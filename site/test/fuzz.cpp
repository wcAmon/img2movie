// 亂數測試：把弄壞的 .i2m、弄壞的要求、亂按的管理功能（包括備份、還原、換密碼）丟給網站，看會不會當掉、資料庫會不會亂掉。
//   fuzz [幾秒，預設 20] [種子，預設用現在的時間]      怎麼編：site/test/README.md（要加 -fsanitize=address,undefined 才抓得到踩到別人記憶體的錯）
// 出錯就印出種子並結束（回 1）；用同一個種子再跑一次，前半（.i2m 和資料庫）會照同樣的順序重來。
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>

#include "../app.h"

#if defined(__SANITIZE_ADDRESS__)
#define CHECKED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define CHECKED 1
#endif
#endif
#ifdef CHECKED
extern "C" void __sanitizer_set_report_fd(void* fd);
#endif

using namespace i2m;

namespace {
std::mt19937_64 R; u64 seed = 0; int pick(int n) { return (int)(R() % (u64)n); }
[[noreturn]] void die(const std::string& why) { printf("✗ %s（種子 %llu）\n", why.c_str(), (unsigned long long)seed); fflush(stdout); _exit(1); }
void must(bool ok, const std::string& why) { if (!ok) die(why); }

// 弄壞一段資料：改位元、刪一段、重複一段、換成容易出事的字、和另一段接在一起
std::string spoil(std::string s, const std::vector<std::string>& more) {
    static const char* ODD[] = {"", "0", "-1", "1e999", "99999999999999999999", "4294967296", "null", "[]", "{}", "\"", "\\", "\\u0000", "\\ud800", "\r\n", "\r\n\r\n", "\n", "\t", "%00", "%2e%2e%2f", "../", "//", "?", "<script>", "' OR 1=1 --", "\xff\xfe", "\xc0\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80", ":", ",", ",]", ",}", "//", "/*", "*/", "1e300", "-1e30", "0.5", "true", "\"id\":\"s1\",", "\"meta\":{},", "\"m\\u0065ta\":{\"cover\":\"<b>\"},", "\"cover\":\"<h1>\",", "\"seconds\":1e30,", "\"first\":9,", "[[[[[[[[[[[[[[[[", "HTTP/1.1", "Content-Length: 5\r\n", "Transfer-Encoding: chunked\r\n", "Range: bytes=0-18446744073709551615\r\n", "Range: bytes=-0\r\n", "X-Forwarded-For: ", "X-Forwarded-For: 1.2.3.4, 9.9.9.9\r\n", "X-Forwarded-For: ::1\r\n", "\r\n\r\n\r\n\r\n\r\n\r\n"};
    for (int k = 1 + pick(4); k-- > 0;) {
        const size_t n = s.size(), a = n ? R() % n : 0, m = n ? mmin<size_t>(n - a, 1 + R() % (pick(4) ? 8 : 400)) : 0;
        switch (pick(9)) {
        case 0: if (n) s[a] = (char)(s[a] ^ (1 << pick(8))); break; case 1: if (n) s[a] = (char)R(); break; case 2: s.erase(a, m); break; case 3: s.insert(a, s.substr(a, m)); break; case 4: s.insert(a, ODD[pick((int)std::size(ODD))]); break; case 5: s.replace(a, m, ODD[pick((int)std::size(ODD))]); break; case 6: s.resize(a); break;
        case 7: if (!more.empty()) { const std::string& o = more[(size_t)pick((int)more.size())]; const size_t b = o.empty() ? 0 : R() % o.size(); s = s.substr(0, a) + o.substr(b); } break; default: { size_t d = s.find_first_of("0123456789", a); if (d != std::string::npos) s[d] = (char)('0' + pick(10)); } }
    }
    return s;
}
template <size_t N> std::string lit(const char (&s)[N]) { return std::string(s, N - 1); }      // 裡面有 0 的字也完整
std::string some(int n) { std::string s((size_t)n, 0); for (char& c : s) c = (char)R(); return s; }
struct Fake { Parcel p; std::map<std::string, std::string> data; };
std::string shared[4];
Fake fake(int k) {
    Fake f; f.p.id = "s" + std::to_string(k); f.p.title = "場景 " + std::to_string(pick(1000)); std::string l; for (int i = 0, n = 1 + pick(6); i < n; i++) { const std::string d = pick(3) ? some(1 + pick(9000)) : shared[pick(4)], h = pieceName(d); if (f.data.emplace(h, d).second) f.p.pieces.push_back({h, (u32)d.size()}); l += strf("%s[%d,0,0,\"%s\",%zu]", i ? "," : "", i, h.c_str(), d.size()); }
    f.p.list = strf("{\"format\":1,\"seconds\":%d,\"first\":1,\"pieces\":[", 1 + pick(90)) + l + "]}"; return f;
}
i64 one(Store& s, const char* sql) { Query q(s.db, sql); return q.row() ? q.i(0) : -1; }
void sane(Store& s, bool deep) {      // 資料庫一定要成立的事
    must(one(s, "SELECT count(*) FROM uses WHERE hash NOT IN (SELECT hash FROM piece)") == 0, "有場景用到的內容不見了"); must(one(s, "SELECT count(*) FROM piece WHERE hash NOT IN (SELECT hash FROM uses) AND hash NOT IN (SELECT hash FROM x_need)") == 0, "有沒人用的內容留著"); must(one(s, "SELECT count(*) FROM uses WHERE scene NOT IN (SELECT id FROM scene)") == 0, "刪掉的場景還佔著內容");
    if (!deep) return; for (auto& c : s.scenes()) { Parcel p; std::string e; Query q(s.db, "SELECT hash FROM uses WHERE scene = ?1"); q.text(c.id); while (q.row()) { const auto d = s.piece(q.str(0)); must(d && pieceName(*d) == q.str(0), "內容和名字不一樣：" + q.str(0)); } } Query q(s.db, "PRAGMA integrity_check"); must(q.row() && q.str(0) == "ok", "資料庫壞了：" + q.str(0));
}

bool twice(const Json& j) { if (j.isObj()) { std::vector<std::string> k = j.k; std::sort(k.begin(), k.end()); if (std::adjacent_find(k.begin(), k.end()) != k.end()) return true; } if (j.isObj() || j.isArr()) for (auto& x : j.a) if (twice(x)) return true; return false; }
// 收下的目錄一定要成立的事：沒有寫兩次的鍵、數字在範圍裡、封面是合格的名字
void sound(const Parcel& p, const std::string& dir) { std::string e; const Json j = Json::parse(dir, &e); must(e.empty() && !twice(j), "收了同一個鍵寫兩次的目錄：" + dir.substr(0, 400)); must(p.seconds >= 0 && p.seconds <= PARCEL_SECONDS && (p.cover.empty() || goodPiece(p.cover)) && goodId(p.id) && goodText(p.title, 240) && goodText(p.about, 2000), "收了不合格的欄位：" + dir.substr(0, 400)); must(dir.find("//") == std::string::npos || dir.find('"') < dir.find("//"), "收了註解"); }

u64 parcels(const std::string& dir, f64 until) {
    std::vector<std::string> good; for (int i = 0; i < 6; i++) { const Fake f = fake(i); std::string e; const std::string p = joinPath(dir, "g"); must(writeParcel(p, f.p, [&](const std::string& h, std::string& d) { d = f.data.at(h); return true; }, &e), e); std::string s; readFile(p, s); good.push_back(s); } u64 n = 0, in = 0, kept = 0; const std::string bad = joinPath(dir, "bad");
    for (; nowSec() < until; n++) {
        const std::string s = spoil(good[(size_t)pick(6)], good); Parcel p; std::string e; { std::ofstream(bad, std::ios::binary) << s; } bool same = true; if (readParcel(bad, p, [&](const std::string& h, const std::string& d) { same &= pieceName(d) == h; return true; }, &e)) { in++; Parcel q; sound(p, parcelHead(p).substr(8)); must(same && goodId(p.id) && p.pieces.size() <= PARCEL_COUNT && parseParcel(parcelHead(p).substr(8), q, &e) && q.id == p.id && q.list == p.list && q.title == p.title, "讀進來的東西自己都讀不回去：" + e); } else must(!e.empty(), "讀不進來卻沒有說為什麼");
        const u32 end = s.size() > 8 ? (u8)s[4] | (u32)(u8)s[5] << 8 | (u32)(u8)s[6] << 16 : 0; for (int k = 0; k < 20; k++) { Parcel t; const std::string d = spoil(s.size() > 8 ? s.substr(8, end) : s, good); if (parseParcel(d, t, &e)) { sound(t, d); kept++; } } rawValue(s, "list"); int w = 0, h = 0; pictureType(spoil(lit("\xFF\xD8\xFF\xE0\x00\x04xx\xFF\xC0\x00\x11\x08\x01\x00\x01\x00") + s.substr(0, 60), good), &w, &h); pictureType(spoil(lit("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\1\0\0\0\1\0"), good), &w, &h); pictureType(spoil(lit("RIFF\0\0\0\0WEBPVP8X\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"), good), &w, &h);
    }
    printf("✓ 弄壞的 .i2m：%llu 個，其中 %llu 個改到不影響內容的地方，照樣讀得進來；另外弄壞目錄 %llu 次，收下的 %llu 個都沒有問題\n", (unsigned long long)n, (unsigned long long)in, (unsigned long long)n * 20, (unsigned long long)kept); return n;
}
u64 stores(const std::string& dir, f64 until) {
    Store s, o; std::string e; const std::string db = joinPath(dir, "s.db"); must(s.open(db, &e) && o.open(db, &e), e); s.limit = o.limit = 200000; s.cacheMax = 20000; const std::string bak = joinPath(dir, "s.bak"); std::vector<Fake> F; for (int i = 0; i < 8; i++) F.push_back(fake(i % 5)); u64 n = 0, ok = 0; std::vector<std::string> dirs; for (auto& f : F) dirs.push_back(parcelHead(f.p).substr(8));
    for (; nowSec() < until; n++) {
        Store& t = pick(5) ? s : o; const int k = pick((int)F.size()), was = 1000; int c = was; const Fake& f = F[(size_t)k]; const std::string id = pick(20) ? f.p.id : spoil(f.p.id, dirs); std::string why; Parcel p; std::vector<std::string> need;      // o：另一個程式同時在改同一個檔
        switch (pick(40) ? pick(14) : 14) {
        case 14: { std::string x; must(!backupDb(db, db, &x) && !x.empty(), "備份到自己身上"); must(backupDb(db, bak, &x), "備份不了：" + x); if (!pick(3)) must(restoreDb(bak, db, &x), "還原不了：" + x); break; }
        case 13: { const std::string token = hexOf(some(32)), pass = "密碼 " + std::to_string(n); const i64 day = 1ll << 40; must(t.changePass(pass) && t.login(token, day, "別的") == 401 && t.login(token, day, pass) == 200 && s.logged(token, 1) && o.logged(token, 1), "登入不對"); must(s.changePass("換過 " + pass) && !o.logged(token, 1) && t.login(token, day, pass) == 401, "換過密碼，舊的還能登入"); break; }
        case 12: { const auto it = std::next(f.data.begin(), pick((int)f.data.size())); const u64 size = t.size(it->first); must(!size || size == it->second.size(), "大小不對"); const u64 at = R() % (it->second.size() + 3), most = 1 + R() % 9000; { const HttpPart q = t.part(it->first, at, most); must(size && at < size ? q.data && q.n && q.n <= most && !q.data->compare(q.at, q.n, it->second, (size_t)at, q.n) : !q.data, "只讀一段讀錯了"); } must(*s.inUse <= s.cacheMax, "留在記憶體的超過上限"); t.shown(it->first); break; }
        case 0: case 1: why = t.begin(dirs[(size_t)k], p, need, &c); break; case 2: why = t.begin(spoil(dirs[(size_t)k], dirs), p, need, &c); break; case 3: case 4: case 5: { auto it = f.data.begin(); std::advance(it, pick((int)f.data.size())); why = t.put(it->first, pick(12) ? it->second : spoil(it->second, dirs), &c); break; }
        case 6: { why = t.begin(dirs[(size_t)k], p, need, &c); for (auto& h : need) if (why.empty()) why = t.put(h, f.data.at(h), &c); if (why.empty()) why = t.finish(f.p.id, &c); break; } case 7: why = t.finish(id, &c); break; case 8: why = t.cancel(id, &c); break; case 9: why = t.erase(id, &c); break;
        case 10: { const std::string a = spoil("新的名字", dirs), b = spoil("說明", dirs); const bool h = pick(2); why = t.edit(id, pick(2) ? &a : nullptr, pick(2) ? &b : nullptr, pick(2) ? &h : nullptr, &c); break; } default: { std::string pic = lit("\xFF\xD8\xFF\xE0\x00\x04xx\xFF\xC0\x00\x11\x08\x01\x00\x01\x00"); pic += some(200); why = pick(2) ? t.cover(id, pick(3) ? pic : spoil(pic, dirs), &c) : t.order({F[(size_t)pick(8)].p.id, id}, &c); } }
        ok += why.empty(); must(why.empty() || (c >= 400 && c < 600 && c != 500), strf("拒絕的時候沒有給對的狀態碼（%d）：", c) + why); if (n % 16 == 0) sane(s, n % 512 == 0); if (n % 200 == 0) { F[(size_t)pick(8)] = fake(pick(5)); dirs.clear(); for (auto& x : F) dirs.push_back(parcelHead(x.p).substr(8)); s.shrink(20); }
    }
    sane(s, true); sane(o, true); printf("✓ 亂按管理功能：%llu 次，成功 %llu 次，資料庫每次都對得起來\n", (unsigned long long)n, (unsigned long long)ok); return n;
}
u64 requests(const std::string& dir, f64 until) {
    Site w; SiteOpt o; o.db = joinPath(dir, "w.db"); o.port = 0; o.limit = 3000000; o.cache = 20000; o.proxy = "127.0.0.1"; std::string e; must(w.open(o, &e) && w.st.set("pass", "scrypt$4$8$1$" + hexOf("salt") + "$" + hexOf(scrypt("密碼密碼密碼密碼", "salt", 4, 8, 1, 32))) && w.listen(&e), e); const std::string token(64, 'a'); must(w.st.login(token, 1ll << 40, w.st.get("pass")) == 200, "登不進去"); const Fake f = fake(1); { Parcel p; std::vector<std::string> need; int c = 0; w.st.begin(parcelHead(f.p).substr(8), p, need, &c); for (auto& h : need) w.st.put(h, f.data.at(h), &c); w.st.finish("s1", &c); }
    const std::string host = "127.0.0.1:" + std::to_string(w.net.port()), eng = w.enginePath, ver = w.ver; std::atomic<bool> end{false}; std::thread th([&] { while (!end) w.step(5); });
    auto dial = [&] { for (int again = 0;; again++) { const int fd = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u16)w.net.port()); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); timeval t{3, 0}; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); if (connect(fd, (sockaddr*)&a, sizeof a) == 0) return fd; const int why = errno; close(fd); must(why == EADDRNOTAVAIL && again < 400, std::string("連不上：") + strerror(why)); usleep(50000); } };      // 連得太快，這台電腦的埠暫時用完了：等一下再連
    auto put = [&](int fd, const std::string& s) { size_t k = 0; while (k < s.size()) { const ssize_t n = send(fd, s.data() + k, s.size() - k, 0); if (n <= 0) return; k += (size_t)n; } };
    auto get = [&](const std::string& p) { return "GET " + p + " HTTP/1.1\r\nHost: " + host + "\r\nAccept-Encoding: gzip\r\nCookie: i2m_login=" + token + "\r\n\r\n"; }; auto post = [&](const std::string& p, const std::string& b) { return "POST /api/" + p + " HTTP/1.1\r\nHost: " + host + "\r\nOrigin: http://" + host + "\r\nX-I2M: 1\r\nCookie: i2m_login=" + token + "\r\nContent-Length: " + std::to_string(b.size()) + "\r\n\r\n" + b; };
    const std::string d = parcelHead(f.p).substr(8), h = f.p.pieces[0].first; const std::vector<std::string> good = {get("/"), get("/s/s1?t=3"), get("/p/" + h), get("/admin"), get("/api/state"), get("/api/cams/s1?name=%E9%8F%A1"), get("/app/" + ver + "/player.mjs"), "HEAD " + eng + " HTTP/1.1\r\nHost: x\r\nRange: bytes=5-90\r\nIf-None-Match: \"a\", W/\"b\"\r\n\r\n", post("upload", d), post("piece/" + h, f.data.at(h)), post("finish/s1", "{}"), post("edit/s1", "{\"title\":\"名\",\"about\":\"說\",\"hidden\":false}"), post("order", "{\"ids\":[\"s1\"]}"), post("site", "{\"name\":\"a\",\"about\":\"b\"}"), post("cams/s1", "{\"name\":\"鏡\",\"shots\":[{\"t\":1}]}"), post("dropcam/s1", "{\"name\":\"鏡\"}"), post("cover/s1", "xx"), post("login", "猜猜看"), post("cancel/s1", "{}"), get("/cover/" + h), "GET /p/" + h + " HTTP/1.1\r\nHost: x\r\nX-Forwarded-For: 10.0.0.7, 192.0.2.9\r\nX-Forwarded-Proto: https\r\nRange: bytes=1-2\r\n\r\n", get("/engine/" + std::string(24, 'a') + ".wasm"),
        "GET /x HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n\x81\x85\1\2\3\4abcde"};
    u64 n = 0, back = 0; for (; nowSec() < until; n++) {
        const int fd = dial(); std::string s; for (int k = 1 + pick(3); k-- > 0;) { const std::string& g = good[(size_t)pick((int)good.size())]; s += pick(4) ? spoil(g, good) : g; } if (pick(3)) put(fd, s); else for (size_t a = 0; a < s.size();) { const size_t m = 1 + R() % 700; put(fd, s.substr(a, m)); a += m; if (!pick(6)) usleep(300); }      // 有時候一次送完，有時候一點一點送
        if (pick(4)) { shutdown(fd, SHUT_WR); char b[65536]; bool any = false; for (int k = 0; k < 40; k++) { const ssize_t r = recv(fd, b, sizeof b, 0); if (r <= 0) break; if (!any) must(!strncmp(b, "HTTP/1.1 ", mmin<size_t>(9, (size_t)r)), "回答不是 HTTP：" + std::string(b, mmin<size_t>(60, (size_t)r))); must(memcmp(b, "HTTP/1.1 500", mmin<size_t>(12, (size_t)r)) != 0 || r < 12, "伺服器自己出錯：" + s.substr(0, 300)); any = true; } back += any; }      // 不然就直接掛斷
        close(fd);
        if (n % 200 == 0) { const int g = dial(); put(g, "GET /robots.txt HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n"); std::string a; char b[4096]; for (ssize_t r; (r = recv(g, b, sizeof b, 0)) > 0;) a.append(b, (size_t)r); close(g); must(a.rfind("HTTP/1.1 200", 0) == 0, "正常的要求沒有回答：" + a.substr(0, 80)); }
    }
    // 沒收完就走的，系統要過一會兒才知道，那幾條先不算
    end = true; th.join(); for (int i = 0; i < 40; i++) w.step(5); size_t live = 0; for (auto& c : w.net.conns_) live += !c.dead && !(c.closing && inKernel(c.fd)); must(live < 8 && w.net.conns_.size() <= w.net.maxConns, strf("對方都走了，還留著 %zu 條連線", live)); sane(w.st, true); printf("✓ 弄壞的要求：%llu 次，有回答的 %llu 次，伺服器都還在\n", (unsigned long long)n, (unsigned long long)back); return n;
}
}  // namespace

