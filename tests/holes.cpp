// 減面、做成兩層之後，從外面看有沒有破洞：原本的網格和打包用的網格，各從外面對著表面射線（正對著、斜五十度）
#include <algorithm>
#include <map>

#include "../engine/gfx/render.h"
#include "../engine/live/gather.h"
#include "../engine/live/reduce.h"
#include "../engine/scene/film.h"
#include "test.h"
using namespace i2m;

namespace {
struct Holes { f64 deep = 0, dark = 0; };                                     // 原本第一眼看到的點，現在各有百分之幾：穿過去（深了兩公分以上）、變成背面（黑的那一層戳到前面）
f64 areaOf(const Mesh& m) { f64 s = 0; for (size_t i = 0; i < m.idx.size(); i += 3) { const Vec3 p = m.p[m.idx[i]]; s += 0.5 * len(cross(m.p[m.idx[i + 1]] - p, m.p[m.idx[i + 2]] - p)); } return s; }
Holes holes(const Mesh& a, const Mesh& b, size_t N = 60000) {
    Bvh A, B; A.build(a.p, a.idx); B.build(b.p, b.idx); const size_t nt = a.tris(); std::vector<f64> sum(nt); f64 s = 0; for (size_t i = 0; i < nt; i++) { const Vec3 p = a.p[a.idx[i * 3]]; s += len(cross(a.p[a.idx[i * 3 + 1]] - p, a.p[a.idx[i * 3 + 2]] - p)); sum[i] = s; }
    struct Sum { size_t n = 0, deep = 0, dark = 0; }; std::vector<Sum> part((N + 1023) / 1024); auto side = [](const Mesh& m, const u32* t) { return m.n[t[0]] + m.n[t[1]] + m.n[t[2]]; };
    parallelFor(part.size(), [&](size_t bl) { Sum& q = part[bl]; for (size_t i = bl * 1024; i < mmin(N, bl * 1024 + 1024); i++) {
        const u32 h = hash3((u32)i, 7, 31); const size_t t = mmin(nt - 1, (size_t)(std::lower_bound(sum.begin(), sum.end(), ((f64)i + hashf(h)) / (f64)N * s) - sum.begin())); const u32* I = &a.idx[t * 3]; f32 u = hashf(hash32(h + 1)), v = hashf(hash32(h + 2)); if (u + v > 1) u = 1 - u, v = 1 - v;
        const Vec3 p0 = a.p[I[0]], e1 = a.p[I[1]] - p0, e2 = a.p[I[2]] - p0, p = p0 + e1 * u + e2 * v; Vec3 g = norm(cross(e1, e2)); if (dot(g, side(a, I)) < 0) g = -g; const Vec3 x = norm(cross(g, fabsf(g.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0))), y = cross(g, x); const f32 w = hashf(hash32(h + 3)) * TAU;
        for (f32 tilt : {0.0f, 0.9f}) { const Vec3 d = g * cosf(tilt) + (x * cosf(w) + y * sinf(w)) * sinf(tilt); const Hit h0 = A.ray(p + d * 1.5f, -d, 1.51f); if (!h0.ok() || fabsf(h0.t - 1.5f) > 0.003f) continue;      // 站在一公尺半外，第一眼看到的就是這一點
            q.n++; const Hit h1 = B.ray(p + d * 1.5f, -d, 50); if (!h1.ok() || h1.t > 1.52f) q.deep++; else if (h1.t < 1.51f && dot(side(b, &b.idx[B.order[h1.tri] * 3]), d) < 0) q.dark++; } } });
    Sum all; for (auto& q : part) all.n += q.n, all.deep += q.deep, all.dark += q.dark; return {100.0 * (f64)all.deep / (f64)mmax<size_t>(1, all.n), 100.0 * (f64)all.dark / (f64)mmax<size_t>(1, all.n)};
}
}  // namespace

