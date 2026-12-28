// 打包成網頁版：減面、記憶體、省下重算
#include <atomic>
#include <thread>

#include "../engine/core/os.h"
#include "../engine/live/castbake.h"
#include "../engine/live/dark.h"
#include "../engine/live/foliage.h"
#include "../engine/live/gather.h"
#include "../engine/live/packer.h"
#include "../engine/live/reduce.h"
#include "../engine/scene/film.h"
#include "test.h"

static const char* const WALKER = R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":0.5,"at":[1,1.5,3],"look":[0,1.2,0],"fov":30},{"name":"二","from":0.5,"to":1,"at":[-2,1.2,2],"look":[0,1,0],"fov":40}],"actors":[{"id":"a","make":"human","at":[0,0,0],"motion":"walk","hairStyle":"bob"}]})";
static bool open(Film& F, const char* t) { F.world.useCache = false; std::string e; const Json d = Json::parse(t, &e); CHECK(e.empty(), "%s", e.c_str()); if (F.open(d, "x.json")) return true; CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return false; }
// 做事的時候另外一條執行緒看著：這個程式最多比開始時多用幾 MB
struct Watch { std::atomic<bool> stop{false}; size_t lo = memUse().now, hi = lo; std::thread t{[this] { while (!stop) { hi = mmax(hi, memUse().now); std::this_thread::sleep_for(std::chrono::milliseconds(3)); } }}; f64 mb() { if (t.joinable()) { stop = true; t.join(); } return (f64)(hi - lo) / 1e6; } ~Watch() { mb(); } };

TEST(trim_dark, "打包 省記憶體的樹：擋不擋得住，和原本的樹一條光線都不差") {
    // 一堆亂的、一片整齊的（邊剛好落在盒子的邊上，最容易差在最後一個位元）、好幾塊疊在同一個地方的
    std::vector<Vec3> P; std::vector<u32> I; auto tri = [&](Vec3 a, Vec3 b, Vec3 c) { const u32 n = (u32)P.size(); P.insert(P.end(), {a, b, c}); I.insert(I.end(), {n, n + 1, n + 2}); }; auto R = [](u32 k) { return hashf(hash32(k * 7 + 3)); };
    for (u32 k = 0; k < 260000; k++) { const Vec3 o(R(k * 9) * 4, R(k * 9 + 1) * 2, R(k * 9 + 2) * 4); tri(o, o + Vec3(R(k * 9 + 3) - 0.5f, R(k * 9 + 4) - 0.5f, R(k * 9 + 5) - 0.5f) * 0.02f, o + Vec3(R(k * 9 + 6) - 0.5f, R(k * 9 + 7) - 0.5f, R(k * 9 + 8) - 0.5f) * 0.02f); }
    for (int x = 0; x < 200; x++) for (int z = 0; z < 200; z++) { const f32 h = 0.02f; const Vec3 o(x * h, 1, z * h); tri(o, o + Vec3(h, 0, 0), o + Vec3(h, 0, h)); tri(o, o + Vec3(h, 0, h), o + Vec3(0, 0, h)); } for (int k = 0; k < 300; k++) tri(Vec3(1, 0.5f, 1), Vec3(1.1f, 0.5f, 1), Vec3(1, 0.5f, 1.1f));
    Bvh A; A.build(P, I); Dark B; B.build(P, I); std::atomic<size_t> bad{0}, yes{0}; const size_t N = 600000;
    parallelFor(N / 1000, [&](size_t b) { for (u32 i = (u32)b * 1000; i < (u32)b * 1000 + 1000; i++) { const f32 h = 0.02f; const bool grid = i % 3 == 0; const Vec3 o = grid ? Vec3(floorf(R(i * 5) * 200) * h, 1.5f, floorf(R(i * 5 + 1) * 200) * h) : Vec3(R(i * 5) * 4, R(i * 5 + 1) * 2, R(i * 5 + 2) * 4), d = grid ? Vec3(0, -1, i % 2 ? 0.0f : 0.02f) : norm(Vec3(R(i * 5 + 2) - 0.5f, R(i * 5 + 3) - 0.5f, R(i * 5 + 4) - 0.5f)); const f32 far = i % 5 ? 3.0f : 0.05f; const bool x = A.ray(o, d, far).ok(); yes += x; bad += x != B.hit(o, d, far); } });
    CHECK(bad == 0, "%zu 條光線的答案不一樣", (size_t)bad); CHECK(yes > N / 5 && yes < N * 4 / 5, "%zu", (size_t)yes); Dark E; E.build(P, {}); CHECK(!E.hit(Vec3(), Vec3(0, 1, 0), 9), "空的"); B.build(P, std::move(B.idx)); CHECK(B.hit(Vec3(1.02f, 0.6f, 1.02f), Vec3(0, -1, 0), 1), "再建一次"); LOG("  %zu 條光線，%zu 條被擋住", N, (size_t)yes);
}

