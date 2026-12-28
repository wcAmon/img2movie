// 走得進去的場景：編碼、減面、植物的清單、走路、人物的曲線、整包
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <map>
#include <set>

#include "../engine/live/count.h"
#include "../engine/live/foliage.h"
#include "../engine/live/meshcodec.h"
#include "../engine/live/pack.h"
#include "../engine/live/packer.h"
#include "../engine/live/source.h"
#include "../engine/live/plantcodec.h"
#include "../engine/live/reduce.h"
#include "../engine/live/sheet.h"
#include "../engine/net/http.h"
#include "test.h"

namespace {
GeoQ geoOf(const Mesh& m, u32 seed) {
    Rng r(seed); GeoQ g; g.step = 0.002f; g.nbits = 8; g.chans = 3; g.idx = m.idx; for (size_t v = 0; v < m.p.size(); v++) { for (int k = 0; k < 3; k++) g.x.push_back((i32)lrintf(m.p[v][k] / g.step)); const Vec2 o = octEnc(m.n[v]); g.n.push_back((i8)lrintf(o.x * 127)); g.n.push_back((i8)lrintf(o.y * 127)); for (int k = 0; k < 3; k++) g.at.push_back((u8)(r.next() & 255)); } return g;
}
typedef std::array<u32, 3> Tri3;
std::multiset<Tri3> trisOf(const std::vector<u32>& idx, const std::vector<u32>* map) { std::multiset<Tri3> s; for (size_t i = 0; i < idx.size(); i += 3) { Tri3 t; for (size_t k = 0; k < 3; k++) t[k] = map ? (*map)[idx[i + k]] : idx[i + k]; std::rotate(t.begin(), std::min_element(t.begin(), t.end()), t.end()); s.insert(t); } return s; }      // 從最小的編號開始寫，方向不變
int openEdges(const Mesh& m) { std::map<std::pair<u32, u32>, int> e; for (size_t i = 0; i < m.idx.size(); i += 3) for (size_t k = 0; k < 3; k++) { const u32 a = m.idx[i + k], b = m.idx[i + (k + 1) % 3]; e[{mmin(a, b), mmax(a, b)}]++; } int n = 0; for (auto& q : e) n += q.second != 2; return n; }
Mesh ball(f32 r, f32 h) { SdfOpt o; o.h = h; Mesh m = meshSdf([r](Vec3 p) { return len(p) - r; }, Box3{Vec3(-r * 1.3f), Vec3(r * 1.3f)}, o); m.uv.assign(m.p.size(), Vec2()); m.c.assign(m.p.size(), 0x808080); m.aux.assign(m.p.size(), 0); return m; }
}  // namespace

TEST(l_coder, "走進去 編碼 大小數字都還原") {
    Rng r(3); std::vector<i32> v{0, 1, -1, 2, -2, 16777215, -16777215}; for (int i = 0; i < 20000; i++) { const i32 a = (i32)(r.f() * (f32)(1 << (r.next() % 23))); v.push_back(r.next() & 1 ? a : -a); }
    Enc e; Num n; Sym<5> y; for (i32 x : v) { n.io(e, x); y.io(e, (u32)x & 31); raw32(e, (u32)x * 2654435761u); } const std::string s = e.done(); Dec d(s.data(), s.size()); Num n2; Sym<5> y2; size_t bad = 0; for (i32 x : v) { bad += n2.io(d) != x; bad += y2.io(d) != ((u32)x & 31); bad += raw32(d, 0) != (u32)x * 2654435761u; } CHECK(!bad, "%zu 個不一樣", bad);
}

TEST(l_mesh, "走進去 網格編碼 頂點和三角形一個不差，壞資料不會當掉") {
    Mesh m = ball(0.5f, 0.05f); m.append(mkBox(Vec3(1, 0.4f, 0.7f))); m.append(mkGrid(3, 2, 14, 9)); m.append(mkTube({Vec3(0, 0, 0), Vec3(0.5f, 1, 0), Vec3(1, 1, 1)}, {0.1f, 0.08f, 0.02f}, 7)); Rng r(7); std::vector<u32> I; for (size_t i = 0; i < m.idx.size(); i += 3) if (r.f() > 0.06f) I.insert(I.end(), &m.idx[i], &m.idx[i] + 3); m.idx = I;      // 隨便挖掉一些：有洞、有孤島
    const u32 a = m.idx[0], b = m.idx[1], z = m.vert(Vec3(0, 2, 0), Vec3(0, 1, 0)); m.tri(a, b, z); m.tri(b, a, z); m.tri(m.idx[3], m.idx[4], m.idx[5]);      // 三片共用一條邊、背靠背、整片重複
    const GeoQ g = geoOf(m, 11); std::vector<u32> o; const std::string s = encodeGeo(g, &o); GeoQ d; CHECK(decodeGeo(s.data(), s.size(), d)); CHECK(d.verts() == o.size()); if (d.verts() != o.size()) return; size_t bad = 0;
    for (size_t v = 0; v < o.size(); v++) { bad += memcmp(&d.x[v * 3], &g.x[o[v] * 3], 12) != 0; bad += memcmp(&d.n[v * 2], &g.n[o[v] * 2], 2) != 0; bad += memcmp(&d.at[v * 3], &g.at[o[v] * 3], 3) != 0; } CHECK(!bad, "%zu 個頂點不一樣", bad); CHECK(trisOf(d.idx, &o) == trisOf(g.idx, nullptr), "三角形不一樣：%zu 和 %zu 個", d.tris(), g.tris());
    CHECK((f32)s.size() < (f32)g.tris() * 6.0f, "%zu 個三角形用了 %zu 個位元組", g.tris(), s.size()); size_t kept = 0;
    for (int i = 0; i < 400; i++) { std::string q = s; if (i & 1) q.resize(r.next() % q.size()); else q[44 + r.next() % (q.size() - 48)] ^= (char)(1 << (r.next() % 8)); GeoQ x; if (decodeGeo(q.data(), q.size(), x) && !(x.x == d.x && x.idx == d.idx && x.at == d.at)) kept++; } CHECK(!kept, "%zu 份壞掉的資料被當成好的", kept);
}

TEST(l_reduce, "走進去 減面 少很多三角形，形狀和顏色的界線還在") {
    Mesh m = ball(0.5f, 0.02f); for (size_t v = 0; v < m.p.size(); v++) m.c[v] = m.p[v].y > 0.1f ? 0x2020c0 : 0x30a030; const size_t n = m.tris(); Mesh a = m; lookReduce(a, 1e-4f); CHECK(a.tris() * 8 < n && a.tris() > 60, "%zu → %zu", n, a.tris()); CHECK(openEdges(a) == 0, "%d 條邊破了", openEdges(a));
    Bvh b; b.build(m); f32 far = 0, turn = 1; for (size_t v = 0; v < a.p.size(); v++) { Vec3 q, g; far = mmax(far, b.closest(a.p[v], 1, &q, &g)); turn = mmin(turn, dot(norm(a.p[v]), a.n[v])); } CHECK(far < 0.012f, "最遠離開原本的表面 %.1f 公釐", far * 1000); CHECK(turn > 0.9f, "法線歪了 %.0f 度", acosf(turn) / DEG);
    size_t wrong = 0, all = 0; for (size_t v = 0; v < a.p.size(); v++) if (fabsf(a.p[v].y - 0.1f) > 0.06f) { all++; wrong += ((a.c[v] & 255) > 120) != (a.p[v].y > 0.1f); } CHECK(all > 20 && wrong * 20 < all, "%zu 個頂點裡有 %zu 個顏色跑到另一邊", all, wrong);
    // 看不到的地方有破洞：先補起來。看得到的洞不能補
    Mesh h = ball(0.5f, 0.05f); std::vector<u32> I; const Vec3 at = h.p[h.idx[0]]; for (size_t i = 0; i < h.idx.size(); i += 3) { bool cut = false; for (size_t k = 0; k < 3; k++) cut |= dist(h.p[h.idx[i + k]], at) < 0.08f; if (!cut) I.insert(I.end(), &h.idx[i], &h.idx[i] + 3); } h.idx = I; CHECK(openEdges(h) > 4); std::vector<f32> imp(h.p.size(), 1); { Mesh s = h; std::vector<u8> hid(s.p.size(), 0); std::vector<f32> q = imp; CHECK(closeHoles(s, hid, q) == 0); } std::vector<u8> hid(h.p.size(), 1); CHECK(closeHoles(h, hid, imp) == 1); CHECK(openEdges(h) == 0, "還有 %d 條邊開著", openEdges(h)); CHECK(hid.size() == h.p.size() && imp.size() == h.p.size());
}

TEST(l_codes, "走進去 材質的座標 木紋、布、葉片、毛的方向存得進去也解得出來") {
    const std::vector<u32> kinds{K_WOOD, K_CLOTH, K_LEAF, K_COAT, K_STONE}; Rng r(5); Mesh m; auto rv = [&] { return norm(Vec3(r.f() - 0.5f, r.f() - 0.5f, r.f() - 0.5f)); };
    for (u32 k = 0; k < 40; k++) { Mesh q = mkBox(Vec3(0.3f, 0.2f, 0.1f)); const Vec2 uv = octEnc(k < 6 ? Vec3(k % 3 == 0, k % 3 == 1, k % 3 == 2) * (k < 3 ? 1.0f : -1.0f) : rv()); const u32 aux = (r.next() & 255) << 8 | (r.next() & 255) << 16 | (r.next() & 255) << 24; q.aux.assign(q.p.size(), aux); q.uv.assign(q.p.size(), uv); Mat34 x; x.m[0][3] = (f32)k; m.append(q, x); }
    { Mesh q = mkGrid(3, 2, 12, 8); q.uv.resize(q.p.size()); q.aux.assign(q.p.size(), 1); for (size_t v = 0; v < q.p.size(); v++) q.uv[v] = Vec2(q.p[v].x + 7.5f, q.p[v].z * 0.9f); m.append(q); } { Mesh q = mkGrid(1, 1, 3, 3); q.uv.resize(q.p.size()); q.aux.resize(q.p.size()); for (size_t v = 0; v < q.p.size(); v++) { q.uv[v] = Vec2(q.p[v].x * 2, q.p[v].z + 0.5f); q.aux[v] = 2 | (r.next() & 255) << 16 | (r.next() & 255) << 24; } m.append(q); }
    { Mesh q = mkGrid(1, 1, 3, 3); q.uv.resize(q.p.size()); q.aux.assign(q.p.size(), 3); for (Vec2& u : q.uv) u = octEnc(rv()); m.append(q); } m.c.assign(m.p.size(), 0x40808080); std::vector<u32> order; const std::string s = packSolid(m, {}, kinds, {}, 0.001f, &order); Mesh d; std::vector<u8> limb; f32 flat = 0; std::vector<std::vector<Vec3>> L; CHECK(unpackSolid(s.data(), s.size(), kinds, d, limb, flat, L)); CHECK(d.p.size() == order.size()); if (d.p.size() != order.size()) return;
    f32 turn = 0, angle = 0, cloth = 0, leaf = 0, fur = 0; size_t bad = 0; for (size_t i = 0; i < order.size(); i++) {      // 照 web/live/glsl/solid.vert.glsl 的算法解回來
        const u32 v = order[i], x = m.aux[v], y = d.aux[i], q[4] = {d.c[i] >> 24, y >> 8 & 255, y >> 16 & 255, y >> 24}; auto S8 = [](u32 b) { return (f32)(i8)(u8)b / 127; }; auto S16 = [](u32 a, u32 b) { return (f32)(i16)(u16)(a | b << 8); }; bad += (x & 255) != (y & 255); const Vec2 uv = m.uv[v];
        switch (x & 255) {
            case 0: { turn = mmax(turn, acosf(mmin(1.0f, dot(octDec(uv), octDec(Vec2(S8(q[0]), S8(q[2]))))))); const f32 a = (f32)(x >> 8 & 255) / 255 + (f32)(x >> 16 & 255) / 65025, b = (f32)q[1] / 255; angle = mmax(angle, fabsf(a - b) * PI); bad += q[3] != x >> 24; break; }
            case 1: cloth = mmax(cloth, mmax(fabsf(S16(q[0], q[1]) * flat - uv.x), fabsf(S16(q[2], q[3]) * flat - uv.y))); break;
            case 2: leaf = mmax(leaf, mmax(fabsf(S8(q[0]) - uv.x), fabsf((f32)q[1] / 255 - uv.y))); bad += q[2] != (x >> 16 & 255) || q[3] != x >> 24; break;
            case 3: fur = mmax(fur, acosf(mmin(1.0f, dot(octDec(uv), octDec(Vec2(S8(q[0]), S8(q[2]))))))); break;
        } } CHECK(!bad, "%zu 個頂點的材質或亂數不一樣", bad); CHECK(turn < 0.012f && angle < 0.0065f, "木紋歪了 %.2f 度、%.2f 度", turn / DEG, angle / DEG); CHECK(cloth < 0.0006f, "布的座標差 %.2f 公釐", cloth * 1000); CHECK(leaf < 0.005f && fur < 0.016f, "葉片差 %.4f、毛的方向歪 %.2f 度", leaf, fur / DEG);
    // 減面不可以把兩塊木料混在一起
    Mesh w = m; std::set<u32> A, B; for (size_t v = 0; v < w.p.size(); v++) if ((w.aux[v] & 255) == 0) A.insert(w.aux[v]); lookReduce(w, 1e-3f, kinds); for (size_t v = 0; v < w.p.size(); v++) if ((w.aux[v] & 255) == 0) B.insert(w.aux[v]); CHECK(A == B, "減面前 %zu 塊木料，減面後 %zu 塊", A.size(), B.size());
    // 每一種內建材質都有程式可以畫
    const std::set<u32> can{0, 1, 2, 3, 4, 6, 8, 9, 11, 12, 16, 17, 18, 19}; for (auto& q : stdMaterials()) { const Material& a = q.second; f32 f[24] = {}; f[3] = a.rough; f[7] = a.metal; f[14] = a.x1; f[15] = a.x2; CHECK(can.count(liveGroup(a.kind, f)), "%s 沒有程式可以畫", q.first.c_str()); }
}