TEST(hole_block, "打包 減面：倒圓角的石塊減得再粗，角上也不會露出洞") {
    for (const char* box : {R"("box":[0.46,0.16,0.26],"round":0.03)", R"("box":[0.92,0.43,0.5],"round":0.02)"}) {
        std::string e; GenCtx c; c.materials = stdMaterials(); Model m; if (!generate(c, Json::parse(strf("{\"make\":\"shape\",\"parts\":[{%s}]}", box), &e), m, "m")) { CHECK(false, "石塊做不出來"); return; } std::vector<u32> kinds; for (auto& q : m.mats) kinds.push_back(q.kind);
        for (f32 rate : {1e-6f, 4e-5f, 1e-4f}) { Mesh a = m.mesh; lookReduce(a, rate, kinds); const Holes h = holes(m.mesh, a); CHECK(h.deep < 0.25, "%s 交換率 %g：%.2f%% 的視線穿過石頭", box, rate, h.deep); CHECK(h.dark < 0.1, "%s 交換率 %g：%.2f%% 看到背面", box, rate, h.dark); LOG("    %s 交換率 %g：%zu → %zu 個三角形，破洞 %.3f%%、背面 %.3f%%", box, rate, m.mesh.tris(), a.tris(), h.deep, h.dark); }
    }
}

TEST(hole_wall, "打包 石塊疊的牆、鋪地的石頭、空心的石牆，減面後從外面看沒有洞；單片的燈罩還是做成兩層") {
    std::string e; auto arch = [](int seed) { return strf(R"({"make":"wall","length":12.4,"height":3.6,"thick":0.85,"course":0.43,"block":0.92,"ruin":0.22,"solid":3.3,"detail":0.02,"moss":0.35,"seed":%d,"openings":[{"at":-0.41,"width":1.84,"spring":2.0,"ring":0.3,"ringOut":0.06,"impost":0.24,"impostWidth":0.34},{"at":-3.38,"width":1.84,"spring":2.0,"ring":0.3,"ringOut":0.06,"impost":0.24,"impostWidth":0.34}],"moldings":[{"kind":"attic","y":0,"h":0.42,"out":0.1},{"kind":"band","y":3.26,"h":0.2,"out":0.12}]})", seed); };
    const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0,"size":60},"explore":{"area":[-8,-7,8,7]},"shots":[{"name":"一","from":0,"to":1,"at":[0,1.6,5],"look":[0,1,0],"fov":40}],"models":{
        "石塊":{"make":"shape","parts":[{"box":[0.46,0.16,0.26],"round":0.03}]},"燈罩":{"make":"shape","parts":[{"lathe":[[0.05,0.2],[0.2,0]],"open":true}]},"牆一":)" + arch(51) + R"(,"牆二":)" + arch(52) + R"(,"牆三":)" + arch(53) + R"(},
        "place":[{"model":"石塊","at":[-2.64,0.08,1],"repeat":{"count":12,"step":[0.48,0,0],"rows":10,"rowStep":[0,0,0.28]}},{"model":"石塊","at":[3,0.08,3],"repeat":{"count":6,"step":[0.47,0,0],"rows":8,"rowStep":[0,0.165,0]}},{"model":"燈罩","at":[0,1.9,3]},{"model":"牆一","at":[0,0,-3]},{"model":"牆二","at":[-7,0,0],"turn":90},{"model":"牆三","at":[7,0,0],"turn":-90}]})", &e); CHECK(e.empty(), "%s", e.c_str());
    Film F; F.world.useCache = false; if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; } std::map<std::string, Mesh> was; for (auto& q : F.models) was[q.first] = q.second->mesh;
    LiveSrc S; LiveGather o; viewLive(F, S); gatherLive(F, S, o); std::map<std::string, f64> area; for (auto& M : S.models) area[M.name] = areaOf(M.solid); focusLive(F, S, walkLive(F, S), o); int seen = 0;
    for (auto& M : S.models) { if (!was.count(M.name) || M.solid.idx.empty()) continue; const f64 more = areaOf(M.solid) / area[M.name]; if (M.name == "燈罩") { CHECK(more > 1.7, "燈罩只有一層（面積 %.2f 倍）", more); seen++; continue; }
        const bool wall = M.name != "石塊"; const Holes h = holes(was[M.name], M.solid, wall ? 200000 : 60000); seen++; LOG("    %s：%zu → %zu 個三角形，面積 %.2f 倍，破洞 %.3f%%、背面 %.3f%%", M.name.c_str(), was[M.name].tris(), M.solid.tris(), more, h.deep, h.dark);
        CHECK(more < 1.1, "%s 是實心的，卻做成兩層（面積 %.2f 倍）", M.name.c_str(), more); CHECK(h.dark < 0.4, "%s：%.2f%% 的地方看到背面", M.name.c_str(), h.dark); CHECK(h.deep < (wall ? 0.6 : 0.25), "%s：%.2f%% 的視線穿過去", M.name.c_str(), h.deep); }
    CHECK(seen == 6, "只找到 %d 種東西", seen);
}

