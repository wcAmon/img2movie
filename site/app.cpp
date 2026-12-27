#include "app.h"

#include <time.h>

#include "files.h"

namespace i2m {
namespace {

constexpr i64 STAY = 30 * 86400;                                              // 登入一次可以用多久
const char* COOKIE = "i2m_login";
// 只跑自己的程式、只連自己；引擎要編 WASM、在背景執行緒解場景（blob:），縮圖是 data:
const char* CSP = "default-src 'none'; script-src 'self' 'wasm-unsafe-eval'%s; style-src 'self'; img-src 'self' blob: data:; connect-src 'self'; worker-src 'self' blob:; manifest-src 'self'; base-uri 'none'; form-action 'self'; frame-ancestors 'self'";

bool starts(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }
void head(HttpResponse& r, const char* k, const std::string& v) { r.headers.push_back({k, v}); }
void json(HttpResponse& r, int status, const Json& j) { r.status = status; r.type = "application/json; charset=utf-8"; r.body = j.dump(); head(r, "Cache-Control", "no-store"); }
void say(HttpResponse& r, int status, const std::string& why) { Json j = Json::obj(); if (status < 300) j.set("ok", Json(true)); else j.set("error", Json(why)); json(r, status, j); }
std::string inScript(std::string s) { for (size_t i = 0; (i = s.find('<', i)) != std::string::npos; i += 6) s.replace(i, 1, "\\u003c"); return s; }      // JSON 放進 <script>：小於只會出現在文字裡，寫成 \u003c 意思一樣，但不會提早結束標籤
int hue(const std::string& id) { return (int)(hashStr(id) % 6); }

}  // namespace

std::string esc(const std::string& s) { std::string o; for (char c : s) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '"') o += "&quot;"; else if (c == '\'') o += "&#39;"; else o += c; } return o; }
std::string fillPage(const std::string& t, const std::map<std::string, std::string>& v) {
    std::string o; size_t i = 0; for (;;) { const size_t a = t.find("{{", i); if (a == std::string::npos) return o + t.substr(i); const bool raw = t.compare(a, 3, "{{{") == 0; const char* end = raw ? "}}}" : "}}"; const size_t n = raw ? 3 : 2, b = t.find(end, a); if (b == std::string::npos) return o + t.substr(i); o += t.substr(i, a - i); const auto it = v.find(t.substr(a + n, b - a - n)); if (it != v.end()) o += raw ? it->second : esc(it->second); i = b + n; }
}
std::string lengthText(f64 s) { const int n = (int)(s + 0.5); return strf("%d:%02d", n / 60, n % 60); }
std::string sizeText(u64 b) { return b < 1000000 ? strf("%.0f KB", (f64)b / 1e3) : b < 1000000000 ? strf("%.1f MB", (f64)b / 1e6) : strf("%.2f GB", (f64)b / 1e9); }