// 以前「看得到多少」把八個姿勢的樹和頂點全部留著，一個人就要多用一 GB；十個人的街景用到 17 GB，把整台電腦拖進交換檔
TEST(trim_mem, "打包 一個人變成資料，多用的記憶體有限") {
    Film F; if (!open(F, WALKER)) return; Watch w; CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; std::string e; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); const f64 mb = w.mb();
    CHECK(!C.parts.empty() && !C.hairs.empty()); CHECK(mb < 750, "多用了 %.0f MB", mb); LOG("    多用 %.0f MB", mb);
}

// 人多的時候，每一格的頂點一批一批角色算，算完就放掉。分幾批都不能改變結果
TEST(trim_lots, "打包 角色分成幾批算，壓出來的位元組都一樣") {
    std::string z[2]; for (int way = 0; way < 2; way++) {
        Film F; if (!open(F, R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[1,1.5,4],"look":[0,1.2,0],"fov":40}],"models":{"盒":{"make":"shape","parts":[{"box":[0.3,0.3,0.3],"round":0.02}]}},"actors":[{"id":"a","make":"human","at":[-0.6,0,0],"motion":"walk","hairStyle":"bob"},{"id":"箱","make":"prop","model":"盒","keys":[{"t":0,"at":[-2,0,1]},{"t":1,"at":[-1,0.2,1]}]},{"id":"b","make":"human","at":[0.6,0,0],"motion":"idle","seed":5,"wear":[{"kind":"dress","color":"#3f6b8a"}]}]})")) return;
        CastBake o; o.glowRays = 0; o.room = way ? 1 : 1e12; LiveCast C; std::vector<Material> mats; CastSteps st; std::string e; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); if (C.parts.size() < 3 || C.hairs.size() < 2) { CHECK(false, "%zu 塊、%zu 叢頭髮", C.parts.size(), C.hairs.size()); return; }
        z[way] = packCastTime(C); for (size_t i = 0; i < C.parts.size(); i++) z[way] += packCastPart(C.parts[i], o.step, st.part[i]); for (size_t i = 0; i < C.hairs.size(); i++) z[way] += packCastHair(C.hairs[i], st.hair[i]);
    }
    CHECK(z[0] == z[1], "%zu／%zu 個位元組", z[0].size(), z[1].size());
}

// 幾百萬個點分成幾批量，顯示卡的緩衝才不會跟著人數變大。每個點的亂數照它在全部裡面的編號，所以分幾批都一樣
TEST(trim_batch, "顯示卡 打包 量光分成幾批、建加速結構的暫存共用一塊，結果都一樣") {
    std::vector<BakeLight> L[3]; f64 used[2] = {0, 0}; Film F; if (!open(F, WALKER)) return;
    for (int way = 0; way < 2; way++) {
        Renderer R; std::string e; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return; } R.thrift = way == 1; R.resize(16, 16); const size_t m0 = R.vk.allocated; Stage S; if (!S.attach(R, F, &e)) { CHECK(false, "%s", e.c_str()); return; } S.frame(0.0f); std::vector<BakePoint> pts;
        const auto P = F.actors[0]->parts(); for (size_t k = 0; k < P.size(); k++) if (P[k].rest && !P[k].hair) { std::vector<Vec3> p(P[k].verts); std::vector<Renderer::DynMap::A> a(p.size()); F.evalActors(0.6f); F.actors[0]->write((int)k, {p.data(), a.data()}); for (size_t i = 0; i < p.size(); i += p.size() / 3000 + 1) { BakePoint b; b.p = p[i]; const i16 *q = (const i16*)&a[i].n; b.n = octDec(Vec2(q[0] / 32767.0f, q[1] / 32767.0f)); b.mode = 0; pts.push_back(b); } }
        RenderOpt o; o.bounces = 2; std::vector<BakeLight> x; R.bake(pts, 32, x, o); S.frame(0.6f); R.bake(pts, 64, L[way], o); used[way] = (f64)(R.vk.allocated - m0) / 1e6; if (way) continue;
        for (size_t a = 0, n; a < pts.size(); a += n) { n = mmin<size_t>(1111, pts.size() - a); const std::vector<BakePoint> q(pts.begin() + (std::ptrdiff_t)a, pts.begin() + (std::ptrdiff_t)(a + n)); R.bake(q, 64, x, o, a); L[2].insert(L[2].end(), x.begin(), x.end()); }
    }
    size_t bad = 0; f64 e = 0, all = 0; for (size_t i = 0; i < L[0].size(); i++) { bad += memcmp(&L[0][i], &L[2][i], sizeof(BakeLight)) != 0; e += len(L[0][i].c[0] - L[1][i].c[0]); all += len(L[0][i].c[0]); }
    CHECK(L[0].size() > 2000 && L[2].size() == L[0].size() && bad == 0, "分成幾批：%zu 個點裡 %zu 個不一樣", L[0].size(), bad); CHECK(all > 0 && e < all * 0.005, "共用暫存：光差了 %.2f%%", 100 * e / all); CHECK(used[1] < used[0] - 30, "顯示卡的記憶體 %.0f → %.0f MB", used[0], used[1]); LOG("    %zu 個點；顯示卡的記憶體 %.0f → %.0f MB，光差 %.3f%%", L[0].size(), used[0], used[1], 100 * e / all);
}

