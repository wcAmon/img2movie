// 打包：上次做好的光留著用；人物身上的光，光線少很多也要一樣準
#include <map>

#include "../engine/core/image.h"
#include "../engine/live/packer.h"
#include "../engine/scene/film.h"
#include "test.h"

static bool noCard() { Renderer R; std::string e; if (R.init(&e)) return false; LOG("  （跳過：%s）", e.c_str()); return true; }
static bool samePack(const LivePack& a, const LivePack& b) { if (a.pieces.size() != b.pieces.size()) return false; for (size_t i = 0; i < a.pieces.size(); i++) if (a.pieces[i].kind != b.pieces[i].kind || a.pieces[i].index != b.pieces[i].index || a.pieces[i].data != b.pieces[i].data) return false; return true; }

// 以前每次打包都從頭烘一次光，只改一個字也要等好幾分鐘
TEST(bake_keep, "顯示卡 打包 內容和上次一樣就直接用上次的光，一個位元組都不差；改了什麼就重算什麼，不會拿到舊的") {
    if (noCard()) return; const std::string dir = tmpDir() + "/keep"; makeDirs(dir); const std::string f = dir + "/film.json";
    auto paint = [&](u8 r) { Image im(32, 32); for (size_t i = 0; i < im.px.size(); i += 3) im.px[i] = r, im.px[i + 1] = 90, im.px[i + 2] = 60; CHECK(writePng(dir + "/a.png", im), "圖存不了"); };
    // 人站在鏡頭和球中間：有沒有他，走得到的範圍都一樣（範圍變了，場景的光本來就要重算）。coat：外套的顏色（空的：沒有人，只有一顆會動的球）；ball：地上那顆球多大；power：天空多亮；to：會動的球走到哪裡
    auto film = [&](const char* title, const std::string& coat, const char* ball, const char* power, const char* to) { writeFile(f, strf(R"({"title":"%s","fps":12,"duration":0.5,"sky":{"skyPower":%s},"ground":{"size":20,"noise":0,"hillHeight":0},"shots":[{"name":"一","from":0,"to":0.5,"at":[0,1.6,4],"look":[0,1,0],"fov":40}],
        "models":{"球":{"make":"shape","parts":[{"ball":%s}]},"畫":{"make":"picture","image":"a.png","size":[1,1]}},"place":[{"model":"球","at":[1.2,0.4,0]},{"model":"畫","at":[-1,1.2,-0.8]}],
        "actors":[%s{"id":"b","make":"prop","model":"球","keys":[{"t":0,"at":[-0.8,0.3,0.6]},{"t":0.5,"at":[%s,0.3,0.6]}]}]})", title, power, ball, coat.empty() ? "" : strf(R"({"id":"a","make":"human","at":[0,0,0.7],"height":1.7,"pose":"stand","hairStyle":"bob","wear":[{"kind":"shirt","color":"%s"},{"kind":"skirt"}]},)", coat.c_str()).c_str(), to)); };
    auto pack = [&](u32 want, const char* what, LivePack& P, int rays = 8, bool fresh = false) { PackOpt o; o.scene.rays = 16; o.cast.glowRays = rays; o.fresh = fresh; std::string e; P = LivePack(); if (!packFilm(f, o, P, &e)) { CHECK(false, "%s：%s", what, e.c_str()); return; } LOG("    %s：場景的光%s、人物%s", what, P.kept & 1 ? "用上次的" : "重算", P.kept & 2 ? "用上次的" : "重算"); CHECK(P.kept == want, "%s：該是 %u，結果是 %u（1 場景的光、2 人物，是上次留下來的）", what, want, P.kept); };
    LivePack A, B; paint(200); film("甲", "#aa3322", "0.4", "1", "-0.5"); pack(0, "第一次", A); pack(3, "原封不動再打包一次", B); CHECK(samePack(A, B), "用上次的光，打包出來的內容卻不一樣"); film("甲", "#2233aa", "0.4", "1", "-0.5"); pack(1, "只換衣服的顏色", B); CHECK(!samePack(A, B), "衣服換了顏色，內容卻沒變");
    film("甲", "", "0.4", "1", "-0.5"); pack(1, "人走了", A); film("乙", "", "0.4", "1", "-0.5"); pack(3, "只改片名", B); CHECK(samePack(A, B), "只改片名，內容卻不一樣"); pack(1, "人物的光線條數不一樣", B, 16); film("乙", "", "0.4", "1", "-0.500001"); pack(1, "球多走百萬分之一公尺", B); film("乙", "", "0.45", "1", "-0.5"); pack(0, "地上的球大一點", B); film("乙", "", "0.4", "1.1", "-0.5"); pack(0, "天空亮一點", B);
    film("乙", "", "0.4", "1", "-0.5"); pack(3, "改回來", B); CHECK(samePack(A, B), "改回來以後，內容和原本的不一樣"); pack(0, "說好全部重算", B, 8, true); paint(90); pack(0, "圖換了內容、檔名沒變", B); CHECK(!samePack(A, B), "圖換了，內容卻沒變"); pack(3, "換過圖再打包一次", B);
    // 檔案壞掉（磁碟滿了、寫到一半）：當作沒有，不可以拿來用，也不可以當掉
    std::error_code ec; int n = 0; for (auto& x : std::filesystem::directory_iterator(dir + "/cache", ec)) if (x.path().extension() == ".keep") { std::string d; readFile(x.path().string(), d); if (n++ % 2) d.resize(d.size() * 2 / 3); else d[d.size() - 9] ^= 4; writeFile(x.path().string(), d); } CHECK(n >= 4, "只留了 %d 份", n); pack(0, "留下來的檔案全部壞掉", B);
}

// 以前同一個場景打包兩次，光的資料會差幾個數字：Mac 的系統建光追用的樹，同樣的三角形每次建出來不一樣，打在接縫上、或打在疊在一起的兩片上的光線就換一個答案
TEST(bake_same, "顯示卡 打包 同一個場景從頭算四次，每一條光線的答案都一樣") {
    if (noCard()) return; std::string e; const Json d = Json::parse(R"({"title":"t","fps":12,"duration":0.5,"sky":{"sunElev":35,"sunAzim":60,"sunPower":3,"skyPower":1},"ground":{"size":60,"noise":0,"hillHeight":0},"shots":[{"name":"一","from":0,"to":0.5,"at":[0,1.6,4],"look":[0,0.5,0],"fov":40}],
        "models":{"草地":{"make":"shape","parts":[{"extrude":[[-40,-40],[40,-40],[40,40],[-40,40]],"holes":[[[-3.22,-3.22],[3.22,-3.22],[3.22,3.22],[-3.22,3.22]]],"depth":0.2,"at":[0,-0.1,0],"turn":[90,0,0]}]},
        "水池":{"make":"shape","parts":[{"box":[6.38,0.1,6.38],"at":[0,-1.2,0],"round":0},{"box":[0.2,1.4,6.4],"at":[3.1,-0.5,0],"mirror":"x"},{"box":[6.4,1.4,0.2],"at":[0,-0.5,3.1],"mirror":"z"}]},"樹":{"make":"tree","height":6}},
        "place":[{"model":"草地","at":[0,0.02,0]},{"model":"水池","at":[0,0,0]},{"model":"樹","at":[5,0,0]},{"model":"樹","at":[-5,0,2]}]})", &e); CHECK(e.empty(), "%s", e.c_str());
    Film F; F.world.useCache = false; if (!F.open(d, "x.json")) { CHECK(false, "讀不進來：%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    std::vector<BakePoint> pts(1 << 18); for (size_t i = 0; i < pts.size(); i++) { BakePoint& b = pts[i]; b.mode = 1; b.p = Vec3((f32)(i % 128) / 127 * 14 - 7, 0.3f + (f32)(i >> 14) * 0.25f, (f32)(i / 128 % 128) / 127 * 14 - 7); b.r = 0; }
    std::vector<BakeLight> L[4]; for (auto& l : L) { Renderer R; Stage St; Camera cam; RenderOpt ro; ro.bounces = 2; if (!R.init(&e)) { CHECK(false, "%s", e.c_str()); return; } R.thrift = true; R.resize(64, 64); if (!St.attach(R, F, &e)) { CHECK(false, "%s", e.c_str()); return; } R.setCamera(cam); St.frame(0); R.bake(pts, 128, l, ro); }
    for (int k = 1; k < 4; k++) { size_t n = 0; for (size_t i = 0; i < pts.size(); i++) n += memcmp(&L[0][i], &L[k][i], sizeof(BakeLight)) != 0; CHECK(!n, "第 %d 次有 %zu 個點的光和第一次不一樣（一共 %zu 個點）", k + 1, n, pts.size()); }
}

// 以前每一刻只從頂點那一片裡的一個地方追 128 條；光線少了，雜訊就多，走路時衣服上一格一格地閃。現在八個地方一起量、每一刻接著同一串亂數、再照兩半差多少把雜訊去掉，48 條就夠
TEST(bake_even, "顯示卡 打包 人物身上的光：48 條光線算出來的，和 2048 條的差不多，前後兩刻也不跳") {
    if (noCard()) return; std::string e; const Json d = Json::parse(R"({"title":"t","fps":12,"duration":2,"sky":{"sunElev":35,"sunAzim":60,"sunPower":3,"skyPower":1},"ground":{"size":20,"noise":0,"hillHeight":0},"shots":[{"name":"一","from":0,"to":2,"at":[0,1.6,4],"look":[0,1,0],"fov":40}],
        "models":{"牆":{"make":"shape","parts":[{"box":[4,2.6,0.2],"at":[0,1.3,-0.7]},{"box":[0.2,2.6,1.6],"at":[-0.9,1.3,0]}],"color":"#a86a48"}},"place":[{"model":"牆","at":[0,0,0]}],
        "actors":[{"id":"a","make":"human","height":1.7,"hairStyle":"bob","keys":[{"t":0,"at":[-0.4,0,0],"yaw":60},{"t":2,"at":[0.5,0,0.2],"yaw":140}],"wear":[{"kind":"shirt"},{"kind":"skirt"}]}]})", &e); CHECK(e.empty(), "%s", e.c_str());
    Film F, G; F.world.useCache = G.world.useCache = false; G.only = {"nobody"}; if (!F.open(d, "x.json") || !G.open(d, "x.json")) { CHECK(false, "讀不進來：%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    LiveSrc S; LiveGather o; o.rays = 256; viewLive(F, S); gatherLive(G, S, o); focusLive(G, S, walkLive(G, S), o); CHECK(bakeLive(G, S, o, &e), "%s", e.c_str());
    // 每個頂點（位置、法線、材質都一樣的才比）每一刻露出幾成，開根號後
    typedef std::map<std::string, std::vector<f32>> Lit; auto bake = [&](int rays) { Lit L; CastBake c; c.probe = &S; c.glowRays = rays; LiveCast C; std::vector<Material> m; CastSteps st; CHECK(bakeCast(F, C, m, st, c, &e), "%s", e.c_str()); const size_t K = C.glows, T = (size_t)C.glowCount(); std::vector<f32> k(K * 3);
        for (size_t j = 0; j < T; j++) { C.light((f32)mmin((int)j * C.glowEvery, C.frames - 1) / C.fps, k.data()); auto put = [&](const std::string& id, const i16* q) { auto& x = L[id]; x.resize(T * 3); for (size_t a = 0; a < 3; a++) { f32 s = 0; for (size_t i = 0; i < K; i++) s += (f32)q[i] * CAST_GLOW * k[i * 3 + a]; x[j * 3 + a] = s; } };
            for (size_t a = 0; a < C.parts.size(); a++) { const CastPart& p = C.parts[a]; for (size_t v = 0; v < p.mesh.p.size(); v++) if (!p.isThin(p.mesh.aux[v])) { std::string id = strf("%zu ", a); id.append((const char*)&p.mesh.p[v], 12); id.append((const char*)&p.mesh.n[v], 12); put(id, &p.glow[v * K]); } } for (size_t a = 0; a < C.hairs.size(); a++) for (size_t v = 0; v * K < C.hairs[a].glow.size(); v++) put(strf("髮 %zu %zu", a, v), &C.hairs[a].glow[v * K]); } return L; };
    CHECK(CastBake().glowRays == 48, "平常打包用 %d 條", CastBake().glowRays); const Lit A = bake(48), B = bake(2048); f64 err = 0, jump = 0, n = 0, m = 0; size_t same = 0; for (auto& q : A) { const auto i = B.find(q.first); if (i == B.end() || i->second.size() != q.second.size()) continue; same++; const auto &a = q.second, &b = i->second; for (size_t j = 0; j < a.size(); j++) { err += sq(a[j] - b[j]), n++; if (j >= 3) jump += sq((a[j] - a[j - 3]) - (b[j] - b[j - 3])), m++; } }
    err = sqrt(err / mmax(1.0, n)); jump = sqrt(jump / mmax(1.0, m)); LOG("    %zu 個頂點、一樣的 %zu 個；和 2048 條差 %.4f，前後兩刻的變化差 %.4f", A.size(), same, err, jump); CHECK(same * 10 > A.size() * 8, "兩次的頂點對不起來：%zu / %zu", same, A.size()); CHECK(err < 0.068, "差 %.4f", err); CHECK(jump < 0.05, "前後兩刻跳 %.4f", jump);      // 這部片只有九個時刻，二十四條曲線等於沒有壓，雜訊都留著，所以比真的場景大：現在是 0.058、0.043
}
