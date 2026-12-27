#include "store.h"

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
// meta 裡的 own：在網站上改過的項目。再上傳新的一版時，這幾項留著網站上的
bool owns(const Json& m, const char* what) { for (auto& x : m["own"].a) if (x.str() == what) return true; return false; }
void own(Json& m, const char* what) { if (owns(m, what)) return; Json l = m["own"].isArr() ? m["own"] : Json::arr(); l.push(Json(what)); m.set("own", l); }
Json metaOf(const std::string& s) { Json m = Json::parse(s); return m.isObj() ? m : Json::obj(); }
std::string failed(int* status, int code, const std::string& why) { *status = code; return why; }

}  // namespace

bool Db::fail() { code = sqlite3_extended_errcode(h) & 0xFF; err = sqlite3_errmsg(h); return false; }
bool Db::exec(const char* sql) { return sqlite3_exec(h, sql, nullptr, nullptr, nullptr) == SQLITE_OK || fail(); }
void Db::close() { for (auto& q : ready) sqlite3_finalize(q.second); ready.clear(); if (h) sqlite3_close(h); h = nullptr; }
bool Db::open(const std::string& path, bool readOnly, std::string* why) {
    close(); const mode_t old = umask(077);                                   // 裡面有密碼的雜湊：別的使用者不能讀
    const int r = sqlite3_open_v2(path.c_str(), &h, readOnly ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr); bool ok = r == SQLITE_OK;
    if (ok) { sqlite3_busy_timeout(h, 5000); sqlite3_db_config(h, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr); sqlite3_db_config(h, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr); ok = exec("PRAGMA cell_size_check=ON") && exec("SELECT count(*) FROM sqlite_schema"); }
    i64 id = -1, tables = -1; if (ok) { id = pragma(*this, "PRAGMA application_id"); tables = pragma(*this, "SELECT count(*) FROM sqlite_schema"); ok = id >= 0 && tables >= 0; }
    if (ok && !tables && !readOnly) ok = exec("PRAGMA page_size=16384") && exec("PRAGMA auto_vacuum=INCREMENTAL") && exec("PRAGMA journal_mode=WAL") && exec(strf("BEGIN IMMEDIATE; %s PRAGMA application_id=%d; PRAGMA user_version=%d; COMMIT", TABLES, APP_ID, SCHEMA).c_str());
    else if (ok && id != APP_ID) { ok = false; err = "這個檔不是 img2movie 網站的資料庫"; }
    else if (ok && pragma(*this, "PRAGMA user_version") > SCHEMA) { ok = false; err = "這個資料庫是比較新的版本建的，請更新 img2movie-site"; }
    if (ok && !readOnly) ok = exec("PRAGMA journal_mode=WAL") && exec("PRAGMA synchronous=NORMAL") && exec("PRAGMA temp_store=MEMORY") && exec("PRAGMA cache_size=-32000");
    umask(old); if (!ok) { if (err.empty()) err = h ? sqlite3_errmsg(h) : "記憶體不夠"; if (why) *why = path + "：" + err; close(); } return ok;
}

Query::Query(Db& d, const char* sql) : db(d) {
    sqlite3_stmt*& q = d.ready[sql]; if (!q && sqlite3_prepare_v3(d.h, sql, -1, SQLITE_PREPARE_PERSISTENT, &q, nullptr) != SQLITE_OK) { d.fail(); LOG("資料庫：%s（%s）", d.err.c_str(), sql); q = nullptr; bad = true; } s = q;
}
Query::~Query() { if (s) { sqlite3_reset(s); sqlite3_clear_bindings(s); } }
Query& Query::text(const std::string& v) { if (s) bad |= sqlite3_bind_text(s, ++n, v.data(), (int)v.size(), SQLITE_TRANSIENT) != SQLITE_OK; return *this; }
Query& Query::blob(const std::string& v) { if (s) bad |= sqlite3_bind_blob(s, ++n, v.data(), (int)v.size(), SQLITE_STATIC) != SQLITE_OK; return *this; }      // 大塊的不再複製一份：呼叫的人要留著它到 run() 結束
Query& Query::num(i64 v) { if (s) bad |= sqlite3_bind_int64(s, ++n, v) != SQLITE_OK; return *this; }
bool Query::row() { if (bad || !s) return false; const int r = sqlite3_step(s); if (r != SQLITE_ROW && r != SQLITE_DONE) { db.fail(); bad = true; LOG("資料庫：%s", db.err.c_str()); } return r == SQLITE_ROW; }
bool Query::run() { while (row()) {} return !bad; }
std::string Query::str(int k) const { const void* p = sqlite3_column_blob(s, k); const int b = sqlite3_column_bytes(s, k); return p && b > 0 ? std::string((const char*)p, (size_t)b) : std::string(); }
i64 Query::i(int k) const { return sqlite3_column_int64(s, k); }