TEST(trim_rope, "打包 繩子、欄杆是管子做的，不是植物的莖：照一般的東西減面、烘光，不可以抽稀") {
    std::string e; auto make = [&](const std::string& t, Model& m) { GenCtx c; c.materials = stdMaterials(); const bool ok = generate(c, Json::parse(t, &e), m, "m"); CHECK(ok && e.empty(), "做不出來：%s", c.errors.empty() ? e.c_str() : c.errors[0].c_str()); return ok; };
    std::string way[3]; for (int s = 0; s < 3; s++) for (int k = 0; k <= 60; k++) { const f32 u = (f32)k / 60, a = u * 40 + (f32)s * TAU / 3; way[s] += strf("%s[%.4f,%.4f,%.4f]", k ? "," : "", u * 1.1f - 0.55f, 0.8f - 0.4f * 4 * u * (1 - u) + 0.012f * cosf(a), 0.012f * sinf(a)); }
    std::string t = R"({"make":"shape","parts":[)"; for (auto& w : way) t += "{\"tube\":[" + w + R"(],"r":0.02,"smooth":false,"sides":14},)"; t += R"({"capsule":[[-0.6,0.85,0],[-0.5,0.75,0]],"r":0.034}]})"; Model m; if (!make(t, m)) return;
    const Foliage f = findFoliage(m); CHECK(f.count() == 0, "絞繩被當成 %zu 段植物的莖", f.stem.size()); size_t n = 0; for (auto& r : f.rest) n += r.tris(); CHECK(n == m.mesh.tris(), "少了三角形：%zu 剩 %zu", m.mesh.tris(), n);
    Model tree; if (!make(R"({"make":"tree","seed":2,"height":5})", tree)) return; { Foliage g = findFoliage(tree); CHECK(g.stem.size() > 100 && !g.leaf.empty()); int thin = 99; for (auto& q : g.stem) thin = mmin(thin, (int)q.side); CHECK(thin < 6, "樹最細的枝有 %d 邊：和繩子分不出來了", thin); }
}

TEST(trim_round, "打包 減面：倒圓角的箱子不重要的時候只剩幾片，重要的時候角還是圓的") {
    std::string e; GenCtx c; c.materials = stdMaterials(); Model m; if (!generate(c, Json::parse(R"({"make":"shape","parts":[{"box":[0.6,0.4,0.3],"round":0.02}]})", &e), m, "m")) { CHECK(false, "箱子做不出來"); return; }
    std::vector<u32> kinds; for (auto& q : m.mats) kinds.push_back(q.kind); struct Want { f32 rate, w; size_t most; f32 off; };
    for (Want q : {Want{8e-7f, 1, 520, 0.0015f}, Want{1e-4f, 1, 160, 0.009f}, Want{1e-4f, 0.03f, 90, 0.012f}, Want{1e-4f, 0.01f, 48, 0.014f}}) {      // 交換率：小場景、大場景
        Mesh a = m.mesh; lookReduce(a, q.rate, kinds, std::vector<f32>(a.p.size(), q.w)); Bvh B; B.build(a.p, a.idx); f32 far = 0; for (auto& p : m.mesh.p) { Vec3 o, n; far = mmax(far, B.closest(p, 1, &o, &n)); }
        CHECK(a.tris() <= q.most, "重要性 %g：%zu 個三角形只收到 %zu 個", q.w, m.mesh.tris(), a.tris()); CHECK(far < q.off, "重要性 %g：形狀差了 %.1f 公釐", q.w, far * 1e3f); LOG("    交換率 %g、重要性 %g：%zu → %zu 個三角形，最多差 %.2f 公釐", q.rate, q.w, m.mesh.tris(), a.tris(), far * 1e3f);
    }
}

TEST(trim_many, "打包 減面：同一塊石頭擺兩百份，畫起來不會變成幾百萬個三角形；只有一份的球不受影響") {
    std::string e, items; for (int i = 0; i < 200; i++) items += strf("{\"model\":\"石\",\"at\":[%d,0,%d]},", i % 20 * 2 - 20, -(i / 20) * 2 - 4);
    const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0},"shots":[{"name":"一","from":0,"to":1,"at":[0,1.6,5],"look":[0,0.5,0],"fov":40}],"models":{"石":{"make":"rock","size":[1,0.6,0.8],"seed":3},"球":{"make":"shape","parts":[{"ball":0.3}]}},"place":[)" + items + R"({"model":"球","at":[0,1,2]}]})", &e); CHECK(e.empty(), "%s", e.c_str());
    Film F; F.world.useCache = false; if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; } LiveSrc S; gatherLive(F, S, LiveGather()); size_t all = 0, ball = 0; for (auto& t : S.items) { const LiveSrcModel& M = S.models[t.model]; if (M.name == "石") all += M.solid.tris(); if (M.name == "球") ball += M.solid.tris(); }
    CHECK(all > 20000 && all < 1000000, "兩百塊石頭加起來 %zu 個三角形", all); CHECK(ball > 300, "球只剩 %zu 個三角形", ball); LOG("    兩百塊石頭 %zu 個、球 %zu 個（交換率 %g）", all, ball, S.rate);
}

