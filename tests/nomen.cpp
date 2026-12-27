// Nomen Land 的房間（web/nomen/、export nomen）：網頁版改了，或房間的檔案寫了平台不收的東西，在這裡就會知道
#include <dirent.h>

#include "../engine/core/base.h"
#include "test.h"

namespace {

std::string web(const std::string& f) { std::string s; readFile(std::string(I2M_ROOT) + "/web/" + f, s); return s; }
std::vector<std::string> names(const std::string& dir) { std::vector<std::string> v; if (DIR* d = opendir((std::string(I2M_ROOT) + "/web/" + dir).c_str())) { while (dirent* e = readdir(d)) if (e->d_name[0] != '.') v.push_back(e->d_name); closedir(d); } return v; }
size_t count(const std::string& s, const std::string& a) { size_t n = 0, i = 0; while ((i = s.find(a, i)) != std::string::npos) { n++; i += a.size(); } return n; }

}  // namespace

TEST(nomen_page, "房間 頁面從網頁版拿來的部分都還在") {
    const std::string w = web("live/walk.html"), p = web("nomen/index.html"), js = web("nomen/main.mjs"), css = web("nomen/room.css"); CHECK(w.size() > 5000 && p.size() > 500 && js.size() > 2000);
    for (const char* mark : {"<style>", "</style>", "<body class=\"busy\">", "<script type=\"module\">"}) CHECK(count(w, mark) == 1);
    for (const char* id : {"head", "title", "big", "load", "fail", "why", "more", "again", "shot", "tools", "dock"}) CHECK(count(w, std::string("id=\"") + id + "\"") == 1);
    for (const char* hole : {"{{title}}", "{{walk.html 的樣式}}", "{{room.css}}", "{{先拿}}", "{{walk.html 的內容}}"}) CHECK(count(p, hole) >= 1);
    for (const char* id : {"home", "lobby", "manage", "admin", "file", "sending", "half", "have", "cards", "note", "line"}) { CHECK(count(p, std::string("id=\"") + id + "\"") == 1); CHECK(count(w, std::string("id=\"") + id + "\"") == 0); }      // 兩邊合成一頁，名字不能撞到
    for (const char* v : {"--edge", "--dim", "--line", "--hot"}) CHECK(count(css, std::string("var(") + v + ")") > 0 && count(w, std::string(v) + ":") > 0);
    CHECK(js.find("import { site } from \"nomen/site\"; import { record } from \"nomen/record\";") != std::string::npos);      // 平台只認頁面第一個模組裡直接寫的 import
}

TEST(nomen_server, "房間 server.js 照平台的規矩") {
    const std::string s = web("nomen/server.js"), code = web("nomen/code.mjs"); CHECK(count(s, "// @code") == 1 && s.size() + code.size() < (100u << 10)); CHECK(count(s, "import ") == 0 && count(code, "import ") == 0);      // 一個檔、不能 import
    for (const char* no : {"eval(", "new Function", "setTimeout", "setInterval", "fetch(", "TextEncoder", "TextDecoder", "crypto.", "btoa(", "atob(", "DROP TABLE", "DELETE FROM scene;", "shaNew", "shaAdd", "nameOf("}) { CHECK(count(s, no) == 0); if (strncmp(no, "sha", 3) && strncmp(no, "name", 4)) CHECK(count(code, no) == 0); }      // 平台沒有的、不該出現的；雜湊由頁面算，server.js 算一列就要幾十毫秒
    for (const char* t : {"engine(hash", "scene(id", "piece(hash", "uses(scene", "x_job(id", "x_dir(k", "x_card(scene", "x_cam(who"}) CHECK(count(s, std::string("CREATE TABLE IF NOT EXISTS ") + t) == 1); CHECK(count(s, "CREATE TABLE") == count(s, "CREATE TABLE IF NOT EXISTS"));
    for (const char* f : {"onStart", "onPlayerJoin", "onPlayerLeave", "onMessage"}) CHECK(count(s, std::string("function ") + f + "(") == 1); CHECK(count(s, "p.operator === true || p.test === true") == 1);      // 只有屋主這邊能上傳
}

TEST(nomen_files, "房間 放出去的檔案裡沒有電腦上的路徑和帳號") {
    int n = 0; for (const char* dir : {"nomen", "nomen/dev", "nomen/test", "live"}) for (auto& f : names(dir)) {
        const std::string s = web(std::string(dir) + "/" + f); if (s.empty() || f.find(".bin") != std::string::npos) continue; n++; bool ok = true; for (const char* no : {"/Users/", "/home/", "nmn_", "Bearer ", "@gmail", "/test/#", "lr-0", "PRIVATE KEY"}) ok &= count(s, no) == 0; if (!ok) printf("    %s/%s\n", dir, f.c_str()); CHECK(ok);
    }
    CHECK(n > 20); for (const char* f : {"README.md", "LOG.md"}) CHECK(!web(std::string("nomen/dev/") + f).empty() && count(web(std::string("nomen/dev/") + f), "{{") == 0);      // 沒有留著還沒填的空格
}
