#include "store.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#include <set>

#include "../third_party/sqlite/sqlite3.h"
#include "auth.h"

namespace i2m {
namespace {

constexpr int APP_ID = 0x49324d31, SCHEMA = 1;                                // "I2M1"：認得出是不是我們的檔案
constexpr i64 WEEK = 7 * 86400;
constexpr u64 PART = 65536;                                                   // 沒有整包放在記憶體的時候，一條連線一次拿這麼多
const char* TABLES =
    "CREATE TABLE engine(hash TEXT PRIMARY KEY, bytes INTEGER NOT NULL, data BLOB NOT NULL, at INTEGER NOT NULL) STRICT;"
    "CREATE TABLE scene(id TEXT PRIMARY KEY, title TEXT NOT NULL, list TEXT NOT NULL, meta TEXT NOT NULL, bytes INTEGER NOT NULL, ord INTEGER NOT NULL, at INTEGER NOT NULL) STRICT;"
    "CREATE TABLE piece(hash TEXT NOT NULL, seq INTEGER NOT NULL, data BLOB NOT NULL, PRIMARY KEY(hash, seq)) STRICT;"
    "CREATE TABLE uses(scene TEXT NOT NULL, hash TEXT NOT NULL, PRIMARY KEY(scene, hash)) STRICT, WITHOUT ROWID;"
    "CREATE INDEX uses_hash ON uses(hash);"
    "CREATE TABLE x_set(k TEXT PRIMARY KEY, v TEXT NOT NULL) STRICT, WITHOUT ROWID;"
    "CREATE TABLE x_login(token BLOB PRIMARY KEY, until INTEGER NOT NULL) STRICT, WITHOUT ROWID;"
    "CREATE TABLE x_upload(id TEXT PRIMARY KEY, dir TEXT NOT NULL, at INTEGER NOT NULL) STRICT;"
    "CREATE TABLE x_need(up TEXT NOT NULL, hash TEXT NOT NULL, bytes INTEGER NOT NULL, PRIMARY KEY(up, hash)) STRICT, WITHOUT ROWID;"
    "CREATE INDEX x_need_hash ON x_need(hash);"
    "CREATE TABLE x_cam(scene TEXT NOT NULL, name TEXT NOT NULL, shots TEXT NOT NULL, at INTEGER NOT NULL, PRIMARY KEY(scene, name)) STRICT, WITHOUT ROWID;";

i64 pragma(Db& db, const char* sql) { Query q(db, sql); return q.row() ? q.i(0) : -1; }
u64 sizeOf(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 ? (u64)st.st_size : 0; }
i64 clockNow() { return (i64)time(nullptr); }
bool owns(const Json& m, const char* what) { for (auto& x : m["own"].a) if (x.str() == what) return true; return false; }
// 存進資料庫的 meta 一律由檢查過的欄位重新組，不留檔案裡的原文
std::string metaOf(const SceneRow& s) {
    Json m = Json::obj(), own = Json::arr(); if (!s.about.empty()) m.set("about", Json(s.about)); if (!s.cover.empty()) m.set("cover", Json(s.cover)); if (s.hidden) m.set("hidden", Json(true)); if (s.ownTitle) own.push(Json("title")); if (s.ownAbout) own.push(Json("about")); if (s.ownCover) own.push(Json("cover")); if (own.size()) m.set("own", own); return m.dump();
}
std::string failed(int* status, int code, const std::string& why) { *status = code; return why; }

}  // namespace

bool Db::fail() { code = sqlite3_extended_errcode(h) & 0xFF; err = sqlite3_errmsg(h); busy |= code == SQLITE_BUSY || code == SQLITE_LOCKED; return false; }
bool Db::exec(const char* sql) { return sqlite3_exec(h, sql, nullptr, nullptr, nullptr) == SQLITE_OK || fail(); }
bool Db::write(const char* sql) { sqlite3_busy_timeout(h, writeWait); const bool ok = exec(sql); sqlite3_busy_timeout(h, readWait); return ok; }
void Db::patience(int read, int write) { readWait = read; writeWait = write; sqlite3_busy_timeout(h, read); }
void Db::close() { for (auto& q : ready) sqlite3_finalize(q.second); ready.clear(); if (h) sqlite3_close(h); h = nullptr; }
bool Db::raw(const std::string& path, bool readOnly) {
    close(); const mode_t old = umask(077); const int r = sqlite3_open_v2(path.c_str(), &h, readOnly ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr); umask(old); if (!h) { err = "記憶體不夠"; return false; } if (r != SQLITE_OK) return fail();
    sqlite3_busy_timeout(h, readWait); sqlite3_db_config(h, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr); sqlite3_db_config(h, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr); return exec("PRAGMA cell_size_check=ON") && exec("SELECT count(*) FROM sqlite_schema");
}
bool Db::open(const std::string& path, bool readOnly, std::string* why) {
    err.clear(); const mode_t old = umask(077); bool ok = raw(path, readOnly);      // 裡面有密碼的雜湊：別的使用者不能讀
    i64 id = -1, tables = -1; if (ok) { id = pragma(*this, "PRAGMA application_id"); tables = pragma(*this, "SELECT count(*) FROM sqlite_schema"); ok = id >= 0 && tables >= 0; }
    if (ok && !tables && !readOnly) ok = exec("PRAGMA page_size=16384") && exec("PRAGMA auto_vacuum=INCREMENTAL") && exec("PRAGMA journal_mode=WAL") && exec(strf("BEGIN IMMEDIATE; %s PRAGMA application_id=%d; PRAGMA user_version=%d; COMMIT", TABLES, APP_ID, SCHEMA).c_str());
    else if (ok && id != APP_ID) { ok = false; err = "這個檔不是 img2movie 網站的資料庫"; }
    else if (ok && pragma(*this, "PRAGMA user_version") > SCHEMA) { ok = false; err = "這個資料庫是比較新的版本建的，請更新 img2movie-site"; }
    if (ok && !readOnly) ok = exec("PRAGMA journal_mode=WAL") && exec("PRAGMA synchronous=NORMAL") && exec("PRAGMA temp_store=MEMORY") && exec("PRAGMA cache_size=-32000");
    umask(old); if (!ok) { if (err.empty()) err = "打不開"; if (why) *why = path + "：" + err; close(); } return ok;
}

Query::Query(Db& d, const char* sql) : db(d) {
    sqlite3_stmt*& q = d.ready[sql]; if (!q && sqlite3_prepare_v3(d.h, sql, -1, SQLITE_PREPARE_PERSISTENT, &q, nullptr) != SQLITE_OK) { d.fail(); LOG("資料庫：%s（%s）", d.err.c_str(), sql); q = nullptr; bad = true; } s = q;
}
Query::~Query() { if (s) { sqlite3_reset(s); sqlite3_clear_bindings(s); } }
Query& Query::text(const std::string& v) { if (s) bad |= sqlite3_bind_text(s, ++n, v.data(), (int)v.size(), SQLITE_TRANSIENT) != SQLITE_OK; return *this; }
Query& Query::blob(const std::string& v) { if (s) bad |= sqlite3_bind_blob(s, ++n, v.data(), (int)v.size(), SQLITE_STATIC) != SQLITE_OK; return *this; }      // 大塊的不再複製一份：呼叫的人要留著它到 run() 結束
Query& Query::num(i64 v) { if (s) bad |= sqlite3_bind_int64(s, ++n, v) != SQLITE_OK; return *this; }
bool Query::row() { if (bad || !s) return false; const int r = sqlite3_step(s); if (r != SQLITE_ROW && r != SQLITE_DONE) { db.fail(); bad = true; if (db.code != SQLITE_BUSY) LOG("資料庫：%s", db.err.c_str()); } return r == SQLITE_ROW; }
bool Query::run() { while (row()) {} return !bad; }
std::string Query::str(int k) const { const void* p = sqlite3_column_blob(s, k); const int b = sqlite3_column_bytes(s, k); return p && b > 0 ? std::string((const char*)p, (size_t)b) : std::string(); }
i64 Query::i(int k) const { return sqlite3_column_int64(s, k); }

bool Store::open(const std::string& p, std::string* err) { path = p; if (!db.open(p, false, err)) return false; tidy(clockNow()); return true; }
u64 Store::version() { return (u64)pragma(db, "PRAGMA data_version") << 32 ^ db.looks; }
std::string Store::trouble(int* status) {
    if (db.code == SQLITE_FULL) return failed(status, 507, "伺服器的磁碟滿了"); if (db.code == SQLITE_BUSY) return failed(status, 503, "資料庫正在忙，等一下再試"); LOG("資料庫寫不進去：%s", db.err.c_str()); return failed(status, 500, "資料庫寫不進去：" + db.err);
}

const std::vector<SceneRow>& Store::scenes() {
    const u64 v = version(); if (v == rowsAt) return rows; std::vector<SceneRow> now; Query q(db, "SELECT id, title, list, meta, bytes, ord, at FROM scene ORDER BY ord, id");
    while (q.row()) {
        SceneRow s; s.id = q.str(0); s.title = q.str(1); s.list = q.str(2); s.meta = q.str(3); s.bytes = (u64)q.i(4); s.ord = q.i(5); s.at = q.i(6); if (!goodId(s.id)) continue; const Json m = Json::parse(s.meta), L = Json::parse(s.list);      // 存進去之前都檢查過，但是資料庫可能是還原別人給的、或舊版寫的，所以拿出來再檢查一次
        s.about = m.str("about", ""); s.cover = m.str("cover", ""); if (!goodPiece(s.cover)) s.cover.clear(); s.hidden = m.boolean("hidden", false); s.ownTitle = owns(m, "title"); s.ownAbout = owns(m, "about"); s.ownCover = owns(m, "cover");
        s.seconds = L["seconds"].num(); if (!(s.seconds >= 0 && s.seconds <= PARCEL_SECONDS)) s.seconds = 0; s.pieces = L["pieces"].size(); const f64 first = L["first"].num(); for (size_t i = 0; (f64)i < first && i < s.pieces && i < 64; i++) { const std::string h = L["pieces"][i][3].str(); if (goodPiece(h)) s.first.push_back(h); } now.push_back(std::move(s));
    }
    if (!q.bad) { rows.swap(now); rowsAt = v; } return rows;                  // 讀不到（資料庫正在忙）就先用手上的，下次再讀
}
const SceneRow* Store::find(const std::string& id) { for (auto& s : scenes()) if (s.id == id) return &s; return nullptr; }
bool Store::shown(const std::string& hash) {
    const u64 v = version(); if (v != shownAt) { std::unordered_set<std::string> now; bool ok = true; for (auto& c : scenes()) if (!c.hidden) { Query q(db, "SELECT hash FROM uses WHERE scene = ?1"); q.text(c.id); while (q.row()) now.insert(q.str(0)); ok &= !q.bad; } if (ok) { shown_.swap(now); shownAt = v; } }
    return shown_.count(hash) > 0;
}

// ── 內容 ──
void Store::forget() { kept.clear(); recent.clear(); }
void Store::fresh() { const i64 v = pragma(db, "PRAGMA data_version"); if (v != keptAt && v >= 0) { keptAt = v; forget(); } }      // 別的程式改過資料庫（例如 remove）：留在記憶體的可能已經刪掉了
std::shared_ptr<const std::string> Store::hold(std::string&& d) {
    struct Block { std::string data; std::shared_ptr<u64> sum; ~Block() { *sum -= data.size(); } }; const auto b = std::make_shared<Block>(); b->data = std::move(d); b->sum = inUse; *inUse += b->data.size(); return {b, &b->data};
}
bool Store::room(u64 n) {      // 騰出 n 個位元組：從最久沒用的開始丟。正在送給人的丟了也不會變少，所以留著
    if (n > cacheMax) return false; for (auto it = recent.end(); *inUse + n > cacheMax && it != recent.begin();) { const auto k = kept.find(*--it); if (k->second.data.use_count() > 1) continue; kept.erase(k); it = recent.erase(it); } return *inUse + n <= cacheMax;
}
u64 Store::size(const std::string& hash, bool engine) {
    fresh(); const auto it = kept.find(engine ? "e" + hash : hash); if (it != kept.end()) return it->second.data->size(); Query q(db, engine ? "SELECT sum(length(data)) FROM engine WHERE hash = ?1" : "SELECT sum(length(data)) FROM piece WHERE hash = ?1"); q.text(hash); return q.row() ? (u64)mmax<i64>(0, q.i(0)) : 0;      // length 只看那一列的開頭，不會讀內容
}
HttpPart Store::part(const std::string& hash, u64 at, u64 most, bool engine) {
    fresh(); const std::string key = engine ? "e" + hash : hash; const auto it = kept.find(key); if (it != kept.end()) { recent.splice(recent.begin(), recent, it->second.at); const auto& d = it->second.data; if (at >= d->size()) return {}; return {d, (size_t)at, (size_t)mmin(most, (u64)d->size() - at)}; }      // 名字就是內容的雜湊，所以留著的一定不會過期
    std::vector<std::pair<i64, u64>> rows; u64 all = 0; { Query q(db, engine ? "SELECT rowid, length(data) FROM engine WHERE hash = ?1" : "SELECT rowid, length(data) FROM piece WHERE hash = ?1 ORDER BY seq"); q.text(hash); while (q.row()) { rows.push_back({q.i(0), (u64)q.i(1)}); all += rows.back().second; } if (q.bad) return {}; }      // 一包可以分成好幾列放
    if (at >= all || !most) return {}; const bool whole = !at && most >= all && room(all); const u64 n = whole ? all : mmin(mmin(most, all - at), PART); std::string d((size_t)n, 0); u64 got = 0, skip = at;
    for (auto& r : rows) {
        if (skip >= r.second) { skip -= r.second; continue; } const u64 k = mmin(n - got, r.second - skip); sqlite3_blob* b = nullptr; int e = sqlite3_blob_open(db.h, "main", engine ? "engine" : "piece", "data", r.first, 0, &b); if (e == SQLITE_OK) e = sqlite3_blob_read(b, &d[(size_t)got], (int)k, (int)skip); if (e != SQLITE_OK) db.fail(); sqlite3_blob_close(b); if (e != SQLITE_OK) { if (db.code != SQLITE_BUSY) LOG("資料庫：%s", db.err.c_str()); return {}; }
        got += k; skip = 0; if (got == n) break; }
    loaded += n; const auto p = hold(std::move(d)); if (whole) { recent.push_front(key); kept[key] = {p, recent.begin()}; } return {p, 0, (size_t)n};
}
std::shared_ptr<const std::string> Store::piece(const std::string& hash) {
    const u64 n = size(hash); if (!n) return nullptr; HttpPart p = part(hash, 0, n); if (p.data && !p.at && p.data->size() == n) return p.data; std::string d; while (d.size() < n) { p = part(hash, d.size(), n - d.size()); if (!p.data) return nullptr; d.append(*p.data, p.at, p.n); } return std::make_shared<const std::string>(std::move(d));
}
Store::Look Store::look(const std::string& hash) {      // 名字就是內容的雜湊：看過一次就記住，不會變
    const auto it = looks_.find(hash); if (it != looks_.end()) return it->second; const auto d = piece(hash); if (!d) return {}; if (looks_.size() > 20000) looks_.clear(); Look k; k.type = pictureType(*d, &k.w, &k.h); return looks_[hash] = k;
}

bool Store::putEngine(const std::string& hash, const std::string& gz, u64 bytes) {
    { Query q(db, "SELECT hash FROM engine ORDER BY at DESC, rowid DESC LIMIT 1"); if (q.row() && q.str(0) == hash) return true; }
    Change c(db); const i64 now = clockNow(); return c.open && Query(db, "INSERT INTO engine(hash, bytes, data, at) VALUES(?1, ?2, ?3, ?4) ON CONFLICT(hash) DO UPDATE SET at = excluded.at").text(hash).num((i64)bytes).blob(gz).num(now).run() && Query(db, "DELETE FROM engine WHERE hash <> ?1 AND hash NOT IN (SELECT hash FROM engine WHERE hash <> ?1 ORDER BY at DESC, rowid DESC LIMIT 2)").text(hash).run() && c.done();
}
Space Store::space() {
    const u64 v = (u64)pragma(db, "PRAGMA data_version") << 32 ^ db.changes; if (v != spaceAt) { Query q(db, "SELECT coalesce(sum(length(data)), 0) FROM piece"); space_.scenes = q.row() ? (u64)q.i(0) : 0; spaceAt = v; }
    space_.file = sizeOf(path) + sizeOf(path + "-wal"); struct statvfs f; if (statvfs(dirOf(path).c_str(), &f) == 0) space_.free = (u64)f.f_bavail * f.f_frsize; space_.limit = limit; return space_;
}

std::string Store::begin(const std::string& dir, Parcel& p, std::vector<std::string>& need, int* status) {
    need.clear(); std::string e; if (!parseParcel(dir, p, &e)) return failed(status, 422, e); u64 left = 0; std::vector<std::pair<std::string, u32>> want;
    for (auto& it : p.pieces) { Query q(db, "SELECT sum(length(data)) FROM piece WHERE hash = ?1"); q.text(it.first); const i64 have = q.row() ? q.i(0) : 0; if (!have) { need.push_back(it.first); left += it.second; } else if (have != (i64)it.second) return failed(status, 422, "目錄寫的大小和內容對不上：" + it.first); }
    { Query q(db, "SELECT coalesce(sum(bytes), 0) FROM x_need WHERE up <> ?1 AND hash NOT IN (SELECT hash FROM piece)"); q.text(p.id); if (q.row()) left += (u64)q.i(0); }      // 別的上傳還沒傳到的也要算進去
    const Space s = space(); if (limit && s.scenes + left > limit) return failed(status, 507, "放不下：已經用了 " + std::to_string(s.scenes / 1000000) + " MB，上限是 " + std::to_string(limit / 1000000) + " MB"); if (s.free && s.free < left + (64u << 20)) return failed(status, 507, "伺服器的磁碟快滿了");
    Change c(db); bool ok = c.open && Query(db, "INSERT INTO x_upload(id, dir, at) VALUES(?1, ?2, ?3) ON CONFLICT(id) DO UPDATE SET dir = excluded.dir, at = excluded.at").text(p.id).text(dir).num(clockNow()).run() && Query(db, "DELETE FROM x_need WHERE up = ?1").text(p.id).run();
    for (auto& it : p.pieces) ok = ok && Query(db, "INSERT INTO x_need(up, hash, bytes) VALUES(?1, ?2, ?3)").text(p.id).text(it.first).num(it.second).run();      // 已經有的也列進去：上傳到一半的時候，別人刪掉另一個場景不能把共用的包帶走
    ok = ok && sweep(); if (ok && c.done()) { *status = 200; return ""; } return trouble(status);      // 換了一個檔重傳：前一次傳上來、現在用不到的就不要了
}
std::string Store::put(const std::string& hash, const std::string& data, int* status) {
    i64 want = -1; { Query q(db, "SELECT bytes FROM x_need WHERE hash = ?1 LIMIT 1"); q.text(hash); if (q.row()) want = q.i(0); } if (want < 0) return failed(status, 409, "現在沒有在等這一包，請重新選一次檔案");
    if ((i64)data.size() != want || pieceName(data) != hash) return failed(status, 422, "這一包在路上壞了，請再送一次");
    Change c(db); if (c.open && Query(db, "INSERT INTO piece(hash, seq, data) VALUES(?1, 0, ?2) ON CONFLICT DO NOTHING").text(hash).blob(data).run() && c.done(false)) { *status = 200; return ""; } return trouble(status);
}
std::string Store::finish(const std::string& id, int* status) {
    std::string dir, e; { Query q(db, "SELECT dir FROM x_upload WHERE id = ?1"); q.text(id); if (q.row()) dir = q.str(0); } Parcel p; if (dir.empty() || !parseParcel(dir, p, &e)) return failed(status, 409, "沒有正在上傳的這個場景，請重新選一次檔案");
    { Query q(db, "SELECT count(*) FROM x_need WHERE up = ?1 AND hash NOT IN (SELECT hash FROM piece)"); q.text(id); const i64 n = q.row() ? q.i(0) : -1; if (n) return failed(status, 409, "還差 " + std::to_string(n) + " 包沒有傳到"); }
    SceneRow m; m.title = p.title; m.about = p.about; m.cover = p.cover; if (const SceneRow* old = find(id)) {      // 更新：在網站上改過的、新的一版沒寫的，留著原本的
        m.ord = old->ord; m.hidden = old->hidden; m.ownTitle = old->ownTitle; m.ownAbout = old->ownAbout; m.ownCover = old->ownCover; if (m.ownTitle) m.title = old->title; if (m.ownAbout || m.about.empty()) m.about = old->about; if (m.ownCover || m.cover.empty()) m.cover = old->cover; }
    else { Query q(db, "SELECT coalesce(min(ord), 1) - 1 FROM scene"); m.ord = q.row() ? q.i(0) : 0; }      // 新的排最前面
    Change c(db); bool ok = c.open && Query(db, "INSERT INTO scene(id, title, list, meta, bytes, ord, at) VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7) ON CONFLICT(id) DO UPDATE SET title = excluded.title, list = excluded.list, meta = excluded.meta, bytes = excluded.bytes, at = excluded.at").text(id).text(m.title).text(p.list).text(metaOf(m)).num((i64)p.bytes()).num(m.ord).num(clockNow()).run()
        && Query(db, "DELETE FROM uses WHERE scene = ?1").text(id).run() && Query(db, "INSERT INTO uses(scene, hash) SELECT up, hash FROM x_need WHERE up = ?1").text(id).run() && (m.cover.empty() || Query(db, "INSERT INTO uses(scene, hash) SELECT ?1, ?2 WHERE EXISTS (SELECT 1 FROM piece WHERE hash = ?2) ON CONFLICT DO NOTHING").text(id).text(m.cover).run())
        && Query(db, "DELETE FROM x_need WHERE up = ?1").text(id).run() && Query(db, "DELETE FROM x_upload WHERE id = ?1").text(id).run() && sweep(); if (ok && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::cancel(const std::string& id, int* status) { Change c(db); if (c.open && Query(db, "DELETE FROM x_need WHERE up = ?1").text(id).run() && Query(db, "DELETE FROM x_upload WHERE id = ?1").text(id).run() && sweep() && c.done()) { *status = 200; return ""; } return trouble(status); }
bool Store::sweep() { const bool ok = Query(db, "DELETE FROM piece WHERE hash NOT IN (SELECT hash FROM uses) AND hash NOT IN (SELECT hash FROM x_need)").run(); if (sqlite3_changes(db.h) > 0) forget(); return ok; }      // 沒有人用的才刪；記憶體裡的也要忘掉，不然刪掉的場景還拿得到
std::string Store::edit(const std::string& id, const std::string* title, const std::string* about, const bool* hidden, int* status) {
    const SceneRow* s = find(id); if (!s) return failed(status, 404, "沒有這個場景"); if (title && (title->empty() || !goodText(*title, 240) || title->find('\n') != std::string::npos)) return failed(status, 422, "名稱不能空白，最多大約 80 個字"); if (about && !goodText(*about, 2000)) return failed(status, 422, "說明最多大約 600 個字");
    SceneRow m = *s; if (title && *title != m.title) { m.title = *title; m.ownTitle = true; } if (about && *about != m.about) { m.about = *about; m.ownAbout = true; } if (hidden) m.hidden = *hidden;
    Change c(db); if (c.open && Query(db, "UPDATE scene SET title = ?2, meta = ?3 WHERE id = ?1").text(id).text(m.title).text(metaOf(m)).run() && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::cover(const std::string& id, const std::string& pic, int* status) {
    const SceneRow* s = find(id); if (!s) return failed(status, 404, "沒有這個場景"); if (!pictureType(pic)) return failed(status, 422, "封面要是 JPEG、PNG 或 WebP 圖片"); if (limit && space().scenes + pic.size() > limit) return failed(status, 507, "放不下：空間用完了"); const std::string h = pieceName(pic), was = s->cover; bool shared = false; { const Json L = Json::parse(s->list); for (auto& q : L["pieces"].a) shared |= q[3].str() == was; }
    SceneRow m = *s; m.cover = h; m.ownCover = true; Change c(db); const bool ok = c.open && Query(db, "INSERT INTO piece(hash, seq, data) VALUES(?1, 0, ?2) ON CONFLICT DO NOTHING").text(h).blob(pic).run() && (was.empty() || shared || Query(db, "DELETE FROM uses WHERE scene = ?1 AND hash = ?2").text(id).text(was).run())
        && Query(db, "INSERT INTO uses(scene, hash) VALUES(?1, ?2) ON CONFLICT DO NOTHING").text(id).text(h).run() && Query(db, "UPDATE scene SET meta = ?2 WHERE id = ?1").text(id).text(metaOf(m)).run() && sweep(); if (ok && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::order(const std::vector<std::string>& ids, int* status) {
    std::vector<std::string> all = ids; std::set<std::string> seen(ids.begin(), ids.end()); if (seen.size() != ids.size()) return failed(status, 422, "同一個場景列了兩次"); for (auto& s : scenes()) if (!seen.count(s.id)) all.push_back(s.id);      // 沒列到的（剛好別人新增的）排後面
    Change c(db); bool ok = c.open; for (size_t i = 0; i < all.size(); i++) ok = ok && Query(db, "UPDATE scene SET ord = ?2 WHERE id = ?1").text(all[i]).num((i64)i).run(); if (ok && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::erase(const std::string& id, int* status) {
    if (!find(id)) return failed(status, 404, "沒有這個場景"); Change c(db); const bool ok = c.open && Query(db, "DELETE FROM scene WHERE id = ?1").text(id).run() && Query(db, "DELETE FROM uses WHERE scene = ?1").text(id).run() && Query(db, "DELETE FROM x_cam WHERE scene = ?1").text(id).run() && sweep(); if (ok && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::vector<UploadRow> Store::uploads() {
    std::vector<UploadRow> v; { Query q(db, "SELECT id, CASE WHEN json_valid(dir) THEN json_extract(dir, '$.title') ELSE id END, at FROM x_upload ORDER BY at DESC"); while (q.row()) { UploadRow u; u.id = q.str(0); u.title = q.str(1); u.at = q.i(2); v.push_back(u); } }
    for (auto& u : v) { Query q(db, "SELECT count(*), sum(bytes), coalesce(sum(n.hash NOT IN (SELECT hash FROM piece)), 0), coalesce(sum(CASE WHEN n.hash NOT IN (SELECT hash FROM piece) THEN bytes END), 0) FROM x_need n WHERE up = ?1"); q.text(u.id); if (q.row()) { u.pieces = (size_t)q.i(0); u.bytes = (u64)q.i(1); u.left = (size_t)q.i(2); u.leftBytes = (u64)q.i(3); } } return v;
}
std::vector<CamRow> Store::cams() { std::vector<CamRow> v; Query q(db, "SELECT scene, name, at FROM x_cam ORDER BY scene, at DESC"); while (q.row()) v.push_back({q.str(0), q.str(1), q.i(2)}); return v; }
bool Store::cam(const std::string& scene, const std::string& name, std::string& shots) { Query q(db, "SELECT shots FROM x_cam WHERE scene = ?1 AND name = ?2"); q.text(scene).text(name); if (!q.row()) return false; shots = q.str(0); return true; }
std::string Store::keepCam(const std::string& scene, const std::string& name, const std::string& shots, int* status) {
    if (!find(scene)) return failed(status, 404, "沒有這個場景"); if (name.empty() || !goodText(name, 120) || name.find('\n') != std::string::npos) return failed(status, 422, "鏡頭的名字不能空白，最多 40 個字"); { Query q(db, "SELECT count(*) FROM x_cam WHERE scene = ?1 AND name <> ?2"); q.text(scene).text(name); if (q.row() && q.i(0) >= 200) return failed(status, 409, "這個場景已經存了 200 組鏡頭，先刪掉一些"); }
    Change c(db); if (c.open && Query(db, "INSERT INTO x_cam(scene, name, shots, at) VALUES(?1, ?2, ?3, ?4) ON CONFLICT(scene, name) DO UPDATE SET shots = excluded.shots, at = excluded.at").text(scene).text(name).text(shots).num(clockNow()).run() && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::dropCam(const std::string& scene, const std::string& name, int* status) { Change c(db); if (c.open && Query(db, "DELETE FROM x_cam WHERE scene = ?1 AND name = ?2").text(scene).text(name).run() && c.done()) { *status = 200; return ""; } return trouble(status); }

std::string Store::get(const char* k) { Query q(db, "SELECT v FROM x_set WHERE k = ?1"); q.text(k); return q.row() ? q.str(0) : ""; }
bool Store::set(const char* k, const std::string& v) { Change c(db); return c.open && Query(db, "INSERT INTO x_set(k, v) VALUES(?1, ?2) ON CONFLICT(k) DO UPDATE SET v = excluded.v").text(k).text(v).run() && c.done(); }
bool Store::changePass(const std::string& v) { Change c(db); return c.open && Query(db, "INSERT INTO x_set(k, v) VALUES('pass', ?1) ON CONFLICT(k) DO UPDATE SET v = excluded.v").text(v).run() && Query(db, "DELETE FROM x_login").run() && c.done(false); }
int Store::login(const std::string& token, i64 until, const std::string& pass) {
    Change c(db); if (!c.open) return db.code == SQLITE_BUSY ? 503 : 500; const std::string h = sha256(token); if (!Query(db, "INSERT INTO x_login(token, until) SELECT ?1, ?2 WHERE EXISTS (SELECT 1 FROM x_set WHERE k = 'pass' AND v = ?3)").blob(h).num(until).text(pass).run()) return 500; if (sqlite3_changes(db.h) != 1) return 401;
    return Query(db, "DELETE FROM x_login WHERE token NOT IN (SELECT token FROM x_login ORDER BY until DESC LIMIT 50)").run() && c.done(false) ? 200 : 500;
}
bool Store::logged(const std::string& token, i64 now) { if (token.empty()) return false; const std::string h = sha256(token); Query q(db, "SELECT 1 FROM x_login WHERE token = ?1 AND until > ?2"); q.blob(h).num(now); return q.row(); }
bool Store::logout(const std::string& token) { const std::string h = sha256(token); Change c(db); return c.open && Query(db, "DELETE FROM x_login WHERE token = ?1").blob(h).run() && c.done(false); }
void Store::tidy(i64 now) { Change c(db); if (c.open && Query(db, "DELETE FROM x_login WHERE until <= ?1").num(now).run() && Query(db, "DELETE FROM x_need WHERE up IN (SELECT id FROM x_upload WHERE at < ?1)").num(now - WEEK).run() && Query(db, "DELETE FROM x_upload WHERE at < ?1").num(now - WEEK).run() && sweep()) c.done(); }
bool Store::shrink(int pages) { if (pragma(db, "PRAGMA freelist_count") <= 0) return false; return db.write(strf("PRAGMA incremental_vacuum(%d)", pages).c_str()) && pragma(db, "PRAGMA freelist_count") > 0; }

namespace {
bool sameFile(const std::string& a, const std::string& b) { struct stat x, y; return stat(a.c_str(), &x) == 0 && stat(b.c_str(), &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino; }      // 路徑寫法不同、連結、大小寫都看得出來
void toDisk(const std::string& p) { const int fd = ::open(p.c_str(), O_RDONLY | O_CLOEXEC); if (fd >= 0) { fsync(fd); ::close(fd); } }
void removeDb(const std::string& p) { for (const char* x : {"", "-journal", "-wal", "-shm"}) unlink((p + x).c_str()); }
bool healthy(Db& d) { Query q(d, "PRAGMA integrity_check"); return q.row() && q.str(0) == "ok"; }
// 目的地本來就有檔案：只蓋掉以前的備份。別的檔、任何網站正在用（或用過）的資料庫都不碰
std::string notBackup(const std::string& p) {
    Db d; std::string e; for (const char* x : {"-wal", "-shm", "-journal"}) if (fileExists(p + x)) return p + " 是網站正在用的資料庫（旁邊有 " + x + "），不是備份。換一個檔名"; if (!d.open(p, true, &e)) return p + " 已經存在，而且不是這個網站的備份。換一個檔名"; d.close();
    u8 b[20] = {}; const int fd = ::open(p.c_str(), O_RDONLY | O_CLOEXEC); const bool ok = fd >= 0 && pread(fd, b, 20, 0) == 20; if (fd >= 0) ::close(fd); if (!ok || b[18] != 1 || b[19] != 1) return p + " 是網站用的資料庫，不是備份。換一個檔名";      // 檔頭這兩格：網站用的是 2（WAL），備份是 1
    d.readWait = d.writeWait = 0; if (!d.raw(p, false) || !d.exec("BEGIN EXCLUSIVE")) return p + " 正被別的程式打開。先關掉它，或換一個檔名"; d.exec("ROLLBACK"); return "";
}
}  // namespace

bool backupDb(const std::string& from, const std::string& to, std::string* err) {
    if (!fileExists(from)) { *err = "找不到資料庫：" + from; return false; } if (sameFile(from, to)) { *err = to + " 就是網站現在用的資料庫，不能備份到自己身上。換一個檔名"; return false; } if (fileExists(to) && !(*err = notBackup(to)).empty()) return false;
    Db db; if (!db.open(from, false, err)) return false; const std::string tmp = to + strf(".%d.tmp", (int)getpid()); removeDb(tmp); const mode_t old = umask(077); bool ok; { Query q(db, "VACUUM INTO ?1"); q.text(tmp); ok = q.run(); } if (!ok) *err = "備份不了：" + db.err;
    if (ok) { Db d; ok = d.raw(tmp, false) && d.exec("PRAGMA secure_delete=ON") && d.exec("DELETE FROM x_login") && healthy(d); if (!ok) *err = "備份不了：寫出來的檔案檢查不過（" + (d.err.empty() ? std::string("資料庫本身可能壞了") : d.err) + "）。原本的備份沒有動"; }      // 登入的憑證不必跟著備份走
    umask(old); if (ok) { toDisk(tmp); ok = rename(tmp.c_str(), to.c_str()) == 0; if (!ok) *err = "備份不了：寫不進 " + to; else toDisk(dirOf(to)); } if (!ok) removeDb(tmp); return ok;
}
bool restoreDb(const std::string& from, const std::string& to, std::string* err) {
    if (!fileExists(from)) { *err = "找不到備份檔：" + from; return false; } if (sameFile(from, to)) { *err = from + " 就是網站現在用的資料庫，不是備份"; return false; } { Db a; if (!a.open(from, true, err)) return false; if (!healthy(a)) { *err = "備份檔壞了，沒有動原來的資料庫"; return false; } }
    // 先在旁邊建一個新的，把內容一張表一張表抄過去，再一次換上：備份裡登入過的憑證、多出來的東西（別人給的檔可能有）都不會跟著進來，中間也沒有「舊憑證還能用」的空檔
    const std::string tmp = to + strf(".%d.tmp", (int)getpid()); removeDb(tmp); bool ok; { Db t; ok = t.open(tmp, false, err); if (ok) { { Query q(t, "ATTACH ?1 AS old"); q.text(from); ok = q.run(); } ok = ok && t.exec("BEGIN IMMEDIATE"); for (const char* x : {"engine(hash, bytes, data, at)", "scene(id, title, list, meta, bytes, ord, at)", "piece(hash, seq, data)", "uses(scene, hash)", "x_set(k, v)", "x_upload(id, dir, at)", "x_need(up, hash, bytes)", "x_cam(scene, name, shots, at)"}) { const std::string s = x, n = s.substr(0, s.find('(')), c = s.substr(n.size() + 1, s.size() - n.size() - 2); ok = ok && t.exec(("INSERT INTO main." + s + " SELECT " + c + " FROM old." + n + (n == "engine" ? " ORDER BY at, rowid" : "")).c_str()); } ok = ok && t.exec("COMMIT") && t.exec("DETACH old");
        if (!ok) *err = "還原不了：" + t.err + "。沒有動原來的資料庫"; }
        Db b; if (ok) ok = b.open(to, false, err); if (ok) { sqlite3_backup* k = sqlite3_backup_init(b.h, "main", t.h, "main"); const int r = k ? sqlite3_backup_step(k, -1) : SQLITE_ERROR; if (k) sqlite3_backup_finish(k); ok = r == SQLITE_DONE; if (!ok) *err = std::string("還原不了：") + (r == SQLITE_BUSY ? "資料庫正被別的程式占著，等一下再試" : sqlite3_errmsg(b.h)); } }
    removeDb(tmp); return ok;
}

}  // namespace i2m
