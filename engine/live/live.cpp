#include "live.h"

#include <numeric>

namespace i2m {

// ───────────────────────────── 分叢 ─────────────────────────────
static u32 spread3(u32 x) { x &= 1023; x = (x | x << 16) & 0x30000ff; x = (x | x << 8) & 0x300f00f; x = (x | x << 4) & 0x30c30c3; x = (x | x << 2) & 0x9249249; return x; }
static u32 morton(Vec3 p, const Box3& b) { const Vec3 q = (p - b.lo) / vmax(b.hi - b.lo, Vec3(1e-6f)) * 1023.0f; return spread3((u32)mclamp(q.x, 0.0f, 1023.0f)) | spread3((u32)mclamp(q.y, 0.0f, 1023.0f)) << 1 | spread3((u32)mclamp(q.z, 0.0f, 1023.0f)) << 2; }
static u32 pos0(Vec3 p, Vec3 o, u32& z) { const Vec3 q = (p - o) * (1 / LIVE_STEP); auto s = [](f32 x) { return (u32)(u16)(i16)mclamp(floorf(x + 0.5f), -32767.0f, 32767.0f); }; z = s(q.z); return s(q.x) | s(q.y) << 16; }
static u32 log8(f32 x, f32 lo, f32 per) { return (u32)mclamp(floorf(log2f(mmax(x, lo) / lo) * per + 0.5f), 0.0f, 255.0f); }
static u32 log16(f32 x, f32 lo, f32 per) { return (u32)mclamp(floorf(log2f(mmax(x, lo) / lo) * per + 0.5f), 0.0f, 65535.0f); }
static u32 snorm2(Vec3 n) { const Vec2 e = octEnc(n); auto q = [](f32 x) { return (u32)(u16)(i16)floorf(mclamp(x, -1.0f, 1.0f) * 32767 + 0.5f); }; return q(e.x) | q(e.y) << 16; }
static u32 quat32(Quat q) {                                                   // 最大的那個不存：2＋10＋10＋10
    const f32 v[4] = {q.x, q.y, q.z, q.w}; int k = 0; for (int i = 1; i < 4; i++) if (fabsf(v[i]) > fabsf(v[k])) k = i;
    const f32 s = v[k] < 0 ? -1.0f : 1.0f; u32 o = (u32)k, at = 2; for (int i = 0; i < 4; i++) if (i != k) { o |= (u32)mclamp(floorf(v[i] * s * 1.41421356f * 511 + 512.5f), 0.0f, 1023.0f) << at; at += 10; } return o;
}
// 分層：先照空間排成一條線，再用「位元倒過來」的順序抽，任何一段開頭都均勻散在整株上。最粗的一層抽四分之一的四分之一…，剩下的留給下一層。
// 回傳每一層的編號（0 最細），層裡照空間順序切成一叢一叢；叢裡照抽到的先後排，少畫幾筆時就是均勻地少
template <class R> static std::vector<std::vector<std::vector<u32>>> layers(const std::vector<R>& v, const Box3& b) {
    const u32 N = (u32)v.size(); std::vector<std::vector<std::vector<u32>>> out; if (!N) return out;
    std::vector<std::pair<u32, u32>> k(N); for (u32 i = 0; i < N; i++) k[i] = {morton(v[i].p, b), i}; std::sort(k.begin(), k.end());
    int bits = 0; while ((1u << bits) < N) bits++;
    std::vector<u32> seq; seq.reserve(N); for (u32 i = 0; i < (1u << bits); i++) { u32 r = 0; for (int q = 0; q < bits; q++) r |= ((i >> q) & 1) << (bits - 1 - q); if (r < N) seq.push_back(r); }      // 第幾個抽到 → 在線上的位置
    int C = 1; while (C < 12 && (N >> (2 * (C - 1))) > LIVE_PACK) C++;
    out.resize((size_t)C);
    for (int c = 0; c < C; c++) {
        const u32 hi = N >> (2 * c), lo = c == C - 1 ? 0 : N >> (2 * (c + 1)), n = hi - lo; std::vector<std::pair<u32, u32>> q; for (u32 i = lo; i < hi; i++) q.push_back({seq[i], i}); std::sort(q.begin(), q.end());
        const u32 m = (n + LIVE_PACK - 1) / LIVE_PACK; for (u32 j = 0; j < m; j++) { std::vector<u32> g; for (u32 i = (u32)((u64)n * j / m); i < (u32)((u64)n * (j + 1) / m); i++) g.push_back(q[i].second); std::sort(g.begin(), g.end()); for (u32& x : g) x = k[seq[x]].second; out[(size_t)c].push_back(g); }
    }
    return out;
}
// 葉子之間互相遮多少：把葉子的面積攤進格子，沿 14 個方向一路走過去看剩多少光。只留「比周圍四十公分的空間暗多少」，更大範圍的明暗由烘好的光點負責
LeafShade::LeafShade(const std::vector<LeafRec>& L, const Box3& bb) {
    if (L.size() < 40) return; std::vector<Vec4> p; p.reserve(L.size()); for (auto& l : L) { const Vec3 q = l.p + rot(l.q, Vec3(0, l.L * 0.5f, 0)); p.push_back(Vec4(q.x, q.y, q.z, l.L * l.W * 0.3f)); } cast(p, bb, 0.06f, 150000, 0.4f, 1e-3f);      // 投影面積：葉形約佔方框六成、方向平均再打對折
}
void LeafShade::cast(const std::vector<Vec4>& P, const Box3& bb, f32 least, f32 most, f32 far, f32 dark) {
    const f32 pad = far + 0.1f; lo = bb.lo - Vec3(pad); const Vec3 e = bb.hi - bb.lo + Vec3(2 * pad); cell = mmax(least, cbrtf(e.x * e.y * e.z / most)); for (int i = 0; i < 3; i++) n[i] = (int)ceilf(e[i] / cell) + 1;
    std::vector<f32> a((size_t)n[0] * n[1] * n[2], 0); for (auto& l : P) { int k[3]; at(l.xyz(), k); a[id(k[0], k[1], k[2])] += l.w; } fall(a, mmax(1, (int)(far / cell)), dark);
}
void LeafShade::fall(const std::vector<f32>& a, int R, f32 dark) {
    const size_t N = a.size(); std::vector<f32> s(N, 0), T(N), E[2]; f32 ws = 0;
    const f32 st[2] = {cell, cell * 1.7320508f}; for (int k = 0; k < 2; k++) { E[k].resize(N); for (size_t i = 0; i < N; i++) E[k][i] = a[i] > 0 ? expf(-a[i] / (cell * cell * cell) * st[k] * 0.5f) : 1; }      // 走半格剩多少光
    for (int d = 0; d < 27; d++) {
        const int dx = d % 3 - 1, dy = (d / 3) % 3 - 1, dz = d / 9 - 1, m = abs(dx) + abs(dy) + abs(dz); if (m == 0 || m == 2) continue;      // 面 6 個、角 8 個
        const f32 w = mmax(0.25f, 0.55f + 0.6f * dy / sqrtf((f32)m)); ws += w; const std::vector<f32>& H = E[m == 3];
        for (int kz = 0; kz < n[2]; kz++) for (int ky = 0; ky < n[1]; ky++) for (int kx = 0; kx < n[0]; kx++) {      // 從光來的那一側往裡走
            const int x = dx > 0 ? n[0] - 1 - kx : kx, y = dy > 0 ? n[1] - 1 - ky : ky, z = dz > 0 ? n[2] - 1 - kz : kz, X = x + dx, Y = y + dy, Z = z + dz; const size_t i = id(x, y, z); const bool in = X >= 0 && Y >= 0 && Z >= 0 && X < n[0] && Y < n[1] && Z < n[2];
            f32 t = 1; if (in) { const size_t j = id(X, Y, Z); t = T[j] * H[j]; } t *= H[i]; T[i] = t; s[i] += w * t;      // T：到格子中心剩多少
        }
    }
    for (f32& x : s) x /= ws;
    if (R == 0) { v = std::move(s); return; } std::vector<f32> q = s; for (int ax = 0; ax < 3; ax++) blur(q, ax, R); v.resize(N); for (size_t i = 0; i < N; i++) v[i] = s[i] / mmax(dark, q[i]);
}
f32 LeafShade::get(Vec3 p) const {
    if (v.empty()) return 1;
    const Vec3 q = (p - lo) / cell; const int x = mclamp((int)q.x, 0, n[0] - 2), y = mclamp((int)q.y, 0, n[1] - 2), z = mclamp((int)q.z, 0, n[2] - 2); const f32 fx = msat(q.x - x), fy = msat(q.y - y), fz = msat(q.z - z); const size_t i = id(x, y, z), J = (size_t)n[0], K = (size_t)n[0] * n[1];
    auto r = [&](size_t k) { return mlerp(mlerp(v[k], v[k + 1], fx), mlerp(v[k + J], v[k + J + 1], fx), fy); }; return mlerp(r(i), r(i + K), fz);
}
void LeafShade::blur(std::vector<f32>& a, int ax, int R) const {                     // 前後各 R 格的平均；格子外面是空的（一樣亮）
    const int st[3] = {1, n[0], n[0] * n[1]}, L = n[ax], A = ax == 0 ? 1 : 0, B = ax == 2 ? 1 : 2; std::vector<f32> t((size_t)L); const f32 k1 = 1.0f / (f32)(2 * R + 1);
    for (int j = 0; j < n[B]; j++) for (int i = 0; i < n[A]; i++) { const size_t o = (size_t)i * st[A] + (size_t)j * st[B]; auto g = [&](int k) { return k < 0 || k >= L ? 1.0f : a[o + (size_t)k * st[ax]]; }; f32 s = 0; for (int k = -R; k <= R; k++) s += g(k); for (int k = 0; k < L; k++) { t[(size_t)k] = s * k1; s += g(k + R + 1) - g(k - R); } for (int k = 0; k < L; k++) a[o + (size_t)k * st[ax]] = t[(size_t)k]; }
}
// 莖的中心線少留幾點：拿掉之後差不到 tol 的點
static void thin(const StemRec& s, f32 tol, std::vector<u32>& keep) {
    keep.clear(); const u32 n = (u32)s.p.size(); if (tol <= 0) { for (u32 i = 0; i < n; i++) keep.push_back(i); return; }
    std::vector<u8> on(n, 0); on[0] = on[n - 1] = 1; std::vector<std::pair<u32, u32>> st{{0, n - 1}};
    while (!st.empty()) { auto [a, b] = st.back(); st.pop_back(); f32 best = tol; u32 at = 0; const Vec3 d = s.p[b] - s.p[a]; const f32 l2 = len2(d); for (u32 i = a + 1; i < b; i++) { const f32 t = l2 > 0 ? msat(dot(s.p[i] - s.p[a], d) / l2) : 0, e = dist(s.p[i], s.p[a] + d * t) + fabsf(s.r[i] - mlerp(s.r[a], s.r[b], t)) * 2; if (e > best) { best = e; at = i; } } if (at) { on[at] = 1; st.push_back({a, at}); st.push_back({at, b}); } }
    for (u32 i = 0; i < n; i++) if (on[i]) keep.push_back(i);
}
// 一叢要少畫幾片、放大幾倍，是照整叢的平均大小算的。大小差太多的（六公釐的花瓣旁邊有六公分的葉子）另外一叢，不然遠看時花瓣放大九倍，葉子也跟著變成半公尺的三角形
static void bySize(std::vector<std::vector<u32>>& C, const std::vector<LeafRec>& L) {
    for (size_t i = 0, n = C.size(); i < n; i++) {
        f64 s = 0; for (u32 k : C[i]) s += L[k].L; const f32 top = (f32)(s / (f64)C[i].size()) * 3; const auto at = std::stable_partition(C[i].begin(), C[i].end(), [&](u32 k) { return L[k].L <= top; });
        if (at != C[i].end()) { std::vector<u32> big(at, C[i].end()); C[i].erase(at, C[i].end()); C.push_back(std::move(big)); }
    }
}
static void ball(LiveCluster& c, const Box3& b, f32 more = 0) {               // 外接球和外接盒；more：葉子多寬、莖多粗，四周多留一點
    c.c = c.o = b.center(); c.r = len(b.hi - b.lo) * 0.5f + more; const Vec3 h = ((b.hi - b.lo) * 0.5f + Vec3(more)) * (255 / mmax(c.r, 1e-9f)); auto q = [](f32 x) { return (u32)mclamp(ceilf(x), 0.0f, 255.0f); }; c.box = q(h.x) | q(h.y) << 8 | q(h.z) << 16;
}
static Vec3 halfOf(const LiveCluster& c) { return Vec3((f32)(c.box & 255), (f32)(c.box >> 8 & 255), (f32)(c.box >> 16 & 255)) * (c.r / 255); }

u32 LiveScene::add(const Foliage& f, const Mesh* solid, const std::vector<u8>& solidLimb, f32 flat, const std::vector<u32>& matKind, const std::vector<u32>& group, const std::vector<Vec4>& limbs, u32 matBase, f32 back) {
    LiveModel M; Box3 bb; for (auto& l : f.leaf) bb.add(l.p); for (auto& l : f.blade) bb.add(l.p); for (auto& l : f.fuzz) bb.add(l.p); for (auto& s : f.stem) for (auto& p : s.p) bb.add(p);
    M.mat = matBase; M.style = (u32)style.size() / 8; M.limb = (u32)limb.size(); limb.insert(limb.end(), limbs.begin(), limbs.end()); if (limbs.size() > 1) M.wind = 2; const size_t cl0 = cl.size(); for (auto& l : limbs) M.bend = mmax(M.bend, l.w);
    // 葉子：三種拓撲各自分層。樣式（形狀、材質、寬長比、摺）種類不多，放在另一張表
    std::vector<LeafRec> G[3]; for (auto& l : f.leaf) G[l.shape == 1 ? 1 : l.shape == 4 ? 2 : 0].push_back(l); const LeafShade sh(f.leaf, bb); std::vector<u32> keys;
    for (int g = 0; g < 3; g++) {
        auto Ls = layers(G[g], bb); for (auto& C : Ls) bySize(C, G[g]); M.classes[g] = (u8)Ls.size();
        for (size_t c = 0; c < Ls.size(); c++) { M.at[g][c] = (u32)cl.size(); for (auto& ids : Ls[c]) {
            LiveCluster q; q.kind = (u8)g; q.cls = (u8)c; q.first[0] = (u32)leaf.size(); q.n[0] = (u16)ids.size(); Box3 b; f64 sl = 0; for (u32 i : ids) { const LeafRec& l = G[g][i]; b.add(l.p); b.add(l.p + rot(l.q, Vec3(0, l.L, 0))); sl += l.L; } q.size = (f32)(sl / (f64)ids.size()); ball(q, b, q.size * 0.3f);
            for (u32 i : ids) {
                const LeafRec& l = G[g][i]; const f32 as = l.W / l.L; const u32 fo = l.shape == 4 ? (u32)l.fold : (u32)mclamp(l.fold * 8 + 0.5f, 0.0f, 7.0f), key = l.shape | (u32)l.flat << 3 | (u32)l.mat << 4 | fo << 12 | (u32)mclamp(as * 20 + 0.5f, 0.0f, 63.0f) << 16 | (l.lit ? 1u : 0u) << 22;
                u32 s = 0; while (s < keys.size() && keys[s] != key) s++; if (s == keys.size()) { if (s < 64) { keys.push_back(key); const f32 v[8] = {(f32)l.shape, (f32)(matBase + l.mat), as, l.shape == 4 ? 0.1f : l.fold, (f32)l.flat, l.lit ? 1.0f : 0.0f, matKind[l.mat] == 5 ? 1.0f : 0.0f, back}; style.insert(style.end(), v, v + 8); } else s = 63; }
                LiveRec r; u32 z; r.w[0] = pos0(l.p, q.o, z); r.w[1] = z | log8(l.L, 0.002f, 28) << 16 | (u32)l.rnd << 24; r.w[2] = quat32(l.q); const u32 ao = l.lit ? l.lit : (u32)mclamp(sh.get(l.p + rot(l.q, Vec3(0, l.L * 0.5f, 0))) * 15.5f + 0.5f, 0.0f, 31.0f);
                r.w[3] = (u32)(l.tint >> 3) | (u32)(l.dry >> 5) << 5 | (u32)mclamp((l.curl + 1) * 15.5f + 0.5f, 0.0f, 31.0f) << 8 | s << 13 | (u32)l.limb << 19 | ao << 25; leaf.push_back(r);
            }
            cl.push_back(q);
        } }
        M.at[g][Ls.size()] = (u32)cl.size();
    }
    {   // 莖：粗的一叢、細的一叢（遠看時整叢細的不畫），叢裡靠在一起；每一叢有三種精細度的走線
        std::vector<std::vector<u32>> C(13); std::vector<StemRec> S; for (auto& s : f.stem) for (size_t a = 0; a + 1 < s.p.size(); a += LIVE_PACK - 1) { StemRec q = s; const size_t e = mmin(s.p.size(), a + LIVE_PACK); q.p.assign(s.p.begin() + (long)a, s.p.begin() + (long)e); q.r.assign(s.r.begin() + (long)a, s.r.begin() + (long)e); S.push_back(q); }
        for (u32 i = 0; i < S.size(); i++) C[(size_t)mclamp((int)(log2f(0.08f / mmax(S[i].r[0], 1e-5f)) * 1.5f), 0, 12)].push_back(i);
        int nc = 0; for (auto& c : C) if (!c.empty()) {
            std::sort(c.begin(), c.end(), [&](u32 a, u32 b) { const u32 x = morton((S[a].p[0] + S[a].p.back()) * 0.5f, bb), y = morton((S[b].p[0] + S[b].p.back()) * 0.5f, bb); return x != y ? x < y : a < b; }); M.at[LK_STEM][nc] = (u32)cl.size();
            for (size_t i = 0; i < c.size();) {
                size_t e = i, n = 0; while (e < c.size() && n + S[c[e]].p.size() <= LIVE_PACK) n += S[c[e++]].p.size();
                LiveCluster q; q.kind = LK_STEM; q.cls = (u8)nc; Box3 b; f64 sr = 0; for (size_t j = i; j < e; j++) { for (auto& p : S[c[j]].p) b.add(p); for (f32 r : S[c[j]].r) sr += r; q.size = mmax(q.size, S[c[j]].r[0]); } q.h = (f32)(sr / (f64)n); ball(q, b, q.size); std::vector<u32> keep;
                { const std::vector<u32> t(c.begin() + (long)i, c.begin() + (long)e); int bits = 0; while ((1u << bits) < t.size()) bits++; size_t o = i; for (u32 k = 0; k < 1u << bits; k++) { u32 r = 0; for (int b2 = 0; b2 < bits; b2++) r |= (k >> b2 & 1) << (bits - 1 - b2); if (r < t.size()) c[o++] = t[r]; } }      // 和葉子一樣換個先後：少畫幾根的時候均勻地少
                for (int l = 0; l < 3; l++) { q.first[l] = (u32)stem.size(); for (size_t j = i; j < e; j++) { const StemRec& s = S[c[j]]; thin(s, l == 0 ? 0.0f : l == 1 ? 0.006f : 0.025f, keep); for (u32 k : keep) { LiveRec r; u32 z; r.w[0] = pos0(s.p[k], q.o, z); r.w[1] = z | log16(s.r[k], 0.0002f, 6400) << 16; const bool leafy = s.v >= 0; r.w[2] = (s.col & 0xffffffu) | (leafy ? (s.aux >> 25) << 1 | (matKind[s.aux & 255] == 5 ? 1u : 0u) : (u32)mclamp(sh.get(s.p[k]) * 128 + 0.5f, 0.0f, 255.0f)) << 24; r.w[3] = (s.aux & 255) | (leafy ? (u32)(msat(s.v) * 255 + 0.5f) : s.aux >> 8 & 255) << 8 | (s.v < 0 ? 0u : 1u) << 16 | (k + 1 == s.p.size() ? 1u : 0u) << 17 | (u32)s.limb << 18 | (s.aux >> 16 & 255) << 24; stem.push_back(r); } } q.n[l] = (u16)(stem.size() - q.first[l]); }
                cl.push_back(q); i = e;
            }
            nc++;
        }
        M.classes[LK_STEM] = (u8)nc; M.at[LK_STEM][nc] = (u32)cl.size();
    }
    {   auto Ls = layers(f.blade, bb); M.classes[LK_BLADE] = (u8)Ls.size();
        for (size_t c = 0; c < Ls.size(); c++) { M.at[LK_BLADE][c] = (u32)cl.size(); for (auto& ids : Ls[c]) {
            LiveCluster q; q.kind = LK_BLADE; q.cls = (u8)c; q.first[0] = (u32)blade.size(); q.n[0] = (u16)ids.size(); Box3 b; f64 sw = 0, h = 0; for (u32 i : ids) { const BladeRec& g = f.blade[i]; b.add(g.p); b.add(g.p + Vec3(cosf(g.yaw) * g.h * 0.7f, g.h, sinf(g.yaw) * g.h * 0.7f)); sw += g.w; h += g.h; } ball(q, b); q.size = (f32)(sw / (f64)ids.size()); q.h = (f32)(h / (f64)ids.size());
            for (u32 i : ids) { const BladeRec& g = f.blade[i]; LiveRec r; u32 z; auto u = [](f32 x, f32 hi) { return (u32)(msat(x / hi) * 255 + 0.5f); }; r.w[0] = pos0(g.p, q.o, z); r.w[1] = z | (u32)(mfract(g.yaw / TAU + 0.5f) * 255 + 0.5f) << 16 | (u32)g.rnd << 24; r.w[2] = log16(g.h, 0.001f, 5000) | log16(g.w, 0.0001f, 6400) << 16; r.w[3] = u(g.e0, 0.5f) | u(g.bend, 1.5f) << 8 | (u32)g.tint << 16; blade.push_back(r); }
            cl.push_back(q);
        } }
        M.at[LK_BLADE][Ls.size()] = (u32)cl.size();
    }
    {   auto Ls = layers(f.fuzz, bb); M.classes[LK_FUZZ] = (u8)Ls.size();
        for (size_t c = 0; c < Ls.size(); c++) { M.at[LK_FUZZ][c] = (u32)cl.size(); for (auto& ids : Ls[c]) {
            LiveCluster q; q.kind = LK_FUZZ; q.cls = (u8)c; q.first[0] = (u32)fuzz.size(); q.n[0] = (u16)ids.size(); Box3 b; f64 h = 0; for (u32 i : ids) { b.add(f.fuzz[i].p); b.add(f.fuzz[i].p + f.fuzz[i].d); h += len(f.fuzz[i].d); } ball(q, b); q.size = (f32)(h / (f64)ids.size());
            for (u32 i : ids) { const FuzzRec& g = f.fuzz[i]; const f32 l = len(g.d); LiveRec r; u32 z; r.w[0] = pos0(g.p, q.o, z); r.w[1] = z | log8(l, 0.001f, 36) << 16 | (u32)g.c0 << 24; r.w[2] = snorm2(g.d / mmax(l, 1e-6f)); r.w[3] = (u32)g.c1[0] | (u32)g.c1[1] << 8 | (u32)g.c1[2] << 16 | (u32)g.mat << 24; fuzz.push_back(r); }
            cl.push_back(q);
        } }
        M.at[LK_FUZZ][Ls.size()] = (u32)cl.size();
    }
    M.at[LK_SOLID][0] = (u32)cl.size();
    if (solid && !solid->idx.empty()) {                                       // 固定網格：照材質種類分開，每六百多個三角形一塊
        const Mesh& m = *solid; Box3 b; for (auto& p : m.p) b.add(p); const Vec3 sz = vmax(b.hi - b.lo, Vec3(1e-4f)); const u32 v0 = (u32)vtx.size() / LIVE_VTX, st = (u32)style.size() / 8; { const f32 v[8] = {b.lo.x, b.lo.y, b.lo.z, flat, sz.x, sz.y, sz.z, 0}; style.insert(style.end(), v, v + 8); }
        auto u = [](f32 x) { return (u32)(msat(x) * 65535 + 0.5f); }; for (size_t i = 0; i < m.verts(); i++) { const Vec3 q = (m.p[i] - b.lo) / sz; const u32 v[LIVE_VTX] = {u(q.x) | u(q.y) << 16, u(q.z) | (u32)(solidLimb.empty() ? 0 : solidLimb[i]) << 16, snorm2(m.n[i]), m.c[i], m.aux[i]}; vtx.insert(vtx.end(), v, v + LIVE_VTX); }
        std::vector<std::pair<u64, u32>> k; for (u32 t = 0; t < m.tris(); t++) { const u32 a = m.idx[t * 3]; k.push_back({(u64)group[m.aux[a] & 255] << 32 | morton((m.p[a] + m.p[m.idx[t * 3 + 1]] + m.p[m.idx[t * 3 + 2]]) / 3, b), t}); } std::sort(k.begin(), k.end());
        for (size_t a = 0; a < k.size();) {
            size_t e = a; const u64 mk = k[a].first >> 32; size_t same = a; while (same < k.size() && k[same].first >> 32 == mk) same++; const size_t left = same - a, parts = mmax<size_t>(1, (left + 320) / 640); e = a + (left + parts - 1) / parts;
            LiveCluster q; q.kind = LK_SOLID; q.cls = (u8)mk; q.first[0] = (u32)idx.size(); q.cnt = (u32)(e - a) * 3; q.first[1] = st; Box3 c; for (size_t i = a; i < e; i++) for (int j = 0; j < 3; j++) { const u32 x = m.idx[k[i].second * 3 + (u32)j]; c.add(m.p[x]); idx.push_back(v0 + x); } ball(q, c); cl.push_back(q); a = e;
        }
    }
    M.classes[LK_SOLID] = 1; M.at[LK_SOLID][1] = (u32)cl.size();
    Box3 w; for (size_t i = cl0; i < cl.size(); i++) { const Vec3 h = halfOf(cl[i]); w.add(cl[i].c - h); w.add(cl[i].c + h); } if (cl.size() > cl0) { M.c = w.center(); M.h = (w.hi - w.lo) * 0.5f; } for (size_t i = cl0; i < cl.size(); i++) M.r = mmax(M.r, dist(cl[i].c, M.c) + cl[i].r);
    models.push_back(M); return (u32)models.size() - 1;
}
void LiveScene::place(const Mat34& m, u32 model, Vec3 tint, u32 seed, f32 wind, u32 light, u32 mask, f32 cal) {
    LiveItem i{}; memcpy(i.m, m.m, 48); LiveModel& M = models[model]; i.s = mmax(len(m.col(0)), mmax(len(m.col(1)), len(m.col(2)))); i.c = m.pt(M.c); i.r = M.r * i.s; auto t = [](f32 x) { return (u32)mclamp(x * 512 + 0.5f, 0.0f, 1023.0f); };
    i.tint = t(tint.x) | t(tint.y) << 10 | t(tint.z) << 20; i.seed = seed & 0xffff; i.model = model; i.wind = wind; i.light = light; i.mask = mask; i.cal = cal; if (wind > 0 && !M.wind) M.wind = 1; items.push_back(i);
}
void LiveScene::finish() {
    Box3 b; for (auto& i : items) b.add(i.c); std::vector<std::pair<u32, u32>> k; for (u32 i = 0; i < items.size(); i++) k.push_back({morton(i < items.size() ? items[i].c : Vec3(), b), i}); std::sort(k.begin(), k.end());
    std::vector<LiveItem> o; o.reserve(items.size()); for (auto& q : k) o.push_back(items[q.second]);
    // 大的（樹、牆）自己一組；小的十六件一組
    std::stable_sort(o.begin(), o.end(), [](const LiveItem& a, const LiveItem& c) { return (a.r > 1.5f) > (c.r > 1.5f); }); items = std::move(o); groups.clear();
    for (u32 a = 0; a < items.size();) { u32 e = a + 1; if (items[a].r <= 1.5f) while (e < items.size() && e - a < 16) e++; Box3 c; f32 big = 0; for (u32 i = a; i < e; i++) { c.add(items[i].c); big = mmax(big, items[i].r); } LiveGroup g{c.center(), 0, a, e - a, big, 0}; for (u32 i = a; i < e; i++) g.r = mmax(g.r, dist(items[i].c, g.c) + items[i].r); groups.push_back(g); a = e; }
}

// 全場景的葉子一起算。LeafShade 只看自己那一棵：樹叢靠在一起的地方，真的是最暗的，卻和外面一樣亮。這一層只留「比周圍一公尺半暗多少」，更大範圍的明暗光點量到了。
// 已經算過的份不能再乘一次，不然單獨的盆栽、曬著太陽的花圃會比影片暗一到兩成：
//   裡圈的光點半公尺一個，自己就看得出樹叢裡暗 → 不加；兩公尺一個的外圈才加
//   小的（一公尺半以內：盆栽、花圃、蕨類）自己遮自己已經整份在每一片葉子裡 → 除以「只有它自己的時候」；旁邊固定有誰（花圃一整排都一樣），校正（cal）量到了 → 再除以這一種的平均
//   大的（樹、大灌木）平均暗多少，校正量到了 → 和校正取比較暗的那一個，不相乘。拿路徑追蹤量過的葉子來比：站在遺跡的樹叢裡，一公尺半內的葉子真的要乘 0.32，這樣算是 0.33；
//   直接乘是 0.28，而且水池、桌子、車子的樹會比沒有這一層還不準（和真光的差：水池 0.204 → 0.233，這樣算是 0.194）
// 只會變暗、不會變亮：看得到的大多是最外面那一層，校正已經讓它們差不多準了；試過讓平均不變（裡面暗下去多少，外面就亮起來多少），遺跡影片鏡頭裡的樹叢反而太亮
static Vec3 move(const LiveItem& t, Vec3 b) { const f32* m = t.m; return Vec3(m[0] * b.x + m[1] * b.y + m[2] * b.z + m[3], m[4] * b.x + m[5] * b.y + m[6] * b.z + m[7], m[8] * b.x + m[9] * b.y + m[10] * b.z + m[11]); }
static void leafField(const LiveSrc& src, LiveScene& S) {
    Box3 bb; std::vector<Box3> mb(src.models.size()); std::vector<f32> big(src.models.size(), 0); for (size_t m = 0; m < mb.size(); m++) for (auto& l : src.models[m].f.leaf) mb[m].add(l.p + rot(l.q, Vec3(0, l.L * 0.5f, 0)));
    for (auto& t : S.items) if (!src.models[t.model].f.leaf.empty()) { big[t.model] = mmax(big[t.model], t.s); const Box3& b = mb[t.model]; for (int i = 0; i < 8; i++) bb.add(move(t, Vec3(i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z))); }
    if (bb.lo.x > bb.hi.x) return; const f32 far = 1.5f, dark = 0.02f; const Vec3 room = bb.hi - bb.lo + Vec3(2 * far + 0.2f); const f32 vol = room.x * room.y * room.z, cell = mmax(mmax(0.2f, mmax(room.x, mmax(room.y, room.z)) / 254), mmax(cbrtf(vol / 1e6f), mmin(0.5f, cbrtf(vol / 3e5f))));      // 半公尺一格；場景小就細一點（矮花圃的外層和裡面才分得開），大場景粗一點。顯示卡的 3D 貼圖只保證一邊 256 格
    if (cell > far) return;                                                   // 幾百公尺長：一格比「周圍一公尺半」還大，分不出一叢裡面哪裡暗，算了只會整排一起變暗
    std::vector<std::vector<Vec4>> blob(src.models.size()); u64 all = 0; i64 left = 1 << 25;      // left：小的植物一共最多算幾格
    for (size_t m = 0; m < blob.size(); m++) {                                // 同一種的葉子先併成半格一團：幾萬片只剩幾百團，每一棵照著擺
        const auto& L = src.models[m].f.leaf; if (L.empty() || !(big[m] > 0)) continue; const f32 k = big[m] * 2 / cell; std::vector<std::pair<u64, u32>> o; o.reserve(L.size()); auto g = [&](f32 x) { return (u64)((i64)floorf(x * k) + (1 << 20)) & 0x1fffff; };
        for (u32 i = 0; i < L.size(); i++) o.push_back({g(L[i].p.x) | g(L[i].p.y) << 21 | g(L[i].p.z) << 42, i}); std::sort(o.begin(), o.end());
        for (size_t i = 0; i < o.size();) { Vec3 c(0); f32 w = 0; const u64 at = o[i].first; for (; i < o.size() && o[i].first == at; i++) { const LeafRec& l = L[o[i].second]; const f32 a = mmax(1e-9f, l.L * l.W * 0.3f); c += (l.p + rot(l.q, Vec3(0, l.L * 0.5f, 0))) * a; w += a; } c = c / w; blob[m].push_back(Vec4(c.x, c.y, c.z, w)); }
    }
    for (auto& t : S.items) all += blob[t.model].size(); if (all < 40 || all > 1 << 23) return;      // 場景檔是別人給的：二十萬個位元組就能說自己有幾億團，記憶體放不下、手機整頁不見。真的場景最多三百四十萬團；太多就不算這一層，其他照畫
    std::vector<Vec4> p; p.reserve((size_t)all); for (auto& t : S.items) for (auto& b : blob[t.model]) { const Vec3 q = move(t, b.xyz()); p.push_back(Vec4(q.x, q.y, q.z, b.w * t.s * t.s)); }
    const LeafShade F(p, bb, cell, 1e6f, far, dark); const size_t N = F.v.size(); const LiveGrid& G = src.grid[0]; auto outer = [&](int x, int z) {      // 這裡的光有幾成是外圈的光點給的（volume.glsl 的 lat）
        const f32 u = (F.lo.x + F.cell * (f32)x - G.x) / G.step, v = (F.lo.z + F.cell * (f32)z - G.z) / G.step; return G.nx > 0 ? 1 - msat(0.5f * mmin(mmin(u, (f32)G.nx - 1 - u), mmin(v, (f32)G.nz - 1 - v))) : 1.0f; };
    std::vector<f32> a, top(N, 0), w(N, 0); std::vector<f64> up(blob.size(), 0), down(blob.size(), 0);
    for (int lap = 0; lap < 2; lap++) { size_t from = 0; for (auto& t : S.items) {      // 第一輪只算小的那幾種平均剩幾成（up ÷ down；和校正一樣開根號再平均，露在外面的份量重）
        const size_t c = blob[t.model].size(); if (!c) continue; const Vec4* P = &p[from]; from += c; int lo[3] = {1 << 30, 1 << 30, 1 << 30}, hi[3] = {-1, -1, -1}, k[3]; const Vec3 e = (mb[t.model].hi - mb[t.model].lo) * t.s; const bool tiny = mmax(e.x, mmax(e.y, e.z)) < far; if (lap == 0 && !tiny) continue;
        if (!tiny) { for (size_t i = 0; i < c; i++) { F.at(P[i].xyz(), k); const size_t q = F.id(k[0], k[1], k[2]); w[q] += P[i].w; top[q] += P[i].w * mmin(1.0f, F.v[q] / mclamp(t.cal, dark, 1.0f)); } continue; }      // w、top：每一格照葉子多少平均
        for (size_t i = 0; i < c; i++) { F.at(P[i].xyz(), k); for (int q = 0; q < 3; q++) { lo[q] = mmin(lo[q], k[q]); hi[q] = mmax(hi[q], k[q]); } } if (outer(lo[0], lo[2]) + outer(hi[0], hi[2]) + outer(lo[0], hi[2]) + outer(hi[0], lo[2]) <= 0) continue;
        LeafShade O; O.cell = F.cell; for (int q = 0; q < 3; q++) O.n[q] = hi[q] - lo[q] + 1; if ((left -= (i64)O.n[0] * O.n[1] * O.n[2]) < 0) return; a.assign((size_t)O.n[0] * O.n[1] * O.n[2], 0); for (size_t i = 0; i < c; i++) { F.at(P[i].xyz(), k); a[O.id(k[0] - lo[0], k[1] - lo[1], k[2] - lo[2])] += P[i].w; } O.fall(a, 0, dark);
        const f32 g = lap && down[t.model] > 0 ? (f32)sq(up[t.model] / down[t.model]) : 1;
        for (int z = 0; z < O.n[2]; z++) for (int y = 0; y < O.n[1]; y++) for (int x = 0; x < O.n[0]; x++) { const size_t q = O.id(x, y, z); if (!(a[q] > 0)) continue; const size_t j = F.id(x + lo[0], y + lo[1], z + lo[2]); const f32 r = mmin(1.0f, mmin(1.0f, F.v[j]) / mmax(dark, O.v[q]));
            if (lap == 0) { const f64 b = a[q] * sqrtf(O.v[q]); up[t.model] += b * sqrtf(r); down[t.model] += b; } else { w[j] += a[q]; top[j] += a[q] * mmin(1.0f, r / g); } }
    } }
    LeafField& o = S.field; o.lo = F.lo; o.cell = F.cell; for (int i = 0; i < 3; i++) o.n[i] = F.n[i]; o.v.assign(N, 255); a.assign(N, 0); std::vector<f32> m(N, 0);      // 一片葉子讀旁邊八格：沒有葉子的格子（a、m）照旁邊有葉子的填
    for (int z = 0; z < F.n[2]; z++) for (int y = 0; y < F.n[1]; y++) for (int x = 0; x < F.n[0]; x++) { const size_t q = F.id(x, y, z); if (w[q] > 0) for (int d = 0; d < 27; d++) { const int X = x + d % 3 - 1, Y = y + d / 3 % 3 - 1, Z = z + d / 9 - 1; if (X < 0 || Y < 0 || Z < 0 || X >= F.n[0] || Y >= F.n[1] || Z >= F.n[2]) continue; const size_t j = F.id(X, Y, Z); if (!(w[j] > 0)) { a[j] += top[q]; m[j] += w[q]; } } }
    for (int z = 0; z < F.n[2]; z++) for (int x = 0; x < F.n[0]; x++) if (const f32 out = outer(x, z); out > 0) for (int y = 0; y < F.n[1]; y++) { const size_t q = F.id(x, y, z); const f32 k = w[q] > 0 ? top[q] / w[q] : m[q] > 0 ? a[q] / m[q] : 1; o.v[q] = (u8)(sqrtf(1 - out * (1 - k)) * 255 + 0.5f); }      // 存根號：暗的地方分得細
}

void liveBuild(const LiveSrc& src, LiveScene& S, bool all) {
    std::vector<u32> base, id; for (auto& m : src.models) { base.push_back((u32)S.vtx.size() / LIVE_VTX); std::vector<u32> g; for (size_t k = 0; k < m.kinds.size(); k++) { static const f32 none[24] = {}; g.push_back(liveGroup(m.kinds[k], (m.mat + k + 1) * 24 <= src.mats.size() ? &src.mats[(m.mat + k) * 24] : none)); } id.push_back(S.add(m.f, &m.solid, m.limb, m.flat, m.kinds, g, m.limbs, m.mat, m.back)); }
    for (auto& t : src.items) S.place(t.xf, id[t.model], t.tint, t.seed, t.wind, t.light == LIVE_DARK ? LIVE_DARK : t.light - base[t.model], t.mask, t.cal);
    S.finish(); if (all) leafField(src, S);
}
std::vector<u32> LiveScene::potOf() const {
    // 盆：直立、高和寬差不多，葉子長在正上方。草地上灌木旁邊的石頭又扁又歪，不算（以前遺跡一半的灌木被當成盆栽，擋到人就整叢不見）
    std::vector<u32> o(items.size(), ~0u), some, cup, leafy; auto wide = [&](u32 k) { const Vec3 h = models[items[k].model].h; return mmax(h.x, h.z) * items[k].s; };
    for (u32 i = 0; i < (u32)items.size(); i++) { const LiveItem& a = items[i]; const LiveModel& M = models[a.model]; if (M.at[LK_STEM][0] > M.at[LK_LEAF][0]) { if (a.r < 1.2f) leafy.push_back(i); } else if (a.r < 0.7f && a.r > 0.08f) { some.push_back(i); if (M.h.y * a.s > 0.6f * wide(i) && a.m[5] > 0.999f * a.s) cup.push_back(i); } }
    if ((u64)leafy.size() * some.size() > 200000000) return o;                // 別人給的檔擺了幾萬叢、幾萬件：一叢一件比下去，畫面要停好幾秒
    for (u32 i : leafy) {
        f32 near = 0; auto over = [&](u32 k) { const Vec3 d = items[i].c - items[k].c; return d.x * d.x + d.z * d.z < near * near && fabsf(d.y) < items[i].r ? d.y : -9; };
        u32 pot = ~0u; for (u32 k : cup) { near = 0.4f * wide(k); if (over(k) > 0.1f) { pot = k; break; } } if (pot == ~0u) continue;
        near = 0.4f * wide(pot); if (o[pot] != ~0u) pot = o[pot]; o[i] = pot; for (u32 k : some) if (over(k) > -9) o[k] = pot;      // 莖、墊在葉子裡的球也是這一盆的：只收一半，那顆黑球就浮在半空中
    }
    return o;
}
std::vector<LiveItemRec> LiveScene::itemRecs() const {
    const std::vector<u32> pot = potOf(); std::vector<LiveItemRec> o(items.size()); for (size_t i = 0; i < items.size(); i++) { const LiveItem& a = items[i]; memcpy(o[i].m, a.m, 48); o[i].tint = a.tint; o[i].seed = a.seed; o[i].wind = a.wind; o[i].kind = models[a.model].wind | (u32)mclamp(a.cal * 100 + 0.5f, 1.0f, 255.0f) << 8 | (u32)(pot[i] != ~0u) << 16; } return o;
}

// ───────────────────────────── 每一格：哪些小叢看得到、畫幾筆 ─────────────────────────────
static const u32 PER[8] = {8, 16, 24, 32, 48, 64, 96, 128}; static const u8 PER_OF[16] = {0, 1, 2, 3, 4, 4, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7}; static u32 perOf(f32 n) { return PER_OF[(mclamp((u32)ceilf(n), 1u, LIVE_PACK) - 1) >> 3]; }      // 每一種形狀再照「要畫幾筆」分八批，少的就不必叫顯示卡跑滿
static const u32 SHAPE_TRIS[LS_COUNT] = {0, 6, 12, 32, 2, 1, 2, 7, 3, 1, 1};
void liveWind(Vec3 D, f32 strength, f32 gust, f32 speed, Vec2 lo, f32 step, f32 t, f32* out) {
    for (int j = 0; j < LIVE_WIND; j++) for (int i = 0; i < LIVE_WIND; i++) {
        const f32 x = lo.x + (f32)i * step, z = lo.y + (f32)j * step, g = fbm(Vec3(x * 0.10f - D.x * t * speed * 0.10f, t * 0.12f, z * 0.10f - D.z * t * speed * 0.10f), 3, 901), s = strength * mmax(0.0f, 1 + gust * 1.8f * g), side = 0.35f * noise1(t * 0.55f + x * 0.07f + z * 0.05f, 17);
        f32* o = out + (j * LIVE_WIND + i) * 2; o[0] = (D.x - D.z * side) * s; o[1] = (D.z + D.x * side) * s;
    }
}
void LiveCull::depth(const u8* p, u32 w, u32 h, bool more) {
    static f32 T[256]; if (T[255] == 0) { for (int i = 0; i < 255; i++) T[i] = exp2f((f32)i / 34); T[255] = 1e9f; }
    size_t l = 0; for (int W = (int)w, H = (int)h;; W = (W + 1) >> 1, H = (H + 1) >> 1, l++) { if (lev_.size() <= l) lev_.push_back({}); Lev& q = lev_[l]; q.w = W; q.h = H; q.z.resize((size_t)W * H); q.o.resize((size_t)W * H); if (W == 1 && H == 1) break; } lev_.resize(l + 1);
    more &= far_.size() == (size_t)w * h; far_.resize((size_t)w * h); for (size_t i = 0; i < (size_t)w * h; i++) { const u8* q = p + i * 4; F4 z = {T[q[0]], T[q[1]], T[q[2]], T[q[3]]}; if (more) for (int k = 0; k < 4; k++) z[k] = mmax(z[k], far_[i].v[k]); far_[i].v = z; lev_[0].z[i] = z[0]; lev_[0].o[i] = z[3]; }
    for (size_t k = 1; k <= l; k++) { const Lev& a = lev_[k - 1]; Lev& b = lev_[k]; for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) { const size_t X = (size_t)x * 2, X1 = (size_t)mmin(x * 2 + 1, a.w - 1), Y = (size_t)y * 2 * a.w, Y1 = (size_t)mmin(y * 2 + 1, a.h - 1) * a.w, at = (size_t)y * b.w + x; b.z[at] = mmax(mmax(a.z[Y + X], a.z[Y + X1]), mmax(a.z[Y1 + X], a.z[Y1 + X1])); b.o[at] = mmax(mmax(a.o[Y + X], a.o[Y + X1]), mmax(a.o[Y1 + X], a.o[Y1 + X1])); } }
}
// 遮擋：外接球在那一格畫面上蓋到的範圍裡，大約幾成的像素比它遠（看得穿的洞）。0：完全被擋住
LiveCull::Hole LiveCull::look(const LiveView& V, f32 x0, f32 x1, f32 y0, f32 y1, f32 zn, bool whole) const {      // 範圍（裁切空間）、最近的那一面多遠；whole：只問是不是完全擋住
    static const f32 HOLE[4] = {2.0f / 64, 5.0f / 64, 15.0f / 64, 42.0f / 64}; const f32 EDGE = 0.03f;      // 一小格裡比它遠的：有 1–3 個、4–12 個、13–31 個、更多，各多算這麼多
    f32 all = 1; if (x0 < -1 || x1 > 1 || y0 < -1 || y1 > 1) {                // 畫面邊上：那一格沒畫到、現在卻看得到的那一條，不知道後面有什麼，當作洞（窄到 EDGE 以內的，當作和旁邊一樣）
        const f32 gx = V.move / zn * V.px - EDGE, gy = V.move / zn * V.py - EDGE; f32 ex = 0, ey = 0; if (x0 < -1) { ex = mmin(-1 - x0, mmax(0.0f, V.side[0] + gx)); x0 = -1; } if (x1 > 1) { ex += mmin(x1 - 1, mmax(0.0f, V.side[1] + gx)); x1 = 1; } if (y0 < -1) { ey = mmin(-1 - y0, mmax(0.0f, V.side[2] + gy)); y0 = -1; } if (y1 > 1) { ey += mmin(y1 - 1, mmax(0.0f, V.side[3] + gy)); y1 = 1; }
        if (x1 <= x0 || y1 <= y0) return {1, true}; if (ex + ey > 0) all = (x1 - x0) * (y1 - y0) / ((x1 - x0 + ex) * (y1 - y0 + ey));
    }
    const Lev& L0 = lev_[0]; const f32 W = (f32)L0.w * 0.5f, H = (f32)L0.h * 0.5f; const int i0 = mmin((int)((x0 + 1) * W), L0.w - 1), i1 = mmin((int)((x1 + 1) * W), L0.w - 1), j0 = mmin((int)((y0 + 1) * H), L0.h - 1), j1 = mmin((int)((y1 + 1) * H), L0.h - 1);
    const int nx = i1 - i0 + 1, ny = j1 - j0 + 1; const bool wide = nx > 4 || ny > 4; size_t l = 0; if (whole || wide) {      // 範圍大：先用縮小的那幾層問有沒有洞（那一層不超過四格乘四格）
        const int m = mmax(i1 - i0, j1 - j0); while (m > 3 << l) l++; if (l >= lev_.size()) return {1, true}; const Lev& L = lev_[l]; f32 z = 0; for (int j = j0 >> l; j <= j1 >> l; j++) for (int i = i0 >> l; i <= i1 >> l; i++) z = mmax(z, L.z[(size_t)j * L.w + i]);
        if (whole) return {z >= zn || all < 1 ? 1.0f : 0.0f, true}; if (z < zn) return {all < 1 ? mmax(0.004f, 1 - all) : 0, false};
    }
    const F4 zz = {zn, zn, zn, zn}; int x[4], y[4]; for (int k = 0; k < 4; k++) { x[k] = i0 + (nx * (2 * k + 1) >> 3); y[k] = j0 + (ny * (2 * k + 1) >> 3); }      // 橫直各看四格：不到四格的重複看，每一格都看得到
    I4 s4 = {0, 0, 0, 0}; for (int k = 0; k < 4; k++) { const Q4* q = &far_[(size_t)y[k] * L0.w]; s4 -= (I4)(q[x[0]].v >= zz) + (I4)(q[x[1]].v >= zz) + (I4)(q[x[2]].v >= zz) + (I4)(q[x[3]].v >= zz); }
    if (s4[0] == 0 && !wide && all >= 1) return {0, false}; const f32 h = ((f32)s4[0] * HOLE[0] + (f32)s4[1] * HOLE[1] + (f32)s4[2] * HOLE[2] + (f32)s4[3] * HOLE[3]) / 16, open = mmax(0.004f, 1 - (1 - h) * all); if (s4[3] || open > 0.09f) return {open, s4[3] > 0};
    // 再下去葉子會放大到兩倍以上（LiveQuality::veil），先確定沒有東西會露出馬腳：從牆頭、牆角露出來的，外面一點就整片看得穿，沒有東西把放大的葉子裁掉，它會整片伸出去。看範圍外面四格（最粗的葉子大約伸這麼遠）那四條線
    for (int k = 0; k < 4; k++) { const int d = k & 1 ? 4 : -4, a = k < 2 ? (k ? j1 : j0) + d : (k & 1 ? i1 : i0) + d; if (a < 0 || a >= (k < 2 ? L0.h : L0.w)) continue; int n = 0; for (int e = 0; e < 4; e++) n += (k < 2 ? far_[(size_t)a * L0.w + x[e]] : far_[(size_t)y[e] * L0.w + a]).v[3] >= zn; if (n > 2) return {open, true}; }
    bool gap = false; if (wide) { const Lev& L = lev_[l]; for (int j = j0 >> l; j <= j1 >> l; j++) for (int i = i0 >> l; i <= i1 >> l; i++) gap |= L.o[(size_t)j * L.w + i] >= zn; } return {open, false, gap};      // 很大一叢，抽的十六格剛好都不在那個開口上
}
LiveCull::Hole LiveCull::holes(const LiveView& V, Vec3 c, Vec3 e, bool whole) const {
    if (!V.occ || lev_.empty() || lev_[0].w < 2) return {1, true}; const f32* m = V.ovp; const f32 k = V.move + V.slack, r = e.z + k, w = m[3] * c.x + m[7] * c.y + m[11] * c.z + m[15], zn = w - r; if (zn < 0.3f) return {1, true}; const f32 X = m[0] * c.x + m[4] * c.y + m[8] * c.z + m[12], Y = m[1] * c.x + m[5] * c.y + m[9] * c.z + m[13], a = 1 / zn, b = 1 / (w + r), rx = e.x + k * V.px, ry = e.y + k * V.py;
    const f32 x0 = X - rx, x1 = X + rx, y0 = Y - ry, y1 = Y + ry; return look(V, x0 * (x0 < 0 ? a : b), x1 * (x1 > 0 ? a : b), y0 * (y0 < 0 ? a : b), y1 * (y1 > 0 ? a : b), zn, whole);
}
void LiveCull::prep(const LiveScene& S) {                                     // 每個模型有哪幾層、每一層的小叢四個一組直著排（一次算四個）
    model_.assign(S.models.size() + 1, 0); layer_.clear(); pack_.clear();
    for (size_t i = 0; i < S.models.size(); i++) {
        const LiveModel& M = S.models[i]; model_[i] = (u32)layer_.size(); for (int k = 0; k < LK_COUNT; k++) for (int c = 0; c < M.classes[k]; c++) {
            const u32 a = M.at[k][c], e = M.at[k][c + 1]; if (a == e) continue; Layer Y{(u32)pack_.size(), a, e, (u8)k, 0, 1, 0}; if (k != LK_STEM && k != LK_SOLID) { Y.hi = 1.0f / (f32)(1u << (2 * c)); Y.lo = c + 1 == M.classes[k] ? 0 : Y.hi * 0.25f; }
            for (u32 q = a; q < e; q += 4) { Pack P; for (u32 j = 0; j < 4; j++) { const LiveCluster& C = S.cl[mmin(q + j, e - 1)]; P.x[j] = C.c.x; P.y[j] = C.c.y; P.z[j] = C.c.z; P.r[j] = C.r; P.size[j] = C.size; const Vec3 h = halfOf(C); P.hx[j] = h.x; P.hy[j] = h.y; P.hz[j] = h.z; Y.most = mmax(Y.most, C.size); } pack_.push_back(P); } layer_.push_back(Y);
        }
    }
    model_.back() = (u32)layer_.size(); of_ = &S; clusters_ = S.cl.size();
}
f32 LiveCull::leafFit(f32 lo, f32 hi, f32 most, f32 room) const {
    auto count = [&](f32 p) { f32 n = 0; for (int i = 0; i < 32; i++) { const f32 x = (1.125f + 0.25f * (f32)(i & 3)) * (f32)(1 << (i >> 2)) / 8 / p; n += load_[i] * mmin(1.0f, x * x); } return n; }; const f32 was = count(px_); if (was <= 0) return hi;
    const f32 k = (f32)leaves_ / was, other = (f32)(tris - leaves_), rest = room * mmax(most, 1.05f * (other + count(hi) * k)) - other; if (count(lo) * k <= rest) return lo; if (count(hi) * k >= rest) return hi; for (int i = 0; i < 12; i++) { const f32 m = sqrtf(lo * hi); (count(m) * k > rest ? lo : hi) = m; } return hi;      // k：直方圖只數了最粗的那一層，照真的送了幾個三角形校正
}
void LiveCull::run(const LiveScene& S, const LiveView& V) {
    for (auto& a : b_) for (auto& b : a) b.clear(); inst.clear(); draws.clear(); tris = leaves_ = 0; seen = 0; px_ = V.q.leafPx; for (f32& n : load_) n = 0; const LiveQuality& Q = V.q; if (of_ != &S || clusters_ != S.cl.size()) prep(S);
    auto out = [&](Vec3 c, f32 r, bool& in) { in = true; for (u32 i = 0; i < V.np; i++) { const f32 d = V.pl[i][0] * c.x + V.pl[i][1] * c.y + V.pl[i][2] * c.z + V.pl[i][3]; if (d < -r) return true; if (d < r) in = false; } return false; };
    auto near = [&](Vec3 c, f32 r) { return V.ortho ? 1.0f : mmax(0.25f, dist(c, V.eye) - r); };
    const bool occ = V.occ && !lev_.empty() && lev_[0].w > 1; const f32* ov = V.ovp; const f32 slack = V.move + V.slack;
    f32 veil[257]; for (int i = 0; i <= 256; i++) veil[i] = mclamp(powf(Q.open * 256 / mmax(1.0f, (f32)i), 0.32f), 1.0f, Q.veil);      // 洞佔幾成 → 畫多粗
    const f32 TAIL = 1.11f;                                                   // 最後一成是縮小的（plant.vert.glsl 的 keep），多畫一點補回來
    // 一叢要畫哪一種形狀、畫幾筆。px：一公尺（模型的）是幾個像素；d：多遠
    auto emit = [&](const Layer& Y, u32 ii, u32 q, f32 px, f32 d, f32 high, Hole o) {
        const LiveCluster& C = S.cl[q]; const int k = Y.kind; if (k == LK_SOLID) { b_[LS_SOLID][0].push_back({ii, q, 0, 1, d}); return; }
        f32 g = veil[(int)(o.open * 256 + 0.5f)]; if (o.win || o.gap) g = mmin(g, o.win ? Q.win : Q.gap); const f32 l = C.size * px;      // 只從幾個小洞露出來的：少畫幾片、放大補回來（蓋住的面積一樣，洞裡看到的還是綠的）
        if (k == LK_STEM) { g = mmin(g, 1.5f); if (l < Q.stemPx * g) return; const int e = 0.025f * px < Q.stemTol * g ? 2 : 0.006f * px < Q.stemTol * g ? 1 : 0; const f32 N = (f32)C.n[e], n = N * (C.h * px < Q.line ? C.h * px / Q.line : 1.0f) * TAIL + 0.01f; b_[LS_STEM][perOf(mmin(n, N))].push_back({ii, q | (u32)e << 30, n, 1, d}); return; }
        f32 f, s; LiveShape sh;
        if (k == LK_BLADE) { f = mmin(1.0f, l / (Q.bladePx * g)); s = 1 / f; const f32 h = C.h * px; sh = h > Q.blade4 * g ? LS_BLADE4 : h > Q.blade2 * g ? LS_BLADE2 : LS_BLADE1; }
        else { if (Y.lo == 0 && k != LK_FUZZ) { const f32 u = l / g; u32 v; memcpy(&v, &u, 4); load_[mclamp((int)(v >> 21) - 496, 0, 31)] += (f32)C.n[0] / Y.hi; } const f32 P = mmax(Q.leafPx * g, Q.soft * high * V.ppm), x = l / P; f = mmin(1.0f, x * x); s = 1 / mmin(1.0f, x); sh = k == LK_FUZZ ? LS_FUZZ : l > (k == LK_PINNA ? Q.pinnaNear : Q.leafNear) * g ? (LiveShape)(LS_LEAF7 + k) : k == LK_IVY && l > Q.leafNear * 0.45f * g ? LS_LEAF7 : mmax(l, P) > Q.leafTri * g ? LS_LEAF2 : LS_LEAF1; if (k == LK_FUZZ && f < 0.02f) return; }
        if (f <= Y.lo) return; const f32 n = (f32)C.n[0] * (f >= Y.hi ? 1.0f : (f - Y.lo) / (Y.hi - Y.lo)) * TAIL + 0.01f; b_[sh][perOf(mmin(n, (f32)C.n[0]))].push_back({ii, q, n, s, d});      // 最後一成慢慢長出來，走近的時候不會一片片冒
    };
    auto all = [](f32 x) { return F4{x, x, x, x}; }; auto pick = [](I4 m, F4 a, F4 b) { return (F4)(((I4)a & m) | ((I4)b & ~m)); }; auto some = [](I4 m) { return (m[0] | m[1] | m[2] | m[3]) != 0; };
    const F4 zero = all(0), one1 = all(1); const I4 on = {-1, -1, -1, -1}; const bool post = V.bit == 2 && !V.ortho;      // 有眼睛、看會擋光的東西：這是一盞燈的影子圖
    for (const LiveGroup& G : S.groups) {
        bool gin; if (out(G.c, G.r, gin)) continue; if (2 * G.big * V.ppm / near(G.c, G.r) < Q.minPx || holes(V, G.c, Vec3(G.r * V.px, G.r * V.py, G.r), true).open <= 0) continue;
        for (u32 ii = G.first; ii < G.first + G.n; ii++) {
            const LiveItem& I = S.items[ii]; if (V.offN && std::find(V.off, V.off + V.offN, ii) != V.off + V.offN) continue; if (!(I.mask & V.bit) || (post && (I.mask & LIVE_POST) && postOf(I.c, I.r, V.eye))) continue; bool iin = gin; if (!gin && out(I.c, I.r, iin)) continue; const f32 d0 = near(I.c, I.r), k0 = V.ppm / d0 * I.s; if (2 * I.r * V.ppm < Q.minPx * d0) continue;
            const LiveModel& M = S.models[I.model]; const f32* m = I.m;
            // 外接盒往某個方向伸出去多少：盒子的三條邊各自投影過去再加起來。sway：風最多把它吹開多遠（小叢的位置是沒有風的時候量的）
            f32 pa[6][3], ca[3][3]; const f32 sway = 1.2f * (M.wind == 1 ? I.wind * mmax(0.0f, I.c.y + I.r - m[7]) : M.wind == 2 ? M.bend * I.r : 0.0f); if (!iin) { bool off = false; for (u32 i = 0; i < V.np; i++) { const f32* p = V.pl[i]; for (int k = 0; k < 3; k++) pa[i][k] = fabsf(p[0] * m[k] + p[1] * m[4 + k] + p[2] * m[8 + k]); off |= p[0] * I.c.x + p[1] * I.c.y + p[2] * I.c.z + p[3] < -(pa[i][0] * M.h.x + pa[i][1] * M.h.y + pa[i][2] * M.h.z + sway); } if (off) continue; }
            if (occ) for (int i = 0; i < 3; i++) { const f32* p = ov + (i == 2 ? 3 : i); for (int k = 0; k < 3; k++) ca[i][k] = fabsf(p[0] * m[k] + p[4] * m[4 + k] + p[8] * m[8 + k]); }
            auto ext = [&](int i) { return ca[i][0] * M.h.x + ca[i][1] * M.h.y + ca[i][2] * M.h.z; }; seen++; const bool one = M.at[LK_SOLID][1] - M.at[LK_LEAF][0] <= 3; Hole hole = {1, true}; if (occ && (G.n > 1 || one)) { hole = holes(V, I.c, Vec3(ext(0) + sway * V.px, ext(1) + sway * V.py, ext(2) + sway), !one); if (hole.open <= 0) continue; }      // 整件只有一兩叢：不必再一叢一叢查
            for (u32 y = model_[I.model]; y < model_[I.model + 1]; y++) {
                const Layer& Y = layer_[y]; const bool stem = Y.kind == LK_STEM, solid = Y.kind == LK_SOLID; const f32 big = Y.most * k0; if (!solid && (stem ? big < Q.stemPx : Y.kind == LK_BLADE ? big <= Q.bladePx * Y.lo : big * big <= Q.leafPx * Q.leafPx * Y.lo)) continue;      // 遠的樹：最細的那幾層佔了大半的小叢，一片也不會畫
                if (one) { for (u32 q = Y.a; q < Y.e; q++) emit(Y, ii, q, k0, d0, I.c.y, hole); continue; }
                for (u32 q = Y.a, at = Y.at; q < Y.e; q += 4, at++) {         // 四叢一起算
                    const Pack& P = pack_[at]; const F4 wx = P.x * m[0] + P.y * m[1] + P.z * m[2] + m[3], wy = P.x * m[4] + P.y * m[5] + P.z * m[6] + m[7], wz = P.x * m[8] + P.y * m[9] + P.z * m[10] + m[11], R = P.r * I.s, more = Y.kind < LK_STEM ? P.size * I.s + sway : all(solid ? 0 : sway);
                    I4 ok = on; for (u32 j = Y.e - q; j < 4; j++) ok[j] = 0; if (!iin) for (u32 i = 0; i < V.np; i++) ok &= (I4)(wx * V.pl[i][0] + wy * V.pl[i][1] + wz * V.pl[i][2] + V.pl[i][3] >= -(P.hx * pa[i][0] + P.hy * pa[i][1] + P.hz * pa[i][2] + more)); if (!some(ok)) continue;
                    F4 d = one1; if (!V.ortho) { const F4 ex = wx - V.eye.x, ey = wy - V.eye.y, ez = wz - V.eye.z, dd = ex * ex + ey * ey + ez * ez; for (int j = 0; j < 4; j++) d[j] = sqrtf(dd[j]); d -= R * 0.6f; d = pick((I4)(d > 0.25f), d, all(0.25f)); }
                    const F4 px = all(V.ppm * I.s) / d, l = P.size * px; if (!solid) { ok &= stem ? (I4)(l >= Q.stemPx) : Y.kind == LK_BLADE ? (I4)(l > Q.bladePx * Y.lo) : (I4)(l * l > Q.leafPx * Q.leafPx * Y.lo); if (stem && V.ortho) ok &= (I4)(P.size * I.s >= pick((I4)(wy > zero), wy, zero) * (Q.soft * 0.12f)); if (!some(ok)) continue; }
                    if (!occ) { for (u32 j = 0; j < 4; j++) if (ok[j]) emit(Y, ii, q + j, px[j], d[j], wy[j], {1, true}); continue; }
                    const F4 e = more + slack, r = P.hx * ca[2][0] + P.hy * ca[2][1] + P.hz * ca[2][2] + e, w = wx * ov[3] + wy * ov[7] + wz * ov[11] + ov[15], zn = w - r, X = wx * ov[0] + wy * ov[4] + wz * ov[8] + ov[12], Yy = wx * ov[1] + wy * ov[5] + wz * ov[9] + ov[13], a = one1 / zn, b = one1 / (w + r), rx = P.hx * ca[0][0] + P.hy * ca[0][1] + P.hz * ca[0][2] + e * V.px, ry = P.hx * ca[1][0] + P.hy * ca[1][1] + P.hz * ca[1][2] + e * V.py;
                    F4 x0 = X - rx, x1 = X + rx, y0 = Yy - ry, y1 = Yy + ry; x0 *= pick((I4)(x0 < zero), a, b); x1 *= pick((I4)(x1 > zero), a, b); y0 *= pick((I4)(y0 < zero), a, b); y1 *= pick((I4)(y1 > zero), a, b);
                    for (u32 j = 0; j < 4; j++) if (ok[j]) { Hole o = {1, true}; if (zn[j] >= 0.3f) { o = look(V, x0[j], x1[j], y0[j], y1[j], zn[j], solid); if (o.open <= 0) continue; } emit(Y, ii, q + j, px[j], d[j], wy[j], o); }
                }
            }
        }
    }
    // 排成顯示卡要的樣子：每一種形狀由近到遠
    size_t tot = 0; for (auto& a : b_) for (auto& b : a) tot += b.size(); inst.resize(tot); u32 at = 0;
    for (int sh = 0; sh < LS_COUNT; sh++) for (u32 p = 0; p < 8; p++) {
        auto& b = b_[sh][p]; const u32 n = (u32)b.size(); if (!n) continue;
        if (sh == LS_SOLID) {                                                 // 固定網格：同一塊的很多件一次畫；同一件連在一起的幾塊也併成一次
            ord_.resize(n); std::iota(ord_.begin(), ord_.end(), 0u); std::sort(ord_.begin(), ord_.end(), [&](u32 x, u32 y) { const Ref &X = b[x], &Y = b[y]; if (S.cl[X.cl].cls != S.cl[Y.cl].cls) return S.cl[X.cl].cls < S.cl[Y.cl].cls; return X.cl != Y.cl ? X.cl < Y.cl : X.d != Y.d ? X.d < Y.d : X.item < Y.item; });
            for (u32 i = 0; i < n;) {
                u32 e = i + 1; const Ref& r = b[ord_[i]]; const LiveCluster& C = S.cl[r.cl]; while (e < n && b[ord_[e]].cl == r.cl) e++; tris += (f64)(C.cnt / 3) * (e - i); LiveDraw* p2 = draws.empty() ? nullptr : &draws.back();
                if (p2 && e == i + 1 && p2->count == 1 && p2->matKind == C.cls && p2->idx + p2->cnt == C.first[0] && inst[p2->first].item == r.item) { p2->cnt += C.cnt; p2->d = mmin(p2->d, r.d); i = e; continue; }
                draws.push_back({LS_SOLID, 0, at, e - i, C.first[0], C.cnt, C.cls, r.d}); for (; i < e; i++) { const LiveItem& I = S.items[b[ord_[i]].item]; const LiveModel& M = S.models[I.model]; inst[at++] = {I.light, b[ord_[i]].item, C.first[1] | M.limb << 16, M.mat, Vec3(), 1}; }
            }
            std::stable_sort(draws.begin(), draws.end(), [](const LiveDraw& x, const LiveDraw& y) { return x.matKind != y.matKind ? x.matKind < y.matKind : x.d < y.d; }); continue;
        }
        u32 cnt[81] = {}; auto bin = [&](const Ref& r) { u32 v; memcpy(&v, &r.d, 4); return V.ortho ? 0u : mclamp((int)(v >> 20) - (125 << 3), 0, 79); };      // 距離每遠一倍分八格（浮點數的指數和前三位）
        for (auto& r : b) cnt[bin(r) + 1]++; for (int i = 0; i < 80; i++) cnt[i + 1] += cnt[i]; LiveInst* to = &inst[at]; u64 t = 0;
        for (auto& r : b) { const LiveCluster& C = S.cl[r.cl & 0x3fffffff]; const LiveModel& M = S.models[S.items[r.item].model]; const u32 l = r.cl >> 30; to[cnt[bin(r)]++] = {C.first[l] | (u32)(C.n[l] - 1) << 24, r.item, M.style | M.limb << 16, M.mat | (u32)mclamp(r.n * 256, 0.0f, 65535.0f) << 16, C.o, r.s}; t += mmin((u32)ceilf(r.n), (u32)C.n[l]); }
        tris += (f64)SHAPE_TRIS[sh] * (f64)t; if (sh >= LS_LEAF7 && sh < LS_STEM) leaves_ += (f64)SHAPE_TRIS[sh] * (f64)t; draws.push_back({(u32)sh, PER[p], at, n, 0, 0, 0, 0}); at += n;
    }
    inst.resize(at);
}

}  // namespace i2m
