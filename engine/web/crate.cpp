#include "crate.h"

namespace i2m {

u16 toHalf(f32 x) {
    u32 v; memcpy(&v, &x, 4); const u32 s = v >> 16 & 0x8000; v &= 0x7fffffff; if (v > 0x7f800000) return 0x7fff; if (v > 0x47ffefff) return (u16)(s | 0x7c00);
    if (v < 0x38800000) { const int e = 113 - (int)(v >> 23); v = e < 24 ? ((v & 0x7fffff) | 0x800000) >> e : 0; } else v += 0xc8000000; return (u16)(s | (v + 0xfff + (v >> 13 & 1)) >> 13);
}
f64 six(f32 x) {
    if (x == 0 || !(x - x == 0)) return x; const f64 v = fabs((f64)x); int e = (int)floor(log10(v)); static const f64 P[] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    int k = 5 - e; if (k > 22) return x; auto q = [&](int j) { return nearbyint(j >= 0 ? v * P[j] : v / P[-j]); }; f64 n = q(k); if (n >= 1e6) n = q(--k); else if (n < 1e5) n = q(++k); const f64 r = k >= 0 ? n / P[k] : n * P[-k]; return x < 0 ? -r : r;
}

void Land::take(const Crate& c) {
    for (int k = 0; k < 2; k++) { const Crate::Grid& g = c.grid[k]; grid[k] = {{six(g.x), six(g.z)}, six(g.step), {six(g.a), six(g.b), six(g.c)}, {g.nx, g.ny, g.nz}}; } auto all = [&](std::vector<f32>& v, CrateSpan k) { v.assign(c.get<f32>(k), c.get<f32>(k) + c.count<f32>(k)); }; all(floor, CR_FLOOR); all(avg, CR_AVG);
    const int n = grid[0].n[0] * grid[0].n[2]; f64 s = 0; for (int i = 0; i < n; i++) s += floor[(size_t)i]; mean = s / n;
}
f64 Land::ground(f64 x, f64 z) const {
    const Grid& g = grid[0]; if (floor.empty()) return 0; const f64 u = clamp((x - g.lo[0]) / g.step, 0, g.n[0] - 1.01), v = clamp((z - g.lo[1]) / g.step, 0, g.n[2] - 1.01), i = ::floor(u), k = ::floor(v), a = u - i, b = v - k;
    auto F = [&](f64 q, f64 r) { return (f64)floor[(size_t)(r * g.n[0] + q)]; }; return (F(i, k) * (1 - a) + F(i + 1, k) * a) * (1 - b) + (F(i, k + 1) * (1 - a) + F(i + 1, k + 1) * a) * b;
}
f64 Land::dim(D3 p) const {
    size_t o = 0, f = 0; if (avg.empty()) return 1; for (int q = 0; q < 2; q++) {
        const Grid& g = grid[q]; const int nx = g.n[0], ny = g.n[1], nz = g.n[2]; const f64 u = (p.x - g.lo[0]) / g.step, v = (p.z - g.lo[1]) / g.step; if (q == 0 && !(u >= 0 && v >= 0 && u <= nx - 1 && v <= nz - 1)) { o += (size_t)(nx * ny * nz); f += (size_t)(nx * nz); continue; }
        const int i = (int)clamp(round0(u), 0, nx - 1), k = (int)clamp(round0(v), 0, nz - 1), y = (int)clamp(round0(log2(fmax((p.y - floor[f + (size_t)(k * nx + i)] - g.up[2]) / g.up[0] + 1, 1e-3)) / log2(g.up[1])), 0, ny - 1); o += (size_t)((k * ny + y) * nx + i); break;
    }
    const f32* d = &avg[o * 3]; return fmax(1e-5, 0.2126 * d[0] + 0.7152 * d[1] + 0.0722 * d[2]);
}

bool Crater::take(u32 kind, u32 index, const void* p, size_t n) {
    if (kind == PK_HEAD) head.assign((const char*)p, n); if (kind == PK_EXTRA) extra.assign((const char*)p, n); if (kind == PK_HEAD || kind == PK_EXTRA || kind == PK_GRID) light = true; return L.take(kind, index, p, n);
}
void Crater::build() {
    L.build(O); Crate C; std::vector<std::vector<u8>> own(CR_COUNT); const void* src[CR_COUNT] = {}; auto put = [&](CrateSpan k, const auto& v) { src[k] = v.data(); C.bytes[k] = (u32)(v.size() * sizeof(v[0])); }; auto mine = [&](CrateSpan k, const auto& v) { own[k].assign((const u8*)v.data(), (const u8*)v.data() + v.size() * sizeof(v[0])); put(k, own[k]); };
    put(CR_LEAF, O.leaf); put(CR_STEM, O.stem); put(CR_BLADE, O.blade); put(CR_FUZZ, O.fuzz); put(CR_VTX, O.vtx); put(CR_IDX, O.idx); put(CR_CL, O.cl); put(CR_MODELS, O.models); put(CR_ITEMS, O.items); put(CR_GROUPS, O.groups); put(CR_LIMB, O.limb); mine(CR_RECS, O.itemRecs());
    { std::vector<u32> v; v.reserve(L.src.vert.size()); for (auto& q : L.src.vert) v.push_back(rgb9e5(q)); mine(CR_LIGHT, v); }
    { const size_t n = O.style.size() / 8, h = (n + 1023) / 1024; std::vector<f32> a(1024 * h * 8, 0); for (size_t i = 0; i < n; i++) { const size_t x = i & 1023, y = (i >> 10) * 2; memcpy(&a[(y * 1024 + x) * 4], &O.style[i * 8], 16); memcpy(&a[((y + 1) * 1024 + x) * 4], &O.style[i * 8 + 4], 16); } C.styleH = (i32)h * 2; mine(CR_STYLE, a); }      // 葉子的樣式：一筆上下兩格
    for (int k = 0; k < 2; k++) { const LiveGrid& g = L.src.grid[k]; C.grid[k] = {g.x, g.z, g.step, g.a, g.b, g.c, g.nx, g.ny, g.nz}; }
    if (light) {                                                              // 光點 → 三塊（紅、綠、藍，每塊四個係數）＋看得到多少天空＋地面多高；兩層疊在一起
        light = false; const LiveGrid *g = L.src.grid; const int W = mmax(g[0].nx, g[1].nx), H = mmax(g[0].ny, g[1].ny), Z = g[0].nz + g[1].nz; C.vw = W; C.vh = H; C.vz = Z; const size_t N = (size_t)W * (size_t)H * (size_t)Z; std::vector<u16> T[3], S(N * 2, 0), F((size_t)W * (size_t)Z * 2, 0); for (auto& t : T) t.assign(N * 4, 0); std::vector<f32> flo, avg; int z0 = 0;
        for (int k = 0; k < 2; k++) { size_t p = 0, q = 0; for (int z = 0; z < g[k].nz; z++) { for (int x = 0; x < g[k].nx; x++) { F[((size_t)(z + z0) * (size_t)W + (size_t)x) * 2] = toHalf(g[k].floor[q]); flo.push_back(g[k].floor[q++]); } for (int y = 0; y < g[k].ny; y++) for (int x = 0; x < g[k].nx; x++) { const size_t o = ((size_t)((z + z0) * H + y) * (size_t)W + (size_t)x) * 4; const f32* s = &g[k].sh[p]; S[o / 2] = toHalf(g[k].sky[p / 12]); for (int c = 0; c < 3; c++) { avg.push_back(s[c * 4]); for (int e = 0; e < 4; e++) T[c][o + (size_t)e] = toHalf(s[c * 4 + e]); } p += 12; } } z0 += g[k].nz; }
        for (int c = 0; c < 3; c++) mine((CrateSpan)(CR_VOL_R + c), T[c]); mine(CR_VOL_S, S); mine(CR_VOL_F, F); mine(CR_FLOOR, flo); mine(CR_AVG, avg); put(CR_HEAD, head); put(CR_EXTRA, extra);
        if (sky.px.empty()) bakeSky(L.head.sky, sky); std::vector<u32> px(sky.px.size()); std::vector<u8> pa(px.size()); for (size_t i = 0; i < px.size(); i++) { px[i] = rgb9e5(sky.px[i].xyz()); pa[i] = (u8)(msat(sky.px[i].w) * 255 + 0.5f); } mine(CR_SKY, px); mine(CR_SKYA, pa);
        C.skyW = sky.w; C.skyH = sky.h; for (int e = 0; e < 3; e++) { C.sunDir[e] = sky.sunDir[e]; C.sunE[e] = sky.sunE[e]; C.skyAvg[e] = sky.avg[e]; } C.stars = sky.stars; C.disc = sky.disc;
    }
    size_t n = (sizeof(Crate) + 15) & ~(size_t)15; for (u32 k = 0; k < CR_COUNT; k++) { C.at[k] = (u32)n; n += (C.bytes[k] + 15u) & ~15u; } out.assign(n, 0); memcpy(out.data(), &C, sizeof C); for (u32 k = 0; k < CR_COUNT; k++) if (C.bytes[k]) memcpy(&out[C.at[k]], src[k], C.bytes[k]);
}

}  // namespace i2m