TEST(l_floor, "走進去 大平面 切細了才存得下影子，收回來影子的邊還在") {
    Mesh m = mkBox(Vec3(10, 0.1f, 10)); m.uv.resize(m.p.size()); m.c.assign(m.p.size(), 0x808080); m.aux.assign(m.p.size(), 0); std::vector<f32> lim(m.p.size(), 0.25f), imp(m.p.size(), 1); std::vector<u8> hid(m.p.size(), 0); splitLong(m, lim, imp, hid); f32 far = 0, area = 0; for (size_t i = 0; i < m.idx.size(); i += 3) { const Vec3 a = m.p[m.idx[i]], b = m.p[m.idx[i + 1]], c = m.p[m.idx[i + 2]]; far = mmax(far, mmax(dist(a, b), mmax(dist(b, c), dist(a, c)))); area += 0.5f * len(cross(b - a, c - a)); }
    CHECK(far < 0.2501f, "最長的邊還有 %.2f 公尺", far); CHECK(fabsf(area - 204) < 0.05f, "面積變成 %.2f", area); CHECK(lim.size() == m.p.size() && imp.size() == m.p.size() && hid.size() == m.p.size() && m.n.size() == m.p.size() && m.uv.size() == m.p.size()); { std::map<std::pair<u32, u32>, int> e; for (size_t i = 0; i < m.idx.size(); i += 3) for (size_t k = 0; k < 3; k++) e[{mmin(m.idx[i + k], m.idx[i + (k + 1) % 3]), mmax(m.idx[i + k], m.idx[i + (k + 1) % 3])}]++; f32 edge = 0; for (auto& q : e) if (q.second != 2) edge += dist(m.p[q.first.first], m.p[q.first.second]); CHECK(edge < 2 * (12 * 10.0f), "切出裂縫：開著的邊共 %.1f 公尺", edge); }      // 盒子的六面本來就不相連：開著的只有稜線
    auto lit = [](Vec3 p, Vec3 n) { return n.y > 0.5f ? Vec3(0.3f, 0.35f, 0.5f) + Vec3(2, 1.8f, 1.5f) * msmooth(2.0f, 2.6f, len(Vec3(p.x - 1, 0, p.z))) : Vec3(0.2f); }; std::vector<Vec3> E; std::vector<f32> a; for (size_t v = 0; v < m.p.size(); v++) { E.push_back(lit(m.p[v], m.n[v])); for (int k = 0; k < 3; k++) a.push_back(sqrtf(E[v][k])); }
    Mesh q = m; lookReduce(q, 1e-4f, {K_PLAIN}, imp, 1, hid, a); CHECK(q.tris() * 6 < m.tris() && q.tris() > 40, "%zu → %zu", m.tris(), q.tris()); const std::vector<Vec3> e = MeshOnto(m, q).light(E.data()); f64 s = 0; size_t n = 0; Bvh B; B.build(q.p, q.idx); Rng r(9); for (int i = 0; i < 4000; i++) { const Vec3 p((r.f() - 0.5f) * 9.8f, 1, (r.f() - 0.5f) * 9.8f); const Hit h = B.ray(p, Vec3(0, -1, 0), 5); if (!h.ok()) continue; const u32* t = &q.idx[B.order[h.tri] * 3]; const f32 g = luma(e[t[0]]) * (1 - h.u - h.v) + luma(e[t[1]]) * h.u + luma(e[t[2]]) * h.v; s += sq(sqrtf(g) - sqrtf(luma(lit(p, Vec3(0, 1, 0))))); n++; } CHECK(n > 3900); const f32 rms = sqrtf((f32)(s / (f64)n)); CHECK(rms < 0.05f, "影子差了 %.3f", rms); LOG("    地板 %zu → %zu 個三角形，影子的誤差 %.3f", m.tris(), q.tris(), rms);
}

TEST(l_onto, "走進去 搬光 兩面相接的邊各用各的光，不會沾到隔壁那一面") {
    // 亮的牆和黑的頂面在同一條邊上：位置一樣、頂點各有各的。曾經只找最近的三角形，磚牆頂上就出現一條條黑斑
    auto side = [](int n, bool top) { Mesh m; for (int j = 0; j <= n; j++) for (int i = 0; i <= n; i++) { const f32 u = (f32)i / (f32)n, v = (f32)j / (f32)n; m.p.push_back(top ? Vec3(u, 1, v) : Vec3(u, v, 0)); m.n.push_back(top ? Vec3(0, 1, 0) : Vec3(0, 0, -1)); m.c.push_back(~0u); m.aux.push_back(0); } const u32 w = (u32)n + 1; for (u32 j = 0; j < (u32)n; j++) for (u32 i = 0; i < (u32)n; i++) { const u32 q = j * w + i; m.tri(q, q + w, q + 1); m.tri(q + 1, q + w, q + w + 1); } return m; };
    for (int n : {1, 2}) { Mesh fine = side(16, false), rough = side(n, false); const size_t wall = fine.verts(), keep = rough.verts(); fine.append(side(16, true)); rough.append(side(n, true)); std::vector<Vec3> e(fine.verts()); for (size_t v = 0; v < wall; v++) e[v] = Vec3(1);
        const std::vector<Vec3> r = MeshOnto(fine, rough).light(e.data()); f32 lo = 1, hi = 0; for (size_t v = 0; v < r.size(); v++) if (v < keep) lo = mmin(lo, r[v].x); else hi = mmax(hi, r[v].x); CHECK(lo > 0.98f && hi < 0.02f, "牆最暗的角 %.2f（應該是 1），頂面最亮的角 %.2f（應該是 0）", lo, hi); }
}
TEST(l_extra, "走進去 燈和環境圖 存了再讀回來一樣") {
    LiveExtra e; e.env = {Vec3(1, 2, 3), Vec3(-4, 0.5f, 6)}; LiveLamp a; a.at = Vec3(2.2f, 2.75f, -0.6f); a.power = Vec3(9, 7, 4); a.radius = 0.14f; e.lamps.push_back(a); LiveLamp b = a; b.cosIn = 0.97f; b.cosOut = 0.91f; b.dir = norm(Vec3(1, -2, 0.5f)); b.from = 1; b.to = 3; b.fps = 30; for (int i = 0; i < 90; i++) { b.k.push_back(0.7f + 0.3f * sinf((f32)i)); for (int k = 0; k < 6; k++) b.move.push_back(k < 3 ? b.at[k] + 0.02f * (f32)i : b.dir[k - 3]); } e.lamps.push_back(b);
    e.lamps[0].open.resize(256); for (int i = 0; i < 256; i++) e.lamps[0].open[(size_t)i] = (u8)(i * 7); const std::string s = packExtra(e); LiveExtra d; CHECK(unpackExtra(s.data(), s.size(), d)); CHECK(d.env.size() == 2 && d.lamps.size() == 2); if (d.lamps.size() != 2) return; CHECK(dist(d.env[1], e.env[1]) == 0 && dist(d.lamps[0].at, a.at) == 0 && d.lamps[0].k.empty() && d.lamps[0].cosOut == -1 && d.lamps[1].cosIn == b.cosIn && d.lamps[1].to == 3); f32 k = 0, p = 0; CHECK(d.lamps[1].k.size() == 90 && d.lamps[1].move.size() == 540); for (size_t i = 0; i < d.lamps[1].k.size(); i++) k = mmax(k, fabsf(d.lamps[1].k[i] - b.k[i])); for (size_t i = 0; i < d.lamps[1].move.size(); i++) p = mmax(p, fabsf(d.lamps[1].move[i] - b.move[i])); CHECK(k < 0.001f && p < 0.0011f, "差 %.4f、%.4f", k, p); CHECK(d.lamps[0].open == e.lamps[0].open && d.lamps[1].open.empty()); for (size_t n = 0; n + 1 < s.size(); n += 7) { LiveExtra x; unpackExtra(s.data(), n, x); }      // 斷掉的資料不會當掉
}

TEST(l_near, "走進去 切細 離東西近的地方切得細，遠的地方不切") {
    Mesh m = mkBox(Vec3(10, 0.1f, 10)); m.uv.resize(m.p.size()); m.c.assign(m.p.size(), 0x808080); m.aux.assign(m.p.size(), 0); std::vector<f32> lim, imp; std::vector<u8> hid; const Vec3 leg(1.3f, 0.05f, -0.7f); int asked = 0;
    auto ask = [&](u32 from) { asked++; lim.resize(m.p.size()); for (u32 v = from; v < m.p.size(); v++) { const f32 d = len(Vec3(m.p[v].x - leg.x, 0, m.p[v].z - leg.z)); lim[v] = d < 0.04f ? COVER : mclamp(d * 0.4f, 0.03f, 1.5f); } }; ask(0); splitLong(m, lim, imp, hid, 200000, ask);
    f32 near = 0, far = 0, area = 0; for (size_t i = 0; i < m.idx.size(); i += 3) { const Vec3 a = m.p[m.idx[i]], b = m.p[m.idx[i + 1]], c = m.p[m.idx[i + 2]], q = (a + b + c) / 3; const f32 d = len(Vec3(q.x - leg.x, 0, q.z - leg.z)), e = mmax(len(a - b), mmax(len(b - c), len(c - a))); area += len(cross(b - a, c - a)) * 0.5f; if (d < 0.12f) near = mmax(near, e); if (d > 5) far = mmax(far, e); }
    CHECK(asked > 3 && near < 0.12f && far > 0.5f && m.tris() < 6000, "旁邊的邊長 %.3f、遠處 %.2f、%zu 個三角形", near, far, m.tris()); CHECK(fabsf(area - 204) < 0.05f, "面積變了：%.3f", area);
}
TEST(l_env, "走進去 環境圖 站在看得到亮面的空處，不會站進房子裡") {
    LiveSrc S; auto put = [&](Mesh g, u32 kind, f32 rough, Vec3 at) { LiveSrcModel M; g.uv.resize(g.p.size()); g.c.assign(g.p.size(), 0xffffff); g.aux.assign(g.p.size(), 0); M.solid = g; M.kinds = {kind}; M.limbs.push_back(Vec4()); M.mat = (u32)S.mats.size() / 24; M.clear = kind == K_GLASS; S.mats.resize(S.mats.size() + 24, 0); f32* q = &S.mats[S.mats.size() - 24]; q[0] = q[1] = q[2] = 0.5f; q[3] = rough; q[20] = (f32)kind; LiveSrcItem t; t.xf = mtrs(at, Quat(), Vec3(1, 1, 1)); t.model = (u32)S.models.size(); S.models.push_back(M); S.items.push_back(t); };
    put(mkBox(Vec3(30, 0.1f, 30)), K_PLAIN, 0.9f, Vec3(0, -0.05f, 0)); put(mkBox(Vec3(6, 4, 6)), K_TILE, 0.25f, Vec3(-8, 2, 0)); put(mkBox(Vec3(0.24f, 0.24f, 0.24f)), K_GLASS, 0, Vec3(3, 1, 1)); envLive(S, {}); CHECK(S.more.env.size() >= 1 && S.more.env.size() <= 4); f32 ball = 9;
    for (Vec3 p : S.more.env) { CHECK(!(fabsf(p.x + 8) < 3.1f && p.y < 4.1f && fabsf(p.z) < 3.1f) && p.y > 0.1f, "站進房子或地底下了：%.2f, %.2f, %.2f", p.x, p.y, p.z); ball = mmin(ball, dist(p, Vec3(3, 1, 1))); } CHECK(ball < 1.8f, "玻璃球旁邊沒有：最近的在 %.2f 公尺", ball);
    // 一整排粗糙的鐵柱：照出來本來就是糊的，不能把圖都搶過去；也不能貼著東西站（柱子後面一大片看不到，牆在圖上是斜斜的一片）
    for (int i = 0; i < 28; i++) put(mkBox(Vec3(0.12f, 0.9f, 0.12f)), K_METAL, 0.55f, Vec3(-12 + (f32)i * 0.9f, 0.45f, 8)); S.more.env.clear(); envLive(S, {}); ball = 9; f32 post = 9; const Vec3 first = S.more.env.empty() ? Vec3(0, 0, 8) : S.more.env[0]; for (Vec3 p : S.more.env) { ball = mmin(ball, dist(p, Vec3(3, 1, 1))); for (int i = 0; i < 28; i++) post = mmin(post, len(Vec3(p.x + 12 - (f32)i * 0.9f, 0, p.z - 8))); }
    CHECK(first.z < 6, "第一張圖給了鐵柱：%.2f, %.2f, %.2f", first.x, first.y, first.z); CHECK(ball < 1.8f, "玻璃球旁邊最近的一張在 %.2f 公尺", ball); CHECK(post > 0.4f, "有一張圖貼著鐵柱站：%.2f 公尺", post);
}

TEST(l_plant, "走進去 植物 每一片葉子都認得，存成清單再長回來一樣多") {
    for (const char* t : {R"({"make":"fern","seed":3})", R"({"make":"bush","seed":5})", R"({"make":"tree","seed":2,"height":6})", R"({"make":"herb","seed":4})"}) {
        const Json j = J(t); const std::string k = j.str("make", ""); GenCtx c; c.materials = stdMaterials(); Model m; if (!generate(c, j, m, "m")) { CHECK(false, "%s 做不出來：%s", t, c.errors.empty() ? "" : c.errors[0].c_str()); continue; }
        std::vector<Vec4> L{Vec4(0, 0, 0, 0)}; size_t all = m.mesh.tris(), rest = 0; Box3 b0 = m.mesh.bounds(); for (auto& p : m.parts) { L.push_back(Vec4(p.pivot, p.wind)); all += p.mesh.tris(); const Box3 q = p.mesh.bounds(); b0.add(q.lo + p.pivot); b0.add(q.hi + p.pivot); }
        const Foliage f = findFoliage(m); for (auto& r : f.rest) rest += r.tris(); CHECK(f.leaf.size() > 20 && rest * 12 < all, "%s：認出 %zu 片葉子、%zu 段莖，%zu 個三角形裡有 %zu 個認不出來", k.c_str(), f.leaf.size(), f.stem.size(), all, rest);
        const std::string s = encodePlant(f, L, PlantOpt()); Foliage g; CHECK(decodePlant(s.data(), s.size(), L, g), "%s 解不開", k.c_str()); CHECK(g.leaf.size() == f.leaf.size() && g.stem.size() == f.stem.size(), "%s：%zu 片葉子變成 %zu、%zu 段莖變成 %zu", k.c_str(), f.leaf.size(), g.leaf.size(), f.stem.size(), g.stem.size());
        f32 a = 0, b = 0; Box3 x, y; auto sum = [](const LeafRec& l, f32& s, Box3& q) { s += l.L * l.W; q.add(l.p); q.add(l.p + rot(l.q, Vec3(0, l.L, 0))); }; for (auto& l : f.leaf) sum(l, a, x); for (auto& l : g.leaf) sum(l, b, y); CHECK(fabsf(a - b) < a * 0.08f, "%s：葉子面積 %.3f 變成 %.3f 平方公尺", k.c_str(), a, b); const f32 e = len(x.hi - x.lo); CHECK(dist(x.lo, y.lo) < e * 0.08f && dist(x.hi, y.hi) < e * 0.08f, "%s 的外框變了 %.3f、%.3f（大小 %.2f）", k.c_str(), dist(x.lo, y.lo), dist(x.hi, y.hi), e);
        Foliage g2; CHECK(decodePlant(s.data(), s.size(), L, g2) && g2.leaf.size() == g.leaf.size() && !memcmp((const void*)&g2.leaf[0].p, (const void*)&g.leaf[0].p, 12), "同一份資料每次長出來要一樣"); LOG("    %s：%zu 個三角形 → %zu 片葉子、%zu 段莖 → %.1f KB", k.c_str(), all, f.leaf.size(), f.stem.size(), (f32)s.size() / 1e3f);
    }
}

