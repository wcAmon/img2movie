#include "cloth.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <queue>
#include <thread>

namespace i2m {

std::vector<int> Cloth::grid(const std::string& name, u32 mat, int nu, int nv, bool wrap, const std::function<Vec3(int, int)>& pos, const std::function<Vec2(int, int)>& pattern, const std::function<bool(int, int)>& keep, f32 dragK, f32 shear, f32 bend, f32 off, int subdiv, const std::function<f32(int, int, int, int)>& rest) {
    std::vector<int> id((size_t)(nu * nv), -1); ClothPiece P; P.name = name; P.mat = mat; P.v0 = x.size(); P.subdiv = subdiv; P.drag = dragK; P.nu = nu; P.nv = nv; int pi = (int)pieces.size(); auto I = [&](int i, int j) -> int& { return id[(size_t)(j * nu + i)]; };
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) if (!keep || keep(i, j)) { I(i, j) = (int)x.size(); x.push_back(pos(i, j)); w.push_back(1); drag.push_back(dragK); thick.push_back(gap); pat.push_back(pattern(i, j)); piece.push_back(pi); torsoOff.push_back(off); nocol.push_back(0); zone.push_back(1); row_.push_back((u16)j); col_.push_back((u16)i); }
    auto at = [&](int i, int j) -> int { if (wrap) i = (i % nu + nu) % nu; if (i < 0 || j < 0 || i >= nu || j >= nv) return -1; return I(i, j); };
    // 裁片上相鄰兩點的距離；接起來的那一圈用平均寬度
    auto L = [&](int i, int j, int i2, int j2) { if (rest) return rest(i, j, i2, j2); Vec2 a = pattern(i, j), b; if (wrap && i2 >= nu) { Vec2 e0 = pattern(nu - 2, j2), e1 = pattern(nu - 1, j2); b = e1 + (e1 - e0) * (f32)(i2 - nu + 1); } else if (wrap && i2 < 0) { Vec2 e0 = pattern(0, j2), e1 = pattern(1, j2); b = e0 + (e1 - e0) * (f32)i2; } else b = pattern(i2, j2); return len(b - a); };
    auto con = [&](int i, int j, int i2, int j2, f32 c) { int a = at(i, j), b = at(i2, j2); if (a >= 0 && b >= 0) dist.push_back({(u32)a, (u32)b, L(i, j, i2, j2), c}); };
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { if (at(i, j) < 0) continue; con(i, j, i + 1, j, 0); con(i, j, i, j + 1, 0); con(i, j, i + 1, j + 1, shear); con(i, j, i - 1, j + 1, shear); if (at(i + 1, j) >= 0) con(i, j, i + 2, j, bend); if (at(i, j + 1) >= 0) con(i, j, i, j + 2, bend); }
    for (int j = 0; j + 1 < nv; j++) for (int i = 0; i < nu; i++) {
        int a = at(i, j), b = at(i + 1, j), c = at(i + 1, j + 1), d = at(i, j + 1); if (!wrap && i + 1 >= nu) continue; u32 v0 = (u32)P.v0; auto T = [&](int p, int q2, int r) { if (p < 0 || q2 < 0 || r < 0) return; P.tri.push_back((u32)p - v0); P.tri.push_back((u32)q2 - v0); P.tri.push_back((u32)r - v0); };
        if ((i + j) & 1) { T(a, d, c); T(a, c, b); if (a < 0) T(b, d, c); if (c < 0) T(a, d, b); } else { T(a, d, b); T(b, d, c); if (b < 0) T(a, d, c); if (d < 0) T(a, c, b); }
    }
    P.vn = x.size() - P.v0; P.uv.assign(pat.begin() + (i64)P.v0, pat.end()); pieces.push_back(P); return id;
}
// Loop 細分，記成「細頂點＝粗頂點的加權和」
static void subdivide(ClothPiece& P) {
    typedef std::vector<std::pair<u32, f32>> Row; std::vector<Row> S(P.vn); for (size_t i = 0; i < P.vn; i++) S[i] = {{(u32)i, 1.0f}}; std::vector<u32> tri = P.tri; std::vector<Vec2> uv = P.uv;
    for (int lv = 0; lv < P.subdiv; lv++) {
        size_t n = S.size(); std::map<std::pair<u32, u32>, u32> em; struct E { u32 a, b, o0, o1; int c; }; std::vector<E> es; auto edge = [&](u32 a, u32 b, u32 o) { auto k = std::minmax(a, b); auto it = em.find(k); if (it == em.end()) { em[k] = (u32)es.size(); es.push_back({k.first, k.second, o, 0, 1}); return (u32)es.size() - 1; } es[it->second].o1 = o; es[it->second].c++; return it->second; };
        std::vector<u32> te(tri.size()); for (size_t t = 0; t < tri.size(); t += 3) for (int k = 0; k < 3; k++) te[t + (size_t)k] = edge(tri[t + (size_t)k], tri[t + (size_t)(k + 1) % 3], tri[t + (size_t)(k + 2) % 3]);
        std::vector<std::vector<u32>> nb(n), bn(n); for (auto& e : es) { nb[e.a].push_back(e.b); nb[e.b].push_back(e.a); if (e.c == 1) { bn[e.a].push_back(e.b); bn[e.b].push_back(e.a); } }
        std::vector<Row> R(n + es.size()); std::vector<Vec2> U(n + es.size()); auto acc = [&](Row& r, const Row& s, f32 w) { for (auto& p : s) { bool f = false; for (auto& q : r) if (q.first == p.first) { q.second += p.second * w; f = true; break; } if (!f) r.push_back({p.first, p.second * w}); } };
        parallelFor(n, [&](size_t i) { U[i] = uv[i]; if (bn[i].size() == 2) { acc(R[i], S[i], 0.75f); for (u32 k : bn[i]) acc(R[i], S[k], 0.125f); } else if (!bn[i].empty()) R[i] = S[i]; else { f32 k = (f32)nb[i].size(), b = k == 3 ? 3.0f / 16 : 3.0f / (8 * k); acc(R[i], S[i], 1 - k * b); for (u32 q : nb[i]) acc(R[i], S[q], b); } }, 256);
        parallelFor(es.size(), [&](size_t i) { auto& e = es[i]; Row& r = R[n + i]; U[n + i] = (uv[e.a] + uv[e.b]) * 0.5f; if (e.c == 2) { acc(r, S[e.a], 0.375f); acc(r, S[e.b], 0.375f); acc(r, S[e.o0], 0.125f); acc(r, S[e.o1], 0.125f); } else { acc(r, S[e.a], 0.5f); acc(r, S[e.b], 0.5f); } }, 256);
        std::vector<u32> nt; nt.reserve(tri.size() * 4); for (size_t t = 0; t < tri.size(); t += 3) { u32 a = tri[t], b = tri[t + 1], c = tri[t + 2], x = (u32)n + te[t], y = (u32)n + te[t + 1], z = (u32)n + te[t + 2]; for (u32 v : {a, x, z, x, b, y, z, y, c, x, y, z}) nt.push_back(v); }
        S.swap(R); uv.swap(U); tri.swap(nt);
    }
    // 接起來的那一圈 uv 會從頭跳到尾：跨過去的三角形另外複製頂點
    f32 lo = 1e9f, hi = -1e9f; for (auto& u : uv) { lo = mmin(lo, u.x); hi = mmax(hi, u.x); } (void)lo; (void)hi;
    P.so.assign(1, 0); for (auto& r : S) { for (auto& p : r) if (fabsf(p.second) > 1e-5f) { P.si.push_back(p.first); P.sw.push_back(p.second); } P.so.push_back((u32)P.si.size()); }
    Mesh& m = P.out; m.p.assign(S.size(), Vec3()); m.n.assign(S.size(), Vec3(0, 1, 0)); m.uv = uv; m.c.assign(S.size(), 0x00ffffff); m.aux.assign(S.size(), packAux(P.mat)); m.idx = tri; for (size_t i = 0; i < m.p.size(); i++) m.p[i] = Vec3(uv[i].x, uv[i].y, (f32)i * 1e-6f);
}
f32 Cloth::Grid::at(Vec3 p) const {
    Vec3 q = (p - lo) * (1 / h); if (q.x < 0 || q.y < 0 || q.z < 0 || q.x >= n[0] - 1 || q.y >= n[1] - 1 || q.z >= n[2] - 1) return 0.2f;
    int x = (int)q.x, y = (int)q.y, z = (int)q.z; f32 a = q.x - x, b = q.y - y, c = q.z - z; const f32* e = &d[(size_t)(x + n[0] * (y + n[1] * z))]; size_t Y = (size_t)n[0], Z = (size_t)n[0] * (size_t)n[1];
    return mlerp(mlerp(mlerp(e[0], e[1], a), mlerp(e[Y], e[Y + 1], a), b), mlerp(mlerp(e[Z], e[Z + 1], a), mlerp(e[Z + Y], e[Z + Y + 1], a), b), c);
}
void Cloth::finish() {
    size_t n = x.size(); hold.resize(n, 0); holdAt = x;
    if (torso) { tg_.lo = Vec3(-0.30f, 0.76f, -0.28f); tg_.h = 0.010f; tg_.n[0] = 61; tg_.n[1] = 82; tg_.n[2] = 57; tg_.d.resize((size_t)(tg_.n[0] * tg_.n[1] * tg_.n[2])); parallelFor((size_t)tg_.n[2], [&](size_t z) { for (int y = 0; y < tg_.n[1]; y++) for (int X = 0; X < tg_.n[0]; X++) tg_.d[(size_t)(X + tg_.n[0] * (y + tg_.n[1] * (int)z))] = torso(tg_.lo + Vec3((f32)X, (f32)y, (f32)z) * tg_.h); }); }
    { const int H = 6, HS = 4, CS = 12; std::map<std::pair<int, int>, std::vector<Dist>> b[2]; std::map<std::pair<int, int>, std::vector<Strut>> ac, dn; far_.clear();
      for (auto& d : dist) { const int a = row_[d.a], e = row_[d.b], lo = mmin(a, e), k = lo / H; if (mmax(a, e) - lo > 2) far_.push_back(d); else b[k & 1][{piece[d.a], k}].push_back(d); }
      for (auto& d : struts) { if (row_[d.a] == row_[d.b]) ac[{piece[d.a], row_[d.a] / HS}].push_back(d); else dn[{piece[d.a], col_[d.a] / CS}].push_back(d); }      // 橫的只碰同一列、直的只碰同一欄
      for (int z = 0; z < 2; z++) { band_[z].clear(); for (auto& e : b[z]) band_[z].push_back(std::move(e.second)); } across_.clear(); down_.clear(); for (auto& e : ac) across_.push_back(std::move(e.second)); for (auto& e : dn) down_.push_back(std::move(e.second)); }
    // 牽繩：沿著布走到最近釘點的距離
    std::vector<u8> pinned(n, 0); for (auto& p : pins) if (p.k >= 1) { pinned[p.i] = 1; w[p.i] = 0; } for (auto& p : skinPins) { pinned[p.i] = 1; w[p.i] = 0; }
    std::vector<std::vector<std::pair<u32, f32>>> g(n); for (auto& d : dist) { g[d.a].push_back({d.b, d.rest}); g[d.b].push_back({d.a, d.rest}); }
    std::vector<f32> D(n, 1e9f); std::vector<u32> from(n, ~0u); typedef std::pair<f32, u32> Q; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> pq; for (size_t i = 0; i < n; i++) if (pinned[i]) { D[i] = 0; from[i] = (u32)i; pq.push({0, (u32)i}); }
    while (!pq.empty()) { auto [d, i] = pq.top(); pq.pop(); if (d > D[i]) continue; for (auto& e : g[i]) if (d + e.second < D[e.first]) { D[e.first] = d + e.second; from[e.first] = from[i]; pq.push({D[e.first], e.first}); } }
    leash.clear(); for (size_t i = 0; i < n; i++) if (!pinned[i] && from[i] != ~0u) leash.push_back({(u32)i, from[i], D[i] * 1.01f});
    parallelFor(pieces.size(), [&](size_t i) { subdivide(pieces[i]); });
    // 接縫兩邊的細頂點怎麼配對：縫在一起的粗頂點給同一個亂數，加權和相同的就是同一點
    for (auto& P : pieces) { std::vector<Vec3> r(P.vn); std::vector<u8> on(P.vn, 0); for (size_t i = 0; i < P.vn; i++) for (int z = 0; z < 3; z++) r[i][z] = hashf(hash32((u32)i * 3 + (u32)z + 1)); bool any = false;
        for (auto& e : seams) if (e.first >= P.v0 && e.first < P.v0 + P.vn && e.second >= P.v0 && e.second < P.v0 + P.vn) { r[e.second - P.v0] = r[e.first - P.v0]; on[e.first - P.v0] = on[e.second - P.v0] = 1; any = true; }
        if (!any) continue; std::map<std::array<i32, 3>, u32> m; for (u32 f = 0; f + 1 < P.so.size(); f++) { Vec3 s; bool all = true; for (u32 k = P.so[f]; k < P.so[f + 1]; k++) { s += r[P.si[k]] * P.sw[k]; all &= on[P.si[k]] != 0; } if (!all) continue; const auto q = m.insert({{(i32)lrintf(s.x * 20000), (i32)lrintf(s.y * 20000), (i32)lrintf(s.z * 20000)}, f}); if (!q.second) P.weld.push_back({q.first->second, f}); } }
}
namespace {
// 一隊執行緒從頭跑到尾。每一小步有幾十個小迴圈，每個都去叫醒、等待一次，比真正的計算還久。
// 每個執行緒照同樣的次序走過同樣的迴圈（一個迴圈一關），一關切成小段，誰有空誰拿；晚到的發現這一關已經做完就直接跳過，不必全隊等他。
struct Crew {
    static constexpr u32 R = 64; struct alignas(128) Gate { std::atomic<u64> next{0}, done{0}; } g[R];      // 高 32 位元是第幾關，低的是第幾段
    template <class F> void loop(u32& k, size_t cnt, size_t grain, F&& f) {
        const u64 me = (u64)++k << 32, N = (cnt + grain - 1) / grain; if (!N) return; Gate& q = g[k % R];
        for (auto* c : {&q.done, &q.next}) { u64 o = c->load(std::memory_order_acquire); while (o < me && !c->compare_exchange_weak(o, me)) {} }      // 先到的人開門；done 要先歸零
        for (u64 o = q.next.load(std::memory_order_acquire); o < me + N;) { if (!q.next.compare_exchange_weak(o, o + 1)) continue; const size_t a = (size_t)(o - me); f(a * grain, mmin(cnt, (a + 1) * grain)); q.done.fetch_add(1, std::memory_order_acq_rel); o = q.next.load(std::memory_order_acquire); }
        for (int s = 0; q.done.load(std::memory_order_acquire) < me + N; s++) if (s > 2000) std::this_thread::sleep_for(std::chrono::microseconds(40)); else if (s > 1000) std::this_thread::yield();      // 等很久：多半是還沒做完的那個被別的程式擠下去了，睡一下把核心讓給他
    }
    template <class F> void one(u32& k, F&& f) { loop(k, 1, 1, [&](size_t, size_t) { f(); }); }                 // 只要一個人做
    template <class F> static void run(F&& f) { std::vector<std::thread> t; for (int i = 1; i < mmin(threadCount(), 10); i++) t.emplace_back(f); f(); for (auto& e : t) e.join(); }
};
// 一片布的質點放進粗格子，找某個位置附近有誰
struct Cells {
    f32 cs = 1; u32 mask = 0; std::vector<u32> start, id, key; std::vector<Vec3> at; static u32 H(int a, int b, int c) { return (u32)a * 73856093u ^ (u32)b * 19349663u ^ (u32)c * 83492791u; }
    template <class F> void build(const Vec3* x, u32 a, u32 b, f32 size, int bits, F&& keep) {
        cs = size; mask = (1u << bits) - 1; start.assign((size_t)mask + 2, 0); key.resize(b - a); for (u32 i = a; i < b; i++) { key[i - a] = keep(i) ? H((int)floorf(x[i].x / cs), (int)floorf(x[i].y / cs), (int)floorf(x[i].z / cs)) & mask : ~0u; if (key[i - a] != ~0u) start[key[i - a] + 1]++; }
        for (u32 i = 0; i <= mask; i++) start[i + 1] += start[i]; id.resize(start[mask + 1]); at.resize(id.size()); std::vector<u32> w(start.begin(), start.end() - 1); for (u32 i = a; i < b; i++) if (key[i - a] != ~0u) { const u32 k = w[key[i - a]]++; id[k] = i; at[k] = x[i]; }
    }
    template <class F> void each(Vec3 p, F&& f) const {
        const int X = (int)floorf(p.x / cs), Y = (int)floorf(p.y / cs), Z = (int)floorf(p.z / cs); u32 seen[27]; int ns = 0;
        for (int c = -1; c <= 1; c++) for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { const u32 h = H(X + a, Y + b, Z + c) & mask; bool dup = false; for (int k = 0; k < ns; k++) dup |= seen[k] == h; if (dup) continue; seen[ns++] = h; for (u32 k = start[h]; k < start[h + 1]; k++) f(at[k], id[k]); }
    }
};
// 三角形上離 p 最近的點，寫成重心座標（a 佔 1 − v − w）；回傳距離平方
f32 onTri(Vec3 p, Vec3 a, Vec3 b, Vec3 c, f32& v, f32& w) {
    const Vec3 ab = b - a, ac = c - a, ap = p - a, bp = p - b, cp = p - c; const f32 d1 = dot(ab, ap), d2 = dot(ac, ap), d3 = dot(ab, bp), d4 = dot(ac, bp), d5 = dot(ab, cp), d6 = dot(ac, cp); v = w = 0;
    if (d1 <= 0 && d2 <= 0) return len2(ap); if (d3 >= 0 && d4 <= d3) { v = 1; return len2(bp); } if (d6 >= 0 && d5 <= d6) { w = 1; return len2(cp); }
    const f32 vc = d1 * d4 - d3 * d2, vb = d5 * d2 - d1 * d6, va = d3 * d6 - d5 * d4;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) v = d1 / (d1 - d3); else if (vb <= 0 && d2 >= 0 && d6 <= 0) w = d2 / (d2 - d6); else if (va <= 0 && d4 >= d3 && d5 >= d6) { w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); v = 1 - w; } else { const f32 k = 1 / (va + vb + vc); v = vb * k; w = vc * k; }
    return len2(ap - ab * v - ac * w);
}
}  // namespace
void Cloth::simulate(const Skeleton& sk, const World& W, const std::function<void(f32, Pose&)>& poseAt, f32 preroll, const std::function<Vec3(f32)>& origin) {
    const size_t n = x.size(), NP = pieces.size(), BL = 512; fps = W.fps; t0 = W.simT0(); frames = (int)ceilf(W.simSpan() * fps) + 3; org.assign((size_t)frames, Vec3()); q.assign((size_t)frames * n * 3, 0);
    const int pre = (int)lroundf(preroll * fps), total = pre + frames, SL = 2, MX = 40; const u32 NO = ~0u; const f32 dt = 1 / (fps * substeps), idt2 = 1 / (dt * dt), kd = 1 - 0.35f * dt;
    const f32 FAR = 0.05f, BACK = 0.0012f;                                    // 對面的布離多遠以內才管；已經陷進去的，一小步最多推回去多少
    std::vector<Pose> ps((size_t)substeps + 1); std::vector<Vec3> p(n), nr(n), dx(n), sh(n), wnd(n), v(n, (origin(t0 - pre / fps + 0.02f) - origin(t0 - pre / fps)) * 50.0f);      // 一開始就跟著人走，不是停在半空中被撞上
    std::vector<u32> msk(n), npair(n), pairs(n * (size_t)MX); std::vector<f32> flr(n), face(NP, 0); auto xf = [&](const Pose& P, int b, Vec3 a) { return P.w[(size_t)b].pt(a - sk.b[(size_t)b].at); }; const int hb0 = mmax(hipBone, 0);
    // 每個質點旁邊的三角形和質點。縫在一起的兩點共用同一組：法向、最近的三角形都可以跨過縫線
    std::vector<u32> tris, ts(1, 0), ti, vs(1, 0), vi; for (auto& pc : pieces) for (u32 t : pc.tri) tris.push_back(t + (u32)pc.v0);
    { std::vector<std::vector<u32>> a(n); for (size_t t = 0; t < tris.size(); t++) a[tris[t]].push_back((u32)(t / 3 * 3)); for (auto& e : seams) { auto u = a[e.first]; u.insert(u.end(), a[e.second].begin(), a[e.second].end()); a[e.first] = a[e.second] = u; }
      for (size_t i = 0; i < n; i++) { std::vector<u32> b; for (u32 t : a[i]) { ti.push_back(t); for (int e = 0; e < 3; e++) if (const u32 j = tris[t + (u32)e]; j != i && std::find(b.begin(), b.end(), j) == b.end()) b.push_back(j); } vi.insert(vi.end(), b.begin(), b.end()); ts.push_back((u32)ti.size()); vs.push_back((u32)vi.size()); } }
    // 格子上的左、右、上、下（沒有的是 NO；縫起來的邊接到對面去）
    std::vector<std::array<u32, 4>> side(n, {{NO, NO, NO, NO}}); for (auto& pc : pieces) { if (pc.nu < 3) continue; std::vector<u32> at((size_t)(pc.nu * pc.nv), NO); const u32 a = (u32)pc.v0, b = a + (u32)pc.vn; for (u32 i = a; i < b; i++) at[(size_t)(row_[i] * pc.nu + col_[i])] = i;
        for (u32 i = a; i < b; i++) { const u32* c = &at[(size_t)(row_[i] * pc.nu + col_[i])]; if (col_[i]) side[i][0] = c[-1]; if (col_[i] + 1 < pc.nu) side[i][1] = c[1]; if (row_[i]) side[i][2] = c[-pc.nu]; if (row_[i] + 1 < pc.nv) side[i][3] = c[pc.nu]; } }
    for (auto& e : seams) for (size_t d = 0; d < 4; d++) { u32 &a = side[e.first][d], &b = side[e.second][d]; if (a == NO) a = b; else if (b == NO) b = a; }
    // 每一片布最多跟另外兩片比裡外
    struct Slot { int to = -1; f32 sign = 0, w = 0; u32 zone = 0; }; struct Near { u32 v = ~0u, t = ~0u; f32 b = 0, c = 0, h = 0; u8 st = 0, sharp = 0; };      /* st：0 沒有、1 在對的那一邊、2 看著它穿過去了（要推回來）、3 分不清楚（不管它）；sharp：在尖褶旁邊，用三角形自己的法向 */ std::vector<Slot> slot(NP * SL); std::vector<Near> nb(n * SL); std::vector<u8> rel(NP * NP, 0), aim(NP, 0); std::vector<Vec3> y[3] = {std::vector<Vec3>(n), std::vector<Vec3>(n), std::vector<Vec3>(n)};
    for (auto& o : order) { auto add = [&](int a, Slot s) { for (int k = 0; k < SL; k++) if (Slot& e = slot[(size_t)(a * SL + k)]; e.to < 0) { e = s; aim[(size_t)s.to] = 1; return; } LOG("⚠ 布：%s 要比的對象太多，只比前兩片", pieces[(size_t)a].name.c_str()); }; add(o.out, {o.in, 1, o.both ? 0.75f : 1.0f, o.zone}); if (o.both) add(o.in, {o.out, -1, 0.25f, ~1u}); rel[(size_t)o.in * NP + (size_t)o.out] = rel[(size_t)o.out * NP + (size_t)o.in] = 1; }
    // 真的穿過去了沒有，不能只看一個點的正負號（尖褶旁邊會看錯）：每格找一次「哪些邊刺穿了對面的三角形」，把布沿著這些邊切開，切下來的小塊就是跑到錯的那一邊的（bad），整塊一起拉回來
    std::vector<std::pair<u32, u32>> edge; std::vector<size_t> es(1, 0); for (auto& pc : pieces) { std::vector<std::pair<u32, u32>> a; for (size_t t = 0; t < pc.tri.size(); t += 3) for (size_t e = 0; e < 3; e++) a.push_back(std::minmax(pc.tri[t + e] + (u32)pc.v0, pc.tri[t + (e + 1) % 3] + (u32)pc.v0)); for (auto& e : seams) if (e.first >= pc.v0 && e.first < pc.v0 + pc.vn) a.push_back(std::minmax(e.first, e.second)); std::sort(a.begin(), a.end()); a.erase(std::unique(a.begin(), a.end()), a.end()); edge.insert(edge.end(), a.begin(), a.end()); es.push_back(edge.size()); }
    std::vector<u32> tv(1, 0); for (auto& pc : pieces) tv.push_back(tv.back() + (u32)pc.tri.size() / 3); std::vector<Cells> tcell(NP); std::vector<Vec3> mid(tris.size() / 3); std::vector<u8> cut(edge.size() * SL, 0), bad(n * SL, 0);
    std::vector<Cells> cell(NP); Cells all; f32 tm = 0; for (f32 k : thick) tm = mmax(tm, k); const f32 R = (tm + gap) * 0.5f + 0.012f; std::vector<Vec3> xm(n);
    std::vector<int> bi(n, -1); const u32 r0 = belt.rope < 0 ? 0 : (u32)pieces[(size_t)belt.rope].v0; const int rn = belt.rope < 0 ? 0 : (int)pieces[(size_t)belt.rope].vn;
    // 開場先放鬆：裁好的形狀和布自己的長度不會剛好一樣，一放手就全部變成速度。前半秒只准慢慢動，固定點也從擺好的地方慢慢走到定位
    // 質點 i 相對於對面那片布（第 z 個對象）：N 是「它該在的那一邊」，h、h0 是這一小步結束、開始時離多遠
    struct Touch { Vec3 N, on, on0; f32 h = 0, h0 = 0, g = 0; const u32* T = nullptr; f32 k[3]; }; auto touch = [&](size_t i, int z, Touch& c) {
        const Near& e = nb[i * SL + (size_t)z]; if (e.st != 1 && e.st != 2) return false; const Slot& o = slot[(size_t)piece[i] * SL + (size_t)z]; const u32* T = c.T = &tris[e.t]; const f32 a = c.k[0] = 1 - e.b - e.c, b = c.k[1] = e.b, d = c.k[2] = e.c;
        const Vec3 N = e.sharp ? cross(x[T[1]] - x[T[0]], x[T[2]] - x[T[0]]) : nr[T[0]] * a + nr[T[1]] * b + nr[T[2]] * d; const f32 l = len(N); if (l < 1e-9f) return false; c.N = N * (face[(size_t)o.to] * o.sign / l); c.on = p[T[0]] * a + p[T[1]] * b + p[T[2]] * d; c.on0 = x[T[0]] * a + x[T[1]] * b + x[T[2]] * d;
        c.h = dot(p[i] - c.on, c.N); c.h0 = dot(x[i] - c.on0, c.N); c.g = (thick[i] + thick[T[0]]) * 0.5f; return true; };
    auto pull = [&](const Dist& d) { const f32 wa = w[d.a], wb = w[d.b], ws = wa + wb; if (ws == 0) return; const Vec3 g = p[d.b] - p[d.a]; const f32 l = len(g); if (l < 1e-7f) return; const f32 c = (l - d.rest) / ((ws + d.comp * idt2) * l); p[d.a] += g * (c * wa); p[d.b] -= g * (c * wb); };
    // 兩個膠囊之間那片面上離 c 最近的點（兩條直線之間拉的面，輪流投影兩次就夠近了）；回傳離面多遠（負的是陷進去）
    auto web = [&](const Web& h, const std::vector<Vec3>& ca, const std::vector<Vec3>& cb, Vec3 c, Vec3& on, f32& u) {
        const Vec3 a0 = ca[(size_t)h.a], a1 = cb[(size_t)h.a], b0 = ca[(size_t)h.b], b1 = cb[(size_t)h.b]; f32 t = 0; u = 0.5f;
        for (int it = 0; it < 3; it++) { const Vec3 p0 = lerp(a0, b0, u), d = lerp(a1, b1, u) - p0; t = msat(dot(c - p0, d) / mmax(1e-9f, len2(d))); const Vec3 q0 = lerp(a0, a1, t), e = lerp(b0, b1, t) - q0; u = msat(dot(c - q0, e) / mmax(1e-9f, len2(e))); on = q0 + e * u; }
        const ClothCollider &A = caps[(size_t)h.a], &B = caps[(size_t)h.b]; return len(c - on) - h.k * mlerp(mlerp(A.ra, B.ra, u), mlerp(A.rb, B.rb, u), t); };
    const int calm = mmin(pre, (int)(0.5f * fps)) * substeps; std::vector<Vec3> off(pins.size() + skinPins.size()); Vec3 go0;
    Crew C;
    Crew::run([&] { u32 k = 0; std::vector<Vec3> ca(caps.size()), cb(caps.size()); for (int fr = 0; fr < total; fr++) {
        const f32 tf = t0 + (fr - pre) / fps; const size_t f = (size_t)mmax(0, fr - pre);
        if (fr >= pre) {
            // 存下來的順一順：只拿掉一格一格上下跳的細紋（低通 1 − h³，h 是一格一折的成分；四格一折的剩九成，更寬的不動），模擬本身不受影響
            C.one(k, [&] { org[f] = origin(tf); }); C.loop(k, n, BL, [&](size_t a, size_t b) { std::copy(x.begin() + (i64)a, x.begin() + (i64)b, y[0].begin() + (i64)a); });
            for (size_t d = 0; d < 4; d += 2) { for (int e = 0; e < 3; e++) C.loop(k, n, BL, [&](size_t a, size_t b) { const auto& g = y[e]; auto& o = y[e == 1 ? 2 : 1]; for (size_t i = a; i < b; i++) { const u32 l = side[i][d], r = side[i][d + 1]; o[i] = l == NO || r == NO || w[i] == 0 ? Vec3() : (g[i] - (g[l] + g[r]) * 0.5f) * 0.5f; } });
                C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) y[0][i] -= y[1][i]; }); }
            C.one(k, [&] { for (auto& e : seams) y[0][e.first] = y[0][e.second] = (y[0][e.first] + y[0][e.second]) * 0.5f; });
            C.loop(k, n, BL, [&](size_t a, size_t b) { i16* o = &q[f * n * 3]; for (size_t i = a; i < b; i++) for (int z = 0; z < 3; z++) o[i * 3 + (size_t)z] = (i16)mclamp((y[0][i][z] - org[f][z]) * 12000.0f, -32767.0f, 32767.0f); });
        }
        if (fr + 1 == total) break;
        C.loop(k, (size_t)substeps + 1, 1, [&](size_t s, size_t) { poseAt(tf + (f32)s * dt, ps[s]); });
        // 每格問一次：附近有誰、地面多高、風多大、可能碰到哪些膠囊（布一格最多移動幾公分）
        for (size_t e = 0; e < caps.size(); e++) { const Pose& M = ps[(size_t)substeps / 2]; ca[e] = xf(M, caps[e].bone, caps[e].a); cb[e] = xf(M, caps[e].bone, caps[e].b); }
        const Vec3 og = origin(tf); const f32 ref = W.floor(og.x * sc, og.z * sc, og.y * sc) / sc;
        C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) {
            const Vec3 c = x[i]; flr[i] = c.y < ref + 0.45f ? W.floor(c.x * sc, c.z * sc, (c.y + 0.3f) * sc) / sc + 0.010f : -1e9f; wnd[i] = W.windAt(c, tf) * 1.9f; u32 m = 0; for (size_t e = 0; e < caps.size(); e++) { const Vec3 ab = cb[e] - ca[e]; const f32 u = msat(dot(c - ca[e], ab) / len2(ab)); if (len2(c - ca[e] - ab * u) < sq(mlerp(caps[e].ra, caps[e].rb, u) + 0.11f)) m |= 1u << e; } for (size_t e = 0; e < webs.size(); e++) { Vec3 on; f32 u; if (piece[i] != belt.rope && web(webs[e], ca, cb, c, on, u) < 0.11f) m |= 1u << (28 + e); } msk[i] = m;
            bi[i] = -1; if (belt.side.size() && belt.side[i]) { f32 best = 0.06f * 0.06f; for (int e = 0; e < rn; e++) { const f32 d = len2(x[r0 + (u32)e] - c); if (d < best) { best = d; bi[i] = e; } } }
        } });
        C.one(k, [&] { go0 = (origin(tf + 1 / fps) - og) * fps; if (fr) return; for (size_t e = 0; e < pins.size(); e++) off[e] = x[pins[e].i] - xf(ps[0], pins[e].bone, pins[e].at); for (size_t e = 0; e < skinPins.size(); e++) { Vec3 g; for (int z = 0; z < skinPins[e].n; z++) g += xf(ps[0], skinPins[e].bone[z], skinPins[e].at[z]) * skinPins[e].w[z]; off[pins.size() + e] = x[skinPins[e].i] - g; } });
        for (int s = 0; s < substeps; s++) {
            const f32 rest = 1 - ease(mmin(1.0f, (fr * substeps + s) / (f32)mmax(calm, 1))), cap = rest > 0 ? mlerp(9.0f, 0.15f, sqrtf(rest)) : 9.0f;
            const Pose &A = ps[(size_t)s], &B = ps[(size_t)s + 1]; for (size_t e = 0; e < caps.size(); e++) { ca[e] = xf(B, caps[e].bone, caps[e].a); cb[e] = xf(B, caps[e].bone, caps[e].b); }
            if (s % 2 == 0) {
                C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { Vec3 m; for (u32 e = ts[i]; e < ts[i + 1]; e++) { const u32* T = &tris[ti[e]]; m += cross(x[T[1]] - x[T[0]], x[T[2]] - x[T[0]]); } nr[i] = norm(m); } });
                if (!fr && !s) C.one(k, [&] { const Vec3 o = xf(A, hb0, sk.b[(size_t)hb0].at); for (size_t e = 0; e < NP; e++) { f32 m = 0; for (size_t i = pieces[e].v0; i < pieces[e].v0 + pieces[e].vn; i++) m += dot(nr[i], xz(x[i] - o)); face[e] = m < 0 ? -1.0f : 1.0f; } });      // 這一片的法向要不要反過來才是朝外
                // 對面那一片布上最近的三角形。先找最近的質點：一格找四次（腿一格掃過十幾公分，只找一次的話，布會從老遠直接衝過去），中間從上次的地方往旁邊走過去就好
                const bool look = s % 4 == 0; if (look) {
                    C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) xm[i] = x[i] + v[i] * (2 * dt); });
                    C.loop(k, NP + 1, 1, [&](size_t e, size_t) { if (e == NP) all.build(xm.data(), 0, (u32)n, R, 17, [&](u32 i) { return !nocol[i]; }); else if (aim[e]) cell[e].build(x.data(), (u32)pieces[e].v0, (u32)(pieces[e].v0 + pieces[e].vn), FAR, 13, [&](u32 i) { return zone[i] != 0; }); });
                    // 接下來四小步會靠到一起的質點（看相對速度，不是只看現在多遠）
                    C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) {
                        npair[i] = 0; if (nocol[i]) continue; const size_t me = (size_t)piece[i]; u32 cnt = 0; all.each(xm[i], [&](Vec3 y, u32 j) {
                            if (j == i || cnt >= (u32)MX) return; const size_t o = (size_t)piece[j]; const f32 rr = (o == me ? pieces[me].self : (thick[i] + thick[j]) * 0.5f) + 0.003f; Vec3 d = y - xm[i]; if (const f32 l = len2(d); l > rr * rr) { if (l > R * R) return; const Vec3 u = v[j] - v[i]; const f32 uu = len2(u); if (uu < 1e-6f) return; d += u * mclamp(-dot(d, u) / uu, -2 * dt, 2 * dt); if (len2(d) > rr * rr) return; }
                            if (o != me && (rel[me * NP + o] ? zone[i] && zone[j] : (int)o == belt.rope && belt.side.size() && belt.side[i])) return; if (o != me && (int)me == belt.rope && belt.side.size() && belt.side[j]) return; if (o == me && len2(Vec3(pat[i].x - pat[j].x, pat[i].y - pat[j].y, 0)) < sq(pieces[me].self * 1.8f)) return; pairs[i * (size_t)MX + cnt++] = j; }); npair[i] = cnt;
                    } });
                }
                if (!s) {
                    C.loop(k, NP, 1, [&](size_t e, size_t) { if (!aim[e]) return; for (u32 t = tv[e]; t < tv[e + 1]; t++) mid[t] = (x[tris[t * 3]] + x[tris[t * 3 + 1]] + x[tris[t * 3 + 2]]) / 3; tcell[e].build(mid.data(), tv[e], tv[e + 1], 0.024f, 14, [&](u32 t) { return zone[tris[t * 3]] && zone[tris[t * 3 + 1]] && zone[tris[t * 3 + 2]]; }); });
                    C.loop(k, edge.size(), BL, [&](size_t a, size_t b) { for (size_t q = a; q < b; q++) for (size_t z = 0; z < SL; z++) {
                        const u32 i = edge[q].first, j = edge[q].second; const Slot& o = slot[(size_t)piece[i] * SL + z]; u8& hit = cut[q * SL + z]; hit = 0; if (o.to < 0 || !zone[i] || !zone[j]) continue; const Vec3 A = x[i], d = x[j] - A, c = A + d * 0.5f; const f32 far = sq(0.5f * len(d) + 0.0135f);
                        tcell[(size_t)o.to].each(c, [&](Vec3 m, u32 t) { if (hit || len2(m - c) > far) return; const u32* T = &tris[t * 3]; if (!(o.zone >> zone[T[0]] & o.zone >> zone[T[1]] & o.zone >> zone[T[2]] & 1)) return; const Vec3 u = x[T[1]] - x[T[0]], v2 = x[T[2]] - x[T[0]], P = cross(d, v2); const f32 det = dot(u, P); if (fabsf(det) < 1e-14f) return; const Vec3 w0 = A - x[T[0]], Q = cross(w0, u); const f32 g = 1 / det, b1 = dot(w0, P) * g, b2 = dot(d, Q) * g, l = dot(v2, Q) * g; const f32 e = 1e-4f; hit = b1 > -e && b2 > -e && b1 + b2 < 1 + e && l >= 0 && l <= 1; }); } });
                    C.loop(k, NP * SL, 1, [&](size_t e, size_t) {
                        const size_t P = e / SL, z = e % SL, a0 = pieces[P].v0, m = pieces[P].vn; if (slot[e].to < 0) return; for (size_t i = 0; i < m; i++) bad[(a0 + i) * SL + z] = 0; bool any = false; for (size_t q = es[P]; q < es[P + 1]; q++) any |= cut[q * SL + z] != 0; if (!any) return;
                        std::vector<u32> up(m), num(m, 0); for (size_t i = 0; i < m; i++) up[i] = (u32)i; auto top = [&](u32 i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }; for (size_t q = es[P]; q < es[P + 1]; q++) if (!cut[q * SL + z]) { const u32 a = top(edge[q].first - (u32)a0), b = top(edge[q].second - (u32)a0); if (a != b) up[mmax(a, b)] = mmin(a, b); }
                        u32 big = 0; for (size_t i = 0; i < m; i++) if (const u32 t = top((u32)i); ++num[t] > num[big]) big = t; for (size_t i = 0; i < m; i++) bad[(a0 + i) * SL + z] = top((u32)i) != big; });
                }
                C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) for (int z = 0; z < SL; z++) {
                    Near& e = nb[i * SL + (size_t)z]; const Slot& o = slot[(size_t)piece[i] * SL + (size_t)z]; const Vec3 c = x[i]; if (o.to < 0 || nocol[i] || !zone[i] || w[i] == 0) continue; const u8 st0 = e.st; const f32 h0 = e.h; e.t = NO; e.st = 0; if (look) { e.v = NO; f32 b0 = FAR * FAR; cell[(size_t)o.to].each(c, [&](Vec3 y, u32 j) { if (!(o.zone >> zone[j] & 1)) return; const f32 d = len2(y - c); if (d < b0) { b0 = d; e.v = j; } }); } if (e.v == NO) continue; f32 best = len2(x[e.v] - c); for (int it = 0; it < 8; it++) { u32 m = e.v; for (u32 y = vs[e.v]; y < vs[e.v + 1]; y++) if (const f32 d = len2(x[vi[y]] - c); d < best) { best = d; m = vi[y]; } if (m == e.v) break; e.v = m; }
                    if (best > sq(FAR + 0.015f) || !(o.zone >> zone[e.v] & 1)) continue; f32 bd = 1e9f, ba = 0; Vec3 F; for (u32 y = ts[e.v]; y < ts[e.v + 1]; y++) { const u32* T = &tris[ti[y]]; f32 b2, c2; const f32 d = onTri(c, x[T[0]], x[T[1]], x[T[2]], b2, c2); if (d > bd + 1e-9f) continue; const Vec3 f = norm(cross(x[T[1]] - x[T[0]], x[T[2]] - x[T[0]])); const f32 a = fabsf(dot(c - x[T[0]] * (1 - b2 - c2) - x[T[1]] * b2 - x[T[2]] * c2, f)); if (d < bd - 1e-9f || a > ba) bd = mmin(bd, d), ba = a, F = f, e.t = ti[y], e.b = b2, e.c = c2; }      /* 最近的點在稜線上時幾片一樣近：挑正對著它的那一片，裡外才準 */
                    if (e.t == NO) continue; const u32* T = &tris[e.t]; const f32 a2 = 1 - e.b - e.c; const Vec3 d = c - (x[T[0]] * a2 + x[T[1]] * e.b + x[T[2]] * e.c), N = norm(nr[T[0]] * a2 + nr[T[1]] * e.b + nr[T[2]] * e.c); const f32 hn = dot(d, N); if (len2(d) - hn * hn > sq(0.7f * fabsf(hn) + 0.004f) && len2(d) - ba * ba > sq(0.7f * ba + 0.004f)) { e.t = NO; continue; }      // 從布邊旁邊繞過去的不算
                    e.sharp = dot(N, F) < 0.35f; e.h = dot(d, F) * face[(size_t)o.to] * o.sign; const bool near = fabsf(e.h - h0) < 0.012f; e.st = e.h >= 0 ? 1 : !fr && !s ? 2 : (st0 == 1 || st0 == 2) && near ? 2 : 3; if (bad[i * SL + (size_t)z]) e.st = e.h < 0 ? 2 : 3;      // 忽然跳號的是換到尖褶的另一面，不是真的穿過去
                } });
            }
            C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { if (w[i] == 0) { p[i] = x[i]; continue; } bool in = false; for (int z = 0; z < SL; z++) in |= nb[i * SL + (size_t)z].st == 1 && slot[(size_t)piece[i] * SL + (size_t)z].sign < 0; const Vec3 wd = (in ? lerp(wnd[i], go0, 0.7f) : wnd[i]) - v[i]; const f32 dn = dot(wd, nr[i]); v[i] += (Vec3(0, -gravity, 0) + nr[i] * (dn * drag[i]) + wd * (0.10f * drag[i])) * dt; if (hold[i] > 0) v[i] += (xf(A, hb0, holdAt[i]) - x[i]) * (hold[i] * dt); const Vec3 u = rest > 0 ? v[i] - go0 : v[i]; const f32 l = len(u); if (l > cap) v[i] -= u * (1 - cap / l); p[i] = x[i] + v[i] * dt; } });
            C.one(k, [&] { const Vec3* o = off.data(); for (auto& pn : pins) { const Vec3 g = xf(B, pn.bone, pn.at) + *o++ * rest; p[pn.i] = pn.k >= 1 ? g : lerp(p[pn.i], g, pn.k); } for (auto& pn : skinPins) { Vec3 g = *o++ * rest; for (int e = 0; e < pn.n; e++) g += xf(B, pn.bone[e], pn.at[e]) * pn.w[e]; p[pn.i] = g; } });
            for (int it = 0; it < 2; it++) for (int z = 0; z < 2; z++) C.loop(k, band_[z].size(), 1, [&](size_t q, size_t) { const auto& bt = band_[z][q]; const size_t m = bt.size(); for (size_t e = 0; e < m; e++) pull(bt[it ? m - 1 - e : e]); });      // 第二輪倒著解，才不會往同一邊偏
            if (!far_.empty()) C.one(k, [&] { for (auto& d : far_) pull(d); });
            for (auto* st : {&down_, &across_}) C.loop(k, st->size(), 1, [&](size_t q, size_t) { for (const Strut& d : (*st)[q]) { const f32 wa = w[d.a], wb = w[d.b], ws = wa + wb; const Vec3 g = p[d.b] - p[d.a]; const f32 l2 = len2(g); if (ws == 0 || l2 >= d.min * d.min || l2 < 1e-10f) continue; const f32 l = sqrtf(l2), c = 0.5f * (l - d.min) / (ws * l); p[d.a] += g * (c * wa); p[d.b] -= g * (c * wb); } });
            C.loop(k, leash.size(), BL, [&](size_t a, size_t b) { for (size_t e = a; e < b; e++) { const Leash& h = leash[e]; const Vec3 d = p[h.i] - p[h.to]; const f32 l = len(d); if (l > h.d) p[h.i] = p[h.to] + d * (h.d / l); } });
            // 布和布：每個質點只改自己（讀舊位置），平行也有確定的結果。這一小步才靠近的馬上擋住；本來就陷著的慢慢推回去，而且不算進速度（sh），不然每次修正都是踢它一腳
            const Vec3 hip = xf(B, belt.hip, sk.b[(size_t)belt.hip].at);
            C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) {
                dx[i] = sh[i] = Vec3(); if (w[i] == 0) continue; const Vec3 mv = p[i] - x[i];
                { Vec3 m, m0; int c = 0; for (u32 e = 0; e < npair[i]; e++) { const u32 j = pairs[i * (size_t)MX + e]; const Vec3 d = p[i] - p[j]; const f32 l2 = len2(d), r = piece[i] == piece[j] ? pieces[(size_t)piece[i]].self : (thick[i] + thick[j]) * 0.5f; if (l2 >= r * r || l2 < 1e-12f) continue; const f32 l = sqrtf(l2), late = mclamp(r - len(x[i] - x[j]), 0.0f, r - l), back = mmin(late, BACK), g = w[j] == 0 ? 1.0f : 0.5f; m += d * ((r - l - late + back) / l * g); m0 += d * (back / l * g); m += ((p[j] - x[j]) - mv) * 0.04f; c++; } if (c) { const f32 g = 1.0f / mmax(1.0f, c * 0.6f); dx[i] = m * g; sh[i] = m0 * g; } }
                auto part = [&](Vec3 N, f32 h, f32 h0, f32 g, Vec3 to, f32 kw) { const f32 late = mclamp(g - h0, 0.0f, g - h), back = mmin(late, BACK), go = g - h - late + back; dx[i] += N * (go * kw); sh[i] += N * (back * kw); Vec3 r = to - mv; r -= N * dot(r, N); const f32 l = len(r); if (l > 1e-7f) dx[i] += r * (kw * mmin(1.0f, friction * (go - back) / l + 0.01f)); };
                Touch c; for (int z = 0; z < SL; z++) if (touch(i, z, c) && c.h < c.g) part(c.N, c.h, c.h0, c.g, c.on - c.on0, slot[(size_t)piece[i] * SL + (size_t)z].w);
                if (bi[i] >= 0) { Vec3 on, on0; f32 bd = 1e9f; for (int e = mmax(0, bi[i] - 1); e < mmin(rn - 1, bi[i] + 1); e++) { const Vec3 a2 = p[r0 + (u32)e], u = p[r0 + (u32)e + 1] - a2; const f32 y = msat(dot(p[i] - a2, u) / mmax(1e-9f, len2(u))); const Vec3 q2 = a2 + u * y; if (const f32 d = len2(p[i] - q2); d < bd) { bd = d; on = q2; on0 = lerp(x[r0 + (u32)e], x[r0 + (u32)e + 1], y); } }
                    if (bd < 1) { const Vec3 N = norm(xz(on - hip)) * (f32)belt.side[i], d = p[i] - on; const f32 h = dot(d, N), l2 = len2(d) - h * h; if (l2 < sq(belt.half)) { const f32 g = belt.thick * sqrtf(1 - l2 / sq(belt.half)); if (h < g) part(N, h, dot(x[i] - on0, N), g, on - on0, 0.7f); } } }
            } });
            // 身體和地面
            C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) {
                if (w[i] == 0) continue; Vec3 c = p[i] + dx[i]; const Vec3 pv = x[i] += sh[i];
                auto hit = [&](Vec3 nrm, f32 depth, int bone) { c += nrm * depth; const Xf &wa = A.w[(size_t)bone], &wb = B.w[(size_t)bone]; const Vec3 r = c - wb.pt(wa.inv(pv)), tg = r - nrm * dot(r, nrm); const f32 tl = len(tg); if (tl > 1e-7f) c -= tg * mmin(1.0f, friction * mmax(depth, 0.0004f) / tl); };
                for (size_t e = 0; e < webs.size(); e++) if (msk[i] >> (28 + e) & 1) { Vec3 on; f32 u; const f32 d = web(webs[e], ca, cb, c, on, u) - thick[i] * 0.3f; const Vec3 r = c - on; const f32 l = len(r); if (d < 0 && l > 1e-6f) hit(r * (1 / l), -d, caps[(size_t)(u < 0.5f ? webs[e].a : webs[e].b)].bone); }
                for (u32 m = msk[i] & 0x0fffffffu; m; m &= m - 1) { const size_t e = (size_t)__builtin_ctz(m); const Vec3 ab = cb[e] - ca[e]; const f32 u = msat(dot(c - ca[e], ab) / len2(ab)), r = mlerp(caps[e].ra, caps[e].rb, u) + thick[i] * 0.3f; const Vec3 d = c - ca[e] - ab * u; const f32 l2 = len2(d); if (l2 < r * r && l2 > 1e-12f) { const f32 l = sqrtf(l2); hit(d * (1 / l), r - l, caps[e].bone); } }
                if (torso && (len2(c - B.w[(size_t)spine.bone[0]].p) < sq(0.55f) || len2(c - B.w[(size_t)spine.bone[3]].p) < sq(0.50f))) {
                    Vec3 L[4], l; f32 sw[4]; for (int e = 0; e < 4; e++) L[e] = B.w[(size_t)spine.bone[e]].inv(c) + sk.b[(size_t)spine.bone[e]].at; l = L[1]; for (int e = 0; e < 2; e++) { spine.at(l.y, sw); l = L[0] * sw[0] + L[1] * sw[1] + L[2] * sw[2] + L[3] * sw[3]; }
                    const f32 d = tg_.at(l) - torsoOff[i]; if (d < 0) { const f32 e = 0.006f; const Vec3 g(tg_.at(l + Vec3(e, 0, 0)) - tg_.at(l - Vec3(e, 0, 0)), tg_.at(l + Vec3(0, e, 0)) - tg_.at(l - Vec3(0, e, 0)), tg_.at(l + Vec3(0, 0, e)) - tg_.at(l - Vec3(0, 0, e))); Vec3 dir; int mx = 0; for (int y = 0; y < 4; y++) { dir += B.w[(size_t)spine.bone[y]].dir(g) * sw[y]; if (sw[y] > sw[mx]) mx = y; } hit(norm(dir), -d, spine.bone[mx]); }
                }
                if (c.y < flr[i]) { c.y = flr[i]; c.x = mlerp(c.x, pv.x, 0.3f); c.z = mlerp(c.z, pv.z, 0.3f); }
                p[i] = c;
            } });
            // 身體剛把裡面那一層頂出來：外層跟著讓，由裡到外一片一片做。這一小步結束時不會比開始時陷得更深
            for (size_t e = 0; e < NP; e++) {
                bool any = false; for (int z = 0; z < SL; z++) any |= slot[e * SL + (size_t)z].to >= 0 && slot[e * SL + (size_t)z].sign > 0; if (!any) continue; const size_t a0 = pieces[e].v0;
                C.loop(k, pieces[e].vn, BL, [&](size_t a, size_t b) { Touch c; for (size_t i = a0 + a; i < a0 + b; i++) { dx[i] = Vec3(); if (w[i] == 0) continue; for (int z = 0; z < SL; z++) if (slot[e * SL + (size_t)z].sign > 0 && touch(i, z, c)) if (const f32 d = mmin(c.g * 0.6f, c.h0) - c.h; d > 0) { p[i] += c.N * d; } } });
                C.one(k, [&] { Touch c; for (size_t o = 0; o < NP; o++) for (int z = 0; z < SL; z++) if (const Slot& s2 = slot[o * SL + (size_t)z]; s2.to == (int)e && s2.sign < 0) for (size_t i = pieces[o].v0; i < pieces[o].v0 + pieces[o].vn; i++) if (touch(i, z, c)) if (const f32 d = mmin(c.g * 0.6f, c.h0) - c.h; d > 0) { const f32 s3 = d / (sq(c.k[0]) + sq(c.k[1]) + sq(c.k[2])); for (int y = 0; y < 3; y++) if (const f32 l = s3 * c.k[y]; w[c.T[y]] > 0 && l * l > len2(dx[c.T[y]])) dx[c.T[y]] = c.N * -l; } });
                C.loop(k, pieces[e].vn, BL, [&](size_t a, size_t b) { for (size_t i = a0 + a; i < a0 + b; i++) p[i] += dx[i]; });
            }
            C.loop(k, n, BL, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { v[i] = (p[i] - x[i]) * (kd / dt); x[i] = p[i]; } });
        }
    } });
}
bool Cloth::save(const std::string& path) const { std::string s; s.append((const char*)org.data(), org.size() * sizeof(Vec3)); s.append((const char*)q.data(), q.size() * 2); return writeFile(path, s); }
bool Cloth::load(const std::string& path, const World& w) { std::string s; if (!readFile(path, s)) return false; fps = w.fps; t0 = w.simT0(); frames = (int)ceilf(w.simSpan() * fps) + 3; size_t a = (size_t)frames * sizeof(Vec3), b = (size_t)frames * x.size() * 6; if (s.size() != a + b) return false; org.resize((size_t)frames); q.resize(b / 2); memcpy(org.data(), s.data(), a); memcpy(q.data(), s.data() + a, b); return true; }
void Cloth::sample(f32 t, std::vector<Vec3>& o) const {
    size_t n = x.size(); o.resize(n); f32 u = mclamp((t - t0) * fps, 0.0f, (f32)(frames - 1)); int i = mmin((int)u, frames - 2); f32 f = u - i; int a[4] = {mmax(i - 1, 0), i, i + 1, mmin(i + 2, frames - 1)}; f32 k[4] = {-0.5f * f * f * f + f * f - 0.5f * f, 1.5f * f * f * f - 2.5f * f * f + 1, -1.5f * f * f * f + 2 * f * f + 0.5f * f, 0.5f * f * f * f - 0.5f * f * f};
    Vec3 og; for (int z = 0; z < 4; z++) og += org[(size_t)a[z]] * k[z];
    parallelFor((n + 2047) / 2048, [&](size_t b) { for (size_t v = b * 2048; v < mmin(n, (b + 1) * 2048); v++) { Vec3 s; for (int z = 0; z < 4; z++) { const i16* e = &q[((size_t)a[z] * n + v) * 3]; s += Vec3(e[0], e[1], e[2]) * k[z]; } o[v] = og + s * (1 / 12000.0f); } });
}
void Cloth::write(const ClothPiece& P, const std::vector<Vec3>& pts, SkinOut o) const {
    // o 指向顯示卡的上傳區：只能寫、不要讀（那裡讀回來慢上百倍），所以位置先放在自己的記憶體算完法向再寫出去
    static thread_local std::vector<Vec3> tp, tn; size_t n = P.out.p.size(); tp.resize(n); tn.assign(n, Vec3()); Vec3 *q = tp.data(), *np = tn.data(); const Vec3* src = &pts[P.v0];
    parallelFor((n + 4095) / 4096, [&](size_t b) { for (size_t i = b * 4096; i < mmin(n, (b + 1) * 4096); i++) { Vec3 s; for (u32 k = P.so[i]; k < P.so[i + 1]; k++) s += src[P.si[k]] * P.sw[k]; q[i] = s; } });
    const auto& ix = P.out.idx; for (size_t t = 0; t < ix.size(); t += 3) { Vec3 a = q[ix[t]], b = q[ix[t + 1]], c = q[ix[t + 2]], m = cross(b - a, c - a); np[ix[t]] += m; np[ix[t + 1]] += m; np[ix[t + 2]] += m; }
    for (auto& e : P.weld) np[e.first] = np[e.second] = np[e.first] + np[e.second];
    parallelFor((n + 4095) / 4096, [&](size_t b) { for (size_t i = b * 4096; i < mmin(n, (b + 1) * 4096); i++) { o.p[i] = q[i]; o.a[i] = {packSnorm2(octEnc(norm(np[i]))), P.out.c[i], packHalf2(P.out.uv[i]), P.out.aux[i]}; } });
}
}  // namespace i2m
