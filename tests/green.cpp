// 植物怎麼挑、畫多細（engine/live/live.cpp 的 LiveCull）：看盒子不看球、葉子畫多細看這一格有多少東西、細枝少畫幾根、停住之後躲在後面的都要出來
#include <map>
#include <set>

#include "../engine/live/live.h"
#include "../engine/live/pack.h"
#include "../engine/live/plantcodec.h"
#include "../engine/web/crate.h"
#include "../engine/web/mat.h"
#include "test.h"
using namespace i2m;

namespace {
// 眼睛在原點朝 -Z 看，1280×720、直的視角 40 度；前面有什麼由測試填（一小格八個像素、四個數，由遠到近，和 far.frag.glsl 一樣）
struct Eye {
    LiveScene s; LiveCull c; LiveQuality q; std::vector<u8> far = std::vector<u8>(160 * 90 * 4, 255); M4 P = persp(40 * RAD, 1280 / 720.0, 0.06, 160); f32 ppm = (f32)(720 / (2 * tan(20 * RAD)));
    static u8 code(f32 z) { return (u8)ceilf(log2f(z) * 34); }
    void wall(f32 z, int x0 = 0, int x1 = 160) { for (int y = 0; y < 90; y++) for (int x = 0; x < 160; x++) memset(&far[(size_t)(y * 160 + x) * 4], x >= x0 && x < x1 ? code(z) : 255, 4); }      // 直的 x0–x1 這幾格是 z 公尺外的牆，其餘看得到底
    f64 run() {
        LiveView v; Plane pl[6]; const Cam at = lookAt(D3(), D3(0, 0, -1), 40, 1); const M4 o = mul(P, viewOf(at.pos, at.R, at.U, at.F)); planes(o, pl); for (int i = 0; i < 6; i++) for (int k = 0; k < 4; k++) v.pl[i][k] = (f32)pl[i].p[k];
        v.ppm = ppm; v.q = q; v.occ = 1; memcpy(v.ovp, o.m, 64); v.px = P[0]; v.py = P[5]; v.slack = 0.05f; c.run(s, v); return c.tris;
    }
    void see(bool more = false) { c.depth(far.data(), 160, 90, more); }
    void put(const Foliage& f, const std::vector<Mat34>& M) { const u32 m = s.add(f, nullptr, {}, 0, {0}, {0}, {Vec4()}, 0); for (auto& a : M) s.place(a, m, Vec3(1), 1, 0, 0, 3); s.finish(); }
};
Mat34 at(Vec3 p) { Mat34 M; for (int i = 0; i < 3; i++) M.m[i][3] = p[i]; return M; }
LeafRec leaf(Vec3 p, f32 l) { LeafRec q; q.p = p; q.q = Quat(); q.L = l; q.W = l * 0.6f; return q; }
f32 left(const LeafField& F, Vec3 p) {                                        // 這裡剩幾成光。和顯示卡一樣，八格之間平滑過去
    const Vec3 q = (p - F.lo) / F.cell; f32 v = 0; for (int d = 0; d < 8; d++) { f32 w = 1; size_t at = 0; for (int i = 2; i >= 0; i--) { const f32 x = mclamp(q[i], 0.0f, (f32)F.n[i] - 1); const int k = mmin((int)x, F.n[i] - 2), e = d >> i & 1; w *= e ? x - (f32)k : 1 - (x - (f32)k); at = at * (size_t)F.n[i] + (size_t)(k + e); } v += w * (f32)F.v[at]; } return sq(v / 255);
}
}  // namespace