TEST(l_walk, "走進去 走路 會踩地、上台階、沿著牆滑、鑽過橋下") {
    Mesh m = mkGrid(12, 12, 24, 24); auto box = [&](Vec3 size, Vec3 at) { Mat34 x; x.m[0][3] = at.x; x.m[1][3] = at.y; x.m[2][3] = at.z; m.append(mkBox(size), x); }; box(Vec3(0.3f, 2, 5), Vec3(2, 1, 0)); box(Vec3(1, 0.3f, 1), Vec3(-2, 0.15f, 0)); box(Vec3(1.2f, 0.8f, 1.2f), Vec3(0, 0.4f, -3)); box(Vec3(3, 0.2f, 2), Vec3(-3, 2.5f, 3.5f)); for (int i = 0; i < 40; i++) box(Vec3(1, 0.01f, 1), Vec3(3.6f, 2.3f + 0.04f * (f32)i, -3.6f));      // 頭頂的招牌：筆畫很多，一條直線要穿過四十層
    Bvh B; B.build(m); const WalkMap w = walkMap(B, Box3{Vec3(-5, -1, -5), Vec3(5, 4, 5)}, {Vec3(0, 0.2f, 0)}); CHECK(!w.empty()); if (w.empty()) return; f32 top = 0; for (f32 h : w.h) top = mmax(top, h); CHECK(top < 0.4f, "爬到 %.2f 公尺高的地方去了（牆頂、橋上都走不到）", top);
    Vec3 p = w.move(Vec3(0, 0, 0), 4, 0); CHECK(p.x > 1.35f && p.x < 1.75f, "牆在 1.85，人停在 %.2f", p.x); p = w.move(Vec3(0, 0, 0), 3, 1.5f); CHECK(p.x < 1.75f && p.z > 1.2f, "斜斜撞牆要沿著滑：停在 %.2f, %.2f", p.x, p.z);
    p = w.move(Vec3(-0.8f, 0, 0), -1.2f, 0); CHECK(fabsf(p.y - 0.3f) < 0.02f && p.x < -1.8f, "台階 30 公分上得去：%.2f, %.2f", p.x, p.y); p = w.move(p, 1.4f, 0); CHECK(fabsf(p.y) < 0.02f, "再走下來 %.2f", p.y); p = w.move(Vec3(0, 0, -1), 0, -3); CHECK(p.z > -2.35f && p.y < 0.05f, "80 公分高的桌子過不去：%.2f, %.2f", p.z, p.y);
    p = w.move(Vec3(0, 0, 3.5f), -3, 0); CHECK(p.x < -2.8f && p.y < 0.05f, "橋下淨高 2.4 公尺走得過去：%.2f, %.2f", p.x, p.y); const Vec3 q = w.near(Vec3(0, 5, 0)); CHECK(len(q) < 0.2f); f32 under = 9; CHECK(w.floor(Vec3(3.6f, 0, -3.6f), 0.3f, 0.3f, &under) && fabsf(under) < 0.02f, "筆畫很多的招牌底下應該走得到");
    const std::string s = packWalk(w); WalkMap u; CHECK(unpackWalk(s.data(), s.size(), u) && u.at == w.at && u.h.size() == w.h.size() && u.nx == w.nx && u.step == w.step); f32 e = 0; for (size_t i = 0; i < mmin(u.h.size(), w.h.size()); i++) e = mmax(e, fabsf(u.h[i] - w.h[i])); CHECK(e < 0.006f, "高度差 %.3f", e); LOG("    %zu 格 → %zu 個位元組", w.h.size(), s.size());
}

TEST(l_pivot, "走進去 人物 跟著車子走：看的是車身中間偏上，不是地面上的原點") {      // 代表點以前是模型的原點（車子就在地面），「跟著走」「繞著看」的鏡頭會鑽到車底
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":2,"shots":[{"name":"一","from":0,"to":2,"at":[6,2,6],"look":[0,0.6,0],"fov":40}],"models":{"車":{"make":"shape","parts":[{"box":[1.8,1.2,4],"at":[0,0.8,0],"round":0.05}]}},"paths":{"路":[[0,-3],[0,3]]},"actors":[{"id":"車","name":"車","make":"prop","model":"車","path":"路","speed":1.5}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); if (C.actors.size() != 1) { CHECK(false, "沒有車子"); return; }
    for (f32 t : {0.f, 1.f, 1.9f}) { CastFrame f; C.eval(t, f); const Vec3 p = f.bone[(size_t)C.actors[0].bone].pt(C.actors[0].at); const Xf r = F.actors[0]->root(t); CHECK(p.y > 0.9f && p.y < 1.4f, "第 %.1f 秒看的高度 %.2f 公尺（車身 0.2–1.4）", t, p.y); CHECK(fabsf(p.x - r.p.x) < 0.3f && fabsf(p.z - r.p.z) < 0.3f, "第 %.1f 秒看的地方離車子 %.2f %.2f 公尺", t, p.x - r.p.x, p.z - r.p.z); }
}
TEST(l_paving, "走進去 走路 鋪石的邊剛好落在格線上，平地中間也不會多一道看不見的牆") {
    Mesh m = mkGrid(12, 12, 24, 24); for (int k = -7; k < 7; k++) for (int i = -7; i < 7; i++) { Mesh b = mkBox(Vec3(0.6f, 0.12f, 0.6f)); for (Vec3& v : b.p) if (v.y > 0) { v.x *= 0.9333f; v.z *= 0.9333f; }      // 側面很陡：十二公分高、往內兩公分
        Mat34 x; x.m[0][3] = 0.085f + 0.625f * (f32)i; x.m[1][3] = 0.06f; x.m[2][3] = 0.085f + 0.625f * (f32)k; m.append(b, x); }
    { Mesh b = mkBox(Vec3(3, 0.12f, 1.5f)); for (Vec3& v : b.p) if (v.y > 0) { v.x *= 0.99f; v.z *= 0.98f; } Mat34 x; x.m[0][3] = -3; x.m[1][3] = 0.18f; x.m[2][3] = -1.625f - 0.7425f; m.append(b, x); }      // 人行道：十幾公分高，邊也剛好在格線上
    Bvh B; B.build(m); const WalkMap w = walkMap(B, Box3{Vec3(-5, -1, -5), Vec3(5, 4, 5)}, {Vec3(0, 0.2f, 0)}); CHECK(!w.empty()); if (w.empty()) return;
    int holes = 0; for (int k = 8; k < w.nz - 8; k++) for (int i = 8; i < w.nx - 8; i++) holes += w.level(i, k, 0.05f, 0.34f, 0.34f) > 1e8f; CHECK(holes == 0, "平地中間有 %d 格站不住", holes);
    int stuck = 0; for (int q = 0; q < 64; q++) { const f32 a = 6.2831853f * (f32)q / 64, r = 3.2f; const Vec3 e = w.move(Vec3(0.3f, 0.05f, 0.2f), r * cosf(a), r * sinf(a)); stuck += sqrtf(sq(e.x - 0.3f) + sq(e.z - 0.2f)) < r * 0.98f; } CHECK(stuck == 0, "往 64 個方向走，%d 個方向被看不見的東西卡住", stuck);
}

TEST(l_area, "走進去 走路 沒寫範圍的時候，鏡頭跟著的人、站在鏡頭外面的角色腳下都走得到；太遠的不算") {
    const std::string film = R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0},"shots":[{"name":"一","from":0,"to":1,"at":{"of":"b","offset":[0,1.5,-4]},"look":{"of":"b","offset":[0,1,0]},"fov":30}],"models":{"盒":{"make":"shape","parts":[{"box":[0.3,0.3,0.3]}]}},"actors":[{"id":"a","make":"prop","model":"盒","at":[14,0,0]},{"id":"b","make":"prop","model":"盒","keys":[{"t":0,"at":[-7,0,1]},{"t":1,"at":[-6,0,1]}]},{"id":"c","make":"prop","model":"盒","on":"a","at":[0,0.3,2]},{"id":"d","make":"prop","model":"盒","at":[0,0,60]}]})";
    std::string e; const Json d = Json::parse(film, &e); CHECK(e.empty(), "%s", e.c_str()); LiveSrc S; { Film F; F.world.useCache = false; if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; } viewLive(F, S); } CHECK(S.eye.size() == 5 && dist(S.eye[0], Vec3(-7, 1.5f, 5)) < 0.05f, "跟著人走的鏡頭算錯位置：%.2f, %.2f, %.2f", S.eye[0].x, S.eye[0].y, S.eye[0].z);
    Film G; G.world.useCache = false; G.only = {"nobody"}; if (!G.open(d, "x.json")) { CHECK(false, "%s", G.ctx.errors.empty() ? "" : G.ctx.errors[0].c_str()); return; } LiveSrcModel M; M.solid = mkBox(Vec3(160, 0.1f, 160)); M.solid.aux.assign(M.solid.p.size(), 0); M.kinds = {K_PLAIN}; LiveSrcItem t; t.xf = mtrs(Vec3(0, -0.05f, 0), Quat(), Vec3(1, 1, 1)); t.model = 0; S.models.push_back(M); S.items.push_back(t);      // 打包的時候場景和人是分開讀的
    const WalkMap w = walkLive(G, S); CHECK(!w.empty()); if (w.empty()) return; f32 y = 0; CHECK(w.floor(Vec3(14, 0, 0), 0.3f, 0.3f, &y) && w.floor(Vec3(-6, 0, 1), 0.3f, 0.3f, &y) && w.floor(Vec3(14, 0, 2), 0.3f, 0.3f, &y), "角色腳下走不到：範圍 x %.1f 到 %.1f、z %.1f 到 %.1f", w.x, w.x + (f32)w.nx * w.step, w.z, w.z + (f32)w.nz * w.step); CHECK(w.z + (f32)w.nz * w.step < 20, "六十公尺外的東西不該把範圍拉大（z 到 %.1f）", w.z + (f32)w.nz * w.step);
}

// 一個穿裙子的人走一秒：烘成曲線、壓過、解開，和影片同一刻的表面比
TEST(l_cast, "走進去 人物 存成曲線再解開，和影片差不到幾公釐") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":0.5,"at":[1,1.5,3],"look":[0,1.2,0],"fov":30},{"name":"二","from":0.5,"to":1,"at":[-2,1.2,2],"look":[0,1,0],"fov":40}],"actors":[{"id":"a","make":"human","at":[0,0,0],"motion":"walk","hairStyle":"bob"}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); if (C.parts.empty()) { CHECK(false, "沒有表面"); return; } LiveCast D; const std::string T = packCastTime(C); CHECK(unpackCastTime(T.data(), T.size(), D)); size_t bytes = T.size();
    for (size_t k = 0; k < C.parts.size(); k++) { const std::string s = packCastPart(C.parts[k], o.step, st.part[k]); bytes += s.size(); CastPart p; CHECK(unpackCastPart(s.data(), s.size(), p), "第 %zu 塊解不開", k); CHECK(p.mesh.tris() == C.parts[k].mesh.tris() && p.moving == C.parts[k].moving && p.band.size() == C.parts[k].band.size()); size_t odd = 0; for (auto& q : p.mesh.skin) { int w = 0; for (f32 x : q.w) w += (int)(x * (f32)CAST_WEIGHTS + 0.5f); odd += w != CAST_WEIGHTS; } CHECK(!odd, "%zu 個頂點的權重加起來不是 1：離原點越遠歪越多", odd);
        std::vector<u32> x, y; for (u32 c : C.parts[k].mesh.c) x.push_back(c & 0xffffff); for (u32 c : p.mesh.c) y.push_back(c & 0xffffff); std::sort(x.begin(), x.end()); std::sort(y.begin(), y.end()); CHECK(x == y, "第 %zu 塊的顏色存了要一模一樣：一張臉的顏色都差不多，捨入會整張偏同一邊", k); D.parts.push_back(std::move(p)); }
    for (size_t k = 0; k < C.hairs.size(); k++) { const std::string s = packCastHair(C.hairs[k], st.hair[k]); bytes += s.size(); CastHair h; CHECK(unpackCastHair(s.data(), s.size(), h) && h.count == C.hairs[k].count && h.rest.size() == C.hairs[k].rest.size(), "第 %zu 叢頭髮", k); D.hairs.push_back(std::move(h)); }
    for (f32 t : {0.0f, 0.31f, 0.77f, 1.0f}) {
        F.evalActors(t); std::vector<Vec3> P; std::vector<u32> I; Actor& A = *F.actors[0]; auto Q = A.parts(); for (size_t k = 0; k < Q.size(); k++) if (Q[k].rest) { const size_t b = P.size(); P.resize(b + Q[k].rest->p.size()); std::vector<Renderer::DynMap::A> q(Q[k].rest->p.size()); A.write((int)k, {&P[b], q.data()}); for (u32 i : Q[k].rest->idx) I.push_back((u32)b + i); } Bvh B; B.build(P, I);
        CastFrame f; D.eval(t, f); std::vector<f32> far; size_t at = 0; for (auto& p : D.parts) { for (size_t v = 0; v < p.mesh.p.size(); v++) { Vec3 x = v < p.moving ? f.p[at + v] : p.mesh.p[v]; if (!(p.cloth && v < p.moving)) { Vec3 y; for (int k = 0; k < 4; k++) if (p.mesh.skin[v].w[k] > 0) y += f.bone[p.mesh.skin[v].j[k]].pt(x) * p.mesh.skin[v].w[k]; x = y; } Vec3 on, n; far.push_back(B.closest(x, 0.2f, &on, &n)); } at += p.moving; }
        std::sort(far.begin(), far.end()); const f32 mid = far[far.size() / 2], bad = far[far.size() * 99 / 100]; CHECK(mid < 0.002f && bad < 0.012f, "第 %.2f 秒：一半的頂點差 %.1f 公釐、最差的百分之一差 %.1f 公釐", t, mid * 1000, bad * 1000);
        int s = -1; const CastCam c = D.camera(t, &s); const Camera k = F.camera(t); CHECK(dist(c.p, k.pos) < 1e-3f && fabsf(c.fov - k.fovy) < 0.05f && s == (t < 0.5f ? 0 : 1), "第 %.2f 秒的鏡頭：差 %.4f 公尺、第 %d 個", t, dist(c.p, k.pos), s);
    }
    LOG("    %.0f KB", (f32)bytes / 1e3f);
}

