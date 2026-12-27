// export site：一個可以自己架的完整網站。放在同一個資料夾：伺服器（單一執行檔）、資料庫、說明、設定範例，還有原始碼
// （搬到另一種電腦時在那裡編一次，只要有 C++ 編譯器）。
#include <dirent.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../engine/live/parcel.h"
#include "cli.h"

namespace i2m {
namespace {

std::vector<std::string> filesIn(const std::string& dir) { std::vector<std::string> v; DIR* d = opendir(dir.c_str()); if (!d) return v; while (dirent* e = readdir(d)) if (e->d_name[0] != '.') v.push_back(e->d_name); closedir(d); std::sort(v.begin(), v.end()); return v; }
bool ends(const std::string& s, const char* e) { const size_t n = strlen(e); return s.size() > n && s.compare(s.size() - n, n, e) == 0; }
int spawn(const std::vector<std::string>& a) {                                // 執行另一個程式並等它做完；不經過 shell，檔名裡有什麼字都沒關係
    std::vector<char*> v; for (auto& s : a) v.push_back(const_cast<char*>(s.c_str())); v.push_back(nullptr); fflush(nullptr); const pid_t p = fork(); if (p == 0) { execvp(v[0], v.data()); _exit(127); } int st = 0; if (p < 0 || waitpid(p, &st, 0) < 0) return -1; return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
i64 changed(const std::string& p) { struct stat s; return stat(p.c_str(), &s) == 0 ? (i64)s.st_mtime : 0; }      // 最後修改的時間
bool gzip(const std::string& data, const std::string& tmp, std::string& out) { const std::string f = joinPath(tmp, "z"); unlink((f + ".gz").c_str()); return writeFile(f, data) && spawn({"gzip", "-9", "-n", "-f", f}) == 0 && readFile(f + ".gz", out); }
bool copy(const std::string& from, const std::string& to, bool run = false) { std::string s; if (!readFile(from, s) || !writeFile(to, s)) return false; return !run || chmod(to.c_str(), 0755) == 0; }
bool cut(const std::string& s, const char* a, const char* b, std::string& in, std::string* rest) {      // 剪出 a 和 b 中間那一段；只能剛好有一段
    const size_t i = s.find(a); if (i == std::string::npos || s.find(a, i + 1) != std::string::npos) return false; const size_t j = s.find(b, i); if (j == std::string::npos) return false; in = s.substr(i + strlen(a), j - i - strlen(a)); if (rest) *rest = s.substr(0, i) + s.substr(j + strlen(b)); return true;
}
bool swap1(std::string& s, const std::string& a, const std::string& b) { const size_t i = s.find(a); if (i == std::string::npos || s.find(a, i + 1) != std::string::npos) return false; s.replace(i, a.size(), b); return true; }

// 編進伺服器的檔案：引擎（和 pack 放的完全一樣）加上 site/web/ 的頁面。播放頁的樣子從 walk.html 拆出來，引擎那邊改了這裡自動跟著
bool webFiles(const std::string& out, std::string* err) {
    auto fail = [&](const std::string& w) { *err = w; return false; }; const std::string web = joinPath(I2M_ROOT, "site/web"), tmp = out + strf(".%d.files", (int)getpid()); struct Clean { std::string d; ~Clean() { spawn({"rm", "-rf", d}); } } clean{tmp}; size_t n = 0; if (!makeDirs(tmp) || !enginePage(tmp, &n)) return fail("引擎的檔案不完整");
    struct F { std::string name, raw, gz; }; std::vector<F> v; std::string walk, css, script, scene; for (auto& f : filesIn(joinPath(tmp, "app"))) { F x; readFile(joinPath(tmp, "app/" + f), x.raw); if (f.find(".wasm") != std::string::npos) { x.name = "engine.wasm"; if (f.find(".gz") != std::string::npos) x.gz.swap(x.raw); else if (!gzip(x.raw, tmp, x.gz)) return fail("要有 gzip 這個指令"); else x.raw.clear(); } else x.name = f; v.push_back(x); }
    if (!readFile(joinPath(tmp, "index.html"), walk) || !cut(walk, "<style>", "</style>", css, &walk) || !cut(walk, "<script type=\"module\">", "</script>", script, &walk) || !cut(walk, "<body class=\"busy\">", "</body>", walk, nullptr) || !swap1(walk, "<h1 id=\"big\">走進場景</h1>", "{{{poster}}}<h1 id=\"big\">{{title}}</h1>")) return fail("walk.html 的樣子和以前不一樣，請改 cli/site.cpp 拆它的地方");
    v.push_back({"walk.css", css, ""}); for (auto& f : filesIn(web)) { F x; x.name = f; if (f == "base.css" || !readFile(joinPath(web, f), x.raw)) continue; std::string base; if (ends(f, ".css") && readFile(joinPath(web, "base.css"), base)) swap1(x.raw, "@import \"base.css\";\n", base); if (f == "scene.html" && !swap1(x.raw, "<!--walk-->", walk)) return fail("scene.html 少了 <!--walk-->"); v.push_back(x); }
    { F x; x.name = "parcel.mjs"; if (!readFile(joinPath(I2M_ROOT, "web/live/parcel.mjs"), x.raw)) return fail("少了 web/live/parcel.mjs"); v.push_back(x); }
    std::string o = "// 自動產生（img2movie export webfiles），不要手改\n", list = "static const SiteFile FILES[] = {\n"; auto bytes = [&](const std::string& name, const std::string& d) { o += "static const unsigned char " + name + "[] = {"; for (size_t i = 0; i < d.size(); i++) { o += std::to_string((u8)d[i]); o += i % 40 == 39 ? ",\n" : ","; } o += "0};\n"; };
    for (size_t i = 0; i < v.size(); i++) { F& x = v[i]; const std::string k = std::to_string(i); if (x.gz.empty() && !ends(x.name, ".html") && !gzip(x.raw, tmp, x.gz)) return fail("要有 gzip 這個指令"); if (!x.raw.empty()) bytes("R" + k, x.raw); if (!x.gz.empty()) bytes("Z" + k, x.gz);
        list += "    {\"" + x.name + "\", " + (x.raw.empty() ? "nullptr, 0" : "R" + k + ", " + std::to_string(x.raw.size())) + ", " + (x.gz.empty() ? "nullptr, 0" : "Z" + k + ", " + std::to_string(x.gz.size())) + "},\n"; }
    return writeFile(out, o + list + "};\n") || fail("寫不進 " + out);
}

// 伺服器的原始碼：帶著走，搬到別種電腦可以在那裡編
const char* SOURCES[] = {"engine/core/base.h", "engine/core/base.cpp", "engine/core/math.h", "engine/core/json.h", "engine/core/json.cpp", "engine/net/http.h", "engine/net/http.cpp", "engine/live/format.h", "engine/live/parcel.h", "engine/live/parcel.cpp",
    "site/main.cpp", "site/app.h", "site/app.cpp", "site/store.h", "site/store.cpp", "site/auth.h", "site/auth.cpp", "site/files.h", "site/files.cpp", "site/sqlite.c", "third_party/sqlite/sqlite3.c", "third_party/sqlite/sqlite3.h", "third_party/sqlite/README.md"};

}  // namespace

int exportSite(const Args& a) {
    if (a.has("help") || a.str("out").empty()) { LOG("用法：img2movie export site [影片.json | 場景.i2m …] --out 資料夾\n做一個可以自己架的完整網站：場景清單、播放和探索、分享連結、管理頁。整個資料夾複製到任何一台 Linux 或 macOS 主機就能開。\n  資料夾已經有網站的話，只更新程式和這次給的場景，密碼和其他場景都留著"); return a.has("help") ? 0 : 2; }
    const std::string out = a.str("out"), src = joinPath(out, "source"), root = I2M_ROOT, bin = joinPath(dirOf(selfPath()), "img2movie-site"); std::string err; const bool old = fileExists(joinPath(out, "site.db"));
    if (!makeDirs(out)) { LOG("✗ 建不了資料夾 %s", out.c_str()); return 1; } for (const char* f : SOURCES) { const std::string to = joinPath(src, f); makeDirs(dirOf(to)); if (!copy(joinPath(root, f), to)) { LOG("✗ 找不到伺服器的原始碼 %s（請在原始碼的資料夾裡編譯和執行）", f); return 1; } }
    if (!webFiles(joinPath(src, "site/site_files.inc"), &err)) { LOG("✗ %s", err.c_str()); return 1; } for (auto& f : filesIn(joinPath(root, "site/deploy"))) if (!copy(joinPath(root, "site/deploy/" + f), joinPath(out, f == "README.md" ? f : f == "build.sh" ? "source/build.sh" : "deploy/" + f), ends(f, ".sh"))) { makeDirs(joinPath(out, "deploy")); if (!copy(joinPath(root, "site/deploy/" + f), joinPath(out, "deploy/" + f), ends(f, ".sh"))) { LOG("✗ 寫不進 %s", out.c_str()); return 1; } }
    // 旁邊有現成的伺服器就直接用；但只要有一個原始檔比它新，就重編，免得把舊的程式帶出去
    bool fresh = fileExists(bin); const i64 built = changed(bin); for (const char* f : SOURCES) fresh = fresh && changed(joinPath(root, f)) <= built; for (const char* d : {"site/web", "web/live", "web/live/glsl", "engine/gfx/shaders"}) for (auto& f : filesIn(joinPath(root, d))) fresh = fresh && changed(joinPath(root, std::string(d) + "/" + f)) <= built;
    const std::string exe = joinPath(out, "img2movie-site"); if (fresh) { const std::string tmp = exe + ".new"; if (!copy(bin, tmp, true) || rename(tmp.c_str(), exe.c_str()) != 0) { LOG("✗ 寫不進 %s", exe.c_str()); return 1; } } else { LOG(fileExists(bin) ? "現成的伺服器比原始碼舊，重新編一次" : "現場編伺服器（img2movie 旁邊沒有現成的）"); if (spawn({"sh", joinPath(src, "build.sh")}) != 0) { LOG("✗ 伺服器編不出來。看上面的訊息；修好之後可以自己執行 sh %s", joinPath(src, "build.sh").c_str()); return 1; } }
    int bad = 0; for (size_t i = a.pos.size(); i-- > 0;) { const std::string& p = a.pos[i]; std::string f = p; const bool made = !ends(p, ".i2m"); if (made) { Parcel P; f = joinPath(out, ".scene.i2m"); if (!makeScene(p, a, f, P, &err)) { LOG("✗ %s：%s", p.c_str(), err.c_str()); bad++; continue; } } if (spawn({exe, "add", f, "--db", joinPath(out, "site.db")}) != 0) bad++; if (made) unlink(f.c_str()); }      // 新放的排最前面，所以從最後一個開始放：首頁的順序就和指令寫的一樣
    if (old) LOG("→ %s（更新好了，原來的場景和設定（包括密碼）都在）\n網站正開著的話，關掉再開才會換成新的程式", out.c_str()); else LOG("→ %s\n先設密碼：  cd %s && ./img2movie-site passwd\n再打開網站：./img2movie-site        （http://127.0.0.1:8097/）\n怎麼放到主機上、怎麼加 https：看裡面的 README.md", out.c_str(), out.c_str()); return bad ? 1 : 0;
}
int exportWebFiles(const Args& a) { std::string err; if (a.str("out").empty()) return 2; if (webFiles(a.str("out"), &err)) return 0; LOG("✗ %s", err.c_str()); return 1; }

}  // namespace i2m