TEST(trim_told, "顯示卡 打包 沒加 -v 也會一步一步講做到哪裡，不會安靜好幾分鐘") {
    const std::string dir = tmpDir() + "/told"; makeDirs(dir); const std::string f = dir + "/film.json"; writeFile(f, R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0},"shots":[{"name":"一","from":0,"to":1,"at":[0,1.6,4],"look":[0,0.5,0],"fov":40}],"models":{"球":{"make":"shape","parts":[{"ball":0.3}]}},"place":[{"model":"球","at":[0,0.3,0]}],"actors":[{"id":"a","make":"prop","model":"球","keys":[{"t":0,"at":[1,0.3,0]},{"t":1,"at":[1.5,0.3,0]}]}]})");
    PackOpt o; o.scene.rays = 16; o.cast.glowRays = 8; std::vector<std::string> said; o.told = [&](const std::string& s) { said.push_back(s); }; LivePack P; std::string e; if (!packFilm(f, o, P, &e)) { CHECK(false, "%s", e.c_str()); return; }
    CHECK(said.size() >= 5, "只講了 %zu 句", said.size()); for (auto& s : said) { CHECK(s.find("秒") != std::string::npos, "沒講過了幾秒：%s", s.c_str()); LOG("%s", s.c_str()); }
}

TEST(trim_collar, "打包 外套的領子：裡外兩層只差兩公釐，減面之後裡層不可以從外層戳出來") {
    std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":0.1,"shots":[{"name":"一","from":0,"to":0.1,"at":[0.5,1.7,-1.2],"look":[0,1.45,0],"fov":30}],"actors":[{"id":"a","make":"human","at":[0,0],"seed":21,"height":1.75,"body":{"sex":"male","weight":0.15},"wear":[{"kind":"tshirt"},{"kind":"trousers"},{"kind":"jacket","material":"cotton","length":0.88},{"kind":"sneakers"}],"motion":{"clip":"idle","loop":true}}]})", &e); CHECK(e.empty(), "%s", e.c_str());
    Film F; F.world.useCache = false; if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; } CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); CastFrame f; C.eval(0, f);
    std::vector<Vec3> P; std::vector<u32> I; std::vector<u8> cloth; size_t mv = 0, tris = 0; for (auto& p : C.parts) { const u32 b = (u32)P.size(); for (size_t v = 0; v < p.mesh.p.size(); v++) { const Vec3 q = v < p.moving ? f.p[mv + v] : p.mesh.p[v]; Vec3 x; if (p.cloth && v < p.moving) x = q; else for (int k = 0; k < 4; k++) if (p.mesh.skin[v].w[k] > 0) x += f.bone[p.mesh.skin[v].j[k]].pt(q) * p.mesh.skin[v].w[k]; P.push_back(x); const u32 k = mats[p.mat + (p.mesh.aux[v] & 255)].kind; cloth.push_back(k != K_SKIN && k != K_HAIR && k != K_EYE); } for (u32 i : p.mesh.idx) I.push_back(b + i); mv += p.moving; tris += p.mesh.tris(); }
    Bvh B; B.build(P, I); size_t all = 0, back = 0; for (u32 i = 0; i < 60000; i++) { auto R = [&](u32 k) { return hashf(hash3(i, k, 7)); }; const f32 a = R(1) * TAU; const Vec3 eye(cosf(a), 1.5f + 0.45f * R(2), sinf(a)), to((R(3) - 0.5f) * 0.34f, 1.40f + 0.16f * R(4), (R(5) - 0.5f) * 0.3f), w = norm(to - eye); const Hit h = B.ray(eye, w); if (!h.ok() || !cloth[I[B.order[h.tri] * 3]]) continue; all++; back += dot(B.triN(h.tri), w) > 0; }
    // 完全不減面也有 0.5%（從敞開的前襟看進去）；以前 3.9%、現在 1.7%
    const f32 bad = 100.0f * (f32)back / (f32)mmax((size_t)1, all); CHECK(all > 20000 && bad < 2.2f, "領子一帶有 %.2f%% 看到的是布的背面", bad); CHECK(tris < 34000, "一個人 %zu 個三角形，太多了", tris); LOG("    領子一帶 %zu 條光線，%.2f%% 看到布的背面；一個人 %zu 個三角形", all, bad, tris);
}