// 會飄的布（一格一格模擬的裙子、披肩）：正面要朝外，認得出哪一件是圍成一圈的裙子，解開後和影片差不到幾公釐（被外層蓋住的襯裙故意往裡收了一公分多）
TEST(l_skirt, "走進去 人物 會飄的裙子和披肩：正面朝外、分得出內外、和影片差不多") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":0.5,"shots":[{"name":"一","from":0,"to":0.5,"at":[1,1.2,-4],"look":[0,0.9,0],"fov":35}],"actors":[{"id":"a","make":"human","dress":true,"at":[0,0,0],"motion":"walk"}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); int kind[4] = {}; for (auto& p : C.parts) kind[p.cloth & 3]++; CHECK(kind[3] > 0 && kind[2] > 0, "要認得出圍成一圈的裙子和只是圍在身上的：不是布 %d 塊、帶子 %d、圍在身上 %d、裙子 %d", kind[0], kind[1], kind[2], kind[3]);
    for (f32 t : {0.0f, 0.23f, 0.48f}) {
        F.evalActors(t); std::vector<Vec3> P; std::vector<u32> I; Actor& A = *F.actors[0]; auto Q = A.parts(); for (size_t k = 0; k < Q.size(); k++) if (Q[k].rest) { const size_t b = P.size(); P.resize(b + Q[k].rest->p.size()); std::vector<Renderer::DynMap::A> q(Q[k].rest->p.size()); A.write((int)k, {&P[b], q.data()}); for (u32 i : Q[k].rest->idx) I.push_back((u32)b + i); } Bvh B; B.build(P, I); const Vec3 at = A.root(t).p;
        CastFrame f; C.eval(t, f); size_t mv = 0; for (size_t k = 0; k < C.parts.size(); k++) { const CastPart& p = C.parts[k]; if (p.cloth) { std::vector<f32> far; f64 out = 0, all = 0; for (u32 v = 0; v < p.moving; v++) { Vec3 on, n; far.push_back(B.closest(f.p[mv + v], 0.2f, &on, &n)); } std::sort(far.begin(), far.end()); const f32 mid = far[far.size() / 2], bad = far[far.size() * 98 / 100]; CHECK(mid < 0.013f && bad < 0.03f, "第 %zu 塊布第 %.2f 秒：一半的頂點差 %.1f 公釐、最差的五十分之一差 %.1f 公釐", k, t, mid * 1000, bad * 1000);
            if (p.cloth == 3) { for (size_t i = 0; i < p.mesh.idx.size(); i += 3) { const Vec3 a = f.p[mv + p.mesh.idx[i]], b = f.p[mv + p.mesh.idx[i + 1]], c = f.p[mv + p.mesh.idx[i + 2]], g = cross(b - a, c - a), m = (a + b + c) / 3.0f - at; all += len(g); if (g.x * m.x + g.z * m.z > 0) out += len(g); } CHECK(out > all * 0.65, "第 %zu 塊裙子第 %.2f 秒只有 %.0f%% 的正面朝外", k, t, out * 100 / all); } if (t > 0.4f) LOG("    第 %zu 塊布（種類 %d、%u 點）：差 %.1f、%.1f 公釐", k, p.cloth, p.moving, mid * 1000, bad * 1000); } mv += p.moving; }
    }
}

// 嘴巴、鼻孔裡面看不到的都刪掉了，皮膚又只畫正面：洞沒補好的話，嘴一張開就看穿整個頭。鬍子存的髮根比較稀，多出來的要長在髮根之間，不能擠成一叢一叢
TEST(l_mouth, "走進去 人物 張嘴說話不會看穿整個頭，鬍子長得均勻，格子的接縫還在") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1.6,-1],"look":[0,1.5,0],"fov":30}],"actors":[{"id":"a","make":"human","at":[0,0,0],"body":{"sex":"male"},"hairStyle":"short","beard":0.006,"expression":{"mouth":"a i m","step":0.3},"wear":[{"kind":"shirt","color":"#5a7a9a","check":0.04},{"kind":"trousers"},{"kind":"shoes"}]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); if (C.parts.empty() || C.hairs.empty()) { CHECK(false, "沒有人"); return; } int all = 0, miss = 0;
    for (f32 t : {0.12f, 0.42f, 0.7f}) {
        CastFrame f; C.eval(t, f); std::vector<Vec3> P; std::vector<u32> I; Vec3 eye; size_t ne = 0, at = 0; for (auto& p : C.parts) { const u32 b = (u32)P.size(); for (size_t v = 0; v < p.mesh.p.size(); v++) { Vec3 x = v < p.moving ? f.p[at + v] : p.mesh.p[v]; if (!(p.cloth && v < p.moving)) { Vec3 y; for (int k = 0; k < 4; k++) if (p.mesh.skin[v].w[k] > 0) y += f.bone[p.mesh.skin[v].j[k]].pt(x) * p.mesh.skin[v].w[k]; x = y; } P.push_back(x); if (mats[p.mat + (p.mesh.aux[v] & 255)].kind == K_EYE) eye += x, ne++; } for (u32 i : p.mesh.idx) I.push_back(b + i); at += p.moving; } if (!ne) { CHECK(false, "沒有眼睛"); return; } eye = eye / (f32)ne; Bvh B; B.build(P, I);
        for (int c = 0; c < 9; c++) for (int i = 0; i < 41 * 25; i++) {      // 臉朝 −Z：從前面九個地方看嘴巴那一塊（眼睛下面三到十一公分）
            const Vec3 from = eye + Vec3((f32)(c % 3 - 1) * 0.25f, -0.07f + (f32)(c / 3 - 1) * 0.2f, -0.7f), to = eye + Vec3((f32)(i % 41 - 20) * 0.0015f, -0.03f - (f32)(i / 41) * 0.0033f, 0.02f), w = norm(to - from); f32 s = 0; bool seen = false; for (int k = 0; k < 12; k++) { const Hit h = B.ray(from + w * s, w, 2); if (!h.ok()) break; const u32* q = &I[B.order[h.tri] * 3]; if (dot(cross(P[q[1]] - P[q[0]], P[q[2]] - P[q[0]]), w) < 0) { seen = true; break; } s += h.t + 1e-5f; } all++; miss += !seen; } }
    CHECK(!miss, "%d 條視線裡有 %d 條從嘴巴、鼻孔看穿到頭後面", all, miss);
    { size_t shut = 0, open = 0; for (auto& p : C.parts) { std::set<u32> k; for (u32 x : p.mesh.aux) k.insert(x & 255); for (u32 x : k) if (const Material& m = mats[p.mat + x]; m.kind == K_CLOTH || m.kind == K_LEATHER) (m.flags & 1 ? shut : open)++; } CHECK(shut > 0 && !open, "衣服和鞋子都是封閉的殼，要記下來（背面不畫）：%zu 種有記、%zu 種沒有", shut, open); }
    // 花紋座標在接縫（背後正中、袖子和身體的交界）會跳掉：只能是細細一條，不可以攤成好幾公分寬。離身體中軸四公分內的不看（褲管內側的座標本來就轉得很快）
    auto axis = [](const Vec3& x) { return x.x * x.x + x.z * x.z < sq(0.04f); }; { size_t n = 0, odd = 0; for (auto& p : C.parts) for (size_t i = 0; i < p.mesh.idx.size(); i += 3) { const u32* q = &p.mesh.idx[i]; if (mats[p.mat + (p.mesh.aux[q[0]] & 255)].kind != K_CLOTH || axis(p.mesh.p[q[0]]) || axis(p.mesh.p[q[1]]) || axis(p.mesh.p[q[2]])) continue; f32 far = 0, side = 0; for (int e = 0; e < 3; e++) { const u32 a = q[e], b = q[(e + 1) % 3]; const f32 l = dist(p.mesh.p[a], p.mesh.p[b]); const Vec2 u = p.mesh.uv[a] - p.mesh.uv[b]; side = mmax(side, l); far = mmax(far, sqrtf(u.x * u.x + u.y * u.y) - 4 * l); } n++; const f32 high = len(cross(p.mesh.p[q[1]] - p.mesh.p[q[0]], p.mesh.p[q[2]] - p.mesh.p[q[0]])) / mmax(side, 1e-6f); odd += far > 0.01f && high > 0.008f; } CHECK(n > 1000 && odd <= 5, "%zu 個布的三角形裡，%zu 個橫跨花紋的接縫、又寬過八公釐（鈕扣旁邊、袖子、背後會有一圈圈的線）", n, odd); LOG("    布 %zu 個三角形，把接縫攤開的 %zu 個", n, odd); }
    const CastHair& H = C.hairs[0]; std::vector<CastStrand> R; H.roll(H.count, R); std::vector<Vec3> now, was; for (auto& s : R) if (s.rnd > 255) { Vec3 p = s.off; for (int k = 0; k < 3; k++) p += H.rest[(size_t)s.g[k] * H.pts] * s.w[k]; now.push_back(p); } { size_t q = 0; for (auto& t : H.tuft) for (u32 k = 0; k < t.n; k++, q++) if (t.matte) was.push_back(H.seed[q]); }
    size_t nb = 0; for (auto& p : F.actors[0]->parts()) if (p.hair) for (auto& s : p.hair->strands) nb += s.rnd > 255; const f32 want = (f32)nb / (f32)H.count, got = (f32)now.size() / (f32)R.size(); CHECK(nb > 1000 && fabsf(want - got) < 0.01f, "鬍子該佔 %.3f，擲出來是 %.3f", want, got);
    auto gap = [](const std::vector<Vec3>& P) { f64 s = 0; const size_t K = mmin((size_t)500, P.size()); for (size_t i = 0; i < K; i++) { f32 m = 1; for (size_t j = 0; j < P.size(); j++) if (j != i) m = mmin(m, len2(P[i] - P[j])); s += sqrtf(m); } return (f32)(s / (f64)mmax((size_t)1, K)) * sqrtf((f32)P.size()); };      // 最近的鄰居平均多遠 × √根數：一樣均勻的話，和根數無關
    const f32 even = gap(now) / mmax(1e-9f, gap(was)); CHECK(now.size() > was.size() && even > 1.0f, "鬍子擠成一叢一叢（均勻度 %.2f，真的髮根是 1）", even); LOG("    %d 條視線都看到臉；%zu 根鬍子（存了 %zu 個髮根）的均勻度 %.2f", all, now.size(), was.size(), even);
}