TEST(g_box, "引擎 貼在牆上的藤是扁的：整片在牆後面就不畫，歪著放的一片都不能少") {
    // 兩公尺見方、三公分厚的一片藤，十公尺外；前面四十公分有一道牆。以前看的是外接球：半徑一公尺，前面那一半伸到牆外面來，整片照畫
    Foliage f; Rng r(3); for (int i = 0; i < 512; i++) f.leaf.push_back(leaf(Vec3(r.range(-1, 1), r.range(-1, 1), r.range(-0.015f, 0.015f)), 0.08f)); Eye E; E.put(f, {at({-2.2f, 0, -10}), at({0, 0, -10}), at({2.2f, 0, -10})});
    E.see(); const f64 all = E.run(); E.wall(9.6f); E.see(); const f64 back = E.run(); E.wall(10.3f); E.see(); CHECK(all > 1000 && back == 0 && E.run() == all, "前面空空的畫 %.0f 個三角形，牆在前面四十公分還畫 %.0f 個，牆在後面畫 %.0f 個", all, back, E.c.tris);
    // 隨便歪著放：牆擋住左半邊，從牆外面看得到的每一片葉子，它那一叢都要在
    Eye T; std::vector<Mat34> M; for (int i = 0; i < 60; i++) { Quat t(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)); t = norm(t); Mat34 m = at(Vec3(r.range(-7, 7), r.range(-4, 4), r.range(-14, -6))); for (int k = 0; k < 3; k++) m.setCol(k, rot(t, Vec3(k == 0, k == 1, k == 2))); M.push_back(m); } T.put(f, M); T.wall(8, 0, 80); T.see(); T.run();
    std::set<std::pair<u32, u32>> in; for (auto& i : T.c.inst) in.insert({i.item, i.first & 0xffffff}); int seen = 0, lost = 0, hid = 0; for (u32 k = 0; k < T.s.items.size(); k++) for (auto& C : T.s.cl) {
        const f32* m = T.s.items[k].m; bool see = false; for (u32 i = 0; i < C.n[0]; i++) { const LiveRec& R = T.s.leaf[C.first[0] + i]; const Vec3 a = C.o + Vec3((f32)(i16)(R.w[0] & 0xffff), (f32)(i16)(R.w[0] >> 16), (f32)(i16)(R.w[1] & 0xffff)) * LIVE_STEP, p(m[0] * a.x + m[1] * a.y + m[2] * a.z + m[3], m[4] * a.x + m[5] * a.y + m[6] * a.z + m[7], m[8] * a.x + m[9] * a.y + m[10] * a.z + m[11]); const f32 x = p.x * T.P[0] / -p.z, y = p.y * T.P[5] / -p.z; see |= p.z < -0.1f && fabsf(x) < 1 && fabsf(y) < 1 && (x > 0 || -p.z < 8); }
        const bool on = in.count({k, C.first[0]}) > 0; seen += see; lost += see && !on; hid += !on; }
    CHECK(seen > 60 && lost == 0 && hid > 60, "看得到的 %d 叢少畫了 %d 叢；躲著的、畫面外的有 %d 叢沒畫", seen, lost, hid); LOG("    看得到的 %d 叢都在，另外 %d 叢沒畫", seen, hid);
}

TEST(g_fit, "引擎 葉子畫多細看這一格有多少東西：少就畫細，多就畫粗，整格的三角形不超過給的數") {
    Foliage f; Rng r(7); for (int i = 0; i < 8192; i++) f.leaf.push_back(leaf(Vec3(r.range(0, 1.2f), r.range(0, 1.2f), r.range(-1.2f, 0)), 0.05f)); Eye E; std::vector<Mat34> M; for (int y = 0; y < 4; y++) for (int x = 0; x < 15; x++) M.push_back(at({(f32)x * 1.2f - 9, (f32)y * 1.2f - 2.4f, -30})); E.put(f, M); E.see();
    CHECK(E.c.leafFit(3, 6, 1e6f) == 6, "還沒挑過：不知道有多少，先畫粗的"); const f64 rough = E.run(); E.q.leafPx = 3; const f64 fine = E.run(); CHECK(fine > rough * 2.5, "六個像素 %.0f 個三角形，三個像素 %.0f 個", rough, fine);
    CHECK(E.c.leafFit(3, 6, (f32)fine * 1.1f) == 3, "放得下就用最細的"); for (const f64 give : {rough * 1.5, rough * 2.2}) for (const f32 from : {3.0f, 6.0f}) { E.q.leafPx = from; E.run(); const f32 p = E.c.leafFit(3, 6, (f32)give); E.q.leafPx = p; const f64 got = E.run(); CHECK(p > 3 && p < 6 && fabs(got / give - 1) < 0.12, "給 %.0f 個：從 %.0f 個像素算出 %.2f，畫了 %.0f 個", give, from, p, got); }
    E.q.leafPx = 6; E.run(); const f32 p = E.c.leafFit(3, 6, 1000); E.q.leafPx = p; const f64 got = E.run(); CHECK(got > rough * 1.01 && got < rough * 1.1, "全部畫粗就已經超過的，只再多半成：%.2f 倍", got / rough);
}