Site::~Site() { { std::lock_guard<std::mutex> l(mu); stop = true; } cv.notify_all(); if (worker.joinable()) worker.join(); }
bool Site::open(const SiteOpt& o, std::string* err) {
    opt = o; while (!opt.url.empty() && opt.url.back() == '/') opt.url.pop_back(); st.limit = o.limit; st.cacheMax = o.cache; if (!st.open(o.db, err)) return false;
    size_t n = 0; const SiteFile* F = siteFiles(&n); std::string all, gz; for (size_t i = 0; i < n; i++) {
        Asset a; a.type = mimeType(F[i].name); if (F[i].rawN) a.raw = std::make_shared<const std::string>((const char*)F[i].raw, F[i].rawN); if (F[i].gzN) a.gz = std::make_shared<const std::string>((const char*)F[i].gz, F[i].gzN); const std::string h = pieceName(a.raw ? *a.raw : *a.gz); a.tag = "\"" + h + "\""; all += std::string(F[i].name) + h;
        if (mimeType(F[i].name) == std::string("application/wasm")) { engineName = h; gz = *a.gz; } else files[F[i].name] = a;
    }
    // 播放頁開頭有一小段直接寫在網頁裡的程式（先去拿引擎）。用它的雜湊放行這一段，其他寫在網頁裡的程式一律不跑
    { const std::string t = tpl("scene.html"), a = "<script>"; const size_t i = t.find(a), j = t.find("</script>", i); if (i == std::string::npos || j == std::string::npos) { *err = "scene.html 開頭少了先去拿引擎的那一段"; return false; } const std::string h = sha256(t.substr(i + a.size(), j - i - a.size())); csp = strf(CSP, ""); cspPlay = strf(CSP, (" 'sha256-" + base64((const u8*)h.data(), h.size()) + "'").c_str()); }
    ver = pieceName(all).substr(0, 12); if (engineName.empty()) { *err = "執行檔裡沒有引擎：建置的時候漏了"; return false; } enginePath = "/engine/" + engineName + ".wasm"; u64 bytes = 0; for (int i = 0; i < 4; i++) bytes |= (u64)(u8)gz[gz.size() - 4 + (size_t)i] << (8 * i);      // gzip 的最後四個位元組是解開後的大小
    if (!st.putEngine(engineName, gz, bytes)) { *err = "引擎存不進資料庫：" + st.db.err; return false; }
    net.onHttp = [this](const HttpRequest& q, HttpResponse& r) { try { handle(q, r); } catch (const std::exception& e) { LOG("✗ 沒料到的錯誤（%s %s）：%s", q.method.c_str(), q.path.c_str(), e.what()); r = HttpResponse(); r.status = 500; r.body = "網站出錯了"; } };      // 一個要求出錯，不要讓整個網站停掉
    net.bodyLimit = [this](const HttpRequest& q) { return bodyLimit(q); }; net.maxConns = 4000; net.maxPerIp = 200;
    worker = std::thread([this] { for (;;) { Try t; { std::unique_lock<std::mutex> l(mu); cv.wait(l, [this] { return stop || !todo.empty(); }); if (stop) return; t = todo.front(); todo.pop_front(); } t.ok = checkPass(t.pass, t.saved); t.pass.assign(t.pass.size(), 0); { std::lock_guard<std::mutex> l(mu); done.push_back(t); } net.wake(); } });
    return true;
}
bool Site::listen(std::string* err) { return net.listen(opt.host, opt.port, err); }
void Site::step(int ms) {
    net.poll(more ? mmin(ms, 20) : ms); std::deque<Try> d; { std::lock_guard<std::mutex> l(mu); d.swap(done); } for (auto& t : d) answer(t);
    const f64 now = nowSec(); if (now - tidied > 3600) { tidied = now; st.tidy((i64)time(nullptr)); } if (more || now - shrunk > 5) { shrunk = now; more = st.shrink(200); }      // 一次最多還 200 頁（3 MB）：大的場景刪掉也不會讓別人等
}