// 影片的頭髮一根一根照樣算；包裡只存髮根和分布，瀏覽器自己再擲一次。長短、疏密、一根露出來多寬走樣了，瀏海就遮住眼睛、臉上一條一條黑影
TEST(l_fringe, "走進去 人物 擲出來的頭髮和影片一樣長、一樣勻、蓋住一樣多") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":0.2,"shots":[{"name":"一","from":0,"to":0.2,"at":[0,1.6,-1],"look":[0,1.5,0],"fov":30}],"actors":[{"id":"a","make":"human","at":[0,0,0],"body":{"sex":"male"},"hairStyle":"short","fringe":0.9,"hairLength":0.09},{"id":"b","make":"human","at":[1,0,0],"body":{"sex":"female"},"hairStyle":"long"}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); CHECK(C.hairs.size() == 2); F.evalActors(0); for (size_t who = 0; who < 2 && who < C.hairs.size(); who++) {
        const CastHair& H = C.hairs[who]; auto parts = F.actors[who]->parts(); size_t at = 0; while (at < parts.size() && !parts[at].hair) at++; if (at == parts.size()) { CHECK(false, "沒有頭髮"); return; } const HairDesc& D = *parts[at].hair; std::vector<CastStrand> S[2]; S[0].resize(D.strands.size()); memcpy((void*)S[0].data(), D.strands.data(), D.strands.size() * sizeof(CastStrand)); H.roll(H.count, S[1]);
        auto on = [&](const CastStrand& s, f32 u) { const f32 x = msat(u) * (f32)(H.pts - 1); const u32 i = mmin((u32)x, H.pts - 2); Vec3 q = s.off; for (int k = 0; k < 3; k++) { const Vec3* g = &H.rest[(size_t)s.g[k] * H.pts + i]; q += (g[0] + (g[1] - g[0]) * (x - (f32)i)) * s.w[k]; } return q; };      // 引導髮帶著走到哪裡（不算捲和毛躁）
        // 疏密：離髮際線遠的地方，三公釐內有幾個髮根。隨便撒的起伏是 1，擠成一叢一叢就大得多
        const f32 cell = 0.012f; std::vector<Vec3> R; std::map<std::array<int, 3>, std::vector<Vec3>> g; auto key = [&](const Vec3& p) { return std::array<int, 3>{(int)floorf(p.x / cell), (int)floorf(p.y / cell), (int)floorf(p.z / cell)}; }; for (auto& s : S[1]) if (s.rnd < 256) { R.push_back(on(s, 0)); g[key(R.back())].push_back(R.back()); }
        auto near = [&](const Vec3& p, f32 r) { const auto k = key(p); int n = 0; for (int i = 0; i < 27; i++) { auto it = g.find({k[0] + i % 3 - 1, k[1] + i / 3 % 3 - 1, k[2] + i / 9 - 1}); if (it != g.end()) for (auto& q : it->second) n += len2(q - p) < r * r; } return n; }; std::vector<Vec3> P; std::vector<int> n0; for (size_t i = 0; i < R.size(); i += 1 + R.size() / 2000) { P.push_back(R[i]); n0.push_back(near(P.back(), cell)); } auto mid = n0; std::nth_element(mid.begin(), mid.begin() + (long)mid.size() / 2, mid.end()); f64 a1 = 0, b1 = 0, k1 = 0; for (size_t i = 0; i < P.size(); i++) if (n0[i] > mid[mid.size() / 2] * 0.85) { const f64 x = near(P[i], 0.003f) - 1; a1 += x; b1 += x * x; k1++; } a1 /= k1; const f64 rough = sqrt(mmax(0.0, b1 / k1 - a1 * a1) / a1);
        CHECK(rough < 1.9, "%s 的髮根擠成一叢一叢：疏密的起伏是隨便撒的 %.2f 倍", F.actors[who]->id.c_str(), rough);
        // 瀏海的梢（臉朝 −Z）：最低的那一兩成就在眉毛和眼睛前面
        f32 h[2][3]; if (!who) { for (int z = 0; z < 2; z++) { std::vector<f32> y; for (auto& s : S[z]) if (s.rnd < 256) { const Vec3 t = on(s, s.len); if (t.z < -0.085f) y.push_back(t.y); } std::sort(y.begin(), y.end()); CHECK(y.size() > 2000); for (int k = 0; k < 3; k++) h[z][k] = y.empty() ? 0 : y[(size_t)((f32)y.size() * (k == 0 ? 0.01f : k == 1 ? 0.05f : 0.5f))]; } for (int k = 0; k < 3; k++) CHECK(fabsf(h[1][k] - h[0][k]) < 0.005f, "瀏海的梢高 %.1f 公釐，影片是 %.1f 公釐", h[1][k] * 1000, h[0][k] * 1000); }
        // 露出來多寬：影片真的寫出來的帶子，從三個方向看各有多大，和正對著看的細帶子比
        const size_t V = (size_t)(D.segs + 1) * 2; std::vector<Vec3> p(parts[at].verts); std::vector<Renderer::DynMap::A> a(p.size()); F.actors[who]->write((int)at, {p.data(), a.data()}); f64 real = 0, ours = 0; for (const Vec3& w : {Vec3(0, 0, 1), Vec3(1, 0, 0), norm(Vec3(0.3f, 0.8f, -0.5f))}) for (size_t s = 0; s < D.strands.size(); s += 7) for (size_t k = 0; k < D.segs; k++) { const Vec3* q = &p[s * V + k * 2]; real += 0.5 * (fabsf(dot(cross(q[1] - q[0], q[2] - q[0]), w)) + fabsf(dot(cross(q[3] - q[1], q[2] - q[1]), w))); const Vec3 t = (q[2] + q[3] - q[0] - q[1]) * 0.5f; auto fat = [&](size_t i) { return i == D.segs ? 0.12f : 1 - H.taper * (f32)i / (f32)D.segs; }; ours += len(t - w * dot(t, w)) * H.shown() * 0.5f * (fat(k) + fat(k + 1)); }
        CHECK(fabs(ours / real - 1) < 0.05, "一根頭髮蓋住的面積是影片的 %.2f 倍", ours / real); LOG("    %s：疏密的起伏是隨便撒的 %.2f 倍，一根蓋住的面積是影片的 %.2f 倍", F.actors[who]->id.c_str(), rough, ours / real); if (!who) LOG("    瀏海的梢，最低的 1%%、5%%、一半：%.1f、%.1f、%.1f 公釐（影片 %.1f、%.1f、%.1f）", h[1][0] * 1000, h[1][1] * 1000, h[1][2] * 1000, h[0][0] * 1000, h[0][1] * 1000, h[0][2] * 1000);
    }
}

// 支柱的八個角都埋在上下兩塊板子裡，只問頂點會以為整根都看不見
TEST(l_post, "走進去 道具 兩端插在板子裡的支柱、插在輪圈裡的輻條不會不見") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[2,1,3],"look":[0,0.6,0],"fov":40}],"models":{"架子":{"make":"shape","parts":[{"box":[1,0.08,1],"at":[0,0.5,0]},{"box":[1,0.06,0.4],"at":[0,0.95,0]},{"box":[0.05,0.42,0.3],"at":[0.3,0.72,0],"mirror":"x"}]}},"actors":[{"id":"a","make":"prop","model":"架子","at":[0,0,0]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); CastFrame f; C.eval(0.5f, f); std::vector<Vec3> P; std::vector<u32> I; for (auto& p : C.parts) { const u32 b = (u32)P.size(); for (size_t v = 0; v < p.mesh.p.size(); v++) { Vec3 x; for (int k = 0; k < 4; k++) if (p.mesh.skin[v].w[k] > 0) x += f.bone[p.mesh.skin[v].j[k]].pt(p.mesh.p[v]) * p.mesh.skin[v].w[k]; P.push_back(x); } for (u32 i : p.mesh.idx) I.push_back(b + i); }
    CHECK(!I.empty()); if (I.empty()) return; Bvh B; B.build(P, I); int miss = 0; for (int s = -1; s <= 1; s += 2) for (int y = -1; y <= 1; y++) for (int z = -1; z <= 1; z++) { const Hit h = B.ray(Vec3((f32)s * 2, 0.73f + (f32)y * 0.12f, (f32)z * 0.1f), Vec3((f32)-s, 0, 0), 5); miss += !h.ok() || fabsf(h.t - 1.675f) > 0.008f; } CHECK(!miss, "十八條光線有 %d 條沒打到支柱", miss);
}

// 減面只看誤差有幾公釐的話，眼鏡框變八角形、鈕扣變菱形，十三公釐的結整顆不見：小東西的誤差要照它自己的大小算
TEST(l_tiny, "走進去 道具 眼鏡框、鈕扣、珠子那麼小的東西形狀還在") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1,2.5],"look":[0,1,0],"fov":40}],"models":{"配件":{"make":"shape","parts":[{"torus":[0.0225,0.0015],"at":[0,0,0],"turn":[90,0,0]},{"box":[0.013,0.017,0.015],"at":[0.06,0,0],"round":0.005},{"ball":0.0042,"at":[-0.05,0,0]}]}},"actors":[{"id":"a","make":"prop","model":"配件","at":[0,1,0]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; o.rate *= 0.12f; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); std::vector<Vec3> P; std::vector<u32> I; for (auto& p : C.parts) { const u32 b = (u32)P.size(); P.insert(P.end(), p.mesh.p.begin(), p.mesh.p.end()); for (u32 i : p.mesh.idx) I.push_back(b + i); } CHECK(!I.empty()); if (I.empty()) return; Bvh B; B.build(P, I);
    auto same = [&](Vec3 at, f32 r, const std::function<bool(f32, f32)>& in) { int both = 0, any = 0; for (int y = -60; y <= 60; y++) for (int x = -60; x <= 60; x++) { const f32 u = (f32)x / 60 * r, v = (f32)y / 60 * r; const bool a = in(u, v), b = B.ray(at + Vec3(u, v, 0.5f), Vec3(0, 0, -1), 1).ok(); both += a && b; any += a || b; } return (f32)both / (f32)mmax(1, any); };      // 從正面看，輪廓重疊幾成
    const f32 ring = same(Vec3(0, 0, 0), 0.027f, [](f32 u, f32 v) { return fabsf(sqrtf(u * u + v * v) - 0.0225f) < 0.0015f; }), box = same(Vec3(0.06f, 0, 0), 0.012f, [](f32 u, f32 v) { const f32 x = mmax(0.0f, fabsf(u) - 0.0015f), y = mmax(0.0f, fabsf(v) - 0.0035f); return x * x + y * y < sq(0.005f); }), ball = same(Vec3(-0.05f, 0, 0), 0.006f, [](f32 u, f32 v) { return u * u + v * v < sq(0.0042f); });
    CHECK(ring > 0.75f && box > 0.9f && ball > 0.85f, "輪廓重疊：圓環 %.2f、方塊 %.2f、珠子 %.2f", ring, box, ball); LOG("    輪廓重疊：圓環 %.2f、方塊 %.2f、珠子 %.2f，一共 %zu 個三角形", ring, box, ball, I.size() / 3);
}

// 骨頭只存得下搬、轉、等比的大小：頭上左右各一支角，另一支是左右相反的，曾經整支不見
TEST(l_bent, "走進去 道具 左右相反、三邊不等比的零件都在該在的地方，會變大變小的會講出來") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1,4],"look":[0,0,0],"fov":40}],"models":{"勾":{"make":"shape","parts":[{"box":[0.4,0.08,0.1],"at":[0.2,0,0]},{"box":[0.08,0.5,0.1],"at":[0,0.25,0]},{"ball":0.07,"at":[0.4,0.1,0.06]}]}},"actors":[
        {"id":"反","make":"prop","model":"勾","at":[-1,0,0],"scale":[-1,1,1],"keys":[{"t":0},{"t":1,"at":[-1,0.3,0.4],"turn":[20,80,0]}]},{"id":"扁","make":"prop","model":"勾","at":[1,0,0],"scale":[0.5,1.7,1],"keys":[{"t":0},{"t":1,"turn":[0,-70,30]}]},{"id":"正","make":"prop","model":"勾","at":[0,0,-1],"scale":2},{"id":"脹","make":"prop","model":"勾","at":[0,-2,0],"keys":[{"t":0},{"t":1,"scale":2}]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; o.rate *= 0.02f; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); CHECK(st.notes.size() == 1 && st.notes[0].find("脹") != std::string::npos, "只有「脹」會變大變小，講了 %zu 樣", st.notes.size());
    for (f32 t : {0.0f, 0.4f, 1.0f}) {
        std::vector<Vec3> P, N; std::vector<u32> I; CastFrame f; C.eval(t, f); for (auto& p : C.parts) { const u32 b = (u32)P.size(); for (size_t v = 0; v < p.mesh.p.size(); v++) { Vec3 x, n; for (int k = 0; k < 4; k++) if (p.mesh.skin[v].w[k] > 0) { const Mat34& m = f.bone[p.mesh.skin[v].j[k]]; x += m.pt(p.mesh.p[v]) * p.mesh.skin[v].w[k]; n += m.dir(p.mesh.n[v]) * p.mesh.skin[v].w[k]; } P.push_back(x); N.push_back(n); } for (u32 i : p.mesh.idx) I.push_back(b + i); } if (I.empty()) { CHECK(false, "沒有表面"); return; } Bvh B; B.build(P, I);
        F.evalActors(t); for (size_t a = 0; a < 3; a++) { auto R = F.actors[a]->rigids(); f32 far = 0; size_t back = 0, all = 0; for (size_t k = 0; k < R.size(); k++) { const Mat34 m = F.actors[a]->rigid((int)k); Mesh q = R[k].model->mesh; for (auto& p : R[k].model->parts) q.append(p.mesh, mtrs(p.pivot)); for (size_t v = 0; v < q.p.size(); v++) { Vec3 on, n; far = mmax(far, B.closest(m.pt(q.p[v]), 9, &on, &n)); } } for (size_t i = 0; i < I.size(); i += 3) { const Vec3 g = cross(P[I[i + 1]] - P[I[i]], P[I[i + 2]] - P[I[i]]); all++; back += dot(g, N[I[i]] + N[I[i + 1]] + N[I[i + 2]]) < 0; } CHECK(far < 0.004f && back < all / 50, "%s 第 %.1f 秒：最遠差 %.1f 公釐；%zu 個三角形有 %zu 個繞反了", F.actors[a]->id.c_str(), t, far * 1000, all, back); }
    }
}

// 法線不一樣是故意的：四十五度的倒角、一面一面的球（Blender 匯出的預設）曾經被抹成圓的
TEST(l_facet, "走進去 道具 硬邊和一面一面的樣子不會被抹圓") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1,3],"look":[0,0,0],"fov":40}],"models":{"柱":{"make":"shape","parts":[{"extrude":[[0.3,0],[0.2121,0.2121],[0,0.3],[-0.2121,0.2121],[-0.3,0],[-0.2121,-0.2121],[0,-0.3],[0.2121,-0.2121]],"depth":0.5}]}},"actors":[{"id":"a","make":"prop","model":"柱","at":[0,0,0]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); size_t all = 0, off = 0, src = F.actors[0]->rigids()[0].model->mesh.tris(); for (auto& q : F.actors[0]->rigids()[0].model->parts) src += q.mesh.tris();
    for (auto& p : C.parts) for (size_t i = 0; i < p.mesh.idx.size(); i += 3) { const u32* t = &p.mesh.idx[i]; const Vec3 g = norm(cross(p.mesh.p[t[1]] - p.mesh.p[t[0]], p.mesh.p[t[2]] - p.mesh.p[t[0]])); for (int k = 0; k < 3; k++) all++, off += dot(g, p.mesh.n[t[k]]) < 0.99f; } CHECK(all > 60 && off == 0, "%zu 個角裡有 %zu 個的法線歪了（原本 %zu 個三角形）", all, off, src);
}