TEST(hole_ceiling, "打包 走得進去的小屋，天花板是單片的：外面的空地再大，也要做成裡外兩層") {
    // 站在屋裡，整片天花板都看得到背面；可是眼睛可能在的地方多半在外面，看得到的不到 2%，會被當成「實心的，只是有縫」。只剩一層的話，屋裡看到的天花板就用上面曬太陽那一面的光，亮五倍
    std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0,"size":50},"explore":{"area":[-15,-15,15,15]},"shots":[{"name":"一","from":0,"to":1,"at":[3.2,1.6,7],"look":[0,1.6,0],"fov":50}],"models":{
        "牆":{"make":"shape","parts":[{"box":[5.2,4,0.2],"at":[0,2,-2]},{"box":[0.2,4,4],"at":[-2.5,2,0]},{"box":[0.2,4,4],"at":[2.5,2,0]},{"box":[2,4,0.2],"at":[-1.5,2,2]},{"box":[2,4,0.2],"at":[1.5,2,2]},{"box":[1.02,1.9,0.2],"at":[0,3.05,2]}]},"天花板":{"make":"shape","parts":[{"sheet":[4.8,3.8],"at":[0,3.95,0]}]}},"place":[{"model":"牆"},{"model":"天花板"}]})", &e); CHECK(e.empty(), "%s", e.c_str());
    Film F; F.world.useCache = false; if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    LiveSrc S; LiveGather o; viewLive(F, S); gatherLive(F, S, o); std::map<std::string, f64> area; for (auto& M : S.models) area[M.name] = areaOf(M.solid); focusLive(F, S, walkLive(F, S), o); int seen = 0;
    for (auto& M : S.models) if (const f64 more = areaOf(M.solid) / mmax(1e-9, area[M.name]); M.name == "天花板") { CHECK(more > 1.7, "天花板只有一層（面積 %.2f 倍）", more); seen++; } else if (M.name == "牆") { CHECK(more < 1.1, "牆是實心的，卻做成兩層（面積 %.2f 倍）", more); seen++; } CHECK(seen == 2, "只找到 %d 種東西", seen);
}