// ── 誰來的 ──
std::string Site::cookie(const HttpRequest& q) { const std::string c = q.header("cookie"), k = std::string(COOKIE) + "="; for (size_t i = 0; i < c.size();) { while (i < c.size() && (c[i] == ' ' || c[i] == ';')) i++; const size_t e = mmin(c.find(';', i), c.size()); if (c.compare(i, k.size(), k) == 0) { const std::string v = c.substr(i + k.size(), e - i - k.size()); return v.size() == 64 ? v : ""; } i = e; } return ""; }
Site::Visit Site::visit(const HttpRequest& q) {
    Visit v; v.ip = q.peer; v.host = q.header("host"); if (starts(q.peer, "127.")) {      // 從這台機器連來的才相信這兩個標頭：那是我們自己的反向代理（Caddy、nginx、tailscale serve）加的，別人加的不算
        const std::string f = q.header("x-forwarded-for"); const size_t c = f.rfind(','); std::string ip = f.substr(c == std::string::npos ? 0 : c + 1); while (!ip.empty() && ip[0] == ' ') ip.erase(0, 1); if (!ip.empty() && ip.size() < 64) v.ip = ip; v.https = q.header("x-forwarded-proto") == "https"; }
    if (starts(opt.url, "https://")) v.https = true; bool ok = !v.host.empty() && v.host.size() < 256; for (char c : v.host) ok &= isalnum((u8)c) || strchr(".-:[]_", c); if (!ok) v.host.clear(); v.base = !opt.url.empty() ? opt.url : v.host.empty() ? "" : (v.https ? "https://" : "http://") + v.host; v.admin = st.logged(cookie(q), (i64)time(nullptr)); return v;
}
// 修改的請求：要是自己的頁面送的。別的網站可以讓瀏覽器送出請求，但改不了 Origin，也加不了自訂的標頭
bool Site::sameSite(const HttpRequest& q, const Visit& v) { const std::string o = q.header("origin"), f = q.header("sec-fetch-site"); const size_t k = o.find("://"); return q.header("x-i2m") == "1" && (f.empty() || f == "same-origin") && k != std::string::npos && !v.host.empty() && o.substr(k + 3) == v.host; }
size_t Site::bodyLimit(const HttpRequest& q) {
    if (q.method != "POST") return 0; const bool big = q.path == "/api/upload" || starts(q.path, "/api/piece/") || starts(q.path, "/api/cover/") || starts(q.path, "/api/cams/"); if (!big) return 32768; if (!st.logged(cookie(q), (i64)time(nullptr))) return 0;
    return q.path == "/api/upload" ? PARCEL_HEAD : starts(q.path, "/api/piece/") ? PARCEL_PIECE : starts(q.path, "/api/cover/") ? 2u << 20 : 256u << 10;
}

// ── 網址 ──
void Site::handle(const HttpRequest& q, HttpResponse& r) {
    const std::string& p = q.path; const Visit v = visit(q); head(r, "Referrer-Policy", "same-origin"); if (v.host.empty() && !q.header("host").empty()) { r.status = 400; r.body = "網址不對"; return; } if (starts(p, "/api/")) return api(q, r, v); if (q.method != "GET" && q.method != "HEAD") { r.status = 405; head(r, "Allow", "GET, HEAD"); r.body = "這裡只能看"; return; }
    auto fixed = [&](const std::string& tag) { head(r, "ETag", tag); head(r, "Cache-Control", "public, max-age=31536000, immutable"); if (sameTag(q.header("if-none-match"), tag)) { r.status = 304; r.data.reset(); r.body.clear(); } };      // 網址帶內容的雜湊：內容永遠不會變，瀏覽器不用再問
    if (starts(p, "/p/")) {
        const std::string h = p.substr(3); if (!goodPiece(h) || !(r.data = st.piece(h))) { r.status = 404; r.body = "沒有這一包"; head(r, "Cache-Control", "no-store"); return; } r.type = "application/octet-stream"; head(r, "Content-Security-Policy", "default-src 'none'; sandbox"); head(r, "Cross-Origin-Resource-Policy", "same-origin"); return fixed("\"" + h + "\"");
    }
    if (starts(p, "/cover/")) {                                              // 只當圖片送；內容真的是圖片才送
        const std::string h = p.substr(7); const char* t = nullptr; if (!goodPiece(h) || !(r.data = st.piece(h)) || !(t = pictureType(*r.data))) { r.data.reset(); r.status = 404; r.body = "沒有這張圖"; head(r, "Cache-Control", "no-store"); return; } r.type = t; head(r, "Content-Security-Policy", "default-src 'none'; sandbox"); return fixed("\"" + h + "\"");
    }
    if (starts(p, "/engine/")) {
        std::string h = p.substr(8); if (h.size() == 29 && h.compare(24, 5, ".wasm") == 0) h.resize(24); if (!goodPiece(h) || !(r.data = st.engine(h))) { r.status = 404; r.body = "沒有這一版的引擎，請重新載入網頁"; head(r, "Cache-Control", "no-store"); return; } r.type = "application/wasm"; head(r, "Content-Encoding", "gzip"); return fixed("\"" + h + "\"");      // 資料庫裡就是壓過的；瀏覽器邊收邊解、邊編譯
    }
    if (starts(p, "/app/")) {
        const size_t k = p.find('/', 5); const auto it = files.find(k == std::string::npos ? "" : p.substr(k + 1)); if (it == files.end() || !it->second.gz) { r.status = 404; r.body = "沒有這個檔案"; return; } const Asset& a = it->second; const bool gz = q.header("accept-encoding").find("gzip") != std::string::npos; r.type = a.type; r.data = gz ? a.gz : a.raw; head(r, "Vary", "Accept-Encoding"); if (gz) head(r, "Content-Encoding", "gzip");
        const std::string tag = gz ? a.tag.substr(0, a.tag.size() - 1) + "z\"" : a.tag; if (p.substr(5, k - 5) == ver) return fixed(tag); head(r, "ETag", tag); head(r, "Cache-Control", "no-store"); return;      // 網站剛換新版、頁面還是舊的：給現在的，但不要記住
    }
    if (p == "/") return home(r, v); if (p.size() > 1 && p.back() == '/') {      // 多打了斜線：只轉到自己認得的網址，別人寫的字不會跑進 Location（不然可以拿來把人帶到別的網站）
        const std::string b = p.substr(0, p.find_last_not_of('/') + 1); const bool time = !q.query.empty() && q.query.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789=.&") == std::string::npos;
        if (b.empty() || b == "/admin" || (starts(b, "/s/") && goodId(b.substr(3)))) { r.status = 308; head(r, "Location", (b.empty() ? "/" : b) + (time ? "?" + q.query : "")); return; }
    }
    if (starts(p, "/s/")) return scene(r, v, p.substr(3)); if (p == "/admin") return admin(r, v);
    if (p == "/robots.txt") { r.body = "User-agent: *\nDisallow: /admin\nDisallow: /api/\n"; return; } if (p == "/favicon.ico") { r.status = 204; head(r, "Cache-Control", "max-age=86400"); return; } return lost(r, "找不到這一頁");
}