// 影片兩面都畫、各照各的光；頂點只存得下一份。管子裡面曾經和外面一樣亮，遮陽棚從底下看是曬到太陽的顏色
TEST(l_two, "走進去 薄殼 開口的做成裡外兩層、邊緣封起來；背面看不到的和本來就封閉的不動") {
    auto one = [](Mesh m) { const std::vector<u32> rep = weldIds(m.p); for (u32& i : m.idx) i = rep[i]; return openEdges(m); }; auto vol = [](const Mesh& m) { f64 v = 0; for (size_t i = 0; i < m.idx.size(); i += 3) v += dot(m.p[m.idx[i]], cross(m.p[m.idx[i + 1]], m.p[m.idx[i + 2]])) / 6; return v; }; const auto yes = [](const std::vector<u32>&) { return true; }; const auto no = [](const std::vector<u32>&) { return false; };
    Mesh t = mkTube({Vec3(0, 0, 0), Vec3(0, 0.5f, 0), Vec3(0, 1, 0)}, {0.05f, 0.05f, 0.05f}, 24, false), was = t; CHECK(one(t) == 48, "管子兩端應該各有二十四條開口的邊，有 %d 條", one(t)); CHECK(thicken(t, 0.002f, no) == 0 && t.idx == was.idx); CHECK(thicken(t, 0.002f, yes) == 1 && one(t) == 0, "還有 %d 條邊是開的", one(t));
    const f64 v = vol(t); CHECK(v > 5.6e-4 && v < 6.4e-4, "殼的體積 %.6f（周長 × 高 × 厚大約 0.00061）", v); size_t in = 0, bad = 0; for (size_t i = 0; i < t.idx.size(); i += 3) { const Vec3 a = t.p[t.idx[i]], b = t.p[t.idx[i + 1]], c = t.p[t.idx[i + 2]], g = norm(cross(b - a, c - a)), q = (a + b + c) / 3, r = norm(Vec3(q.x, 0, q.z)); in += dot(g, r) < -0.9f; for (int e = 0; e < 3; e++) bad += dot(g, t.n[t.idx[i + (size_t)e]]) < 0.5f; } CHECK(in == was.tris() && bad == 0, "朝裡的 %zu 個三角形（應該 %zu），%zu 個角的法線歪了", in, was.tris(), bad); CHECK(thicken(t, 0.002f, yes) == 0, "做過的又做了一次"); Mesh box = mkBox(Vec3(1, 1, 1)); CHECK(thicken(box, 0.002f, yes) == 0);
    // 場景：頭上的棚子看得到底面，地面的底面看不到。道具：一片板子兩面都要有
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1.5,4],"look":[0,1.5,0],"fov":40}],"models":{"地":{"make":"shape","parts":[{"sheet":[20,20]}]},"棚":{"make":"shape","parts":[{"sheet":[2,2]}]}},"place":[{"model":"地"},{"model":"棚","at":[0,2.4,0]}],"actors":[{"id":"板","make":"prop","model":"棚","at":[3,1,0]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    auto face = [](const Mesh& m) { f32 a[2] = {0, 0}; for (size_t i = 0; i < m.idx.size(); i += 3) { const f32 y = cross(m.p[m.idx[i + 1]] - m.p[m.idx[i]], m.p[m.idx[i + 2]] - m.p[m.idx[i]]).y / 2; a[y < 0] += fabsf(y); } return Vec2(a[0], a[1]); };
    LiveSrc S; const LiveGather o; viewLive(F, S); gatherLive(F, S, o); const WalkMap W = walkLive(F, S); focusLive(F, S, W, o); for (auto& m : S.models) { const Vec2 a = face(m.solid); const bool roof = m.name == "棚"; CHECK(roof ? a.x > 3.9f && a.y > 3.9f : a.x > 390 && a.y < 1, "%s：朝上 %.1f、朝下 %.1f 平方公尺", m.name.c_str(), a.x, a.y); }
    CastBake q; q.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, q, &e), "%s", e.c_str()); Vec2 a; bool shut = true; for (auto& p : C.parts) { const Vec2 b = face(p.mesh); a = a + b; for (u32 x : p.mesh.aux) shut &= (mats[(size_t)p.mat + (x & 255)].flags & 1) != 0; } CHECK(a.x > 3.9f && a.y > 3.9f && shut, "道具：朝上 %.1f、朝下 %.1f 平方公尺%s", a.x, a.y, shut ? "" : "，沒有標成封閉的殼");
}

// 範圍沒畫到鏡頭：網頁打得開、也看得到，就是走不動。以前打包完什麼都不說，要上傳以後自己走才會發現
TEST(l_nowhere, "走進去 打包 explore.area 沒有包到鏡頭和人：會說走不動、怎麼改") {
    const std::string f = tmpDir() + "/nowhere.json"; for (int k = 0; k < 3; k++) {
        writeFile(f, strf(R"({"title":"x","duration":1,"sky":{},%s"shots":[{"name":"一","from":0,"to":1,"at":[0,1.5,3],"look":[0,1,0]}],"models":{"地":{"make":"shape","parts":[{"box":[30,0.2,30],"at":[0,-0.1,0],"round":0}]}},"place":[{"model":"地"}]})", k == 0 ? R"("explore":{"area":[8,8,12,12]},)" : k == 1 ? R"("explore":{"area":[-4,-4,4,4]},)" : ""));
        PackOpt o; o.scene.rays = 8; LivePack a; std::string e; CHECK(packFilm(f, o, a, &e), "%s", e.c_str()); int n = 0; for (auto& s : a.notes) n += s.find("走不動") != std::string::npos; CHECK(n == (k == 0), "%s：提醒了 %d 次", k == 0 ? "範圍在旁邊" : k == 1 ? "範圍包到鏡頭" : "沒寫範圍", n); }
}

// 減面只問三個角看不看得到，角都貼著、插在別的東西裡就整片收掉：上緣頂到窗楣的板子、四邊插在窗框裡的窗板、夾在兩條橫筆中間的直筆都不見過。桌子底下走路看不到，自由飛看得到，也要留著
TEST(l_buried, "走進去 減面 角都埋在別的東西裡、中間露出來的面還在") {
    struct Want { const char* what; Vec3 lo, hi, n; f32 area; }; const Want WANT[] = {{"頂到窗楣的板子", {-1.5f, 0.9f, 0.05f}, {-0.5f, 2.1f, 0.07f}, {0, 0, 1}, 1.2f}, {"插在窗框裡的窗板", {0.47f, 0.97f, 0.03f}, {1.53f, 2.03f, 0.05f}, {0, 0, 1}, 1.1236f}, {"兩條橫筆中間的直筆", {2, 0.99f, 0.02f}, {2.1f, 1.51f, 0.035f}, {0, 0, 1}, 0.052f}, {"桌子底下", {-3.1f, 0.7f, 0.5f}, {-1.9f, 0.72f, 1.2f}, {0, -1, 0}, 0.84f}};
    for (int many : {150, 0}) {                                              // 多一排圓角的小方塊：三角形夠多，走的是直接減面的那條路；沒有的話是先切細、烘完光再減的那條
        const std::string small = many ? strf(R"(,{"box":[0.03,0.03,0.03],"at":[-2.5,0.3,0.05],"round":0.01,"repeat":{"count":%d,"step":[0.035,0,0]}})", many) : "";
        Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"sky":{},"explore":{"area":[-3,0.5,3,4]},"shots":[{"name":"一","from":0,"to":1,"at":[0,1.5,3.5],"look":[0,1.5,0],"fov":60}],"models":{"地":{"make":"shape","parts":[{"box":[8,0.2,8],"at":[0,-0.1,0],"round":0}]},"牆":{"make":"shape","parts":[{"box":[7,2.8,0.2],"at":[0,1.4,-0.1],"round":0},
            {"box":[1,1.2,0.07],"at":[-1,1.5,0.025],"round":0},{"box":[1.2,0.1,0.12],"at":[-1,2.15,0.04],"round":0},{"box":[1.2,0.1,0.12],"at":[-1,0.85,0.04],"round":0},
            {"box":[1.06,1.06,0.02],"at":[1,1.5,0.03],"round":0},{"box":[1.2,0.1,0.08],"at":[1,0.95,0.03],"round":0},{"box":[1.2,0.1,0.08],"at":[1,2.05,0.03],"round":0},{"box":[0.1,1.2,0.08],"at":[0.45,1.5,0.03],"round":0},{"box":[0.1,1.2,0.08],"at":[1.55,1.5,0.03],"round":0},
            {"box":[0.1,0.52,0.03],"at":[2.05,1.25,0.015],"round":0},{"box":[0.5,0.1,0.04],"at":[2.05,1.55,0.02],"round":0},{"box":[0.5,0.1,0.04],"at":[2.05,0.95,0.02],"round":0},{"box":[1.2,0.04,0.7],"at":[-2.5,0.73,0.85],"round":0})" + small + R"(]}},"place":[{"model":"地"},{"model":"牆"}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
        LiveSrc S; const LiveGather o; viewLive(F, S); gatherLive(F, S, o); const WalkMap W = walkLive(F, S); focusLive(F, S, W, o);
        for (auto& M : S.models) if (M.name == "牆") { CHECK(M.sparse == !many, "要走的不是這條路"); Mesh m = M.solid; if (M.sparse) lookReduce(m, S.rate, M.kinds, M.imp, 1, M.hid);
            for (auto& w : WANT) { f32 a = 0; for (size_t i = 0; i < m.idx.size(); i += 3) { const Vec3 p = m.p[m.idx[i]], g = cross(m.p[m.idx[i + 1]] - p, m.p[m.idx[i + 2]] - p) / 2, c = (p + m.p[m.idx[i + 1]] + m.p[m.idx[i + 2]]) / 3; const f32 s = len(g); if (s > 0 && dot(g, w.n) > 0.95f * s && c.x > w.lo.x && c.y > w.lo.y - 0.005f && c.z > w.lo.z - 0.005f && c.x < w.hi.x && c.y < w.hi.y + 0.005f && c.z < w.hi.z + 0.005f) a += s; } CHECK(fabsf(a - w.area) < w.area * 0.03f, "%s：剩 %.3f 平方公尺，原本 %.3f（%s）", w.what, a, w.area, many ? "直接減面" : "先切細"); } }
    }
}

// 打包時從每一點往外射線，看哪些三角形看得到。玻璃曾經被當成牆：提燈裡的火苗整個被刪掉
TEST(l_glass, "走進去 道具 玻璃罩裡的火苗還在；少了零件會講出來") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1,2],"look":[0,1,0],"fov":40}],"models":{"提燈":{"make":"shape","material":"iron","parts":[{"cylinder":[0.064,0.016],"at":[0,-0.078,0]},{"cylinder":[0.064,0.016],"at":[0,0.078,0]},{"cylinder":[0.046,0.14],"at":[0,0,0],"material":"glass"},{"ellipsoid":[0.012,0.028,0.012],"at":[0,0,0],"material":"light"}]}},"actors":[{"id":"燈","make":"prop","model":"提燈","at":[0,1,0]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); size_t n[32] = {}; for (auto& p : C.parts) for (size_t i = 0; i < p.mesh.idx.size(); i += 3) n[mats[(size_t)p.mat + (p.mesh.aux[p.mesh.idx[i]] & 255)].kind & 31]++;
    CHECK(n[K_LIGHT] > 10 && n[K_GLASS] > 30 && n[K_METAL] > 30, "火苗 %zu、玻璃 %zu、鐵 %zu 個三角形", n[K_LIGHT], n[K_GLASS], n[K_METAL]);
    // 打包完會數一次零件：一個都沒少就不說話；故意拿掉火苗，要講得出是誰的、哪一種
    auto pack = [&](bool flame) { LiveLoad L; for (auto& q : mats) { f32 b[24] = {}; memcpy(b, &q, 80); b[20] = (f32)q.kind; L.head.mats.insert(L.head.mats.end(), b, b + 24); } L.cast = C; if (!flame) for (auto& p : L.cast.parts) { std::vector<u32> k; for (size_t i = 0; i < p.mesh.idx.size(); i += 3) if (mats[(size_t)p.mat + (p.mesh.aux[p.mesh.idx[i]] & 255)].kind != K_LIGHT) k.insert(k.end(), &p.mesh.idx[i], &p.mesh.idx[i] + 3); p.mesh.idx.swap(k); } return countLive(F, L, true); };
    const auto full = pack(true), less = pack(false); CHECK(full.empty(), "一個都沒少，卻說「%s」", full.empty() ? "" : full[0].c_str()); CHECK(less.size() == 1 && less[0].find("燈") != std::string::npos && less[0].find("發光") != std::string::npos, "拿掉火苗，講了 %zu 句：%s", less.size(), less.empty() ? "" : less[0].c_str());
    // 好幾種材質融合成一體的雕塑是一個零件：曾經拿第一個三角形的材質去找整顆頭，說它不見了
    Film H; H.world.useCache = false; const Json h = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1,2],"look":[0,1,0],"fov":40}],"models":{"頭":{"make":"sculpt","material":"felt","detail":0.01,"blend":0.004,"parts":[{"ball":0.1,"at":[0,0,0]},{"ball":0.03,"at":[0,0,-0.1],"material":"plastic"}]}},"actors":[{"id":"狐狸","make":"prop","model":"頭","at":[0,1,0]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!H.open(h, "y.json")) { CHECK(false, "%s", H.ctx.errors.empty() ? "" : H.ctx.errors[0].c_str()); return; }
    { const Model& m = *H.actors[0]->rigids()[0].model; CHECK(m.mats[m.mesh.aux[m.mesh.idx[0]] & 255].kind == K_PLAIN, "這個測試要第一個三角形剛好是鼻子才測得到東西"); }
    LiveLoad L; mats.clear(); CastSteps s2; CHECK(bakeCast(H, L.cast, mats, s2, o, &e), "%s", e.c_str()); for (auto& m : mats) { f32 b[24] = {}; memcpy(b, &m, 80); b[20] = (f32)m.kind; L.head.mats.insert(L.head.mats.end(), b, b + 24); }
    const auto mix = countLive(H, L, true); CHECK(mix.empty(), "融合的雕塑一個都沒少，卻說「%s」", mix.empty() ? "" : mix[0].c_str());

}

// 數零件的時候不能嚇人：給手對準用的隱形小球（"camera": false）影片裡本來就看不到；埋在地面下的那幾面打包時本來就會切掉
TEST(l_quiet, "走進去 道具 少了零件：鏡頭看不到的、埋在地面下的都不算，整塊不見了還是會講") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"ground":{"size":40,"noise":0,"hillHeight":0,"material":"concrete"},"shots":[{"name":"一","from":0,"to":1,"at":[0,1.6,4],"look":[0,0,0],"fov":40}],"models":{"點":{"make":"shape","parts":[{"ball":0.02}]},"土":{"make":"shape","material":"stone","parts":[{"box":[1.3,0.1,1.3],"at":[0,0.02,0],"round":0}]}},"place":[{"model":"土"}],"actors":[{"id":"帶手","make":"prop","model":"點","at":[1,1,0],"camera":false,"shadow":false,"bounce":false}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    auto pack = [&](bool soil) { LiveLoad L; const Model& M = *F.models.at("土"); LiveSrcModel m; m.name = "土"; for (auto& q : M.mats) m.kinds.push_back((u8)q.kind); m.solid = M.mesh; for (auto& p : M.parts) m.solid.append(p.mesh, mtrs(p.pivot)); std::vector<u32> k; for (size_t i = 0; i < m.solid.idx.size(); i += 3) { const u32* t = &m.solid.idx[i]; const Vec3 g = cross(m.solid.p[t[1]] - m.solid.p[t[0]], m.solid.p[t[2]] - m.solid.p[t[0]]); if (g.y > -0.9f * len(g)) k.insert(k.end(), t, t + 3); }
        CHECK(k.size() < m.solid.idx.size(), "底面沒有切掉"); m.solid.idx.swap(k); L.src.models.push_back(m); if (soil) { LiveSrcItem it; for (auto& f : F.items) if (f.id == "土") it.xf = f.xf; it.model = 0; L.src.items.push_back(it); } return countLive(F, L, true); };
    const auto full = pack(true), less = pack(false); CHECK(full.empty(), "一個都沒少，卻說「%s」", full.empty() ? "" : full[0].c_str()); CHECK(less.size() == 1 && less[0].find("土") != std::string::npos, "整塊土不見了，講了 %zu 句：%s", less.size(), less.empty() ? "" : less[0].c_str());
}

