// pack：影片 → 走得進去的版本。輸出是一個資料夾，裡面就是完整的網站（沒有後端也能開）：
//   index.html、app/（引擎，檔名帶雜湊）、data/scene.json（目錄）、data/p/（一塊一塊的內容，用雜湊命名）
// walk：在本機打開它。頁面裡擺好的鏡頭可以存回影片旁邊的 cameras/，再用 render --shots 算成影片。
#include <dirent.h>
#include <signal.h>
#include <unistd.h>

#include "../engine/live/packer.h"
#include "../engine/net/http.h"
#include "cli.h"

namespace i2m {
namespace {

std::vector<std::string> filesIn(const std::string& dir) { std::vector<std::string> v; DIR* d = opendir(dir.c_str()); if (!d) return v; while (dirent* e = readdir(d)) if (e->d_name[0] != '.') v.push_back(e->d_name); closedir(d); std::sort(v.begin(), v.end()); return v; }
bool ends(const std::string& s, const char* e) { const size_t n = strlen(e); return s.size() > n && s.compare(s.size() - n, n, e) == 0; }

// 引擎：頁面、一層很薄的 JS、一個 WASM（著色器也在裡面）。每個場景都一樣，和內容無關。
// WASM 的檔名帶著內容的雜湊：引擎一改名字就換，所以瀏覽器和伺服器可以一直留著，不必問有沒有新的
bool ours(const std::string& n) { return n.rfind("engine-", 0) == 0 && ends(n, ".wasm.gz.bin") && n.size() == 43 && n.find_first_not_of("0123456789abcdef", 7) == 31; }
struct EngineFiles { std::vector<std::pair<std::string, std::string>> f; std::string wasm; };      // 要放進資料夾的每個檔案（位置、內容）；wasm：這一版引擎的檔名
bool readEngine(EngineFiles& E) {      // 打包之前就先讀進來：少了檔案馬上知道，不會烘了十幾分鐘的光才發現；打包途中換了原始碼也不影響
    const std::string web = joinPath(I2M_ROOT, "web/live"); std::string s; if (!readFile(joinPath(web, "engine.wasm.gz"), s)) { LOG("引擎少了 engine.wasm.gz（web/live/build.sh 編出來的）"); return false; } E.wasm = "engine-" + pieceName(s) + ".wasm.gz.bin"; E.f.push_back({"app/" + E.wasm, s});
    if (!readFile(joinPath(web, "walk.html"), s)) { LOG("找不到引擎的頁面：%s（請在原始碼的資料夾裡編譯和執行）", web.c_str()); return false; } const std::string mark = "ENGINE_FILE"; int n = 0; for (size_t i = 0; (i = s.find(mark, i)) != std::string::npos; n++) s.replace(i, mark.size(), E.wasm); if (!n) { LOG("walk.html 裡沒有放引擎檔名的地方"); return false; } E.f.push_back({"index.html", s});
    for (const char* f : {"gl.mjs", "engine.mjs", "peek.mjs", "walk.mjs"}) { if (!readFile(joinPath(web, f), s)) { LOG("引擎少了 %s", f); return false; } E.f.push_back({std::string("app/") + f, s}); }
    return true;
}
bool writeEngine(const EngineFiles& E, const std::string& out, size_t* bytes) {
    const std::string app = joinPath(out, "app"); makeDirs(app); *bytes = 0; for (auto& q : E.f) { *bytes += q.second.size(); if (!writeFile(joinPath(out, q.first), q.second)) return false; }
    static const char* const OLD[] = {"math.mjs", "live.mjs", "cast.mjs", "load.mjs", "render.mjs", "live.wasm.gz.bin", "shaders.json"}; for (auto& f : filesIn(app)) { bool gone = ours(f) && f != E.wasm; for (const char* o : OLD) gone |= f == o; if (gone) unlink(joinPath(app, f).c_str()); }      // 上一版引擎留下的
    return true;
}
bool writePack(const std::string& out, const LivePack& P) {
    const std::string dir = joinPath(out, "data/p"); makeDirs(dir); std::map<std::string, bool> keep; for (auto& q : P.pieces) { const std::string n = pieceName(q.data) + ".bin"; keep[n] = true; if (!fileExists(joinPath(dir, n)) && !writeFile(joinPath(dir, n), q.data)) return false; }
    for (auto& n : filesIn(dir)) if (!keep.count(n) && n.size() == 28 && ends(n, ".bin") && n.find_first_not_of("0123456789abcdef") == 24) unlink(joinPath(dir, n).c_str());      // 上一次打包留下、這次用不到的
    return writeFile(joinPath(out, "data/scene.json"), P.list);
}
volatile sig_atomic_t gEnd = 0;

}  // namespace

bool enginePage(const std::string& out, size_t* bytes) { EngineFiles E; return readEngine(E) && writeEngine(E, out, bytes); }      // 自己架的網站（export site）也用同一份引擎

int cmdPack(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie pack 影片.json [--out 資料夾] [--detail 1] [--quick] [--no-people] [--fresh]\n把影片變成可以走進去的網頁版：石頭、植物、光、人物和馬都壓成資料，瀏覽器即時畫出來。\n  --out        放哪裡（預設：影片旁邊的 walk/）\n  --detail     石頭和地面多細：2＝細一倍（檔案變大），0.5＝粗一倍\n  --quick      光線少追幾倍，先看樣子\n  --no-people  不要人物\n  --fresh      全部重算（平常沒改到的部分用上次的）"); return 2; }
    PackOpt o; o.verbose = o.scene.verbose = o.cast.verbose = gVerbose; o.people = !a.has("no-people"); o.fresh = a.has("fresh"); o.told = [](const std::string& s) { LOG("%s", s.c_str()); }; o.scene.rate /= mclamp((f32)a.num("detail", 1), 0.05f, 20.0f); if (a.has("quick")) { o.scene.rays = 128; o.cast.glowRays = 16; } const std::string out = a.str("out", joinPath(dirOf(a.pos[0]), "walk")); const f64 t0 = nowSec();
    LOG("打包中：減面、烘光、把人物的每一格變成資料。遺跡那樣的場景大約要幾分鐘（-v 看每一步）"); LivePack P; EngineFiles E; if (!readEngine(E)) return 1; std::string err; if (!packFilm(a.pos[0], o, P, &err)) { LOG("%s", err.c_str()); return 1; } size_t eng = 0; if (!writeEngine(E, out, &eng) || !writePack(out, P)) { LOG("寫不進 %s", out.c_str()); return 1; }
    f64 k[4] = {}; for (auto& q : P.pieces) k[q.kind == PK_SOLID ? 0 : q.kind == PK_PLANT || q.kind == PK_LEAFLIGHT ? 1 : q.kind >= PK_TIME && q.kind <= PK_HAIR ? 2 : 3] += (f64)q.data.size() / 1e3; const f64 all = (f64)P.bytes(0, (u32)P.pieces.size()) / 1e3, first = (f64)P.bytes(0, P.first) / 1e3;
    LOG("好了（%.0f 秒）：%s", nowSec() - t0, out.c_str()); LOG("  內容 %.0f KB：石頭和地面 %.0f、植物 %.0f、人物 %.0f、其他 %.0f（光點、擺放、材質、哪裡走得到）", all, k[0], k[1], k[2], k[3]); LOG("  第一眼的畫面要 %.0f KB（另外引擎 %.0f KB，每個場景共用）；一共 %zu 塊", first, (f64)eng / 1e3, P.pieces.size()); LOG("  材質 %u 種（最多 %u 種）", P.mats, MATS_MOST);
    if (all > 4000) LOG("  比 4 MB 大：網路慢的人要等比較久。石頭多的話把看不到的拿掉，或把 explore.area（走得到的範圍）縮小"); if (!P.notes.empty()) { LOG("  和影片不一樣的地方："); for (auto& s : P.notes) LOG("  ・%s", s.c_str()); } LOG("看看：img2movie walk %s%s", a.pos[0].c_str(), a.has("out") ? (" --dir " + a.str("out")).c_str() : ""); return 0;
}

int cmdWalk(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie walk 影片.json [--dir 資料夾] [--port 8096] [--tailnet | --allow 192.168.0.0/16]\n在本機打開 pack 做好的版本。頁面裡存的鏡頭會放進影片旁邊的 cameras/，用 render 影片.json --shots cameras/名稱.json 算成影片"); return 2; }
    const std::string base = dirOf(a.pos[0]), dir = a.str("dir", joinPath(base, "walk")), cams = joinPath(base, "cameras"); if (!fileExists(joinPath(dir, "data/scene.json"))) { LOG("%s 裡面沒有打包好的場景。先執行：img2movie pack %s", dir.c_str(), a.pos[0].c_str()); return 1; }
    std::vector<std::string> allow; std::string host = a.str("host", "127.0.0.1"); const bool tail = a.has("tailnet"); if (tail) { host = "0.0.0.0"; allow = {"127.0.0.0/8", "100.64.0.0/10"}; } for (auto& o : a.opt) if (o.first == "allow") allow.push_back(o.second); if (!allow.empty() && !tail) allow.push_back("127.0.0.0/8");
    if (host != "127.0.0.1" && host != "localhost" && allow.empty()) { LOG("要開給別台電腦連，請加 --tailnet（只收 Tailscale 內部位址）或 --allow 192.168.0.0/16 這樣的範圍"); return 2; }
    NetServer net; if (!allow.empty()) net.onAccept = [&](const std::string& ip) { for (auto& c : allow) if (inRange(ip, c)) return true; return false; };
    net.onHttp = [&](const HttpRequest& q, HttpResponse& r) {
        const std::string h = q.header("host"), from = q.header("origin"); const size_t s = from.find("://"); if (!hostOk(h)) { r.status = 403; return; } const bool eng = q.path.rfind("/app/", 0) == 0 && ours(q.path.substr(5)); r.headers.push_back({"Cache-Control", eng || q.path.rfind("/data/p/", 0) == 0 ? "max-age=31536000, immutable" : "no-cache"});
        if (q.path == "/cameras") {                                           // 存好的鏡頭：GET 列出來、POST 存一個
            r.type = "application/json; charset=utf-8"; if (q.method == "GET") { Json l = Json::arr(); for (auto& n : filesIn(cams)) if (ends(n, ".json")) l.push(Json(n.substr(0, n.size() - 5))); Json o = Json::obj(); o.set("tracks", l); r.body = o.dump(); return; }
            if (q.method != "POST" || (!from.empty() && (s == std::string::npos || from.substr(s + 3) != h))) { r.status = 403; return; } std::string e; const Json m = Json::parse(q.body, &e); if (!e.empty() || !m["shots"].isArr() || !safeName(m.str("name", ""))) { r.status = 400; r.body = "{\"error\":\"鏡頭的名字或內容不對\"}"; return; }
            Json d = Json::obj(); d.set("shots", m["shots"]); makeDirs(cams); const std::string f = joinPath(cams, m.str("name", "") + ".json"); const bool ok = writeFile(f, d.dump(1)); if (ok) LOG("鏡頭存好了：%s", f.c_str()); r.status = ok ? 200 : 500; Json o = Json::obj(); o.set("saved", Json(f)); r.body = ok ? o.dump() : "{\"error\":\"存不了檔案\"}"; return;
        }
        if (q.method != "GET" && q.method != "HEAD") { r.status = 405; return; } std::string p = urlDecode(q.path); if (p == "/") p = "/index.html"; if (p.find("..") != std::string::npos || p.find('\\') != std::string::npos || p.find("/.") != std::string::npos || !fileExists(dir + p)) { r.status = 404; r.body = "找不到"; return; } r.type = mimeType(p); r.file = dir + p; if (eng && q.header("accept-encoding").find("gzip") != std::string::npos) { r.type = "application/wasm"; r.headers.push_back({"Content-Encoding", "gzip"}); }      // 這樣瀏覽器可以邊下載邊編，也會把編好的留到下一次
    };
    std::string err; if (!net.listen(host, (int)a.num("port", 8096), &err)) { LOG("%s", err.c_str()); return 1; } LOG("打開 http://%s:%d/\n按 Ctrl-C 結束", host == "0.0.0.0" ? "（這台機器的位址）" : "127.0.0.1", net.port()); if (host == "0.0.0.0") LOG("iPhone、iPad 開 http 的網址會慢十幾倍（iOS 的瀏覽器在沒加密的網頁上不做即時編譯）。要順的話：tailscale serve %d，再開它印出來的 https 網址", net.port()); signal(SIGINT, [](int) { gEnd = 1; }); signal(SIGTERM, [](int) { gEnd = 1; }); while (!gEnd) net.poll(500); return 0;
}

}  // namespace i2m