// ── 頁面 ──
std::string Site::tpl(const char* name) { const auto it = files.find(name); return it == files.end() || !it->second.raw ? "" : *it->second.raw; }
void Site::page(HttpResponse& r, const std::string& html, bool mine, bool play) {
    r.type = "text/html; charset=utf-8"; r.body = html; head(r, "Content-Security-Policy", play ? cspPlay : csp); head(r, "Cross-Origin-Opener-Policy", "same-origin"); head(r, "Cross-Origin-Resource-Policy", "same-origin"); head(r, "Permissions-Policy", "camera=(), microphone=(), geolocation=(), payment=()"); head(r, "Cache-Control", mine ? "private, no-store" : "no-cache"); head(r, "Vary", "Cookie");
}
std::string Site::meta(const Visit& v, const std::string& title, const std::string& about, const std::string& path, const std::string& cover, const char* css) {
    std::string h = "<meta charset=\"utf-8\">\n<title>" + esc(title) + "</title>\n<meta name=\"viewport\" content=\"width=device-width,initial-scale=1,viewport-fit=cover\">\n<meta name=\"theme-color\" content=\"#171715\">\n<link rel=\"icon\" type=\"image/svg+xml\" href=\"/app/" + ver + "/icon.svg\">\n<link rel=\"stylesheet\" href=\"/app/" + ver + "/" + css + "\">\n"; if (path.empty()) return h;
    auto m = [&](const char* k, const char* n, const std::string& x) { if (!x.empty()) h += std::string("<meta ") + k + "=\"" + n + "\" content=\"" + esc(x) + "\">\n"; }; std::string one = about; for (char& c : one) if (c == '\n') c = ' '; const std::string name = st.get("name"); m("name", "description", one); m("property", "og:type", "website"); m("property", "og:site_name", name.empty() ? "走進場景" : name); m("property", "og:title", title); m("property", "og:description", one);
    if (!v.base.empty()) { m("property", "og:url", v.base + path); h += "<link rel=\"canonical\" href=\"" + esc(v.base + path) + "\">\n"; } if (!cover.empty() && !v.base.empty()) { int w = 0, t = 0; const auto d = st.piece(cover); if (d && pictureType(*d, &w, &t)) { m("property", "og:image", v.base + "/cover/" + cover); m("property", "og:image:width", std::to_string(w)); m("property", "og:image:height", std::to_string(t)); m("property", "og:image:alt", title); } } m("name", "twitter:card", cover.empty() ? "summary" : "summary_large_image"); return h;
}
void Site::home(HttpResponse& r, const Visit& v) {
    std::string cards, cover; size_t n = 0; for (auto& s : st.scenes()) { if (s.hidden) continue; if (cover.empty()) cover = s.cover; const std::string pic = s.cover.empty() ? "<span class=\"blank h" + std::to_string(hue(s.id)) + "\" aria-hidden=\"true\"></span>" : "<img src=\"/cover/" + s.cover + "\" alt=\"\" width=\"1200\" height=\"675\"" + (n ? " loading=\"lazy\"" : " fetchpriority=\"high\" decoding=\"sync\"") + ">";
        cards += "<li><a href=\"/s/" + s.id + "\"><span class=\"pic\">" + pic + "</span><span class=\"txt\"><strong>" + esc(s.title) + "</strong>" + (s.about.empty() ? "" : "<span class=\"about\">" + esc(s.about) + "</span>") + "<small>" + lengthText(s.seconds) + "<i></i>" + sizeText(s.bytes) + "</small></span></a></li>\n"; n++; }
    const std::string name = st.get("name"), about = st.get("about"); page(r, fillPage(tpl("home.html"), {{"head", meta(v, name.empty() ? "走進場景" : name, about, "/", cover, "home.css")}, {"name", name.empty() ? "走進場景" : name}, {"about", about}, {"cards", cards.empty() ? "" : "<ul class=\"scenes" + std::string(n == 1 ? " one" : "") + "\">\n" + cards + "</ul>"}, {"empty", n ? "" : tpl("empty.html")}}), false);
}
void Site::scene(HttpResponse& r, const Visit& v, const std::string& id) {
    const SceneRow* s = goodId(id) ? st.find(id) : nullptr; if (!s || (s->hidden && !v.admin)) return lost(r, "找不到這個場景");
    // 一開始就全部去拿，不要一層一層才發現還缺哪個：程式用 modulepreload；引擎和第一眼要用的前幾包，由 scene.html 開頭那一段先去拿（WebKit 會把 <link rel=preload> 的東西再抓一次，所以不用）
    std::string pre; const std::string app = "/app/" + ver + "/"; for (auto& f : files) if (f.second.type == mimeType("a.mjs") && f.first != "admin.mjs" && f.first != "parcel.mjs") pre += "<link rel=\"modulepreload\" href=\"" + app + f.first + "\">\n";
    Json c = Json::obj(), first = Json::arr(); for (size_t i = 0; i < s->first.size() && i < 12; i++) first.push(Json(s->first[i])); c.set("id", Json(s->id)); c.set("title", Json(s->title)); c.set("engine", Json(enginePath)); c.set("first", first); c.set("admin", Json(v.admin)); c.set("hidden", Json(s->hidden));
    page(r, fillPage(tpl("scene.html"), {{"head", meta(v, s->title, s->about, "/s/" + s->id, s->cover, "walk.css")}, {"css", app + "site.css"}, {"preload", pre}, {"title", s->title}, {"poster", s->cover.empty() ? "" : "<img class=\"poster\" src=\"/cover/" + s->cover + "\" alt=\"\">"}, {"config", inScript(c.dump())}, {"list", inScript(s->list)}, {"player", app + "player.mjs"}}), v.admin, true);
}
void Site::admin(HttpResponse& r, const Visit& v) {
    const bool set = !st.get("pass").empty(), open = !v.https && !starts(v.host, "127.0.0.1") && !starts(v.host, "localhost"); const char* t = !set ? "setup.html" : v.admin ? "admin.html" : "login.html";
    page(r, fillPage(tpl("shell.html"), {{"head", meta(v, "管理", "", "", "", "admin.css")}, {"body", fillPage(tpl(t), {{"warn", open ? tpl("warn.html") : ""}})}, {"script", !set ? "" : "<script type=\"module\" src=\"/app/" + ver + "/admin.mjs\"></script>"}}), true);
}
void Site::lost(HttpResponse& r, const std::string& what) { page(r, fillPage(tpl("shell.html"), {{"head", meta(Visit(), what, "", "", "", "admin.css")}, {"body", "<main class=\"small\"><h1>" + esc(what) + "</h1><p>可能已經下架，或網址打錯了。</p><p><a class=\"do\" href=\"/\">看所有場景</a></p></main>"}}), false); r.status = 404; }