TEST(trim_hem, "打包 大衣的下襬：裡外兩層相接的頂點各用各的法線，不會有幾片三角形整片變暗") {
    std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":0.1,"shots":[{"name":"一","from":0,"to":0.1,"at":[2.5,1.3,2.5],"look":[0,0.9,0],"fov":35}],"actors":[{"id":"a","make":"human","at":[0,0],"seed":14,"height":1.65,"body":{"sex":"female"},"wear":[{"kind":"sweater","fit":"regular"},{"kind":"jeans"},{"kind":"coat","material":"wool","length":0.62},{"kind":"boots","height":0.16}],"motion":{"clip":"stroll"}}]})", &e); CHECK(e.empty(), "%s", e.c_str());
    Film F; F.world.useCache = false; if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; } CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str());
    size_t all = 0, bad = 0, tris = 0; f64 area = 0, dark = 0; for (auto& p : C.parts) for (size_t i = 0; i < p.mesh.idx.size(); i += 3) { const u32* t = &p.mesh.idx[i]; const Material& m = mats[p.mat + (p.mesh.aux[t[0]] & 255)]; if (m.kind != K_CLOTH || !(m.flags & 1)) continue; tris++; const Vec3 a = p.mesh.p[t[0]], b = p.mesh.p[t[1]], c = p.mesh.p[t[2]], g = cross(b - a, c - a); const f32 l = mmax(dist(a, b), mmax(dist(b, c), dist(c, a))); if (len(g) < l * 0.001f) continue; int n = 0; for (int k = 0; k < 3; k++) n += dot(p.mesh.n[t[k]], g) < 0; all += 3; bad += (size_t)n; area += len(g); if (n) dark += len(g); }
    CHECK(tris > 5000, "封閉的布只有 %zu 個三角形", tris); CHECK(bad * 100 < all, "%zu 個角裡有 %zu 個的法線背對自己那一面（碰到的三角形佔布的 %.2f%%）", all, bad, 100 * dark / area); LOG("    封閉的布 %zu 個三角形，%zu 個角裡 %zu 個的法線背對自己那一面（碰到的三角形佔布的 %.2f%%）", tris, all, bad, 100 * dark / area);
}

