// export nomen：Nomen Land 一間 living room 的套件。
//   room/    要放進房間的檔案：頁面、引擎、server.js、給下一個 agent 的說明和原始碼。每一間都一樣，和場景無關
//   scenes/  指定的影片各裝成一個 .i2m，在房間的大廳按「場景管理」上傳。以後加場景只要這一步，套件不必換
// 這裡只寫檔案，不連網路、不碰任何帳號；放進房間由 agent 用自己的身分做。
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <map>

#include "../engine/live/parcel.h"
#include "../engine/net/http.h"
#include "cli.h"

namespace i2m {
namespace {

const char* const PAGE[] = {"main.mjs", "net.mjs", "pieces.mjs", "engine.mjs", "lobby.mjs", "up.mjs", "keep.mjs", "code.mjs"};
bool isDir(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
void walkFiles(const std::string& root, const std::string& at, std::vector<std::string>& out) {      // 照名字排；不收編出來的東西和隱藏檔
    std::vector<std::string> v; DIR* d = opendir(joinPath(root, at.empty() ? "." : at).c_str()); if (!d) return; while (dirent* e = readdir(d)) if (e->d_name[0] != '.') v.push_back(e->d_name); closedir(d); std::sort(v.begin(), v.end());
    for (auto& n : v) { const std::string p = at.empty() ? n : at + "/" + n; if (n == "build" || n == "out" || n == "cache" || n == "node_modules" || n == "__pycache__") continue; if (isDir(joinPath(root, p))) walkFiles(root, p, out); else out.push_back(p); }
}
std::string swap(std::string s, const std::string& a, const std::string& b, int* n) { size_t i = 0; while ((i = s.find(a, i)) != std::string::npos) { s.replace(i, a.size(), b); i += b.size(); (*n)++; } return s; }
std::string html(const std::string& s) { std::string o; for (char c : s) o += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : c == '"' ? "&quot;" : std::string(1, c); return o; }
std::string noModule(const std::string& s) { int n = 0; return swap(s, "\nexport ", "\n", &n); }

// 頁面：放映的部分整段拿 walk.html（樣子永遠和網頁版一樣），外面加上大廳
bool writePage(const std::string& web, const std::string& out, const std::string& title, std::string* err) {
    std::string walk, page, css, pre; if (!readFile(joinPath(web, "live/walk.html"), walk) || !readFile(joinPath(web, "nomen/index.html"), page) || !readFile(joinPath(web, "nomen/room.css"), css)) { *err = "找不到頁面的原始檔：" + web + "（請在原始碼的資料夾裡編譯和執行）"; return false; }
    const size_t a = walk.find("<style>"), b = walk.find("</style>"), c = walk.find("<body class=\"busy\">"), e = walk.rfind("<script type=\"module\">"); if (a == std::string::npos || b == std::string::npos || c == std::string::npos || e == std::string::npos || !(a < b && b < c && c < e)) { *err = "web/live/walk.html 的樣子變了，export nomen 要跟著改"; return false; }
    for (const char* id : {"head", "title", "big", "load", "fail", "why", "more", "again", "shot", "tools"}) if (walk.find("id=\"" + std::string(id) + "\"", c) == std::string::npos) { *err = std::string("web/live/walk.html 裡找不到 #") + id + "，房間的頁面要用到它"; return false; }
    std::vector<std::string> app; walkFiles(out, "app", app); for (const char* f : PAGE) pre += std::string("<link rel=\"modulepreload\" href=\"./room/") + f + "\">\n"; for (auto& f : app) if (f.size() > 4 && f.substr(f.size() - 4) == ".mjs") pre += "<link rel=\"modulepreload\" href=\"./" + f + "\">\n"; if (!pre.empty()) pre.pop_back();      // 一次要齊，不必等一個讀完才知道下一個
    int n[5] = {}; page = swap(page, "{{title}}", html(title), &n[0]); page = swap(page, "{{walk.html 的樣式}}", walk.substr(a + 7, b - a - 7), &n[1]); page = swap(page, "{{room.css}}", css, &n[2]); page = swap(page, "{{先拿}}", pre, &n[3]); page = swap(page, "{{walk.html 的內容}}", walk.substr(c + 19, e - c - 19), &n[4]); for (int i = 0; i < 5; i++) if (n[i] < 1) { *err = "web/nomen/index.html 少了要填的地方"; return false; }
    makeDirs(joinPath(out, "room")); for (const char* f : PAGE) { std::string s; if (!readFile(joinPath(web, std::string("nomen/") + f), s) || !writeFile(joinPath(out, std::string("room/") + f), s)) { *err = std::string("少了 web/nomen/") + f; return false; } }
    std::string code, server; if (!readFile(joinPath(web, "nomen/code.mjs"), code) || !readFile(joinPath(web, "nomen/server.js"), server)) { *err = "少了 web/nomen/server.js"; return false; } const size_t i = server.find("// @code"), j = i == std::string::npos ? i : server.find('\n', i); if (j == std::string::npos) { *err = "web/nomen/server.js 裡沒有放 code.mjs 的地方"; return false; }
    const size_t half = code.find("// ── 以下只有頁面用"); if (half == std::string::npos) { *err = "web/nomen/code.mjs 裡沒有「以下只有頁面用」那一行"; return false; } code.resize(half);      // 雜湊那些不給伺服器
    server.replace(i, j - i, noModule("\n" + code)); return writeFile(joinPath(out, "index.html"), page) && writeFile(joinPath(out, "server.js"), server);
}
// 引擎：平台不收 .wasm 和 .bin，改寫成文字放在 app/engine.js（房間每一版的網址都不同，檔名不必帶雜湊）
bool writeApp(const std::string& web, const std::string& out, std::string* err) {
    size_t bytes = 0; if (!enginePage(out, &bytes)) { *err = "引擎的檔案不齊"; return false; } std::string s; if (!readFile(joinPath(web, "live/parcel.mjs"), s) || !writeFile(joinPath(out, "app/parcel.mjs"), s)) { *err = "少了 web/live/parcel.mjs"; return false; } std::vector<std::string> v; walkFiles(out, "app", v); int n = 0;
    for (auto& f : v) if (f.size() > 4 && f.substr(f.size() - 4) == ".bin") { if (!readFile(joinPath(out, f), s) || !writeFile(joinPath(out, "app/engine.js"), "export default \"" + base64((const u8*)s.data(), s.size()) + "\";\n")) { *err = "寫不了 " + f; return false; } unlink(joinPath(out, f).c_str()); n++; }
    if (n != 1) { *err = "引擎應該只有一個 WASM 檔（web/nomen/engine.mjs 要跟著改）"; return false; } return true;
}
// 原始碼裝成一個 tar：放進房間時只要傳一個檔，下一個 agent 解開就能重做這一包（不帶自架網站的伺服器和引擎的測試，房間用不到）
bool writeTar(const std::string& root, const std::string& to, size_t* count, std::string* err) {
    std::vector<std::string> v; for (const char* f : {"CMakeLists.txt", "README.md", "AGENTS.md"}) if (fileExists(joinPath(root, f))) v.push_back(f); for (const char* d : {"cli", "engine", "tools", "web"}) walkFiles(root, d, v); std::string t; *count = v.size();
    for (auto& f : v) {
        std::string s; if (!readFile(joinPath(root, f), s)) { *err = "讀不到 " + f; return false; } std::string name = "img2movie/" + f, dir; if (name.size() > 100) { const size_t k = name.rfind('/', 155); if (k == std::string::npos || name.size() - k - 1 > 100) { *err = "檔名太長：" + f; return false; } dir = name.substr(0, k); name = name.substr(k + 1); }
        char h[512] = {}; memcpy(h, name.data(), name.size()); memcpy(h + 345, dir.data(), dir.size()); const bool run = access(joinPath(root, f).c_str(), X_OK) == 0; snprintf(h + 100, 8, "%07o", run ? 0755 : 0644); snprintf(h + 108, 8, "%07o", 0); snprintf(h + 116, 8, "%07o", 0); snprintf(h + 124, 12, "%011o", (unsigned)s.size()); snprintf(h + 136, 12, "%011o", 1767225600u);      // 時間固定：內容沒改，檔案就一個位元都不變，不必重傳
        memcpy(h + 257, "ustar\0" "00", 8); h[156] = '0'; memset(h + 148, ' ', 8); unsigned sum = 0; for (char c : h) sum += (u8)c; snprintf(h + 148, 8, "%06o", sum); t.append(h, 512); t += s; t.append((512 - s.size() % 512) % 512, '\0');
    }
    t.append(1024, '\0'); makeDirs(dirOf(to)); return writeFile(to, t);
}
// 平台收不收這一包（build/living-room 那一頁寫的規矩）：在這裡就擋下來，不要傳到一半才被退
bool allowed(const std::string& dir, std::vector<std::pair<std::string, size_t>>& files, std::string* err) {
    std::vector<std::string> v; walkFiles(dir, "", v); size_t all = 0; int n = 0; auto bad = [&](const std::string& f, const char* why) { *err = f + "：" + why; return false; };
    for (auto& f : v) {
        std::string s; if (!readFile(joinPath(dir, f), s)) return bad(f, "讀不到"); files.push_back({f, s.size()}); const bool src = f.rfind("dev/src/", 0) == 0, dev = f.rfind("dev/", 0) == 0; if (src) { if (s.size() > (20u << 20)) return bad(f, "原始碼一個檔最多 20 MiB"); continue; }
        if (f.size() > 120 || std::count(f.begin(), f.end(), '/') > 3 || f.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-/") != std::string::npos) return bad(f, "檔名或層數不行"); const std::string x = f.substr(f.rfind('.') + 1); static const char* const OK[] = {"html", "js", "mjs", "css", "json", "txt"};
        if (dev) { if ((x != "md" && x != "txt" && x != "json") || s.size() > (256u << 10)) return bad(f, "dev/ 只收 256 KiB 以內的文件"); continue; } bool good = false; for (const char* o : OK) good |= x == o; if (!good) return bad(f, "平台不收這種檔"); all += s.size(); n++;
        if (f == "index.html" && s.size() > (2u << 20)) return bad(f, "最多 2 MiB"); if (f == "server.js" && s.size() > (256u << 10)) return bad(f, "最多 256 KiB"); if (s.size() > (50u << 20)) return bad(f, "一個檔最多 50 MiB");
    }
    if (n > 2000 || all > (200u << 20)) { *err = "檔案太多或太大"; return false; } return fileExists(joinPath(dir, "index.html")) && fileExists(joinPath(dir, "server.js"));
}

}  // namespace

int exportNomen(const Args& a) {
    if (a.has("help") || !a.has("out")) { LOG("用法：img2movie export nomen [影片.json …] --out 資料夾 [--title 大廳的名字]\n做出 Nomen Land 一間 living room 要的東西：\n  資料夾/room/     整包放進房間（頁面、引擎、server.js、說明、原始碼）\n  資料夾/scenes/   每部影片一個 .i2m：進房間後在大廳按「場景管理」上傳。要先執行過 img2movie pack\n以後加場景只要：img2movie export scene 影片.json，再上傳那個檔；房間不必換版本。\n這個指令只寫檔案，不會連到 Nomen Land。"); return a.has("help") ? 0 : 2; }
    const std::string out = a.str("out"), room = joinPath(out, "room"), web = joinPath(I2M_ROOT, "web"); std::string err; if (out.empty()) { LOG("--out 後面要寫資料夾"); return 2; } if (isDir(room)) { std::vector<std::string> old; walkFiles(room, "", old); if (!old.empty() && !fileExists(joinPath(room, "room/main.mjs"))) { LOG("✗ %s 裡面有別的東西，換一個資料夾", room.c_str()); return 1; } for (auto& f : old) unlink(joinPath(room, f).c_str()); }      // 只清自己上次寫的
    size_t count = 0; std::string doc; if (!writeApp(web, room, &err) || !writePage(web, room, a.str("title", "走得進去的場景"), &err) || !writeTar(I2M_ROOT, joinPath(room, "dev/src/img2movie.tar"), &count, &err)) { LOG("✗ %s", err.empty() ? "寫不進資料夾" : err.c_str()); return 1; }
    for (const char* f : {"README.md", "LOG.md"}) if (!readFile(joinPath(web, std::string("nomen/dev/") + f), doc) || !writeFile(joinPath(room, std::string("dev/") + f), doc)) { LOG("✗ 少了 web/nomen/dev/%s", f); return 1; }
    std::vector<std::pair<std::string, size_t>> files; if (!allowed(room, files, &err)) { LOG("✗ 平台不會收：%s", err.c_str()); return 1; } size_t load = 0; LOG("→ %s（%zu 個檔）", room.c_str(), files.size()); for (auto& f : files) { LOG("  %-28s %8.1f KB", f.first.c_str(), (f64)f.second / 1e3); if (f.first.rfind("dev/", 0) != 0 && f.first != "server.js") load += f.second; } LOG("  訪客要下載的（頁面＋引擎，之後瀏覽器會記住）：%.0f KB，還沒壓縮", (f64)load / 1e3);
    Args b; for (auto& o : a.opt) if (o.first == "spp" || o.first == "no-cover" || (a.pos.size() == 1 && (o.first == "cover" || o.first == "about" || o.first == "dir" || o.first == "id"))) b.opt.push_back(o); int bad = 0; std::map<std::string, std::string> used;
    for (auto& film : a.pos) { Parcel p; const std::string to = joinPath(out, "scenes"), tmp = joinPath(to, ".new"); if (!makeScene(film, b, tmp, p, &err)) { LOG("✗ %s：%s", film.c_str(), err.c_str()); bad++; continue; } if (!used.emplace(p.id, film).second) { LOG("✗ %s 和 %s 的代號一樣（%s）。資料夾改個名字，或分開匯出、用 --id 指定", film.c_str(), used[p.id].c_str(), p.id.c_str()); unlink(tmp.c_str()); bad++; continue; } const std::string f = joinPath(to, p.id + ".i2m"); rename(tmp.c_str(), f.c_str()); size_t rows = 0; for (auto& q : p.pieces) rows += (q.second + 3199) / 3200; LOG("→ %s（%s：%.1f MB，上傳大約 %.0f 分鐘）", f.c_str(), p.title.c_str(), (f64)p.bytes() / 1e6, ceil((f64)rows / 3.5 / 60)); }
    LOG("接下來：把 room/ 放進試播房（怎麼做寫在 room/dev/README.md），進大廳按「場景管理」上傳 .i2m"); return bad ? 1 : 0;
}

}  // namespace i2m