// ── 登入 ──
void Site::login(const HttpRequest& q, HttpResponse& r, const Visit& v) {
    const std::string saved = st.get("pass"); if (saved.empty()) return say(r, 409, "還沒有設定密碼。請在伺服器上執行 img2movie-site passwd"); const f64 now = nowSec(), w = guard.wait(v.ip, now); if (w > 0) { head(r, "Retry-After", std::to_string((int)w + 1)); return say(r, 429, w > 90 ? "錯太多次了，請等 " + std::to_string((int)(w / 60) + 1) + " 分鐘再試" : "錯太多次了，請等 " + std::to_string((int)w + 1) + " 秒再試"); }
    if (q.body.empty() || q.body.size() > 1024) return say(r, 401, "密碼不對"); { std::lock_guard<std::mutex> l(mu); if (todo.size() >= 4) { head(r, "Retry-After", "2"); return say(r, 503, "很多人同時在登入，等幾秒再試"); } guard.miss(v.ip, now); Try t; t.conn = q.conn; t.pass = q.body; t.saved = saved; t.ip = v.ip; t.https = v.https; todo.push_back(t); } cv.notify_one(); r.later = true;
}
void Site::answer(Try& t) {
    HttpResponse r; if (!t.ok) { LOG("登入失敗（%s）", t.ip.c_str()); say(r, 401, "密碼不對"); net.reply(t.conn, r); return; } guard.good(t.ip); const std::string token = hexOf(randomBytes(32)); if (!st.login(token, (i64)time(nullptr) + STAY)) { say(r, 500, "登入存不進資料庫"); net.reply(t.conn, r); return; }
    LOG("登入（%s）", t.ip.c_str()); say(r, 200, ""); head(r, "Set-Cookie", std::string(COOKIE) + "=" + token + "; Path=/; Max-Age=" + std::to_string(STAY) + "; HttpOnly; SameSite=Strict" + (t.https ? "; Secure" : "")); net.reply(t.conn, r);
}