TEST(hole_strip, "顯示卡 打包 兩塊板子蓋住大半面牆：中間露出來的那一條，打包後和直接烘的一樣亮") {
    // 板子離牆一、兩公分，或像《電影院門口》的相框，背板貼著牆；中間露出十三公分多。切細的額度給得很小，像《電影院門口》那樣切到最粗的一級：最細十五公分，中間那一條可能一個頂點都沒有
    for (const char* gap : {"0.02", "0.01", "相框"}) {
        const bool frame = gap[0] != '0'; const f32 z = frame ? 0 : (f32)atof(gap) + 0.0225f; std::string e; const char* part = frame ? R"({"box":[0.062,1.095,0.045],"at":[-0.359,0,0.0225],"round":0.008},{"box":[0.062,1.095,0.045],"at":[0.359,0,0.0225],"round":0.008},{"box":[0.78,0.062,0.045],"at":[0,0.5165,0.0225],"round":0.008},{"box":[0.78,0.062,0.045],"at":[0,-0.5165,0.0225],"round":0.008},{"box":[0.76,1.075,0.008],"at":[0,0,0.004],"round":0},{"box":[0.655,0.97,0.001],"at":[0,0,0.01],"round":0})" : R"({"box":[0.78,1.095,0.045],"round":0.008})";
        const Json d = Json::parse(strf(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":1,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":12,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"}},"explore":{"area":[-3,0.5,3,5]},"models":{
            "牆":{"make":"shape","material":"灰","parts":[{"box":[3.32,6.1,0.3],"round":0}]},"板":{"make":"shape","material":"灰","parts":[%s]}},
            "place":[{"model":"牆","at":[0.245,2.95,-0.15]},{"model":"板","at":[-0.457,1.617,%.4f]},{"model":"板","at":[0.457,1.617,%.4f]}],"shots":[{"from":0,"to":1,"at":[0,1.6,4],"look":[0,1.5,0],"fov":40}]})", part, z, z), &e); CHECK(e.empty(), "%s", e.c_str());
        Film F; F.world.useCache = false; F.world.simTo = 0.1f; if (!F.open(d, I2M_ROOT)) { CHECK(false, "%s", F.ctx.errors.size() ? F.ctx.errors[0].c_str() : "讀不進來"); return; } { Renderer R; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return; } }
        LiveSrc S; LiveGather o; o.rays = 192; o.split = 1000; o.verbose = getenv("VERB") != nullptr; viewLive(F, S); gatherLive(F, S, o); focusLive(F, S, walkLive(F, S), o); CHECK(bakeLive(F, S, o, &e), "%s", e.c_str());
        const LiveSrcItem* t = nullptr; for (auto& i : S.items) if (S.models[i.model].name == "牆") t = &i; CHECK(t, "找不到牆"); if (!t) return; const Mesh& w = S.models[t->model].solid; std::vector<Vec3> p; for (auto& q : w.p) p.push_back(t->xf.pt(q)); Bvh B; B.build(p, w.idx);
        Renderer R; Stage St; if (!R.init(&e) || !St.attach(R, F, &e)) { CHECK(false, "%s", e.c_str()); return; } R.resize(64, 64); Camera cam; cam.exposure = 1; R.setCamera(cam); St.frame(0); RenderOpt ro; ro.bounces = mmax(1, F.bounces - 1);
        std::vector<BakePoint> at; for (int j = 0; j < 12; j++) for (int i = 0; i < 5; i++) { BakePoint b; b.p = Vec3(-0.056f + 0.028f * (f32)i, 1.15f + 0.08f * (f32)j, 0); b.n = Vec3(0, 0, 1); at.push_back(b); } std::vector<BakeLight> b; R.bake(at, 256, b, ro);
        f64 film = 0, live = 0, low = 9; for (size_t i = 0; i < at.size(); i++) { const Hit h = B.ray(at[i].p + Vec3(0, 0, 0.003f), Vec3(0, 0, -1), 0.02f); if (!h.ok()) { CHECK(false, "牆不見了"); return; } const u32* I = &w.idx[B.order[h.tri] * 3]; const f32 a = luma(b[i].c[0]), q = luma(S.vert[t->light + I[0]]) * (1 - h.u - h.v) + luma(S.vert[t->light + I[1]]) * h.u + luma(S.vert[t->light + I[2]]) * h.v; film += a; live += q; low = mmin(low, (f64)q / a); }
        LOG("    %s：直接烘 %.3f，打包後 %.3f（%.0f%%），最暗的地方 %.0f%%；牆 %zu 個三角形", gap, film / at.size(), live / at.size(), 100 * live / film, 100 * low, w.tris()); CHECK(live > film * 0.9 && live < film * 1.1, "%s：中間那條牆打包後是直接烘的 %.0f%%", gap, 100 * live / film); CHECK(low > 0.6, "%s：最暗的地方只剩 %.0f%%", gap, 100 * low);
    }
}

