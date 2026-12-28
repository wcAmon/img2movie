#include "walk.h"
#include "coder.h"

namespace i2m {
namespace {
const f32 UP = 0.34f, DOWN = 0.6f, QH = 100;                                  // 一步跨得上、跨得下多高；高度存到公分
const u32 MOST = 1 << 22;                                                     // 最多幾格、一共幾層（真的場景最多八萬）
template <class C> bool walkIO(C& c, WalkMap& w, std::vector<i32>& H) {
    Num hd, n[4], first[3], more; for (f32* p : {&w.x, &w.z, &w.step}) { u32 b; memcpy(&b, p, 4); b = raw32(c, b); memcpy(p, &b, 4); } w.nx = hd.io(c, w.nx); w.nz = hd.io(c, w.nz); if (w.nx < 0 || w.nz < 0 || w.nx > (i32)MOST || w.nz > (i32)MOST || (u64)w.nx * (u64)w.nz > MOST) return false;
    if (!C::W && (!sane(w.x) || !sane(w.z) || !(w.step >= 0.01f && w.step <= 10))) return false;
    const size_t N = (size_t)w.nx * (size_t)w.nz; if constexpr (!C::W) { w.at.assign(N + 1, 0); H.clear(); }
    auto cnt = [&](int i, int k) { return i < 0 || k < 0 ? 0 : (int)(w.at[(size_t)k * (size_t)w.nx + (size_t)i + 1] - w.at[(size_t)k * (size_t)w.nx + (size_t)i]); }; i32 last = 0;
    for (int k = 0; k < w.nz; k++) for (int i = 0; i < w.nx; i++) {
        if (i == 0 && c.dry()) return false; const size_t a = (size_t)k * (size_t)w.nx + (size_t)i; const int l = cnt(i - 1, k), t = cnt(i, k - 1), g = mmax(l, t); const i32 q = g + n[mmin(l, 1) + 2 * mmin(t, 1)].io(c, C::W ? cnt(i, k) - g : 0); if (q < 0 || q > 64) return false; if constexpr (!C::W) { w.at[a + 1] = w.at[a] + (u32)q; if (w.at[a + 1] > MOST) return false; }
        for (i32 e = 0; e < q; e++) {                                         // 每一層的高度：猜成左邊、上面那兩格同一層的樣子（平面往前延伸）
            i32 p = last; int how = 0; if (e < l) { p = H[w.at[a - 1] + (u32)e]; how = 1; } if (e < t) { const i32 u = H[w.at[a - (size_t)w.nx] + (u32)e]; if (how) { p = e < cnt(i - 1, k - 1) ? p + u - H[w.at[a - (size_t)w.nx - 1] + (u32)e] : (p + u) / 2; how = 2; } else p = u, how = 1; }
            const i32 v = sum(p, (e ? more : first[how]).io(c, C::W ? H[w.at[a] + (u32)e] - p : 0)); if constexpr (!C::W) H.push_back(v); last = v;
        }
    }
    return true;
}
}  // namespace

f32 WalkMap::level(int i, int k, f32 y, f32 up, f32 down) const {
    if (i < 0 || k < 0 || i >= nx || k >= nz) return 1e9f; const size_t a = (size_t)k * (size_t)nx + (size_t)i; f32 best = 1e9f, d = 1e9f; for (u32 e = at[a]; e < at[a + 1]; e++) { const f32 q = h[e] - y; if (q > up || q < -down) continue; if (fabsf(q) < d) { d = fabsf(q); best = h[e]; } } return best;
}
bool WalkMap::floor(Vec3 p, f32 up, f32 down, f32* y) const {
    const f32 u = (p.x - x) / step, v = (p.z - z) / step; const int i = (int)floorf(u), k = (int)floorf(v); f32 s = 0, w = 0; for (int q = 0; q < 4; q++) { const f32 e = level(i + (q & 1), k + (q >> 1), p.y, up, down); if (e > 1e8f) continue; const f32 a = (q & 1 ? u - (f32)i : 1 - u + (f32)i) * (q >> 1 ? v - (f32)k : 1 - v + (f32)k) + 1e-4f; s += e * a; w += a; } if (w <= 0) return false; *y = s / w; return true;
}
Vec3 WalkMap::move(Vec3 p, f32 dx, f32 dz) const {
    if (empty()) return p + Vec3(dx, 0, dz); const f32 L = sqrtf(dx * dx + dz * dz), R = step * 0.45f; const int N = mclamp((int)ceilf(L / (step * 0.45f)), 1, 256);
    for (int s = 0; s < N; s++) {
        Vec3 q = p + Vec3(dx / (f32)N, 0, dz / (f32)N); for (int it = 0; it < 3; it++) {      // 走不到的格子是一塊塊方磚，身體是一個小圓：重疊多少就推開多少，自然會沿著牆滑。身體多寬畫格子的時候已經算過了，這個圓不能比一格寬，不然只有一格寬的門（風車的門開著只有七十公分）進不去
            const int ci = (int)floorf((q.x - x) / step + 0.5f), ck = (int)floorf((q.z - z) / step + 0.5f); f32 deep = 0; Vec3 out; for (int k = ck - 2; k <= ck + 2; k++) for (int i = ci - 2; i <= ci + 2; i++) {
                if (level(i, k, p.y, UP, DOWN) < 1e8f) continue; const f32 bx = x + (f32)i * step, bz = z + (f32)k * step, hs = step * 0.5f; const f32 nxp = mclamp(q.x, bx - hs, bx + hs), nzp = mclamp(q.z, bz - hs, bz + hs); f32 ex = q.x - nxp, ez = q.z - nzp, d = sqrtf(ex * ex + ez * ez), in;
                if (d > 1e-6f) { in = R - d; ex /= d; ez /= d; } else { const f32 ax = hs - fabsf(q.x - bx), az = hs - fabsf(q.z - bz); if (ax < az) { ex = q.x < bx ? -1.0f : 1.0f; ez = 0; in = ax + R; } else { ez = q.z < bz ? -1.0f : 1.0f; ex = 0; in = az + R; } } if (in > deep) { deep = in; out = Vec3(ex, 0, ez); } }
            if (deep <= 1e-5f) break; q += out * deep; }
        f32 y; const int i = (int)floorf((q.x - x) / step + 0.5f), k = (int)floorf((q.z - z) / step + 0.5f); if (level(i, k, p.y, UP, DOWN) > 1e8f || !floor(q, UP, DOWN, &y)) break; q.y = y; p = q;
    }
    return p;
}
Vec3 WalkMap::near(Vec3 p, const std::vector<u8>* ok) const {
    f32 best = 1e30f; Vec3 r = p; for (int k = 0; k < nz; k++) for (int i = 0; i < nx; i++) { const size_t a = (size_t)k * (size_t)nx + (size_t)i; for (u32 e = at[a]; e < at[a + 1]; e++) { if (ok && !(*ok)[e]) continue; const Vec3 q(x + (f32)i * step, h[e], z + (f32)k * step); const f32 d = sq(q.x - p.x) + sq(q.z - p.z) + sq(mmax(0.0f, fabsf(q.y - p.y) - 0.3f)) * 0.5f; if (d < best) { best = d; r = q; } } } return r;
}
std::vector<u8> WalkMap::mainland() const {
    std::vector<u32> of(h.size(), 0), size{0}, todo; std::vector<u32> cell(h.size()); for (size_t c = 0; c + 1 < at.size(); c++) for (u32 e = at[c]; e < at[c + 1]; e++) cell[e] = (u32)c;      // of：每一層屬於第幾塊
    for (u32 s = 0; s < h.size(); s++) if (!of[s]) { const u32 id = (u32)size.size(); size.push_back(0); of[s] = id; todo.push_back(s); while (!todo.empty()) { const u32 a = todo.back(); todo.pop_back(); size[id]++; const int i = (int)(cell[a] % (u32)nx), k = (int)(cell[a] / (u32)nx); for (int d = 0; d < 4; d++) { const int u = i + (d == 0) - (d == 1), v = k + (d == 2) - (d == 3); if (u < 0 || v < 0 || u >= nx || v >= nz) continue; const size_t c = (size_t)v * (size_t)nx + (size_t)u; for (u32 e = at[c]; e < at[c + 1]; e++) if (!of[e] && fabsf(h[e] - h[a]) <= UP) { of[e] = id; todo.push_back(e); } } } }
    const u32 top = *std::max_element(size.begin(), size.end()); std::vector<u8> o(h.size()); for (size_t e = 0; e < h.size(); e++) o[e] = size[of[e]] * 8 >= top; return o;
}

WalkMap walkMap(const Bvh& B, const Box3& area, const std::vector<Vec3>& from, const WalkOpt& o) {
    WalkMap w; w.step = o.step; w.x = area.lo.x; w.z = area.lo.z; w.nx = mmax(1, (int)ceilf((area.hi.x - area.lo.x) / o.step) + 1); w.nz = mmax(1, (int)ceilf((area.hi.z - area.lo.z) / o.step) + 1); const size_t N = (size_t)w.nx * (size_t)w.nz; std::vector<std::vector<f32>> L(N);
    // 每一格往下找：朝上、頭頂有空間、身體四周沒有東西擋著的，才站得住
    parallelFor((size_t)w.nz, [&](size_t k) { for (int i = 0; i < w.nx; i++) {
        const f32 px = w.x + (f32)i * o.step, pz = w.z + (f32)k * o.step; f32 y = area.hi.y; auto& v = L[k * (size_t)w.nx + (size_t)i];
        for (int q = 0; q < 1000 && y > area.lo.y; q++) {      // 一層一層往下：招牌的筆畫、百葉窗、格柵可以有好幾十層
            const Hit t = B.ray(Vec3(px, y, pz), Vec3(0, -1, 0), y - area.lo.y); if (!t.ok()) break; f32 f = y - t.t; y = f - 0.02f;
            if (fabsf(B.triN(t.tri).y) < o.slope) {      // 剛好打在鋪石的側面、路緣的圓角上：往旁邊幾公分找站得住的，不然平地中間會多一根看不見的柱子
                f32 g = -1e9f; for (int d = 0; d < 8; d++) { const f32 a = 0.785398f * (f32)d, r = o.step * 0.36f; const Hit s = B.ray(Vec3(px + r * cosf(a), f + 0.12f, pz + r * sinf(a)), Vec3(0, -1, 0), 0.24f); if (s.ok() && fabsf(B.triN(s.tri).y) >= o.slope) g = mmax(g, f + 0.12f - s.t); }
                if (g < -1e8f) continue; f = g;
            }
            if (B.ray(Vec3(px, f + 0.04f, pz), Vec3(0, 1, 0), o.tall).ok()) continue;
            bool ok = true; for (f32 u = o.up + o.body; ok && u < o.tall; u += o.body * 1.1f) { Vec3 a, b; ok = B.closest(Vec3(px, f + u, pz), o.body, &a, &b) >= o.body; } if (ok && (v.empty() || v.back() - f > 0.3f)) v.push_back(f);
        }
        std::reverse(v.begin(), v.end());
    } });
    // 從出發的地方一格一格走出去，走不到的（屋頂、牆頂、圍起來的角落）都不留
    std::vector<std::vector<u8>> in(N); for (size_t a = 0; a < N; a++) in[a].assign(L[a].size(), 0); std::vector<std::pair<u32, u32>> st; auto nearest = [&](int i, int k, f32 y, f32 up, f32 down) { int b = -1; f32 d = 1e9f; if (i < 0 || k < 0 || i >= w.nx || k >= w.nz) return b; const auto& v = L[(size_t)k * (size_t)w.nx + (size_t)i]; for (size_t e = 0; e < v.size(); e++) { const f32 q = v[e] - y; if (q <= up && q >= -down && fabsf(q) < d) { d = fabsf(q); b = (int)e; } } return b; };
    for (Vec3 p : from) { const int ci = (int)floorf((p.x - w.x) / o.step + 0.5f), ck = (int)floorf((p.z - w.z) / o.step + 0.5f); f32 best = 1e9f; std::pair<u32, u32> at; for (int k = ck - 8; k <= ck + 8; k++) for (int i = ci - 8; i <= ci + 8; i++) { const int e = nearest(i, k, p.y, 0.6f, 2.6f); if (e < 0) continue; const f32 d = sq((f32)(i - ci)) + sq((f32)(k - ck)); if (d < best) { best = d; at = {(u32)k * (u32)w.nx + (u32)i, (u32)e}; } } if (best < 1e8f && !in[at.first][at.second]) { in[at.first][at.second] = 1; st.push_back(at); } }
    while (!st.empty()) { const auto [a, e] = st.back(); st.pop_back(); const int i = (int)(a % (u32)w.nx), k = (int)(a / (u32)w.nx); const f32 y = L[a][e]; for (int q = 0; q < 4; q++) { const int i2 = i + (q == 0) - (q == 1), k2 = k + (q == 2) - (q == 3), b = nearest(i2, k2, y, o.up, o.up); if (b < 0) continue; const size_t c = (size_t)k2 * (size_t)w.nx + (size_t)i2; if (!in[c][(size_t)b]) { in[c][(size_t)b] = 1; st.push_back({(u32)c, (u32)b}); } } }
    w.at.assign(N + 1, 0); for (size_t a = 0; a < N; a++) { for (size_t e = 0; e < L[a].size(); e++) if (in[a][e]) w.h.push_back(floorf(L[a][e] * QH + 0.5f) / QH); w.at[a + 1] = (u32)w.h.size(); }
    return w;
}
std::string packWalk(const WalkMap& W) { WalkMap w; w.x = W.x; w.z = W.z; w.step = W.step; w.nx = W.nx; w.nz = W.nz; w.at = W.at; std::vector<i32> H; for (f32 q : W.h) H.push_back((i32)floorf(q * QH + 0.5f)); Enc c; if (w.at.empty()) w.at.assign((size_t)w.nx * (size_t)w.nz + 1, 0); walkIO(c, w, H); return c.done(); }
bool unpackWalk(const void* d, size_t n, WalkMap& w) { Dec c(d, n); std::vector<i32> H; w = WalkMap(); if (!walkIO(c, w, H)) return false; for (i32 q : H) w.h.push_back((f32)q / QH); return true; }

}  // namespace i2m