// 整件衣服和沒減面的原本比：從外面打光線，原本看到布的正面，減面後（照瀏覽器的規則：封閉的殼不畫背面）穿過去、露出黑底襯，或法線翻到另一面（整片變暗）的，都算壞的。
// 肩線有一排針孔大的凹洞，減面會把它撐成一公分的黑三角形；下襬的裡外兩層共用頂點，會有幾片整片變暗。輪廓邊上四公釐不算
TEST(trim_worn, "打包 整件衣服：減面以後肩膀不破洞、下襬不發黑，和沒減面的原本比") {
    std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":0.2,"shots":[{"name":"一","from":0,"to":0.2,"at":[1,1.2,4],"look":[1,0.9,0],"fov":40}],"actors":[
        {"id":"坐","make":"human","at":[0,0],"height":1.68,"pose":"sit","hairStyle":"bob","wear":[{"kind":"robe","length":"calf"},{"kind":"shoes"}]},
        {"id":"西裝","make":"human","at":[2,0],"height":1.78,"body":{"sex":"male","weight":0.2},"pose":"stand","wear":[{"kind":"trousers"},{"kind":"shirt"},{"kind":"jacket","material":"wool"},{"kind":"shoes"}]}]})", &e); CHECK(e.empty(), "%s", e.c_str());
    Film F; F.world.useCache = false; if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; } CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); const f32 t = 0.1f;
    struct Soup { std::vector<Vec3> p, n; std::vector<u32> i, kind; std::vector<u8> shut; Bvh b; } A, B; F.evalActors(t); for (auto& H : F.actors) { auto Q = H->parts(); for (size_t k = 0; k < Q.size(); k++) if (Q[k].rest) { const u32 b = (u32)A.p.size(); const Mesh& M = *Q[k].rest; A.p.resize(b + M.p.size()); std::vector<Renderer::DynMap::A> q(M.p.size()); H->write((int)k, {&A.p[b], q.data()}); for (u32 i : M.idx) A.i.push_back(b + i); for (u32 x : M.aux) A.kind.push_back((x & 255) < H->mats.size() ? H->mats[x & 255].kind : 0u); } }
    A.n.assign(A.p.size(), Vec3()); for (size_t i = 0; i < A.i.size(); i += 3) { const Vec3 g = cross(A.p[A.i[i + 1]] - A.p[A.i[i]], A.p[A.i[i + 2]] - A.p[A.i[i]]); for (size_t k = 0; k < 3; k++) A.n[A.i[i + k]] += g; } A.b.build(A.p, A.i);
    CastFrame f; C.eval(t, f); size_t mv = 0; for (auto& p : C.parts) { const u32 b = (u32)B.p.size(); for (size_t i = 0; i < p.mesh.p.size(); i++) { const Vec3 r = i < p.moving ? f.p[mv + i] : p.mesh.p[i]; Vec3 x, z; for (int k = 0; k < 4; k++) if (p.mesh.skin[i].w[k] > 0) { const Mat34& m = f.bone[p.mesh.skin[i].j[k]]; x += m.pt(r) * p.mesh.skin[i].w[k]; z += m.dir(p.mesh.n[i]) * p.mesh.skin[i].w[k]; } const bool flies = p.cloth && i < p.moving; const Material& m = mats[p.mat + (p.mesh.aux[i] & 255)]; B.p.push_back(flies ? r : x); B.n.push_back(flies ? Vec3() : z); B.shut.push_back(m.kind == K_CLOTH && (m.flags & 1) && !p.cloth); } for (u32 i : p.mesh.idx) B.i.push_back(b + i); mv += p.moving; } B.b.build(B.p, B.i);
    auto bad = [&](Vec3 lo, Vec3 hi, int& all) { std::vector<u8> r(200000, 0); parallelFor(r.size() / 1000, [&](size_t bl) { for (u32 i = (u32)bl * 1000; i < (u32)bl * 1000 + 1000; i++) {
        auto R = [&](u32 k) { return hashf(hash3(i, k, 7)); }; const f32 an = R(1) * TAU; const Vec3 to(mlerp(lo.x, hi.x, R(3)), mlerp(lo.y, hi.y, R(4)), mlerp(lo.z, hi.z, R(5))), eye = (lo + hi) * 0.5f + Vec3(cosf(an) * 1.6f, (R(2) - 0.35f) * 1.2f, sinf(an) * 1.6f), w = norm(to - eye); const Hit h = A.b.ray(eye, w); if (!h.ok()) continue; const Vec3 at = eye + w * h.t; const u32* z = &A.i[A.b.order[h.tri] * 3]; if (A.kind[z[0]] != K_CLOTH || at.x < lo.x || at.x > hi.x || at.y < lo.y || at.y > hi.y || at.z < lo.z || at.z > hi.z || dot(A.b.triN(h.tri), w) > -0.17f) continue;
        const Vec3 sx = norm(cross(w, Vec3(0, 1, 0))), sy = cross(sx, w); bool in = true; for (int k = 0; k < 8 && in; k++) { const f32 a8 = (f32)k * PI / 4; const Hit q = A.b.ray(eye + (sx * cosf(a8) + sy * sinf(a8)) * 0.004f, w); in = q.ok() && fabsf(q.t - h.t) < 0.012f && A.kind[A.i[A.b.order[q.tri] * 3]] == K_CLOTH; } if (!in) continue;
        f32 s = 0, lining = 1e9f; Hit q; const u32* y = nullptr; for (int k = 0; k < 24; k++) { q = B.b.ray(eye + w * s, w); if (!q.ok()) break; s += q.t; y = &B.i[B.b.order[q.tri] * 3]; if (!B.shut[y[0]] || dot(cross(B.p[y[1]] - B.p[y[0]], B.p[y[2]] - B.p[y[0]]), w) <= 0) break; lining = mmin(lining, s); s += 1e-5f; q = Hit(); }
        r[i] = 1; if (!q.ok() || s > h.t + 0.025f || lining + 0.064f < s) { r[i] = 2; continue; } Vec3 n = B.n[y[0]] * (1 - q.u - q.v) + B.n[y[1]] * q.u + B.n[y[2]] * q.v; if (B.shut[y[0]]) { const Vec3 g = norm(cross(B.p[y[1]] - B.p[y[0]], B.p[y[2]] - B.p[y[0]])); n = norm(n); n = norm(n + g * mmax(0.0f, 0.5f - dot(n, g))); } const Vec3 was = A.n[z[0]] * (1 - h.u - h.v) + A.n[z[1]] * h.u + A.n[z[2]] * h.v; if (len2(n) > 0 && dot(norm(n), norm(was)) < 0.2f) r[i] = 3; } }, 4);      // 瀏覽器的規則：底襯往後退四格（6.4 公分），法線歪過頭的往面那邊扳（cast.vert、cast.frag）
        all = 0; int n = 0, tilt = 0; for (u8 x : r) all += x > 0, n += x >= 2, tilt += x == 3; LOG("    破的、看到底襯的 %d 條，法線歪掉的 %d 條", n - tilt, tilt); return 100.0f * (f32)n / (f32)mmax(1, all); };
    // 以前：肩膀 0.36%、下襬 0.19%；只有領子那一次的改動：0.33%、0.17%；法線背對才拆開：0.09%、0.10%（西裝後面還有三四片深色的楔子）；現在 0.12%、0.06%
    int n1 = 0, n2 = 0; const f32 shoulder = bad(Vec3(-0.27f, 0.88f, -0.12f), Vec3(0.27f, 1.0f, 0.14f), n1), hem = bad(Vec3(1.76f, 0.80f, -0.2f), Vec3(2.24f, 0.93f, 0.2f), n2); LOG("    肩膀 %d 條光線，壞的 %.2f%%；下襬 %d 條，壞的 %.2f%%", n1, shoulder, n2, hem);
    CHECK(n1 > 10000 && shoulder < 0.2f, "肩膀 %d 條光線，壞的 %.2f%%", n1, shoulder); CHECK(n2 > 10000 && hem < 0.08f, "下襬 %d 條光線，壞的 %.2f%%", n2, hem);
}