// 封閉的殼播放時不畫背面；整個殼做反了的話（遺跡裡女子反摺的袖口、雨傘的傘面），畫出來的會是裡面那一層
TEST(l_shell, "走進去 道具 裡外做反的殼會翻回來") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,2,3],"look":[0,0,0],"fov":40}],"models":{"兩把傘":{"make":"shape","parts":[{"lathe":[[0,0.2],[0.3,0.12],[0.5,0],[0.495,0],[0.3,0.11],[0,0.19]],"sides":12,"at":[-1,0,0],"material":"cloth"},{"lathe":[[0,0.19],[0.3,0.11],[0.495,0],[0.5,0],[0.3,0.12],[0,0.2]],"sides":12,"at":[1,0,0],"material":"cloth"}]}},"actors":[{"id":"a","make":"prop","model":"兩把傘","at":[0,0,0]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); std::vector<Vec3> P, N; std::vector<u32> I; size_t shut = 0; for (auto& p : C.parts) { const u32 b = (u32)P.size(); P.insert(P.end(), p.mesh.p.begin(), p.mesh.p.end()); N.insert(N.end(), p.mesh.n.begin(), p.mesh.n.end()); for (u32 i : p.mesh.idx) I.push_back(b + i); for (u32 x : p.mesh.aux) shut += mats[p.mat + (x & 255)].flags & 1; } CHECK(!I.empty() && shut == P.size(), "%zu 個頂點裡有 %zu 個在封閉的殼上", P.size(), shut); if (I.empty()) return; Bvh B; B.build(P, I);
    for (int s = -1; s <= 1; s += 2) { int all = 0, down = 0; for (int i = 0; i < 200; i++) { const f32 r = 0.45f * sqrtf(((f32)i + 0.5f) / 200), a = (f32)i * 2.4f; const Hit h = B.ray(Vec3((f32)s + r * cosf(a), 1, r * sinf(a)), Vec3(0, -1, 0), 3); if (!h.ok()) continue; const u32* t = &I[B.order[h.tri] * 3]; all++; down += (N[t[0]] + N[t[1]] + N[t[2]]).y < 0; } CHECK(all > 190 && down < 8, "%s：從上面看 %d 處，法線朝下的有 %d 處", s < 0 ? "左邊那把" : "右邊那把", all, down); }
}

TEST(l_grid, "走進去 光點 亮度、方向、看得到多少天空，存了再讀回來差不多，再存一次一模一樣") {
    LiveGrid g; g.x = -3; g.z = -2; g.step = 0.5f; g.a = 0.5f; g.b = 1.5f; g.c = 0.1f; g.nx = 13; g.ny = 5; g.nz = 9; for (int k = 0; k < g.nz; k++) for (int i = 0; i < g.nx; i++) g.floor.push_back(0.2f * sinf((f32)i * 0.4f) + 0.03f * (f32)k); const size_t N = 13 * 5 * 9; g.sh.resize(N * 12); g.sky.resize(N);
    for (size_t q = 0; q < N; q++) { const f32 e = 0.05f + 0.9f * hashf((u32)q), d = 0.6f * hashf((u32)q + 5000) - 0.3f; for (int c = 0; c < 3; c++) { f32* s = &g.sh[q * 12 + (size_t)c * 4]; s[0] = e * (1 + 0.1f * (f32)c); s[1] = s[0] * d; s[2] = s[0] * 0.4f; s[3] = -s[0] * d; } g.sky[q] = 0.06f + 0.8f * hashf((u32)q + 9000); }
    const std::string d = packGrid(g); LiveGrid b; CHECK(unpackGrid(d.data(), d.size(), b)); CHECK(b.nx == g.nx && b.ny == g.ny && b.nz == g.nz && b.sh.size() == g.sh.size() && b.sky.size() == N); if (b.sky.size() != N) return; f32 e0 = 0, e1 = 0, e2 = 0; for (size_t q = 0; q < N; q++) { e0 = mmax(e0, fabsf(b.sh[q * 12] / g.sh[q * 12] - 1)); e1 = mmax(e1, fabsf(b.sh[q * 12 + 1] - g.sh[q * 12 + 1]) / g.sh[q * 12]); e2 = mmax(e2, fabsf(b.sky[q] - g.sky[q])); }
    CHECK(e0 < 0.2f && e1 < 0.25f && e2 < 0.06f, "亮度差 %.3f、方向差 %.3f、天空差 %.3f", e0, e1, e2);
    CHECK(packGrid(b) == d, "解開後再壓一次要一模一樣：烘光用的是解開後的光點，和瀏覽器拿到的必須是同一份");
}
TEST(l_pack, "顯示卡 走進去 整包：每一塊都解得開、內容一樣名字就一樣") {
    { Renderer R; std::string e; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return; } } const std::string f = joinPath(tmpDir(), "s.json");
    writeFile(f, R"({"title":"小場景","fps":24,"duration":1,"size":[320,180],"sky":{"azimuth":200,"elevation":40},"models":{"石":{"make":"rock","size":[0.8,0.5,0.7],"seed":3},"蕨":{"make":"fern","seed":2},"箱":{"make":"shape","material":"wood","parts":[{"box":[1,0.6,1],"at":[0,0.3,0]}]},"地":{"make":"shape","parts":[{"box":[9,0.1,9],"at":[0,-0.05,0]}]}},"place":[{"model":"地","floor":true},{"model":"石","at":[1,0,-1]},{"model":"蕨","at":[-1,0,-1]},{"model":"蕨","at":[-1.4,0,-2]},{"model":"箱","at":[0,0,-3]}],"shots":[{"name":"看","from":0,"to":1,"at":[0,1.5,3],"look":[0,0.5,-1],"fov":45}]})");
    PackOpt o; o.scene.rays = 32; LivePack a, b; std::string e; CHECK(packFilm(f, o, a, &e), "%s", e.c_str()); CHECK(packFilm(f, o, b, &e), "%s", e.c_str()); if (a.pieces.empty()) return; CHECK(a.list == b.list, "同一部影片打包兩次，目錄要一樣"); const Json j = J(a.list.c_str()); CHECK(j["format"].i() == LIVE_FORMAT && j["pieces"].size() == a.pieces.size() && a.first > 3 && a.first <= a.pieces.size()); std::set<u32> kinds; for (auto& q : a.pieces) kinds.insert(q.kind); for (u32 k : {PK_HEAD, PK_GRID, PK_ITEMS, PK_PLANT, PK_SOLID, PK_TIME, PK_WALK}) CHECK(kinds.count(k), "少了第 %u 種", k); CHECK(!kinds.count(PK_PART));
    LiveLoad L; size_t bad = 0; for (size_t i = 0; i < a.pieces.size(); i++) { const LivePiece& q = a.pieces[i]; bad += j["pieces"][i][3].str() != pieceName(q.data); if (!L.take(q.kind, q.index, q.data.data(), q.data.size())) { bad++; continue; } if (i + 1 == a.first) { LiveScene s; L.build(s); CHECK(!s.items.empty() && !s.leaf.empty(), "收到第一眼就要畫得出來"); } } CHECK(!bad, "%zu 塊有問題", bad); LiveScene s; L.build(s); CHECK(s.items.size() >= 4 && !L.walk.empty()); { const LiveGrid& g = L.src.grid[0]; f32 lo = 9, hi = 0, top = 0; for (f32 v : g.sky) lo = mmin(lo, v), hi = mmax(hi, v); for (int k = 0; k < g.nz; k++) for (int i = 0; i < g.nx; i++) top += g.sky[g.id(i, g.ny - 1, k)] / (f32)(g.nx * g.nz); CHECK(lo > 0.03f && hi < 2.5f && top > 0.4f && lo < top * 0.8f, "空地上看得到大半個天空，貼著東西的地方少一點：最少 %.2f、最多 %.2f、最上層平均 %.2f", lo, hi, top); } CHECK(dist(L.cast.camera(0.5f).p, Vec3(0, 1.5f, 3)) < 0.01f, "沒有人物也要有影片的鏡頭");
    for (auto& q : a.pieces) for (int i = 0; i < 6; i++) { std::string x = q.data; if (x.size() < 9) continue; x[(size_t)(hash3((u32)i, (u32)x.size(), 9) % x.size())] ^= 0x15; LiveLoad M = L; M.take(q.kind, q.index, x.data(), x.size()); } LOG("    %zu 塊、%.0f KB，第一眼 %.0f KB", a.pieces.size(), (f32)a.bytes(0, (u32)a.pieces.size()) / 1e3f, (f32)a.bytes(0, a.first) / 1e3f);      // 壞掉的資料可以解不開，不可以當掉
}

TEST(l_lamppost, "走進去 燈 靠著燈桿的東西要有影子：燈桿不畫進自己那盞燈的影子圖，擋掉的光算進每個方向剩幾成") {
    // 影子圖每個方向只記得最近的一層：貼著燈的細桿佔滿正中間，靠在桿子上的板子就沒有影子。掛著壁燈的牆擋掉半邊，不能這樣拿掉
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0},"shots":[{"from":0,"to":1,"at":[0,1.6,5],"look":[0,1,0],"fov":45}],
      "lights":[{"at":[0,2.75,0],"color":"#ffb36b","power":9,"radius":0.14},{"at":[5,2.3,-0.8],"color":"#ffffff","power":9,"radius":0.1}],
      "models":{"燈":{"make":"shape","material":"steel","parts":[{"cylinder":[0.05,2.6],"at":[0,1.3,0]},{"cylinder":[0.12,0.06],"at":[0,0.03,0]},{"ball":0.14,"at":[0,2.75,0],"material":"light"}]},
        "屋":{"make":"shape","parts":[{"box":[3,3,1],"at":[0,1.5,-0.6]},{"box":[0.04,0.04,0.2],"at":[0,2.3,0]}]},"板":{"make":"shape","parts":[{"box":[0.9,0.6,0.05],"at":[0,0.3,0]}]}},
      "place":[{"model":"燈"},{"model":"屋","at":[5,0,-1]},{"model":"板","at":[0,0,0.12]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    LiveSrc S; gatherLive(F, S, LiveGather()); lampsLive(F, S); CHECK(S.more.lamps.size() == 2); if (S.more.lamps.size() != 2) return; int n = 0; for (auto& t : S.items) { const std::string& m = S.models[t.model].name; const bool q = t.mask & LIVE_POST; n += q; CHECK(q == (m == "燈"), "%s %s", m.c_str(), q ? "被當成燈桿" : "沒有被當成燈桿"); } CHECK(n == 1);
    auto left = [&](const LiveLamp& l, Vec3 to) { if (l.open.empty()) return 1.0f; int k = 0; f32 best = -2; for (int i = 0; i < 256; i++) { const f32 c = dot(octDec(Vec2(((f32)(i & 15) + 0.5f) / 8 - 1, ((f32)(i >> 4) + 0.5f) / 8 - 1)), to); if (c > best) best = c, k = i; } return l.open[(size_t)k] / 255.0f; };
    const f32 down = left(S.more.lamps[0], Vec3(0, -1, 0)), side = left(S.more.lamps[0], Vec3(1, 0, 0)); CHECK(down > 0.5f && down < 0.95f && side > 0.97f, "桿子比燈球細：正下方還有大半的光（%.2f），旁邊沒有擋到（%.2f）", down, side);
    // 從那盞燈看出去，桿子不畫、板子要畫；別的燈和太陽照過來，桿子照常有影子
    LiveScene L; liveBuild(S, L); auto drawn = [&](Vec3 eye, u32 ortho) { LiveView V; memset((void*)V.pl, 0, sizeof V.pl); for (auto& q : V.pl) q[3] = 1e9f; V.eye = eye; V.bit = 2; V.ortho = ortho; LiveCull K; K.run(L, V); int post = 0, rest = 0; for (auto& i : K.inst) (L.items[i.item].mask & LIVE_POST ? post : rest)++; return std::make_pair(post > 0, rest > 0); };
    CHECK(drawn(S.more.lamps[0].at, 0) == std::make_pair(false, true), "自己的燈"); CHECK(drawn(S.more.lamps[1].at, 0) == std::make_pair(true, true), "別的燈"); CHECK(drawn(S.more.lamps[0].at, 1) == std::make_pair(true, true), "太陽");
    LiveSrc U; U.models.resize(S.models.size()); U.grid[0] = S.grid[0]; U.grid[1] = S.grid[1]; const std::string p = packItems(S); CHECK(unpackItems(p.data(), p.size(), U)); int m = 0; for (auto& t : U.items) m += (t.mask & LIVE_POST) != 0; CHECK(m == 1, "存進資料再讀回來，%d 件是燈桿", m);
}

TEST(l_seed, "走進去 植物 同一種樹放六棵（有一棵種子很大）：每一棵的位置和花紋都和影片一樣") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0},"shots":[{"from":0,"to":1,"at":[0,1.6,9],"look":[0,1,0],"fov":45}],
      "models":{"樹":{"make":"tree","height":3,"leaves":300,"seed":4},"草":{"make":"tree","height":0.4,"leaves":30,"seed":5}},
      "place":[{"model":"樹","at":[-4,0,0]},{"model":"樹","at":[-2,0,0.3]},{"model":"樹","at":[0,0,-1]},{"model":"樹","at":[2,0,0.123]},{"model":"樹","at":[4,0,0],"seed":999},{"model":"樹","at":[6,0,0],"seed":20261228},{"model":"草","at":[-6,0,-4],"repeat":{"count":40,"step":[0.3,0,0]}}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    LiveSrc S, U; gatherLive(F, S, LiveGather()); U.models.resize(S.models.size()); U.grid[0] = S.grid[0]; U.grid[1] = S.grid[1]; const std::string p = packItems(S); CHECK(unpackItems(p.data(), p.size(), U)); CHECK(U.items.size() == S.items.size(), "%zu 件變成 %zu 件", S.items.size(), U.items.size()); int trees = 0, same = 0; f32 off = 0;
    for (auto& a : F.items) { if (a.model != F.models["樹"].get()) continue; const LiveSrcItem* b = nullptr; for (auto& t : U.items) if (S.models[t.model].name == "樹" && (!b || len2(t.xf.col(3) - a.xf.col(3)) < len2(b->xf.col(3) - a.xf.col(3)))) b = &t; trees++; if (b) { same += b->seed == a.seed; off = mmax(off, len(b->xf.col(3) - a.xf.col(3))); } }
    CHECK(trees >= 6 && same == trees, "%d 棵樹裡，%d 棵的花紋和影片一樣", trees, same); CHECK(off < 0.001f, "位置最多差 %.2f 公分", off * 100);
}