TEST(g_twig, "引擎 細枝至少畫半個多像素粗，就少畫幾根：蓋住的面積和真的一樣") {
    // 半徑四公釐的枝，十公尺外是 0.4 個像素。以前每一根都加粗又全部畫，遠遠看過去樹變成一團褐色
    Foliage f; Rng r(9); for (int i = 0; i < 1500; i++) { StemRec s; const Vec3 a(r.range(-1.5f, 1.5f), r.range(-1.5f, 1.5f), r.range(-0.5f, 0.5f)); s.p = {a, a + Vec3(r.range(-0.2f, 0.2f), 0.3f, r.range(-0.2f, 0.2f))}; s.r = {0.004f, 0.004f}; f.stem.push_back(s); } Eye E; E.put(f, {at({0, 0, -10})}); E.see(); E.q.line = 0.55f; E.run();
    std::map<u32, const LiveCluster*> of; for (auto& C : E.s.cl) for (u32 k : C.first) of[k] = &C; f64 area = 0, want = 0, out[2] = {}; for (auto& i : E.c.inst) { const LiveCluster& C = *of[i.first & 0xffffff]; const f64 n = (f64)(i.mn >> 16) / 256, px = E.ppm / 10 * 0.004; for (u32 k = 0; k + 1 < C.n[0]; k += 2) { const f64 on = mclamp((n - k) / mmax(1.0, 0.1 * n), 0.0, 1.0); area += on * mmax(px, 0.55); want += px; const f32 x = (f32)(i16)(E.s.stem[C.first[0] + k].w[0] & 0xffff) * LIVE_STEP; out[x > 0] += on; } }
    CHECK(want > 100 && area / want > 0.95 && area / want < 1.2, "蓋住的面積是真的 %.2f 倍", area / want); CHECK(fabs(out[0] / out[1] - 1) < 0.25, "少畫的那幾根要散在整叢：左半 %.0f 根、右半 %.0f 根", out[0], out[1]); LOG("    蓋住的面積 %.2f 倍；左右 %.0f、%.0f 根", area / want, out[0], out[1]);
}

TEST(g_calm, "引擎 停住之後每一格的深度合起來看：哪一格看得穿，後面的就要畫出來") {
    // 前面的葉子每一格抖到不一樣的地方，縫也跟著換位置。只看最後一格的話，剛好被擋住的那一叢就一直不出來，疊再多張也沒有
    Foliage f; Rng r(5); for (int i = 0; i < 2048; i++) f.leaf.push_back(leaf(Vec3(r.range(-1.5f, 1.5f), r.range(-1.5f, 1.5f), r.range(-0.2f, 0.2f)), 0.05f)); Eye E; E.put(f, {at({-2.5f, 0, -10}), at({2.5f, 0, -10})}); E.see(); const f64 all = E.run();
    E.wall(5, 0, 80); E.see(); const f64 left = E.run(); E.wall(5, 80, 160); E.see(); const f64 right = E.run(); CHECK(all > 0 && fabs(left / all - 0.5) < 0.05 && fabs(right / all - 0.5) < 0.05, "左右各一叢、一半有牆：畫了 %.2f、%.2f", left / all, right / all); E.see(); E.wall(5, 0, 80); E.see(true); CHECK(E.run() == all, "兩格合起來都看得到，只畫了 %.2f", E.c.tris / all); E.see(); CHECK(E.run() == left, "鏡頭又動了：只看這一格");
}

TEST(g_bark, "引擎 樹叢裡面的枝也被葉子遮著：越裡面越暗") {
    Foliage f; Rng r(11); for (int i = 0; i < 6000; i++) { Vec3 p; do p = Vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)); while (len(p) > 1); f.leaf.push_back(leaf(p * 0.35f, 0.05f)); } for (int i = 0; i < 40; i++) { StemRec s; const f32 a = (f32)i / 40 * TAU, d = i % 2 ? 0.05f : 0.6f; const Vec3 p(cosf(a) * d, 0, sinf(a) * d); s.p = {p, p + Vec3(0, 0.02f, 0)}; s.r = {0.01f, 0.01f}; f.stem.push_back(s); }
    Eye E; E.put(f, {at({0, 0, -5})}); f64 in = 0, out = 0; for (auto& C : E.s.cl) if (C.kind == LK_STEM) for (u32 k = 0; k < C.n[0]; k++) { const LiveRec& R = E.s.stem[C.first[0] + k]; const Vec3 p = C.o + Vec3((f32)(i16)(R.w[0] & 0xffff), 0, (f32)(i16)(R.w[1] & 0xffff)) * LIVE_STEP; (len(p) < 0.3f ? in : out) += (f64)(R.w[2] >> 24) / 128 / 40; }
    CHECK(out > 0.9 && out < 1.6 && in < out * 0.75, "外面的枝 %.2f、裡面的 %.2f", out, in); LOG("    外面的枝 %.2f、裡面的 %.2f", out, in);
}

