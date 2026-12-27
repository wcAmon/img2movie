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
    if (L.size() < 40) return;
    const f32 pad = 0.5f; lo = bb.lo - Vec3(pad); const Vec3 e = bb.hi - bb.lo + Vec3(2 * pad); cell = mmax(0.06f, cbrtf(e.x * e.y * e.z / 150000)); for (int i = 0; i < 3; i++) n[i] = (int)ceilf(e[i] / cell) + 1; const size_t N = (size_t)n[0] * n[1] * n[2]; std::vector<f32> a(N, 0), s(N, 0), T(N), E[2]; f32 ws = 0;
    for (auto& l : L) { const Vec3 q = (l.p + rot(l.q, Vec3(0, l.L * 0.5f, 0)) - lo) / cell; a[id(mclamp((int)(q.x + 0.5f), 0, n[0] - 1), mclamp((int)(q.y + 0.5f), 0, n[1] - 1), mclamp((int)(q.z + 0.5f), 0, n[2] - 1))] += l.L * l.W * 0.3f; }      // 投影面積：葉形約佔方框六成、方向平均再打對折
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
    std::vector<f32> q = s; const int R = mmax(1, (int)(0.4f / cell)); for (int ax = 0; ax < 3; ax++) blur(q, ax, R); v.resize(N); for (size_t i = 0; i < N; i++) v[i] = s[i] / mmax(1e-3f, q[i]);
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
static void ball(LiveCluster& c, const Box3& b) { c.c = c.o = b.center(); c.r = len(b.hi - b.lo) * 0.5f; }