bool Store::open(const std::string& p, std::string* err) { path = p; if (!db.open(p, false, err)) return false; tidy(clockNow()); return true; }
u64 Store::version() { return (u64)pragma(db, "PRAGMA data_version") << 32 ^ db.changes; }
std::string Store::trouble(int* status) {
    if (db.code == SQLITE_FULL) return failed(status, 507, "伺服器的磁碟滿了"); if (db.code == SQLITE_BUSY) return failed(status, 503, "資料庫正在忙，等一下再試"); LOG("資料庫寫不進去：%s", db.err.c_str()); return failed(status, 500, "資料庫寫不進去：" + db.err);
}

const std::vector<SceneRow>& Store::scenes() {
    const u64 v = version(); if (v == rowsAt) return rows; rows.clear(); rowsAt = v; Query q(db, "SELECT id, title, list, meta, bytes, ord, at FROM scene ORDER BY ord, id");
    while (q.row()) {
        SceneRow s; s.id = q.str(0); s.title = q.str(1); s.list = q.str(2); s.meta = q.str(3); s.bytes = (u64)q.i(4); s.ord = q.i(5); s.at = q.i(6); const Json m = metaOf(s.meta), L = Json::parse(s.list); s.about = m.str("about", ""); s.cover = m.str("cover", ""); s.hidden = m.boolean("hidden", false);
        s.seconds = L["seconds"].num(); s.pieces = L["pieces"].size(); for (size_t i = 0, n = (size_t)mmax(0, L.i("first", 0)); i < n && i < s.pieces; i++) { const std::string h = L["pieces"][i][3].str(); if (goodPiece(h)) s.first.push_back(h); } rows.push_back(std::move(s));
    }
    return rows;
}
const SceneRow* Store::find(const std::string& id) { for (auto& s : scenes()) if (s.id == id) return &s; return nullptr; }
std::shared_ptr<const std::string> Store::keep(const std::string& hash, std::string&& data) {
    auto p = std::make_shared<const std::string>(std::move(data)); if (p->size() > cacheMax / 4) return p; recent.push_front(hash); kept[hash] = {p, recent.begin()}; keptBytes += p->size();
    while (keptBytes > cacheMax) { const auto it = kept.find(recent.back()); keptBytes -= it->second.data->size(); kept.erase(it); recent.pop_back(); } return p;
}
std::shared_ptr<const std::string> Store::piece(const std::string& hash) {
    const i64 v = pragma(db, "PRAGMA data_version"); if (v != keptAt) { keptAt = v; forget(); }      // 別的程式改過資料庫（例如 remove）：留在記憶體的可能已經刪掉了
    const auto it = kept.find(hash); if (it != kept.end()) { recent.splice(recent.begin(), recent, it->second.at); return it->second.data; }      // 名字就是內容的雜湊，所以留著的一定不會過期
    std::string d; bool any = false; Query q(db, "SELECT data FROM piece WHERE hash = ?1 ORDER BY seq"); q.text(hash); while (q.row()) { any = true; if (d.empty()) d = q.str(0); else d += q.str(0); } return any && !q.bad ? keep(hash, std::move(d)) : nullptr;
}
std::shared_ptr<const std::string> Store::engine(const std::string& hash) { Query q(db, "SELECT data FROM engine WHERE hash = ?1"); q.text(hash); return q.row() ? std::make_shared<const std::string>(q.str(0)) : nullptr; }
bool Store::putEngine(const std::string& hash, const std::string& gz, u64 bytes) {
    { Query q(db, "SELECT hash FROM engine ORDER BY at DESC, rowid DESC LIMIT 1"); if (q.row() && q.str(0) == hash) return true; }
    Change c(db); const i64 now = clockNow(); return c.open && Query(db, "INSERT INTO engine(hash, bytes, data, at) VALUES(?1, ?2, ?3, ?4) ON CONFLICT(hash) DO UPDATE SET at = excluded.at").text(hash).num((i64)bytes).blob(gz).num(now).run() && Query(db, "DELETE FROM engine WHERE hash <> ?1 AND hash NOT IN (SELECT hash FROM engine WHERE hash <> ?1 ORDER BY at DESC, rowid DESC LIMIT 2)").text(hash).run() && c.done();
}
Space Store::space() {
    const u64 v = version(); if (v != spaceAt) { Query q(db, "SELECT coalesce(sum(length(data)), 0) FROM piece"); space_.scenes = q.row() ? (u64)q.i(0) : 0; spaceAt = v; }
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
    Change c(db); if (c.open && Query(db, "INSERT INTO piece(hash, seq, data) VALUES(?1, 0, ?2) ON CONFLICT DO NOTHING").text(hash).blob(data).run() && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::finish(const std::string& id, int* status) {
    std::string dir, e; { Query q(db, "SELECT dir FROM x_upload WHERE id = ?1"); q.text(id); if (q.row()) dir = q.str(0); } Parcel p; if (dir.empty() || !parseParcel(dir, p, &e)) return failed(status, 409, "沒有正在上傳的這個場景，請重新選一次檔案");
    { Query q(db, "SELECT count(*) FROM x_need WHERE up = ?1 AND hash NOT IN (SELECT hash FROM piece)"); q.text(id); const i64 n = q.row() ? q.i(0) : -1; if (n) return failed(status, 409, "還差 " + std::to_string(n) + " 包沒有傳到"); }
    Json m = metaOf(p.meta); for (const char* k : {"own", "hidden"}) m.set(k, Json()); std::string title = p.title; i64 ord = 0; std::string keepCover;
    const SceneRow* old = find(id); if (old) { const Json was = metaOf(old->meta); ord = old->ord; if (owns(was, "title")) title = old->title; for (const char* k : {"about", "cover"}) if (owns(was, k) || (m[k].isNull() && !was[k].isNull())) m.set(k, was[k]); if (was["own"].isArr()) m.set("own", was["own"]); if (old->hidden) m.set("hidden", Json(true)); keepCover = m.str("cover", ""); }
    else { Query q(db, "SELECT coalesce(min(ord), 1) - 1 FROM scene"); ord = q.row() ? q.i(0) : 0; }      // 新的排最前面
    { Json t = Json::obj(); for (size_t i = 0; i < m.k.size(); i++) if (!m.a[i].isNull()) t.set(m.k[i], m.a[i]); m = t; }
    Change c(db); bool ok = c.open && Query(db, "INSERT INTO scene(id, title, list, meta, bytes, ord, at) VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7) ON CONFLICT(id) DO UPDATE SET title = excluded.title, list = excluded.list, meta = excluded.meta, bytes = excluded.bytes, at = excluded.at").text(id).text(title).text(p.list).text(m.dump()).num((i64)p.bytes()).num(ord).num(clockNow()).run()
        && Query(db, "DELETE FROM uses WHERE scene = ?1").text(id).run() && Query(db, "INSERT INTO uses(scene, hash) SELECT up, hash FROM x_need WHERE up = ?1").text(id).run() && (!goodPiece(keepCover) || Query(db, "INSERT INTO uses(scene, hash) SELECT ?1, ?2 WHERE EXISTS (SELECT 1 FROM piece WHERE hash = ?2) ON CONFLICT DO NOTHING").text(id).text(keepCover).run())
        && Query(db, "DELETE FROM x_need WHERE up = ?1").text(id).run() && Query(db, "DELETE FROM x_upload WHERE id = ?1").text(id).run() && sweep(); if (ok && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::cancel(const std::string& id, int* status) { Change c(db); if (c.open && Query(db, "DELETE FROM x_need WHERE up = ?1").text(id).run() && Query(db, "DELETE FROM x_upload WHERE id = ?1").text(id).run() && sweep() && c.done()) { *status = 200; return ""; } return trouble(status); }
bool Store::sweep() { const bool ok = Query(db, "DELETE FROM piece WHERE hash NOT IN (SELECT hash FROM uses) AND hash NOT IN (SELECT hash FROM x_need)").run(); if (sqlite3_changes(db.h) > 0) forget(); return ok; }      // 沒有人用的才刪；記憶體裡的也要忘掉，不然刪掉的場景還拿得到
void Store::forget() { kept.clear(); recent.clear(); keptBytes = 0; }
std::string Store::edit(const std::string& id, const std::string* title, const std::string* about, const bool* hidden, int* status) {
    const SceneRow* s = find(id); if (!s) return failed(status, 404, "沒有這個場景"); if (title && (title->empty() || !goodText(*title, 240) || title->find('\n') != std::string::npos)) return failed(status, 422, "名稱不能空白，最多大約 80 個字"); if (about && !goodText(*about, 2000)) return failed(status, 422, "說明最多大約 600 個字");
    Json m = metaOf(s->meta); std::string t = s->title; if (title && *title != t) { t = *title; own(m, "title"); } if (about && *about != s->about) { m.set("about", Json(*about)); own(m, "about"); } if (hidden) m.set("hidden", Json(*hidden));
    Change c(db); if (c.open && Query(db, "UPDATE scene SET title = ?2, meta = ?3 WHERE id = ?1").text(id).text(t).text(m.dump()).run() && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::cover(const std::string& id, const std::string& pic, int* status) {
    const SceneRow* s = find(id); if (!s) return failed(status, 404, "沒有這個場景"); if (!pictureType(pic)) return failed(status, 422, "封面要是 JPEG、PNG 或 WebP 圖片"); if (limit && space().scenes + pic.size() > limit) return failed(status, 507, "放不下：空間用完了"); const std::string h = pieceName(pic), was = s->cover; bool shared = false; { const Json L = Json::parse(s->list); for (auto& q : L["pieces"].a) shared |= q[3].str() == was; }
    Json m = metaOf(s->meta); m.set("cover", Json(h)); own(m, "cover"); Change c(db); const bool ok = c.open && Query(db, "INSERT INTO piece(hash, seq, data) VALUES(?1, 0, ?2) ON CONFLICT DO NOTHING").text(h).blob(pic).run() && (was.empty() || shared || Query(db, "DELETE FROM uses WHERE scene = ?1 AND hash = ?2").text(id).text(was).run())
        && Query(db, "INSERT INTO uses(scene, hash) VALUES(?1, ?2) ON CONFLICT DO NOTHING").text(id).text(h).run() && Query(db, "UPDATE scene SET meta = ?2 WHERE id = ?1").text(id).text(m.dump()).run() && sweep(); if (ok && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::order(const std::vector<std::string>& ids, int* status) {
    std::vector<std::string> all = ids; std::set<std::string> seen(ids.begin(), ids.end()); if (seen.size() != ids.size()) return failed(status, 422, "同一個場景列了兩次"); for (auto& s : scenes()) if (!seen.count(s.id)) all.push_back(s.id);      // 沒列到的（剛好別人新增的）排後面
    Change c(db); bool ok = c.open; for (size_t i = 0; i < all.size(); i++) ok = ok && Query(db, "UPDATE scene SET ord = ?2 WHERE id = ?1").text(all[i]).num((i64)i).run(); if (ok && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::string Store::erase(const std::string& id, int* status) {
    if (!find(id)) return failed(status, 404, "沒有這個場景"); Change c(db); const bool ok = c.open && Query(db, "DELETE FROM scene WHERE id = ?1").text(id).run() && Query(db, "DELETE FROM uses WHERE scene = ?1").text(id).run() && Query(db, "DELETE FROM x_cam WHERE scene = ?1").text(id).run() && sweep(); if (ok && c.done()) { *status = 200; return ""; } return trouble(status);
}
std::vector<UploadRow> Store::uploads() {
    std::vector<UploadRow> v; { Query q(db, "SELECT id, json_extract(dir, '$.title'), at FROM x_upload ORDER BY at DESC"); while (q.row()) { UploadRow u; u.id = q.str(0); u.title = q.str(1); u.at = q.i(2); v.push_back(u); } }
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
bool Store::login(const std::string& token, i64 until) { Change c(db); const std::string h = sha256(token); return c.open && Query(db, "INSERT INTO x_login(token, until) VALUES(?1, ?2)").blob(h).num(until).run() && Query(db, "DELETE FROM x_login WHERE token NOT IN (SELECT token FROM x_login ORDER BY until DESC LIMIT 50)").run() && c.done(); }
bool Store::logged(const std::string& token, i64 now) { if (token.empty()) return false; const std::string h = sha256(token); Query q(db, "SELECT 1 FROM x_login WHERE token = ?1 AND until > ?2"); q.blob(h).num(now); return q.row(); }
void Store::logout(const std::string& token) { const std::string h = sha256(token); Change c(db); if (c.open && Query(db, "DELETE FROM x_login WHERE token = ?1").blob(h).run()) c.done(); }
void Store::logoutAll() { Change c(db); if (c.open && Query(db, "DELETE FROM x_login").run()) c.done(); }
void Store::tidy(i64 now) { Change c(db); if (c.open && Query(db, "DELETE FROM x_login WHERE until <= ?1").num(now).run() && Query(db, "DELETE FROM x_need WHERE up IN (SELECT id FROM x_upload WHERE at < ?1)").num(now - WEEK).run() && Query(db, "DELETE FROM x_upload WHERE at < ?1").num(now - WEEK).run() && sweep()) c.done(); }
bool Store::shrink(int pages) { if (pragma(db, "PRAGMA freelist_count") <= 0) return false; return db.exec(strf("PRAGMA incremental_vacuum(%d)", pages).c_str()) && pragma(db, "PRAGMA freelist_count") > 0; }

bool backupDb(const std::string& from, const std::string& to, std::string* err) {
    if (!fileExists(from)) { *err = "找不到資料庫：" + from; return false; } if (fileExists(to)) { Db old; std::string e; if (!old.open(to, true, &e)) { *err = to + " 已經存在，而且不是這個網站的備份。換一個檔名"; return false; } }      // 只蓋掉以前的備份
    Db db; if (!db.open(from, false, err)) return false; const std::string tmp = to + strf(".%d.tmp", (int)getpid()); unlink(tmp.c_str()); const mode_t old = umask(077); bool ok; { Query q(db, "VACUUM INTO ?1"); q.text(tmp); ok = q.run(); } umask(old);
    if (ok && rename(tmp.c_str(), to.c_str()) == 0) return true; unlink(tmp.c_str()); *err = "備份不了：" + (ok ? std::string("寫不進 ") + to : db.err); return false;
}
bool restoreDb(const std::string& from, const std::string& to, std::string* err) {
    Db a, b; if (!a.open(from, true, err)) return false; { Query q(a, "PRAGMA integrity_check"); if (!q.row() || q.str(0) != "ok") { *err = "備份檔壞了，沒有動原來的資料庫"; return false; } } if (!b.open(to, false, err)) return false;
    sqlite3_backup* k = sqlite3_backup_init(b.h, "main", a.h, "main"); int r = k ? sqlite3_backup_step(k, -1) : SQLITE_ERROR; if (k) sqlite3_backup_finish(k); if (r != SQLITE_DONE) { *err = std::string("還原不了：") + sqlite3_errmsg(b.h); return false; } return true;
}

}  // namespace i2m