TEST(g_shine, "引擎 葉子的反光照材質和正反面：記表面的和算光的兩邊排法一樣") {
    // 以前算光的那一道不知道是哪一種葉子，反光一律 0.035：常春藤（0.024）和葉子的背面（再減半）在太陽下發白。現在和粗糙度擠在同一格，一邊改了、另一邊忘了改不會報錯，只會悄悄畫錯
    auto slurp = [](const char* f) { std::string t; CHECK(readFile(joinPath(I2M_ROOT, std::string("web/live/glsl/") + f), t), "讀不到 %s", f); return t; }; const std::string g = slurp("gbuf.glsl"), l = slurp("light.frag.glsl"), v = slurp("plant.frag.glsl"), o = slurp("solid.frag.glsl"); auto has = [](const std::string& t, const char* w) { return t.find(w) != std::string::npos; };
    CHECK(has(g, "(floor(sat(rough) * 63.0 + 0.5) + 64.0 * floor(sat(F0.x * 20.0) * 15.0 + 0.5)) / 1023.0"), "gbuf.glsl 的 leafR 改了：這裡和 light.frag.glsl 要一起改"); CHECK(has(l, "floor(n.z * 1023.0 + 0.5)") && has(l, "F0 = vec3(floor(q / 64.0) / 300.0); rough = mod(q, 64.0) / 63.0;"), "light.frag.glsl 讀第 1 類（植物）的那一行改了");
    CHECK(has(v, "put(c, s.N, leafR(") && has(v, "kind == int(K_MOSS) ? s.rough : leafR(s.rough, s.F0)") && has(o, "KIND == 4 ? leafR(s.rough, s.F0) : s.rough"), "第 1 類的粗糙度那一格都要經過 leafR");
    for (const f32 rough : {0.3f, 0.5f, 0.75f, 1.0f}) for (const f32 F0 : {0.012f, 0.024f, 0.028f, 0.035f, 0.04f}) { const f32 z = floorf((floorf(rough * 63 + 0.5f) + 64 * floorf(msat(F0 * 20) * 15 + 0.5f)) / 1023 * 1023 + 0.5f), f = floorf(z / 64) / 300, r = (z - 64 * floorf(z / 64)) / 63; CHECK(z <= 1023 && fabsf(f - F0) < 0.0018f && fabsf(r - rough) < 0.009f, "粗糙 %.2f、反光 %.3f 讀回來是 %.2f、%.3f", rough, F0, r, f); }
}
TEST(g_field, "引擎 兩叢靠在一起的地方比外面暗：葉子的遮蔽連旁邊幾棵一起算，外面的不變") {
    // 一排七棵一公尺寬的矮樹，棵和棵的中心隔八十公分。以前每一棵只算自己的：棵和棵相接的地方，和一棵單獨站著的邊上一樣亮
    LiveSrc S; S.models.resize(1); LiveSrcModel& M = S.models[0]; Rng r(5); for (int i = 0; i < 6000; i++) { Vec3 p; do p = Vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)); while (len2(p) > 1); M.f.leaf.push_back(leaf(p * 0.5f + Vec3(0, 0.5f, 0), 0.05f)); }
    M.kinds = {0}; M.limbs = {Vec4()}; S.mats.assign(48, 0); for (int i = 0; i < 7; i++) { LiveSrcItem t; t.xf = at(Vec3(0.8f * (f32)(i - 3), 0, 0)); S.items.push_back(t); }
    LiveScene L; liveBuild(S, L); auto f = [&](Vec3 p) { return left(L.field, p); };
    const f32 in = f(Vec3(0.4f, 0.4f, 0)), end = f(Vec3(2.95f, 0.8f, 0)), top = f(Vec3(0, 1.3f, 0)), out = f(Vec3(0, 0.5f, 8)); LiveScene Q; liveBuild(S, Q, false);
    CHECK(in < 0.5f * mmin(end, top) && out > 0.99f && Q.field.v == std::vector<u8>{255} && L.items[0].cal == 1, "剩幾成光：棵和棵相接的地方 %.2f、排頭的邊上 %.2f、頂上 %.2f、八公尺外 %.2f；先不算的時候 %zu 格", in, end, top, out, Q.field.v.size());
}
TEST(g_alone, "引擎 單獨一盆、一排一樣的矮花圃不會因為葉子的遮蔽變暗：自己的份、校正算過的份不再乘一次") {
    // 打包時量過「這一種植物平均照到多少」，自己遮自己、旁邊固定有誰都已經在裡面。以前全場景的葉子又把它們算一次：盆栽、曬著太陽的花圃比影片暗一到兩成
    auto bush = [](int n, Vec3 h, f32 l, u32 seed) { Foliage f; Rng r(seed); for (int i = 0; i < n; i++) { Vec3 p; do p = Vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)); while (len2(p) > 1); f.leaf.push_back(leaf(Vec3(p.x * h.x, (p.y + 1) * h.y, p.z * h.z), l)); } return f; };
    auto make = [](LiveSrc& S, Foliage f, const std::vector<Vec3>& P, f32 cal) { S.models.resize(1); LiveSrcModel& M = S.models[0]; M.f = std::move(f); M.kinds = {0}; M.limbs = {Vec4()}; S.mats.assign(48, 0); for (auto& p : P) { LiveSrcItem t; t.xf = at(p); t.cal = cal; S.items.push_back(t); } };
    auto seen = [](const LiveSrc& S, const LiveScene& L) {                    // 從斜上方看，每五公分一格最靠前的那一片：平均剩幾成
        std::map<std::pair<int, int>, std::pair<f32, Vec3>> top; const Vec3 v = norm(Vec3(0, 1, 1)), r(1, 0, 0), u = cross(v, r); for (auto& t : S.items) for (auto& l : S.models[t.model].f.leaf) { const Vec3 x = t.xf.pt(l.p + Vec3(0, l.L * 0.5f, 0)); auto& q = top[{(int)floorf(dot(x, r) / 0.05f), (int)floorf(dot(x, u) / 0.05f)}]; if (q.first == 0 || dot(x, v) > q.first) q = {dot(x, v), x}; }
        f64 s = 0; for (auto& q : top) s += left(L.field, q.second.second); return (f32)(s / (f64)top.size()); };
    LiveSrc pot, bed; LiveScene Lp, Lb, Ln; make(pot, bush(3000, Vec3(0.45f, 0.3f, 0.45f), 0.06f, 1), {Vec3()}, 1); liveBuild(pot, Lp);
    std::vector<Vec3> row; for (int i = 0; i < 12; i++) row.push_back(Vec3(0.8f * (f32)i, 0, 0)); make(bed, bush(1600, Vec3(0.5f, 0.36f, 0.5f), 0.05f, 2), row, 1); liveBuild(bed, Lb);
    const f32 a = seen(pot, Lp), b = seen(bed, Lb); CHECK(a > 0.99f && b > 0.95f, "看得到的葉子剩幾成光：單獨一盆 %.2f、一排十二棵的花圃 %.2f", a, b);
    LiveGrid& g = bed.grid[0]; g.x = g.z = -10; g.step = 0.5f; g.nx = g.nz = 61; g.ny = 2; liveBuild(bed, Ln); CHECK(*std::min_element(Ln.field.v.begin(), Ln.field.v.end()) == 255, "光點半公尺一個的地方，光點自己就看得出裡面暗，不該再乘");
}
TEST(g_pot, "引擎 盆栽擋到人就整盆不畫：盆、莖、葉子裡墊的球算同一盆，隔壁的盆、沒有盆的藤、長在石頭上的灌木不算") {
    // 餐廳門口那兩盆：花盆、莖、墊在葉子裡的黑球、葉子是分開的四件。以前只認葉子和其中一件，繞著人看的時候盆和葉子收起來了，黑球還在畫面正中間
    LiveScene s; Foliage f; Rng r(7); for (int i = 0; i < 400; i++) { Vec3 p; do p = Vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)); while (len2(p) > 1); f.leaf.push_back(leaf(p * 0.5f, 0.06f)); }
    const u32 leaves = s.add(f, nullptr, {}, 0, {0}, {0}, {Vec4()}, 0); auto solid = [&](Vec3 h) { Mesh m; const Vec3 c[4] = {Vec3(-h.x, -h.y, -h.z), Vec3(h.x, -h.y, h.z), Vec3(h.x, h.y, -h.z), Vec3(-h.x, h.y, h.z)}; for (auto& p : c) m.vert(p, norm(p)); m.tri(0, 1, 2); m.tri(0, 3, 1); m.tri(0, 2, 3); m.tri(1, 3, 2); return s.add(Foliage(), &m, std::vector<u8>(4, 0), 0, {0}, {0}, {Vec4()}, 0); };
    const u32 rock = solid(Vec3(0.3f, 0.12f, 0.26f)), cup = solid(Vec3(0.3f, 0.26f, 0.3f)), stem = solid(Vec3(0.1f, 0.12f, 0.1f)), ball = solid(Vec3(0.38f, 0.38f, 0.38f)), wall = solid(Vec3(3, 2, 0.1f)); std::map<u32, const char*> name = {{leaves, "葉子"}, {cup, "盆"}, {stem, "莖"}, {ball, "球"}, {rock, "石頭"}, {wall, "牆"}};
    auto put = [&](u32 m, Vec3 p) { s.place(at(p), m, Vec3(1), 1, 0, 0, 3); }; for (f32 x : {0.0f, 1.0f}) { put(cup, Vec3(x, 0.26f, 0)); put(stem, Vec3(x, 0.6f, 0)); put(ball, Vec3(x, 1.02f, 0)); put(leaves, Vec3(x, 1.02f, 0)); }      // 兩盆，隔一公尺
    put(wall, Vec3(0, 1, -1)); put(ball, Vec3(8, 1.4f, 0)); put(leaves, Vec3(8, 1.4f, 0)); put(rock, Vec3(12.03f, 0.05f, 0)); put(leaves, Vec3(12, 0.4f, 0)); s.finish();      // 一道牆；一顆球上面爬滿藤，底下沒有盆；一叢灌木剛好長在一塊扁石頭上
    const std::vector<u32> o = s.potOf(); std::map<int, std::set<u32>> pot; std::string left; for (size_t i = 0; i < o.size(); i++) { const LiveItem& a = s.items[i]; const int k = a.model == wall || a.c.x > 4 ? 9 : a.c.x > 0.5f; if (k == 9) CHECK(o[i] == ~0u, "%s（x %.1f）不是盆栽，不該跟著收起來", name[a.model], a.c.x); else { pot[k].insert(o[i]); if (o[i] == ~0u) left += name[a.model]; } }
    CHECK(left.empty(), "盆栽收起來，還留在畫面上的：%s", left.c_str()); CHECK(pot[0].size() == 1 && pot[1].size() == 1 && *pot[0].begin() != *pot[1].begin(), "兩盆各算各的"); const auto rec = s.itemRecs(); for (size_t i = 0; i < o.size(); i++) CHECK((rec[i].kind >> 16 & 1) == (o[i] != ~0u), "著色器那邊認的盆栽要一樣");
}
TEST(g_big, "引擎 大的樹叢：葉子的遮蔽和打包時量的平均取比較暗的那一個，不相乘") {
    // 平均暗多少，打包時的校正已經量到。相乘的話露在外面的葉子也被壓一次：水池的樹籬比影片暗，樹叢裡面也暗過頭。同一排樹叢，校正 1 和 0.5 各算一次來比
    Foliage f; Rng r(6); for (int i = 0; i < 6000; i++) { Vec3 p; do p = Vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)); while (len2(p) > 1); f.leaf.push_back(leaf(p * 1.2f + Vec3(0, 1.2f, 0), 0.1f)); }
    auto field = [&](f32 cal) { LiveSrc S; S.models.resize(1); LiveSrcModel& M = S.models[0]; M.f = f; M.kinds = {0}; M.limbs = {Vec4()}; S.mats.assign(48, 0); for (int i = 0; i < 7; i++) { LiveSrcItem t; t.xf = at(Vec3(1.7f * (f32)i, 0, 0)); t.cal = cal; S.items.push_back(t); } LiveScene L; liveBuild(S, L); return L.field; };
    const LeafField one = field(1), half = field(0.5f); CHECK(one.v.size() == half.v.size() && one.v.size() > 1000, "兩次的格子要一樣大：%zu、%zu", one.v.size(), half.v.size()); f32 off = 0, by = 0; int deep = 0, open = 0;
    for (size_t i = 0; i < mmin(one.v.size(), half.v.size()); i++) { const f32 a = sq(one.v[i] / 255.0f), b = 0.5f * sq(half.v[i] / 255.0f), d = fabsf(b - mmin(0.5f, a)); if (d > off) { off = d; by = a; } deep += a < 0.35f; open += a > 0.6f && a < 0.95f; }
    CHECK(deep > 20 && open > 20 && off < 0.08f, "深處 %d 格、外層 %d 格；和「取比較暗的那一個」最多差 %.2f（在剩 %.2f 的地方）", deep, open, off, by); LOG("    深處 %d 格、外層 %d 格，最多差 %.2f", deep, open, off);
}
TEST(g_lone, "引擎 沒有人物的場景，全場景的葉子也會一起算遮蔽；第一眼的那一份不等它") {
    // 照網頁收包的順序走一遍。以前「最後一次」和「有人物」共用一個記號：院子裡的桌子、後院的水池都有樹，沒有人，永遠不會算
    LiveSrc S; S.models.resize(1); LiveSrcModel& M = S.models[0]; Rng r(5); for (int i = 0; i < 6000; i++) { Vec3 p; do p = Vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)); while (len2(p) > 1); M.f.leaf.push_back(leaf(p + Vec3(0, 1, 0), 0.1f)); }
    LiveHead H; H.mats.assign(48, 0.5f); H.mats[20] = 4; H.mats[44] = 1; H.castMat = 1; { LiveHead::M q; q.kinds = {4}; q.limbs = {Vec4()}; q.mat = 0; q.lit = false; H.models.push_back(q); } M.kinds = {4}; M.limbs = {Vec4()}; S.mats = H.mats; for (int i = 0; i < 7; i++) { LiveSrcItem t; t.xf = at(Vec3(1.6f * (f32)(i - 3), 0, 0)); S.items.push_back(t); }
    for (int k = 0; k < 2; k++) { LiveGrid& g = S.grid[k]; g.nx = g.nz = 5; g.ny = 3; g.step = k ? 6.0f : 0.5f; g.x = k ? -12.0f : 9.0f; g.z = k ? -12.0f : 9.0f; g.a = 0.2f; g.b = 1.6f; g.c = 0.1f; const size_t N = (size_t)(g.nx * g.ny * g.nz); g.floor.assign((size_t)(g.nx * g.nz), 0); g.sh.assign(N * 12, 0.3f); g.sky.assign(N, 1); }
    struct P { u32 kind, index; std::string d; }; const std::string plant = encodePlant(M.f, M.limbs, PlantOpt()); auto run = [&](bool folk) { std::vector<P> Q{{PK_HEAD, 0, packHead(H)}, {PK_GRID, 0, packGrid(S.grid[0])}, {PK_GRID, 1, packGrid(S.grid[1])}, {PK_ITEMS, 0, packItems(S)}, {PK_PLANT, 0, plant}, {PK_WALK, 0, ""}, {PK_PLANT, 0, plant}}; if (folk) Q.push_back({PK_PART, 0, ""});
        std::vector<u32> kinds, o; for (auto& q : Q) kinds.push_back(q.kind); Crater C; for (u32 i = 0; i < Q.size(); i++) { const u32 way = wayOf(kinds, 5, i); if (!(way & WAY_HAND) && !C.take(Q[i].kind, Q[i].index, Q[i].d.data(), Q[i].d.size())) return std::vector<u32>{i, 0, 0, 0, 0}; if (!(way & WAY_BUILD)) continue; C.build(way); const Crate& c = *(const Crate*)C.out.data(); const u8* v = c.get<u8>(CR_LEAFY); u8 least = 255; for (u32 k = 0; k < c.bytes[CR_LEAFY]; k++) least = mmin(least, v[k]); o.push_back(c.bytes[CR_LEAFY]); o.push_back(least); }
        return o; };
    for (bool folk : {false, true}) { const std::vector<u32> o = run(folk); CHECK(o.size() == 4 && o[0] == 1 && o[2] > 1000 && o[3] < 200, "%s人物的場景，排了 %zu 次：第一眼 %u 格，最後 %u 格、最暗 %u", folk ? "有" : "沒有", o.size() / 2, o[0], o.size() > 2 ? o[2] : 0, o.size() > 3 ? o[3] : 255); }
}
// 一種植物（leaves 片葉子，e 公尺見方）在 wide 公尺見方的地上擺 n 次
static LiveSrc sow(u32 leaves, f32 e, u32 n, f32 wide) { LiveSrc S; S.models.resize(1); LiveSrcModel& M = S.models[0]; M.kinds = {0}; M.limbs = {Vec4()}; S.mats.assign(48, 0); auto h = [](u32 i, u32 k) { return hashf(hash3(i, k, 7)); }; for (u32 i = 0; i < leaves; i++) M.f.leaf.push_back(leaf(Vec3(h(i, 0), h(i, 1), h(i, 2)) * e, 0.05f)); for (u32 i = 0; i < n; i++) { LiveSrcItem t; t.xf = at(Vec3(h(i, 3), 0, h(i, 4)) * wide); S.items.push_back(t); } return S; }
TEST(g_flood, "引擎 一點點資料說自己有幾億團葉子的場景檔：這一層不算，記憶體和時間都不會爆") {
    // 場景檔是別人給的。兩萬片葉子的灌木擺三萬次，檔案只有十五萬個位元組，以前背景執行緒要一 GB（再多擺一點就放不下）；一公尺多的盆栽擺五十萬次，光這一層就要算七秒
    for (int k = 0; k < 3; k++) { const LiveSrc S = k == 0 ? sow(20000, 3, 30000, 60) : k == 1 ? sow(12, 1.45f, 500000, 28) : sow(20000, 3, 300, 60); LiveScene L; const f64 t0 = nowSec(); liveBuild(S, L); const f64 t = nowSec() - t0;
        CHECK(k == 2 ? L.field.v.size() > 1000 : L.field.v == std::vector<u8>{255} && t < 4, "%s：%zu 件，格子 %zu 格，%.1f 秒", k == 0 ? "灌木" : k == 1 ? "盆栽" : "一般的場景照算", S.items.size(), L.field.v.size(), t); }
}
TEST(g_crowd, "引擎 五百 KB 說自己擺了幾億叢葉子的場景檔：不排，網頁說場景太大；真的場景的好幾倍以內照排") {
    // 畫面那一邊每一格都要把看得到的一叢一叢排好（一叢五十幾個位元組）：五十萬個位元組的檔，主執行緒就吃掉 2,092 MB。真的場景最多三十五萬叢（遺跡）
    for (u32 n : {300u, 13000u, 20000u}) { Crater C; C.L.src = sow(20000, 3, n, 60); C.L.lit.resize(1); C.build(WAY_LEAFY); u64 all = 0; for (auto& t : C.O.items) { const LiveModel& M = C.O.models[t.model]; all += M.at[LK_SOLID][1] - M.at[LK_LEAF][0]; } CHECK((n < 20000) == (all <= 1 << 21) && C.out.empty() == (all > 1 << 21), "擺 %u 次，%llu 叢：交出去 %zu 個位元組", n, (unsigned long long)all, C.out.size()); }
}
TEST(g_long, "引擎 一長排的樹：遮蔽的格子一邊不超過 256 格（顯示卡只保證這麼多）；長到一格比一叢還大就不算，不會整排一起變暗") {
    Foliage f; Rng r(4); for (int i = 0; i < 3000; i++) { Vec3 p; do p = Vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)); while (len2(p) > 1); f.leaf.push_back(leaf(p * 1.2f + Vec3(0, 1.2f, 0), 0.12f)); }
    for (int n : {120, 700}) { LiveSrc S; S.models.resize(1); LiveSrcModel& M = S.models[0]; M.f = f; M.kinds = {0}; M.limbs = {Vec4()}; S.mats.assign(48, 0); for (int i = 0; i < n; i++) { LiveSrcItem t; t.xf = at(Vec3(1.7f * (f32)i, 0, 0)); S.items.push_back(t); } LiveScene L; liveBuild(S, L); const LeafField& F = L.field;
        CHECK(mmax(F.n[0], mmax(F.n[1], F.n[2])) <= 256 && (n < 500 ? F.v.size() > 1000 : F.v == std::vector<u8>{255}), "%.0f 公尺長：%d×%d×%d 格，一格 %.2f 公尺", 1.7f * (f32)n, F.n[0], F.n[1], F.n[2], F.cell); }
}