// 打包後的光和直接烘的比：at 是表面上的點（和朝外的方向），name 是那件東西。回傳打包後是直接烘的幾倍，量不到就是負的
static f64 lightRatio(const std::string& json, const char* name, const std::vector<BakePoint>& at, size_t split) {
    std::string e; const Json d = Json::parse(json, &e); CHECK(e.empty(), "%s", e.c_str()); Film F; F.world.useCache = false; F.world.simTo = 0.1f; if (!F.open(d, I2M_ROOT)) { CHECK(false, "%s", F.ctx.errors.size() ? F.ctx.errors[0].c_str() : "讀不進來"); return -1; }
    LiveSrc S; LiveGather o; o.rays = 192; o.split = split; viewLive(F, S); gatherLive(F, S, o); focusLive(F, S, walkLive(F, S), o); CHECK(bakeLive(F, S, o, &e), "%s", e.c_str());
    const LiveSrcItem* t = nullptr; for (auto& i : S.items) if (S.models[i.model].name == name) t = &i; if (!t) { CHECK(false, "找不到%s", name); return -1; } const Mesh& w = S.models[t->model].solid; std::vector<Vec3> p; for (auto& q : w.p) p.push_back(t->xf.pt(q)); Bvh B; B.build(p, w.idx);
    Renderer R; Stage St; if (!R.init(&e) || !St.attach(R, F, &e)) { CHECK(false, "%s", e.c_str()); return -1; } R.resize(64, 64); Camera cam; cam.exposure = 1; R.setCamera(cam); St.frame(0); RenderOpt ro; ro.bounces = mmax(1, F.bounces - 1); std::vector<BakeLight> b; R.bake(at, 256, b, ro);
    f64 film = 0, live = 0; for (size_t i = 0; i < at.size(); i++) { const Hit h = B.ray(at[i].p + at[i].n * 0.05f, -at[i].n, 0.1f); if (!h.ok()) continue; const u32* I = &w.idx[B.order[h.tri] * 3]; film += luma(b[i].c[0]); live += luma(S.vert[t->light + I[0]]) * (1 - h.u - h.v) + luma(S.vert[t->light + I[1]]) * h.u + luma(S.vert[t->light + I[2]]) * h.v; }
    LOG("    %s：直接烘 %.4f，打包後 %.4f（%.0f%%）", name, film / at.size(), live / at.size(), 100 * live / mmax(1e-9, film)); return live / mmax(1e-9, film);
}
TEST(hole_cover, "顯示卡 打包 葉子後面的東西不會變亮；貼在牆上的亮窗，旁邊的牆不會亮一圈") {
    { Renderer R; std::string e; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return; } }
    // 餐廳門口的灌木：一顆球外面貼滿葉子。葉子貼得再近，縫裡還是看得到球，不能當成「被板子蓋住」、拿外面的光去填
    std::vector<BakePoint> at; for (int i = 0; i < 800; i++) { const f32 y = 1 - 2 * ((f32)i + 0.5f) / 800, a = (f32)i * 2.39996323f, r = sqrtf(1 - y * y); BakePoint b; b.n = Vec3(r * cosf(a), y, r * sinf(a)); b.p = Vec3(0, 1.02f, 0) + b.n * 0.36f; at.push_back(b); }
    const f64 leaf = lightRatio(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":1,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":12,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"}},"explore":{"area":[-3,0.5,3,5]},"models":{
        "球":{"make":"shape","material":"灰","parts":[{"ellipsoid":[0.36,0.36,0.36],"sides":28}]},"葉":{"make":"ivy","on":["球1"],"seed":11,"leafSize":0.06,"leafShape":0,"density":1.5,"hang":0,"strands":[{"at":[0,1.02,0],"box":[0.45,0.45,0.45],"count":260,"length":0.55,"toward":[0,0.2,0],"wander":1.2}]}},
        "place":[{"id":"球1","model":"球","at":[0,1.02,0]},{"model":"葉"}],"shots":[{"from":0,"to":1,"at":[0,1.2,3],"look":[0,1,0],"fov":40}]})", "球", at, 220000); CHECK(leaf > 0.8 && leaf < 1.9, "葉子後面的球是直接烘的 %.0f%%", 100 * leaf);
    // 夜裡的亮窗：發光的板子離牆五公釐，四邊有框。板子後面的牆亮得多，漏出來框的外面就會亮一圈
    at.clear(); for (int i = 0; i < 40; i++) for (f32 out : {0.04f, 0.1f, 0.16f}) for (int s = -1; s <= 1; s += 2) { BakePoint b; b.n = Vec3(0, 0, 1); b.p = Vec3((f32)s * (0.52f + out), 1.1f + 0.025f * (f32)i, 0); at.push_back(b); }
    const f64 win = lightRatio(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":0.05,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":12,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"},"亮窗":{"from":"light","color":"#ffbf73","x1":1.2}},"explore":{"area":[-3,0.5,3,5]},"models":{
        "牆":{"make":"shape","material":"灰","parts":[{"box":[4,3,0.3],"round":0},{"box":[0.9,1.1,0.01],"at":[0,0.1,0.155],"round":0,"material":"亮窗"},{"box":[0.07,1.24,0.09],"at":[0.485,0.1,0.17]},{"box":[0.07,1.24,0.09],"at":[-0.485,0.1,0.17]},{"box":[1.04,0.07,0.09],"at":[0,0.685,0.17]},{"box":[1.04,0.07,0.09],"at":[0,-0.485,0.17]}]}},
        "place":[{"model":"牆","at":[0,1.5,-0.15]}],"shots":[{"from":0,"to":1,"at":[0,1.6,4],"look":[0,1.5,0],"fov":40}]})", "牆", at, 1000); CHECK(win > 0.7 && win < 1.4, "亮窗旁邊的牆是直接烘的 %.0f%%", 100 * win);
}
TEST(hole_probe, "顯示卡 打包 放很多次的樓由空間光點照：牆斜斜切過光點的格子，牆上不會有一塊一塊的暗") {
    { Renderer R; std::string e; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return; } }
    // 很長一排的樓：同一個模型放超過二十四次，不在頂點上存光。牆和格子差七度，三十公尺裡一定有光點落在牆的裡面和正好在牆上。上下兩塊疊著、樓底沉進地面：從裡面往上往下看到的都是別的東西的正面，只看「打到幾成背面」會以為沒埋住
    std::string place; for (int i = 0; i < 30; i++) place += ",{\"model\":\"樓\",\"at\":[" + std::to_string((i % 5 - 2) * 34) + ",0," + std::to_string(-26 - 9 * (i / 5)) + "]}"; std::string e;
    const Json d = Json::parse(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":1,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":200,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"},"漆":{"from":"paint","color":"#a0a0a0"}},"explore":{"area":[-3,4,3,8]},"models":{
        "樓":{"make":"shape","material":"漆","parts":[{"box":[30,3.2,6],"at":[0,1.3,0],"round":0},{"box":[30,5,6.1],"at":[0,5.3,0],"round":0}]}},"place":[{"model":"樓","at":[0,0,-8],"turn":7})" + place + R"(],"shots":[{"from":0,"to":1,"at":[0,1.6,7],"look":[0,2,-5],"fov":50}]})", &e);
    CHECK(e.empty(), "%s", e.c_str()); Film F; F.world.useCache = false; F.world.simTo = 0.1f; if (!F.open(d, I2M_ROOT)) { CHECK(false, "%s", F.ctx.errors.size() ? F.ctx.errors[0].c_str() : "讀不進來"); return; }
    LiveSrc S; LiveGather o; o.rays = 192; viewLive(F, S); gatherLive(F, S, o); focusLive(F, S, walkLive(F, S), o); CHECK(bakeLive(F, S, o, &e), "%s", e.c_str());
    const LiveSrcItem* t = nullptr; for (auto& i : S.items) if (S.models[i.model].name == "樓" && len(i.xf.col(3) - Vec3(0, 0, -8)) < 0.5f) t = &i; if (!t) { CHECK(false, "找不到樓"); return; } CHECK(!S.models[t->model].lit, "樓應該由空間光點照");
    std::vector<BakePoint> at; constexpr int N = 113, H = 4; for (int i = 0; i < N; i++) for (int j = 0; j < H; j++) { BakePoint b; b.p = t->xf.pt(Vec3(-14 + 0.25f * (f32)i, 0.9f + 0.6f * (f32)j, 3)); b.n = norm(t->xf.pt(Vec3(0, 0, 1)) - t->xf.pt(Vec3())); at.push_back(b); }
    Renderer R; Stage St; if (!R.init(&e) || !St.attach(R, F, &e)) { CHECK(false, "%s", e.c_str()); return; } R.resize(64, 64); Camera cam; cam.exposure = 1; R.setCamera(cam); St.frame(0); RenderOpt ro; ro.bounces = mmax(1, F.bounces - 1); std::vector<BakeLight> b; R.bake(at, 256, b, ro);
    std::vector<f64> r; for (int i = 0; i < N; i++) { f64 film = 0, live = 0; for (int j = 0; j < H; j++) { const size_t q = (size_t)(i * H + j); Vec3 l[4]; S.grid[1].sample(at[q].p, l); film += luma(b[q].c[0]); live += luma(liveIrr(l, at[q].n)); } r.push_back(live * t->cal / mmax(1e-9, film)); }
    std::vector<f64> s = r; std::sort(s.begin(), s.end()); const f64 mid = s[N / 2], lo = s.front() / mid, hi = s.back() / mid; LOG("    牆上的光是直接烘的 %.0f%%；最暗的地方是中間值的 %.0f%%，最亮 %.0f%%", 100 * mid, 100 * lo, 100 * hi); CHECK(lo > 0.88 && hi < 1.12, "牆上最暗 %.0f%%、最亮 %.0f%%", 100 * lo, 100 * hi);
}