// 帽子和衣服在同一張網格裡，傘柄是道具，走的是減面裡不同的兩條路，所以各量一次。從四面八方打光線，打到的點離減面後的面多遠（九成五的點）；鏡頭在兩公尺外，一個像素大約一公釐。以前：帽頂 4.8 公釐、彎鉤 2.8；現在 0.7、0.5
TEST(trim_curve, "打包 圓頂的帽子、傘柄的彎鉤：減面以後近看輪廓還是圓的") {
    Film F; if (!open(F, R"({"title":"x","fps":24,"duration":0.2,"shots":[{"name":"一","from":0,"to":0.2,"at":[0.5,1.7,2.2],"look":[0.5,1.55,0],"fov":30}],"materials":{"木":{"base":"wood"}},
        "models":{"鉤":{"make":"shape","material":"木","parts":[{"cylinder":[0.007,0.4],"at":[0,0.1,0]},{"tube":[[0,-0.1,0],[0,-0.17,0],[0.02,-0.2,0],[0.045,-0.18,0]],"r":0.009}]}},
        "actors":[{"id":"人","make":"human","at":[0,0],"height":1.68,"pose":"stand","hairStyle":"none","wear":[{"kind":"top"},{"kind":"skirt"},{"kind":"shoes"},{"kind":"hat","crown":0.105,"brim":0.03,"curl":0.6,"dome":2.6,"material":"felt"}]},{"id":"傘","make":"prop","model":"鉤","at":[1,1.5,0]}]})")) return;
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; std::string e; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); const f32 t = 0.1f; F.evalActors(t); struct Soup { std::vector<Vec3> p; std::vector<u32> i; Bvh b; } A, B;
    for (auto& H : F.actors) { auto Q = H->parts(); for (size_t k = 0; k < Q.size(); k++) if (Q[k].rest) { const u32 b = (u32)A.p.size(); const Mesh& M = *Q[k].rest; A.p.resize(b + M.p.size()); std::vector<Renderer::DynMap::A> q(M.p.size()); H->write((int)k, {&A.p[b], q.data()}); for (u32 i : M.idx) A.i.push_back(b + i); }
        for (size_t k = 0; k < H->rigids().size(); k++) { const auto R = H->rigids()[k]; Mesh M = R.model->mesh; for (auto& x : R.model->parts) { Mesh y = x.mesh; for (Vec3& z : y.p) z += x.pivot; M.append(y); } const Mat34 m = H->rigid((int)k); const u32 b = (u32)A.p.size(); for (Vec3 x : M.p) A.p.push_back(m.pt(x)); for (u32 i : M.idx) A.i.push_back(b + i); } }
    CastFrame f; C.eval(t, f); size_t mv = 0, tris = 0; for (auto& p : C.parts) { const u32 b = (u32)B.p.size(); for (size_t i = 0; i < p.mesh.p.size(); i++) { const Vec3 r = i < p.moving ? f.p[mv + i] : p.mesh.p[i]; Vec3 x; for (int k = 0; k < 4; k++) if (p.mesh.skin[i].w[k] > 0) x += f.bone[p.mesh.skin[i].j[k]].pt(r) * p.mesh.skin[i].w[k]; B.p.push_back(p.cloth && i < p.moving ? r : x); } for (u32 i : p.mesh.idx) B.i.push_back(b + i); mv += p.moving; tris += p.mesh.tris(); } A.b.build(A.p, A.i); B.b.build(B.p, B.i);
    auto off = [&](Vec3 lo, Vec3 hi, size_t& hits) { std::vector<f32> d; const Vec3 mid = (lo + hi) * 0.5f; for (u32 i = 0; i < 40000; i++) { auto R = [&](u32 k) { return hashf(hash3(i, k, 11)); }; const f32 an = R(1) * TAU; const Vec3 to(mlerp(lo.x, hi.x, R(3)), mlerp(lo.y, hi.y, R(4)), mlerp(lo.z, hi.z, R(5))), eye = mid + Vec3(cosf(an), R(2) * 0.8f, sinf(an)), w = norm(to - eye); const Hit h = A.b.ray(eye, w); if (!h.ok()) continue; const Vec3 x = eye + w * h.t; if (x.x < lo.x || x.x > hi.x || x.y < lo.y || x.y > hi.y || x.z < lo.z || x.z > hi.z) continue; Vec3 c, g; d.push_back(B.b.closest(x, 0.05f, &c, &g) * 1000); } hits = d.size(); if (d.empty()) return 99.0f; std::sort(d.begin(), d.end()); return d[d.size() * 95 / 100]; };
    f32 head = 0; for (Vec3 x : A.p) if (fabsf(x.x) < 0.3f) head = mmax(head, x.y); size_t n1 = 0, n2 = 0; const f32 hat = off(Vec3(-0.2f, head - 0.08f, -0.2f), Vec3(0.2f, head + 0.01f, 0.2f), n1), hook = off(Vec3(0.97f, 1.27f, -0.03f), Vec3(1.07f, 1.42f, 0.03f), n2);
    printf("  帽頂差 %.2f 公釐（%zu 點）、彎鉤差 %.2f 公釐（%zu 點），一共 %zu 個三角形\n", hat, n1, hook, n2, tris); CHECK(n1 > 3000 && n2 > 1000, "%zu %zu", n1, n2); CHECK(hat < 1.0f, "帽頂 %.2f", hat); CHECK(hook < 0.8f, "彎鉤 %.2f", hook);
}