// ── 修改 ──
Json Site::state(const Visit& v) {
    Json j = Json::obj(), S = Json::arr(), U = Json::arr(), C = Json::arr(), P = Json::obj(); for (auto& s : st.scenes()) { Json o = Json::obj(); o.set("id", Json(s.id)); o.set("title", Json(s.title)); o.set("about", Json(s.about)); o.set("cover", Json(s.cover)); o.set("hidden", Json(s.hidden)); o.set("bytes", Json((f64)s.bytes)); o.set("seconds", Json(s.seconds)); o.set("pieces", Json((int)s.pieces)); o.set("at", Json((f64)s.at)); S.push(o); }
    for (auto& u : st.uploads()) { Json o = Json::obj(); o.set("id", Json(u.id)); o.set("title", Json(u.title)); o.set("pieces", Json((int)u.pieces)); o.set("left", Json((int)u.left)); o.set("bytes", Json((f64)u.bytes)); o.set("leftBytes", Json((f64)u.leftBytes)); o.set("at", Json((f64)u.at)); U.push(o); } for (auto& c : st.cams()) { Json o = Json::obj(); o.set("scene", Json(c.scene)); o.set("name", Json(c.name)); o.set("at", Json((f64)c.at)); C.push(o); }
    const Space s = st.space(); P.set("scenes", Json((f64)s.scenes)); P.set("file", Json((f64)s.file)); P.set("free", Json((f64)s.free)); P.set("limit", Json((f64)s.limit)); j.set("name", Json(st.get("name"))); j.set("about", Json(st.get("about"))); j.set("base", Json(v.base)); j.set("scenes", S); j.set("uploads", U); j.set("cams", C); j.set("space", P); return j;
}
void Site::api(const HttpRequest& q, HttpResponse& r, const Visit& v) {
    const std::string p = q.path.substr(5); std::string why; int code = 200; auto end = [&] { say(r, why.empty() ? 200 : code, why); };
    if (q.method == "GET" || q.method == "HEAD") {
        if (!v.admin) return say(r, 401, "請先登入"); if (p == "state") return json(r, 200, state(v));
        if (starts(p, "cams/")) { const std::string id = p.substr(5), name = queryValue(q.query, "name"); std::string s; if (!st.cam(id, name, s)) return say(r, 404, "沒有這組鏡頭"); r.type = "application/json; charset=utf-8"; r.body = s; head(r, "Cache-Control", "no-store"); head(r, "Content-Disposition", "attachment; filename=\"" + (goodId(id) ? id : std::string("scene")) + "-cameras.json\""); return; }
        return say(r, 404, "沒有這個功能");
    }
    if (q.method != "POST") { head(r, "Allow", "GET, POST"); return say(r, 405, "不能這樣用"); } if (!sameSite(q, v)) return say(r, 403, "這個請求不是從這個網站的頁面送出來的"); if (p == "login") return login(q, r, v); if (!v.admin) return say(r, 401, "請先登入");
    if (p == "logout") { st.logout(cookie(q)); head(r, "Set-Cookie", std::string(COOKIE) + "=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict"); return end(); }
    const size_t k = p.find('/'); const std::string what = p.substr(0, k), id = k == std::string::npos ? "" : p.substr(k + 1);
    if (what == "piece") { why = st.put(id, q.body, &code); return end(); } if (what == "cover") { why = st.cover(id, q.body, &code); return end(); }
    if (what == "upload" && id.empty()) {
        Parcel P; std::vector<std::string> need; why = st.begin(q.body, P, need, &code); if (!why.empty()) return end(); Json j = Json::obj(), l = Json::arr(); for (auto& h : need) l.push(Json(h)); j.set("id", Json(P.id)); j.set("need", l); j.set("update", Json(st.find(P.id) != nullptr)); return json(r, 200, j);
    }
    if (what == "finish") { why = st.finish(id, &code); if (why.empty()) LOG("場景放好了：%s（%s）", id.c_str(), v.ip.c_str()); return end(); } if (what == "cancel") { why = st.cancel(id, &code); return end(); } if (what == "delete") { why = st.erase(id, &code); if (why.empty()) LOG("場景刪掉了：%s（%s）", id.c_str(), v.ip.c_str()); return end(); }
    // 剩下的都送一個小小的 JSON
    std::string e; const Json j = Json::parse(q.body, &e); if (!e.empty() || !j.isObj()) return say(r, 400, "送來的內容看不懂");
    if (what == "edit") { const std::string t = j.str("title", ""), a = j.str("about", ""); const bool h = j.boolean("hidden", false); why = st.edit(id, j.has("title") ? &t : nullptr, j.has("about") ? &a : nullptr, j.has("hidden") ? &h : nullptr, &code); return end(); }
    if (what == "order") { std::vector<std::string> ids; for (auto& x : j["ids"].a) ids.push_back(x.str()); why = st.order(ids, &code); return end(); }
    if (what == "site") { const std::string n = j.str("name", ""), a = j.str("about", ""); if (!goodText(n, 120) || n.find('\n') != std::string::npos || !goodText(a, 1000)) return say(r, 422, "名稱最多 40 個字，說明最多 300 個字"); if (!st.set("name", n) || !st.set("about", a)) return say(r, 500, "存不進資料庫"); return end(); }
    if (what == "cams") { if (!j["shots"].isArr() || !j["shots"].size()) return say(r, 422, "裡面沒有鏡頭"); Json d = Json::obj(); d.set("shots", j["shots"]); why = st.keepCam(id, j.str("name", ""), d.dump(1), &code); return end(); } if (what == "dropcam") { why = st.dropCam(id, j.str("name", ""), &code); return end(); }
    return say(r, 404, "沒有這個功能");
}

}  // namespace i2m