int main(int argc, char** argv) {
    char* end = nullptr; const f64 sec = argc > 1 ? strtod(argv[1], &end) : 20; if (argc > 3 || (argc > 1 && (*end || !(sec >= 1)))) { printf("用法：fuzz [幾秒，至少 1，預設 20] [種子]\n"); return 2; }
    seed = argc > 2 ? strtoull(argv[2], nullptr, 10) : (u64)time(nullptr); R.seed(seed); for (auto& s : shared) s = some(3000); char t[] = "/tmp/i2m-fuzz-XXXXXX"; must(mkdtemp(t) != nullptr, "開不了暫存資料夾"); const std::string dir = t; printf("種子 %llu\n", (unsigned long long)seed); fflush(stdout);
#ifdef CHECKED
    __sanitizer_set_report_fd((void*)(intptr_t)dup(2));      // 伺服器自己的記錄不要看，記憶體檢查的報告要看
#endif
    std::set_terminate([] { std::string why = "?"; try { std::rethrow_exception(std::current_exception()); } catch (const std::exception& e) { why = e.what(); } catch (...) {} die("沒有接住的例外：" + why); });
    if (!freopen("/dev/null", "w", stderr)) {} const f64 t0 = nowSec(); parcels(dir, t0 + sec * 0.25); stores(dir, t0 + sec * 0.6); requests(dir, t0 + sec); std::filesystem::remove_all(dir); return 0;
}