u32 LiveScene::add(const Foliage& f, const Mesh* solid, const std::vector<u8>& solidLimb, f32 flat, const std::vector<u32>& matKind, const std::vector<u32>& group, const std::vector<Vec4>& limbs, u32 matBase, f32 back) {
    LiveModel M; Box3 bb; for (auto& l : f.leaf) bb.add(l.p); for (auto& l : f.blade) bb.add(l.p); for (auto& l : f.fuzz) bb.add(l.p); for (auto& s : f.stem) for (auto& p : s.p) bb.add(p);
    M.mat = matBase; M.style = (u32)style.size() / 8; M.limb = (u32)limb.size(); limb.insert(limb.end(), limbs.begin(), limbs.end()); if (limbs.size() > 1) M.wind = 2; std::vector<std::pair<Vec3, f32>> all;
    // 葉子：三種拓撲各自分層。樣式（形狀、材質、寬長比、摺）種類不多，放在另一張表
    std::vector<LeafRec> G[3]; for (auto& l : f.leaf) G[l.shape == 1 ? 1 : l.shape == 4 ? 2 : 0].push_back(l); const LeafShade sh(f.leaf, bb); std::vector<u32> keys;
    for (int g = 0; g < 3; g++) {
        auto Ls = layers(G[g], bb); M.classes[g] = (u8)Ls.size();
        for (size_t c = 0; c < Ls.size(); c++) { M.at[g][c] = (u32)cl.size(); for (auto& ids : Ls[c]) {
            LiveCluster q; q.kind = (u8)g; q.cls = (u8)c; q.first[0] = (u32)leaf.size(); q.n[0] = (u16)ids.size(); Box3 b; f64 sl = 0; for (u32 i : ids) { const LeafRec& l = G[g][i]; b.add(l.p); b.add(l.p + rot(l.q, Vec3(0, l.L, 0))); sl += l.L; } ball(q, b); q.size = (f32)(sl / (f64)ids.size()); q.r += q.size * 0.3f;
            for (u32 i : ids) {
                const LeafRec& l = G[g][i]; const f32 as = l.W / l.L; const u32 fo = l.shape == 4 ? (u32)l.fold : (u32)mclamp(l.fold * 8 + 0.5f, 0.0f, 7.0f), key = l.shape | (u32)l.flat << 3 | (u32)l.mat << 4 | fo << 12 | (u32)mclamp(as * 20 + 0.5f, 0.0f, 63.0f) << 16 | (l.lit ? 1u : 0u) << 22;
                u32 s = 0; while (s < keys.size() && keys[s] != key) s++; if (s == keys.size()) { if (s < 64) { keys.push_back(key); const f32 v[8] = {(f32)l.shape, (f32)(matBase + l.mat), as, l.shape == 4 ? 0.1f : l.fold, (f32)l.flat, l.lit ? 1.0f : 0.0f, matKind[l.mat] == 5 ? 1.0f : 0.0f, back}; style.insert(style.end(), v, v + 8); } else s = 63; }
                LiveRec r; u32 z; r.w[0] = pos0(l.p, q.o, z); r.w[1] = z | log8(l.L, 0.002f, 28) << 16 | (u32)l.rnd << 24; r.w[2] = quat32(l.q); const u32 ao = l.lit ? l.lit : (u32)mclamp(sh.get(l.p + rot(l.q, Vec3(0, l.L * 0.5f, 0))) * 15.5f + 0.5f, 0.0f, 31.0f);
                r.w[3] = (u32)(l.tint >> 3) | (u32)(l.dry >> 5) << 5 | (u32)mclamp((l.curl + 1) * 15.5f + 0.5f, 0.0f, 31.0f) << 8 | s << 13 | (u32)l.limb << 19 | ao << 25; leaf.push_back(r);
            }
            all.push_back({q.c, q.r}); cl.push_back(q);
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
                LiveCluster q; q.kind = LK_STEM; q.cls = (u8)nc; Box3 b; for (size_t j = i; j < e; j++) { for (auto& p : S[c[j]].p) b.add(p); q.size = mmax(q.size, S[c[j]].r[0]); } ball(q, b); q.r += q.size; std::vector<u32> keep;
                for (int l = 0; l < 3; l++) { q.first[l] = (u32)stem.size(); for (size_t j = i; j < e; j++) { const StemRec& s = S[c[j]]; thin(s, l == 0 ? 0.0f : l == 1 ? 0.006f : 0.025f, keep); for (u32 k : keep) { LiveRec r; u32 z; r.w[0] = pos0(s.p[k], q.o, z); r.w[1] = z | log16(s.r[k], 0.0002f, 6400) << 16; const bool leafy = s.v >= 0; r.w[2] = (s.col & 0xffffffu) | (leafy ? (s.aux >> 25) << 1 | (matKind[s.aux & 255] == 5 ? 1u : 0u) : 255u) << 24; r.w[3] = (s.aux & 255) | (leafy ? (u32)(msat(s.v) * 255 + 0.5f) : s.aux >> 8 & 255) << 8 | (s.v < 0 ? 0u : 1u) << 16 | (k + 1 == s.p.size() ? 1u : 0u) << 17 | (u32)s.limb << 18 | (s.aux >> 16 & 255) << 24; stem.push_back(r); } } q.n[l] = (u16)(stem.size() - q.first[l]); }
                all.push_back({q.c, q.r}); cl.push_back(q); i = e;
            }
            nc++;
        }
        M.classes[LK_STEM] = (u8)nc; M.at[LK_STEM][nc] = (u32)cl.size();
    }
    {   auto Ls = layers(f.blade, bb); M.classes[LK_BLADE] = (u8)Ls.size();
        for (size_t c = 0; c < Ls.size(); c++) { M.at[LK_BLADE][c] = (u32)cl.size(); for (auto& ids : Ls[c]) {
            LiveCluster q; q.kind = LK_BLADE; q.cls = (u8)c; q.first[0] = (u32)blade.size(); q.n[0] = (u16)ids.size(); Box3 b; f64 sw = 0, h = 0; for (u32 i : ids) { const BladeRec& g = f.blade[i]; b.add(g.p); b.add(g.p + Vec3(cosf(g.yaw) * g.h * 0.7f, g.h, sinf(g.yaw) * g.h * 0.7f)); sw += g.w; h += g.h; } ball(q, b); q.size = (f32)(sw / (f64)ids.size()); q.h = (f32)(h / (f64)ids.size());
            for (u32 i : ids) { const BladeRec& g = f.blade[i]; LiveRec r; u32 z; auto u = [](f32 x, f32 hi) { return (u32)(msat(x / hi) * 255 + 0.5f); }; r.w[0] = pos0(g.p, q.o, z); r.w[1] = z | (u32)(mfract(g.yaw / TAU + 0.5f) * 255 + 0.5f) << 16 | (u32)g.rnd << 24; r.w[2] = log16(g.h, 0.001f, 5000) | log16(g.w, 0.0001f, 6400) << 16; r.w[3] = u(g.e0, 0.5f) | u(g.bend, 1.5f) << 8 | (u32)g.tint << 16; blade.push_back(r); }
            all.push_back({q.c, q.r}); cl.push_back(q);
        } }
        M.at[LK_BLADE][Ls.size()] = (u32)cl.size();
    }
    {   auto Ls = layers(f.fuzz, bb); M.classes[LK_FUZZ] = (u8)Ls.size();
        for (size_t c = 0; c < Ls.size(); c++) { M.at[LK_FUZZ][c] = (u32)cl.size(); for (auto& ids : Ls[c]) {
            LiveCluster q; q.kind = LK_FUZZ; q.cls = (u8)c; q.first[0] = (u32)fuzz.size(); q.n[0] = (u16)ids.size(); Box3 b; f64 h = 0; for (u32 i : ids) { b.add(f.fuzz[i].p); b.add(f.fuzz[i].p + f.fuzz[i].d); h += len(f.fuzz[i].d); } ball(q, b); q.size = (f32)(h / (f64)ids.size());
            for (u32 i : ids) { const FuzzRec& g = f.fuzz[i]; const f32 l = len(g.d); LiveRec r; u32 z; r.w[0] = pos0(g.p, q.o, z); r.w[1] = z | log8(l, 0.001f, 36) << 16 | (u32)g.c0 << 24; r.w[2] = snorm2(g.d / mmax(l, 1e-6f)); r.w[3] = (u32)g.c1[0] | (u32)g.c1[1] << 8 | (u32)g.c1[2] << 16 | (u32)g.mat << 24; fuzz.push_back(r); }
            all.push_back({q.c, q.r}); cl.push_back(q);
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
            LiveCluster q; q.kind = LK_SOLID; q.cls = (u8)mk; q.first[0] = (u32)idx.size(); q.cnt = (u32)(e - a) * 3; q.first[1] = st; Box3 c; for (size_t i = a; i < e; i++) for (int j = 0; j < 3; j++) { const u32 x = m.idx[k[i].second * 3 + (u32)j]; c.add(m.p[x]); idx.push_back(v0 + x); } ball(q, c); all.push_back({q.c, q.r}); cl.push_back(q); a = e;
        }
    }
    M.classes[LK_SOLID] = 1; M.at[LK_SOLID][1] = (u32)cl.size();
    Box3 w; for (auto& q : all) { w.add(q.first - Vec3(q.second)); w.add(q.first + Vec3(q.second)); } M.c = w.center(); for (auto& q : all) M.r = mmax(M.r, dist(q.first, M.c) + q.second);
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

void liveBuild(const LiveSrc& src, LiveScene& S) {
    std::vector<u32> base, id; for (auto& m : src.models) { base.push_back((u32)S.vtx.size() / LIVE_VTX); std::vector<u32> g; for (size_t k = 0; k < m.kinds.size(); k++) { static const f32 none[24] = {}; g.push_back(liveGroup(m.kinds[k], (m.mat + k + 1) * 24 <= src.mats.size() ? &src.mats[(m.mat + k) * 24] : none)); } id.push_back(S.add(m.f, &m.solid, m.limb, m.flat, m.kinds, g, m.limbs, m.mat, m.back)); }
    for (auto& t : src.items) S.place(t.xf, id[t.model], t.tint, t.seed, t.wind, t.light == LIVE_DARK ? LIVE_DARK : t.light - base[t.model], t.mask, t.cal);
    S.finish();
}
std::vector<LiveItemRec> LiveScene::itemRecs() const {
    std::vector<LiveItemRec> o(items.size()); for (size_t i = 0; i < items.size(); i++) { const LiveItem& a = items[i]; memcpy(o[i].m, a.m, 48); o[i].tint = a.tint; o[i].seed = a.seed; o[i].wind = a.wind; o[i].kind = models[a.model].wind | (u32)mclamp(a.cal * 100 + 0.5f, 1.0f, 255.0f) << 8; } return o;
}

// ───────────────────────────── 每一格：哪些小叢看得到、畫幾筆 ─────────────────────────────
const u32 SUB = LIVE_PACK / 4;                                                // 每一種形狀再照「要畫幾筆」分四批，少的就不必叫顯示卡跑滿
static const u32 SHAPE_TRIS[LS_COUNT] = {0, 6, 12, 32, 2, 1, 2, 7, 3, 1, 1};
void liveWind(Vec3 D, f32 strength, f32 gust, f32 speed, Vec2 lo, f32 step, f32 t, f32* out) {
    for (int j = 0; j < LIVE_WIND; j++) for (int i = 0; i < LIVE_WIND; i++) {
        const f32 x = lo.x + (f32)i * step, z = lo.y + (f32)j * step, g = fbm(Vec3(x * 0.10f - D.x * t * speed * 0.10f, t * 0.12f, z * 0.10f - D.z * t * speed * 0.10f), 3, 901), s = strength * mmax(0.0f, 1 + gust * 1.8f * g), side = 0.35f * noise1(t * 0.55f + x * 0.07f + z * 0.05f, 17);
        f32* o = out + (j * LIVE_WIND + i) * 2; o[0] = (D.x - D.z * side) * s; o[1] = (D.z + D.x * side) * s;
    }
}
void LiveCull::depth(const u8* p, u32 w, u32 h, f32 zn, f32 zf) {
    size_t l = 0; for (int W = (int)w, H = (int)h;; W = (W + 1) >> 1, H = (H + 1) >> 1, l++) { if (lev_.size() <= l) lev_.push_back({}); Lev& q = lev_[l]; q.w = W; q.h = H; q.z.resize((size_t)W * H); if (W == 1 && H == 1) break; } lev_.resize(l + 1);
    for (size_t i = 0; i < (size_t)w * h; i++) { const f32 z = (f32)((u32)p[i * 4] << 16 | (u32)p[i * 4 + 1] << 8 | p[i * 4 + 2]) * (1 / 16777215.0f); lev_[0].z[i] = z >= 1 ? 1e9f : zf * zn / (zf - z * (zf - zn)) * 1.002f + 0.01f; }      // 深度緩衝 → 離鏡頭平面幾公尺，留一點餘裕
    for (size_t k = 1; k <= l; k++) { const Lev& a = lev_[k - 1]; Lev& b = lev_[k]; for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) { const int X = x * 2, Y = y * 2, X1 = mmin(X + 1, a.w - 1), Y1 = mmin(Y + 1, a.h - 1); auto g = [&](int i, int j) { return a.z[(size_t)j * a.w + i]; }; b.z[(size_t)y * b.w + x] = mmax(mmax(g(X, Y), g(X1, Y)), mmax(g(X, Y1), g(X1, Y1))); } }
}
void LiveCull::run(const LiveScene& S, const LiveView& V) {
    for (auto& a : b_) for (auto& b : a) b.clear(); inst.clear(); draws.clear(); tris = 0; seen = 0; const LiveQuality& Q = V.q;
    if (most_.size() != S.models.size()) { most_.assign(S.models.size(), {}); for (size_t i = 0; i < S.models.size(); i++) { const LiveModel& M = S.models[i]; for (int k = 0; k < LK_COUNT; k++) for (int c = 0; c < M.classes[k]; c++) for (u32 q = M.at[k][c]; q < M.at[k][c + 1]; q++) most_[i].v[k][c] = mmax(most_[i].v[k][c], S.cl[q].size); } }
    auto out = [&](Vec3 c, f32 r, bool& in) { in = true; for (u32 i = 0; i < V.np; i++) { const f32 d = V.pl[i][0] * c.x + V.pl[i][1] * c.y + V.pl[i][2] * c.z + V.pl[i][3]; if (d < -r) return true; if (d < r) in = false; } return false; };
    auto near = [&](Vec3 c, f32 r) { return V.ortho ? 1.0f : mmax(0.25f, dist(c, V.eye) - r); };
    const bool occ = V.occ && !lev_.empty() && lev_[0].w > 1;
    auto hidden = [&](Vec3 c, f32 r) {                                        // 外接球在那一格畫面上蓋到的小格，最遠的都還在它前面 → 看不到
        if (!occ) return false;
        const f32* m = V.ovp; r += V.move; const f32 w = m[3] * c.x + m[7] * c.y + m[11] * c.z + m[15], zn = w - r; if (zn < 0.3f) return false;
        const f32 X = m[0] * c.x + m[4] * c.y + m[8] * c.z + m[12], Y = m[1] * c.x + m[5] * c.y + m[9] * c.z + m[13], a = 1 / zn, b = 1 / (w + r), rx = r * V.px, ry = r * V.py; f32 x0 = X - rx, x1 = X + rx, y0 = Y - ry, y1 = Y + ry; x0 *= x0 < 0 ? a : b; x1 *= x1 > 0 ? a : b; y0 *= y0 < 0 ? a : b; y1 *= y1 > 0 ? a : b;
        if (V.turn && (x0 < -1 || x1 > 1 || y0 < -1 || y1 > 1)) return false;      // 剛轉頭：那時候畫面外的不知道
        const Lev& L0 = lev_[0]; auto t = [](f32 x, int n) { return mclamp((int)floorf((x * 0.5f + 0.5f) * (f32)n), 0, n - 1); }; const int i0 = t(x0, L0.w), i1 = t(x1, L0.w), j0 = t(y0, L0.h), j1 = t(y1, L0.h); size_t l = 0; while ((i1 >> l) - (i0 >> l) > 2 || (j1 >> l) - (j0 >> l) > 2) l++; if (l >= lev_.size()) return false;
        const Lev& L = lev_[l]; for (int j = j0 >> l; j <= j1 >> l; j++) for (int i = i0 >> l; i <= i1 >> l; i++) if (L.z[(size_t)j * L.w + i] >= zn) return false; return true;
    };
    for (u32 gi = 0; gi < S.groups.size(); gi++) {
        const LiveGroup& G = S.groups[gi]; bool gin; if (out(G.c, G.r, gin)) continue; if (2 * G.big * V.ppm / near(G.c, G.r) < Q.minPx || hidden(G.c, G.r)) continue;
        for (u32 ii = G.first; ii < G.first + G.n; ii++) {
            const LiveItem& I = S.items[ii]; if (!(I.mask & V.bit)) continue; bool iin = gin; if (!gin && out(I.c, I.r, iin)) continue; const f32 d0 = near(I.c, I.r), k0 = V.ppm / d0; if (2 * I.r * k0 < Q.minPx || (G.n > 1 && hidden(I.c, I.r))) continue;
            const LiveModel& M = S.models[I.model]; const f32* m = I.m; const u32 total = M.at[LK_SOLID][1] - M.at[LK_LEAF][0]; seen++;
            auto world = [&](Vec3 p) { return Vec3(m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]); };
            const bool one = total <= 3;                                      // 整件只有一兩叢：不必再檢查一次
            for (int k = 0; k < LK_COUNT; k++) for (int c = 0; c < M.classes[k]; c++) {
                const u32 a = M.at[k][c], e = M.at[k][c + 1]; if (a == e) continue; f32 hi = 1, lo = 0;
                if (k != LK_STEM && k != LK_SOLID) { hi = 1.0f / (f32)(1u << (2 * c)); lo = c + 1 == M.classes[k] ? 0 : hi * 0.25f; }
                if (k != LK_SOLID && e - a > 2) { const f32 l = most_[I.model].v[k][c] * k0 * I.s; if (k == LK_STEM ? l < Q.stemPx : k == LK_BLADE ? l / Q.bladePx <= lo : l * l / (Q.leafPx * Q.leafPx) <= lo) continue; }      // 遠的樹：最細的那幾層佔了大半的小叢，一片也不會畫
                for (u32 q = a; q < e; q++) {
                    const LiveCluster& C = S.cl[q]; const Vec3 w = one ? I.c : world(C.c); const f32 R = C.r * I.s; f32 d = one ? d0 : near(w, R * 0.6f), px = V.ppm / d * I.s;
                    if (k == LK_STEM) { if (C.size * px < Q.stemPx || (V.ortho && C.size * I.s < Q.soft * mmax(0.0f, w.y) * 0.12f)) continue; }
                    bool in; if (!iin && !one && out(w, R + (k < LK_STEM ? C.size * I.s : 0), in)) continue; if (!one && hidden(w, R + (k < LK_STEM ? C.size * I.s : 0))) continue;
                    if (k == LK_SOLID) { b_[LS_SOLID][0].push_back({ii, q, 0, 1, d}); continue; }
                    if (k == LK_STEM) { const int l = 0.025f * px < Q.stemTol ? 2 : 0.006f * px < Q.stemTol ? 1 : 0; const u32 n = C.n[l]; b_[LS_STEM][mmin(3u, (n - 1) / SUB)].push_back({ii, q | (u32)l << 30, (f32)n, 1, d}); continue; }
                    f32 f, s, P; LiveShape sh;
                    if (k == LK_BLADE) { P = Q.bladePx; const f32 x = C.size * px / P; f = mmin(1.0f, x); s = 1 / f; const f32 h = C.h * px; sh = h > Q.blade4 ? LS_BLADE4 : h > Q.blade2 ? LS_BLADE2 : LS_BLADE1; }
                    else { P = Q.leafPx; if (Q.soft > 0) P = mmax(P, Q.soft * w.y * V.ppm); const f32 l = C.size * px, x = l / P; f = mmin(1.0f, x * x); s = 1 / sqrtf(f); sh = k == LK_FUZZ ? LS_FUZZ : l > (k == LK_PINNA ? Q.pinnaNear : Q.leafNear) ? (LiveShape)(LS_LEAF7 + k) : k == LK_IVY && l > Q.leafNear * 0.45f ? LS_LEAF7 : mmax(l, P) > Q.leafTri ? LS_LEAF2 : LS_LEAF1; if (k == LK_FUZZ && f < 0.02f) continue; }
                    if (f <= lo) continue; const f32 x = f >= hi ? 1.0f : (f - lo) / (hi - lo); const f32 n = (f32)C.n[0] * x * 1.25f + 0.01f;      // 最後兩成慢慢長出來，走近的時候不會一片片冒
                    b_[sh][mmin(3u, ((u32)mmin(ceilf(n), (f32)C.n[0]) - 1) / SUB)].push_back({ii, q, n, s, d});
                }
            }
        }
    }
    // 排成顯示卡要的樣子：每一種形狀由近到遠
    size_t tot = 0; for (auto& a : b_) for (auto& b : a) tot += b.size(); inst.resize(tot); u32 at = 0;
    for (int sh = 0; sh < LS_COUNT; sh++) for (u32 p = 0; p < 4; p++) {
        auto& b = b_[sh][p]; const u32 n = (u32)b.size(); if (!n) continue; ord_.resize(n); u32 cnt[65] = {}; auto bin = [&](const Ref& r) { return V.ortho ? 0u : (u32)mclamp((log2f(r.d) + 2) * 7, 0.0f, 63.0f); };
        if (sh == LS_SOLID) {                                                 // 固定網格：同一塊的很多件一次畫；同一件連在一起的幾塊也併成一次
            std::iota(ord_.begin(), ord_.end(), 0u); std::sort(ord_.begin(), ord_.end(), [&](u32 x, u32 y) { const Ref &X = b[x], &Y = b[y]; if (S.cl[X.cl].cls != S.cl[Y.cl].cls) return S.cl[X.cl].cls < S.cl[Y.cl].cls; return X.cl != Y.cl ? X.cl < Y.cl : X.d != Y.d ? X.d < Y.d : X.item < Y.item; });
            for (u32 i = 0; i < n;) {
                u32 e = i + 1; const Ref& r = b[ord_[i]]; const LiveCluster& C = S.cl[r.cl]; while (e < n && b[ord_[e]].cl == r.cl) e++; tris += (f64)(C.cnt / 3) * (e - i); LiveDraw* p2 = draws.empty() ? nullptr : &draws.back();
                if (p2 && e == i + 1 && p2->count == 1 && p2->matKind == C.cls && p2->idx + p2->cnt == C.first[0] && inst[p2->first].item == r.item) { p2->cnt += C.cnt; p2->d = mmin(p2->d, r.d); i = e; continue; }
                draws.push_back({LS_SOLID, 0, at, e - i, C.first[0], C.cnt, C.cls, r.d}); for (; i < e; i++) { const LiveItem& I = S.items[b[ord_[i]].item]; const LiveModel& M = S.models[I.model]; inst[at++] = {I.light, b[ord_[i]].item, C.first[1] | M.limb << 16, M.mat, Vec3(), 1}; }
            }
            std::stable_sort(draws.begin(), draws.end(), [](const LiveDraw& x, const LiveDraw& y) { return x.matKind != y.matKind ? x.matKind < y.matKind : x.d < y.d; }); continue;
        }
        for (auto& r : b) cnt[bin(r) + 1]++; for (int i = 0; i < 64; i++) cnt[i + 1] += cnt[i]; for (u32 i = 0; i < n; i++) ord_[cnt[bin(b[i])]++] = i;
        const u32 start = at;
        for (u32 i = 0; i < n; i++) {
            const Ref& r = b[ord_[i]]; const LiveItem& I = S.items[r.item]; const LiveCluster& C = S.cl[r.cl & 0x3fffffff]; const LiveModel& M = S.models[I.model]; const u32 l = r.cl >> 30;
            inst[at++] = {C.first[l] | (u32)(C.n[l] - 1) << 24, r.item, M.style | M.limb << 16, M.mat | (u32)mclamp(r.n * 256, 0.0f, 65535.0f) << 16, C.o, r.s}; tris += SHAPE_TRIS[sh] * mmin(ceilf(r.n), (f32)C.n[l]);
        }
        draws.push_back({(u32)sh, (p + 1) * SUB, start, at - start, 0, 0, 0, 0});
    }
    inst.resize(at);
}

}  // namespace i2m