// 道具的模型做多大都可以，用 scale 調成要的大小（從別處拿來的 glb 常常差十倍、一百倍）。同一顆球、同一個彎鉤，做成十分之一、三十分之一再放大，減面後要和本來就做這麼大的一樣圓、差不多多的三角形。
// 以前量「差幾個像素」的時候把模型裡的一公尺當成世界的一公尺：放大十倍的球剩 72 個三角形、差 5 個像素，放大三十倍的差 17 個；現在都是 736 個、差 0.35
TEST(trim_sized, "打包 用 scale 放大的道具：減面以後和本來就做那麼大的一樣圓") {
    const f32 size[4] = {1, 10, 30, 0.1f}; std::string M, A; for (int k = 0; k < 8; k++) { const f32 r = 0.1f / size[k / 2]; if (k) M += ",", A += ",";
        M += k % 2 ? strf(R"("m%d":{"make":"shape","material":"木","parts":[{"tube":[[0,%g,0],[0,%g,0],[%g,%g,0],[%g,%g,0]],"r":%g}]})", k, 2 * r, -r, 0.2f * r, -1.3f * r, 0.45f * r, -1.1f * r, 0.09f * r) : strf(R"("m%d":{"make":"shape","material":"木","parts":[{"ball":%g}]})", k, r); A += strf(R"({"id":"%d","make":"prop","model":"m%d","at":[%g,1.5,0],"scale":%g})", k, k, (f32)k - 3.5f, size[k / 2]); }
    Film F; if (!open(F, (R"({"title":"x","fps":24,"duration":0.2,"shots":[{"name":"一","from":0,"to":0.2,"at":[0,1.5,6],"look":[0,1.5,0],"fov":70}],"materials":{"木":{"base":"wood"}},"models":{)" + M + R"(},"actors":[)" + A + "]}").c_str())) return;
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; std::string e; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); F.evalActors(0.1f); CastFrame f; C.eval(0.1f, f); f32 off[8] = {}; size_t tris[8] = {}; CHECK(C.parts.size() == 8, "應該有八樣道具，有 %zu 樣", C.parts.size());
    for (auto& p : C.parts) { std::vector<Vec3> q; for (size_t i = 0; i < p.mesh.p.size(); i++) q.push_back(f.bone[p.mesh.skin[i].j[0]].pt(p.mesh.p[i])); Bvh b; b.build(q, p.mesh.idx); const Actor& H = *F.actors[(size_t)p.actor]; std::vector<f32> d; for (Vec3 x : H.rigids()[0].model->mesh.p) { Vec3 c, g; d.push_back(b.closest(H.rigid(0).pt(x), 0.2f, &c, &g) * 1000); } std::sort(d.begin(), d.end()); off[p.actor] = d.empty() ? 99 : d[d.size() * 95 / 100]; tris[p.actor] = p.mesh.tris(); }
    for (int k = 0; k < 8; k++) { LOG("    %s做成 %g 分之一再放大：差 %.2f 公釐、%zu 個三角形", k % 2 ? "彎鉤" : "球", size[k / 2], off[k], tris[k]); CHECK(off[k] < 0.8f, "%s做成 %g 分之一再放大，減面後差 %.2f 公釐（鏡頭在兩公尺外，一個像素 1.3 公釐）", k % 2 ? "彎鉤" : "球", size[k / 2], off[k]); CHECK(tris[k] < tris[k % 2] * 2, "%s做成 %g 分之一再放大，有 %zu 個三角形；本來就做這麼大的 %zu 個", k % 2 ? "彎鉤" : "球", size[k / 2], tris[k], tris[k % 2]); }
}