TEST(l_lamparm, "走進去 燈 電線桿伸出手臂掛一盞燈：桿子的影子要在牆上") {
    // 《老街上的招牌》：燈離桿子 1.4 公尺，燈罩、手臂、桿子是同一件，從燈看過去也不到 4%，以前整件當成燈桿，不畫進影子圖；每個方向剩幾成只有 16×16 格，桿子比一格細，鐵捲門上就少一道影子（網頁 97、影片 41）
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0},"shots":[{"from":0,"to":1,"at":[0,1.6,5],"look":[0,1,0],"fov":45}],
      "lights":[{"at":[0,4.45,-1.4],"look":[0,0,-2],"spot":[50,72],"color":"#ffbf80","power":20,"radius":0.09}],
      "models":{"桿":{"make":"shape","parts":[{"cylinder":[0.13,7.4],"at":[0,3.5,0]},{"tube":[[0,4.4,0],[0,4.75,-0.5],[0,4.7,-1.3]],"r":0.03},{"cone":[0.24,0.05,0.18],"at":[0,4.66,-1.4]}]}},"place":[{"model":"桿"}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    LiveSrc S; gatherLive(F, S, LiveGather()); lampsLive(F, S); CHECK(S.more.lamps.size() == 1); int n = 0; for (auto& t : S.items) if (S.models[t.model].name == "桿") { n++; CHECK(!(t.mask & LIVE_POST), "被當成燈桿，牆上就沒有它的影子"); } CHECK(n == 1);
}
TEST(l_lampsign, "走進去 燈 薄招牌上緣夾一盞燈、前面還有一盞：前面那盞照得到招牌，招牌也照常擋住它") {
    // 從夾在上緣的那盞看，招牌只是一條線，會被當成燈桿；從前面那盞看是一整面。以前兩盞都不畫它的影子，擋掉的光又不分遠近算進「每個方向剩幾成」，招牌正面就只剩一成半的光
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0},"shots":[{"from":0,"to":1,"at":[0,1.6,5],"look":[0,1,0],"fov":45}],
      "lights":[{"at":[0,2.06,0],"color":"#ffb36b","power":9,"radius":0.05},{"at":[0,1.5,1],"color":"#ffffff","power":9,"radius":0.05}],
      "models":{"招牌":{"make":"shape","parts":[{"box":[2,1,0.02],"at":[0,1.5,0]},{"cylinder":[0.02,1],"at":[0,0.5,0]}]}},"place":[{"model":"招牌"},{"model":"招牌","at":[8,0,0]}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    LiveSrc S; gatherLive(F, S, LiveGather()); lampsLive(F, S); CHECK(S.more.lamps.size() == 2); if (S.more.lamps.size() != 2) return; const LiveLamp& B = S.more.lamps[1]; u8 least = 255; for (int i = 0; i < 256 && !B.open.empty(); i++) if (octDec(Vec2(((f32)(i & 15) + 0.5f) / 8 - 1, ((f32)(i >> 4) + 0.5f) / 8 - 1)).z < -0.8f) least = mmin(least, B.open[(size_t)i]);
    CHECK(least > 245, "前面那盞照向招牌，只剩 %d%% 的光", least * 100 / 255); LiveScene L; liveBuild(S, L); LiveView V; memset((void*)V.pl, 0, sizeof V.pl); for (auto& q : V.pl) q[3] = 1e9f; V.eye = B.at; V.bit = 2; LiveCull K; K.run(L, V); bool drawn = false; for (auto& i : K.inst) drawn |= dist(L.items[i.item].c, Vec3(0, 1, 0)) < 0.3f && L.items[i.item].r < 3; CHECK(drawn, "前面那盞的影子圖沒有畫招牌");
}
TEST(l_lampposter, "走進去 燈 壁燈旁邊貼一張海報：照到海報的光不會被它自己扣掉") {
    // 《電影院門口》左邊的壁燈：海報離燈泡 23 公分，斜斜看過去擋住不到 4% 的方向，以前就算燈桿。燈桿擋掉的光不分遠近都從那盞燈扣掉，海報照到的只剩三成多
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"ground":{"noise":0,"hillHeight":0},"shots":[{"from":0,"to":1,"at":[0,1.6,5],"look":[0,1,0],"fov":45}],
      "lights":[{"at":[0,1.97,0.179],"color":"#ffb36b","power":1.5,"radius":0.06}],
      "models":{"牆":{"make":"shape","parts":[{"box":[6,4,0.2],"at":[0,2,-0.1]}]},"海報":{"make":"shape","parts":[{"box":[0.375,0.545,0.004],"at":[-0.252,1.568,0.003]}]}},"place":[{"model":"牆"},{"model":"海報"}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    LiveSrc S; gatherLive(F, S, LiveGather()); lampsLive(F, S); CHECK(S.more.lamps.size() == 1); if (S.more.lamps.size() != 1) return; const LiveLamp& l = S.more.lamps[0]; for (auto& t : S.items) CHECK(!(t.mask & LIVE_POST), "%s被當成燈桿", S.models[t.model].name.c_str());
    f32 sum = 0, least = 1; for (int i = 0; i < 9; i++) for (int j = 0; j < 13; j++) { const Vec3 to = norm(Vec3(-0.252f + 0.18f * ((f32)i / 4 - 1), 1.568f + 0.265f * ((f32)j / 6 - 1), 0.005f) - l.at); int k = 0; f32 best = -2; for (int q = 0; q < 256; q++) { const f32 c = dot(octDec(Vec2(((f32)(q & 15) + 0.5f) / 8 - 1, ((f32)(q >> 4) + 0.5f) / 8 - 1)), to); if (c > best) best = c, k = q; } const f32 o = l.open.empty() ? 1 : l.open[(size_t)k] / 255.0f; sum += o / 117; least = mmin(least, o); }
    CHECK(least > 0.95f, "照到海報的光平均剩 %.0f%%，最少的地方剩 %.0f%%", sum * 100, least * 100);
}

// 才剛開始做的影片：什麼都還沒有，也要打得開
TEST(l_bare, "顯示卡 走進去 整包 只有天空、沒有鏡頭、懸空的一樣東西，都打包得起來") {
    { Renderer R; std::string e; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return; } } const std::string f = joinPath(tmpDir(), "b.json");
    for (const char* t : {R"({"title":"只有天空","fps":24,"duration":1,"size":[320,180]})", R"({"title":"沒有鏡頭","fps":24,"duration":1,"size":[320,180],"ground":{"size":20}})", R"({"title":"懸空","fps":24,"duration":1,"size":[320,180],"models":{"箱":{"make":"shape","parts":[{"box":[1,1,1]}]}},"place":[{"model":"箱","at":[0,2,0]}]})"}) {
        writeFile(f, t); PackOpt o; o.scene.rays = 8; LivePack a; std::string e; CHECK(packFilm(f, o, a, &e), "%s：%s", t, e.c_str()); LiveLoad L; for (auto& q : a.pieces) CHECK(L.take(q.kind, q.index, q.data.data(), q.data.size()), "%s：第 %u 種解不開", t, q.kind); LiveScene s; L.build(s); CHECK(J(a.list.c_str())["pieces"].size() == a.pieces.size());
    }
}

// 起點要是在布上隨便挪，會跑到皺褶的背面去：整件衣服偏暗、還會印出身體的形狀
TEST(l_worn, "顯示卡 走進去 人物 衣服收到的天空光和皮膚差不多，不會自己擋自己") {
    { Renderer R; std::string e; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return; } } const std::string f = joinPath(tmpDir(), "w.json");
    writeFile(f, R"({"title":"x","fps":24,"duration":0.2,"size":[320,180],"sky":{"azimuth":0,"elevation":40},"models":{"地":{"make":"shape","parts":[{"box":[9,0.1,9],"at":[0,-0.05,0]}]}},"place":[{"model":"地","floor":true}],"actors":[{"id":"a","make":"human","at":[0,0,0],"wear":[{"kind":"dress","color":"#3f6b8a"},{"kind":"shoes"}]}],"shots":[{"name":"看","from":0,"to":1,"at":[0,1.3,-4],"look":[0,0.9,0],"fov":30}]})");
    PackOpt o; o.scene.rays = 32; LivePack a; std::string e; CHECK(packFilm(f, o, a, &e), "%s", e.c_str()); LiveLoad L; for (auto& q : a.pieces) L.take(q.kind, q.index, q.data.data(), q.data.size()); const LiveCast& C = L.cast; std::vector<f32> g((size_t)C.glows * 3); C.light(0.1f, g.data()); std::vector<f32> k[2];
    for (auto& p : C.parts) for (size_t v = 0; v < p.mesh.p.size(); v++) { if (p.mesh.n[v].y < -0.3f || p.mesh.n[v].y > 0.6f) continue; const u32 kd = (u32)L.head.mats[(size_t)(L.head.castMat + p.mat + (p.mesh.aux[v] & 255)) * 24 + 20]; if (kd != K_CLOTH && kd != K_SKIN) continue; f32 s = 0; for (u32 c = 0; c < C.glows; c++) s += (f32)p.glow[v * C.glows + c] * CAST_GLOW * g[c * 3 + 1]; k[kd == K_CLOTH].push_back(s * s); }
    CHECK(k[0].size() > 50 && k[1].size() > 50, "%zu、%zu", k[0].size(), k[1].size()); if (k[0].empty() || k[1].empty()) return; f32 m[2], lo[2]; for (int i = 0; i < 2; i++) { std::sort(k[i].begin(), k[i].end()); m[i] = k[i][k[i].size() / 2]; lo[i] = k[i][k[i].size() / 5]; }
    CHECK(m[1] > m[0] * 0.8f, "布的中位數 %.2f，皮膚 %.2f：布在自己擋自己", m[1], m[0]); LOG("    露出幾成（中位數、最暗的兩成）：布 %.2f、%.2f，皮膚 %.2f、%.2f", m[1], lo[1], m[0], lo[0]);
}

// 改了 engine/live、engine/web 或著色器要記得重編瀏覽器用的那一份（web/live/build.sh 把每個原始檔的 cksum 寫在旁邊）
// 著色器讀過陣列的尾巴不會報錯，只會悄悄拿到別條曲線：裙襬出現過暗斑
TEST(l_glows, "走進去 著色器的陣列放得下最多條的曲線") {
    std::string s; CHECK(readFile(joinPath(I2M_ROOT, "web/live/glsl/glow.frag.glsl"), s)); CHECK(s.find(strf("uGlow[%u]", CAST_GLOWS)) != std::string::npos, "glow.frag.glsl 的 uGlow 要有 %u 格", CAST_GLOWS); CHECK(CastBake().glows <= (int)CAST_GLOWS);
}

TEST(l_wasm, "走進去 瀏覽器用的 WASM 和現在的原始碼是同一版") {
    std::string l, s; CHECK(readFile(joinPath(I2M_ROOT, "web/live/engine.wasm.src"), l)); std::vector<std::string> bad; size_t n = 0, i = 0; while (i < l.size()) { size_t e = l.find('\n', i); if (e == std::string::npos) e = l.size(); const std::string q = l.substr(i, e - i); i = e + 1; const size_t k = q.find(' '), z = q.rfind(' '); if (k == std::string::npos) continue; n++; const std::string f = q.substr(z + 1); s.clear(); readFile(joinPath(I2M_ROOT, f), s);
        u32 h = 0; auto step = [&](u32 b) { h ^= b << 24; for (int e2 = 0; e2 < 8; e2++) h = h & 0x80000000u ? h << 1 ^ 0x04c11db7u : h << 1; }; for (char c : s) step((u8)c); for (size_t e2 = s.size(); e2; e2 >>= 8) step(e2 & 255); if (std::to_string(~h) != q.substr(0, k)) bad.push_back(f); }
    CHECK(n > 80 && bad.empty(), "%s 改過了，請執行 WASI_SDK=… web/live/build.sh", bad.empty() ? "清單" : bad[0].c_str());
}

TEST(l_http, "走進去 網站 瀏覽器先試 https 的時候馬上斷線，一般的要求照常") {
    // Safari 打開 http 的網址會先試 https，送來的是加密連線的開頭。曾經一直等「標頭結束」，手機上第一眼要多等十幾秒
    NetServer net; net.onHttp = [](const HttpRequest& q, HttpResponse& r) { r.body = "走到 " + q.path; }; std::string err; const bool up = net.listen("127.0.0.1", 0, &err); CHECK(up, "%s", err.c_str()); if (!up) return;
    auto ask = [&](const std::string& s) {
        const int fd = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u16)net.port()); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); std::string got = "沒有回應"; if (connect(fd, (sockaddr*)&a, sizeof a) < 0 || send(fd, s.data(), s.size(), 0) < 0) got = "連不上"; fcntl(fd, F_SETFL, O_NONBLOCK);
        for (const f64 t0 = nowSec(); nowSec() - t0 < 2 && got == "沒有回應";) { net.poll(20); char b[4096]; const ssize_t n = recv(fd, b, sizeof b, 0); if (n > 0) got.assign(b, (size_t)n); else if (n == 0 || errno == ECONNRESET) got = "斷線"; } close(fd); return got; };
    const std::string tls = ask(std::string("\x16\x03\x01\x02\x00\x01\x00\x01\xfc\x03\x03", 11)), web = ask("GET /a HTTP/1.1\r\nHost: x\r\n\r\n"); CHECK(tls == "斷線", "%s", tls.c_str()); CHECK(web.find("200 OK") != std::string::npos && web.find("走到 /a") != std::string::npos, "%s", web.c_str());
}
