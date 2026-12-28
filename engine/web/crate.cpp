#include "crate.h"

namespace i2m {

u16 toHalf(f32 x) {
    u32 v; memcpy(&v, &x, 4); const u32 s = v >> 16 & 0x8000; v &= 0x7fffffff; if (v > 0x7f800000) return 0x7fff; if (v > 0x47ffefff) return (u16)(s | 0x7c00);
    if (v < 0x38800000) { const int e = 113 - (int)(v >> 23); v = e < 24 ? ((v & 0x7fffff) | 0x800000) >> e : 0; } else v += 0xc8000000; return (u16)(s | (v + 0xfff + (v >> 13 & 1)) >> 13);
}
f64 six(f32 x) {
    if (x == 0 || !(x - x == 0)) return x; const f64 v = fabs((f64)x); int e = (int)floor(log10(v)); static const f64 P[] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    int k = 5 - e; if (k > 22 || k < -21) return x; auto q = [&](int j) { return nearbyint(j >= 0 ? v * P[j] : v / P[-j]); }; f64 n = q(k); if (n >= 1e6) n = q(--k); else if (n < 1e5) n = q(++k); const f64 r = k >= 0 ? n / P[k] : n * P[-k]; return x < 0 ? -r : r;
}

void Land::lay(const Crate& c, std::vector<f32> f) {
    for (int k = 0; k < 2; k++) { const Crate::Grid& g = c.grid[k]; grid[k] = {{six(g.x), six(g.z)}, six(g.step), {six(g.a), six(g.b), six(g.c)}, {g.nx, g.ny, g.nz}}; } floor = std::move(f); const int n = grid[0].n[0] * grid[0].n[2]; f64 s = 0; for (int i = 0; i < n; i++) s += floor[(size_t)i]; mean = n ? s / n : 0;
}
template <class T> static std::vector<T> span(const Crate& c, CrateSpan k) { return std::vector<T>(c.get<T>(k), c.get<T>(k) + c.count<T>(k)); }
void Land::take(const Crate& c) { lay(c, span<f32>(c, CR_FLOOR)); avg = span<f32>(c, CR_AVG); }
void Land::fence(const Crate& c) { walls = {c.walls.x, c.walls.z, c.walls.step, c.walls.nx, c.walls.nz, span<f32>(c, CR_WALLY), span<u64>(c, CR_WALL), {}, {}}; walls.widen(); }
void Land::survey(const LiveSrc& S) {                                        // 走得到的範圍外加四公尺。每一片面落在哪幾格就記哪幾格：玻璃和走路的時候一樣會擋，水、光、葉子不算，手臂粗的樹枝算
    const f32 GAP = 0.09f;                                                    // 隔多遠量一點：比一格（十公分）小一點，才不會漏掉一格
    const Grid& g = grid[0]; const f64 w = (g.n[0] - 1) * g.step + 8, d = (g.n[2] - 1) * g.step + 8, st = fmax(0.1, sqrt(w * d / 250000)); Walls& B = walls; B.x = g.lo[0] - 4; B.z = g.lo[1] - 4; B.step = st; B.nx = (int)ceil(w / st); B.nz = (int)ceil(d / st); const size_t n = (size_t)B.nx * (size_t)B.nz; B.bit.assign(n, 0); B.y.resize(n);
    for (int k = 0; k < B.nz; k++) for (int i = 0; i < B.nx; i++) B.y[(size_t)(k * B.nx + i)] = (f32)(ground(B.x + (i + 0.5) * st, B.z + (k + 0.5) * st) - 0.4); const f32 x0 = (f32)B.x, z0 = (f32)B.z, per = (f32)(1 / st), x1 = x0 + (f32)(B.nx * st), z1 = z0 + (f32)(B.nz * st);
    auto mark = [&](Vec3 p) { if (p.x < x0 || p.z < z0 || p.x >= x1 || p.z >= z1) return; const size_t c = mmin(n - 1, (size_t)((p.z - z0) * per) * (size_t)B.nx + (size_t)((p.x - x0) * per)); const f32 y = (p.y - B.y[c]) * 10; if (y >= 0 && y < 64) B.bit[c] |= 1ull << (int)y; };
    i64 left = 1 << 28;                                                       // 最多量這麼多點：好幾公里大的面、幾十萬件一起來，也不會量到天荒地老（量不到的地方，鏡頭穿得過去而已）
    auto face = [&](auto& self, Vec3 a, Vec3 b, Vec3 c) -> void {             // 大的先對半切：整片在範圍外的不必管，剩下的點才會夠密
        if ((left -= 16) < 0 || mmax(a.x, mmax(b.x, c.x)) < x0 || mmax(a.z, mmax(b.z, c.z)) < z0 || mmin(a.x, mmin(b.x, c.x)) >= x1 || mmin(a.z, mmin(b.z, c.z)) >= z1) return; const f32 p = len2(b - a), q = len2(c - b), r = len2(a - c), most = mmax(p, mmax(q, r));
        if (most > 36) { if (q == most) { const Vec3 t = a; a = b; b = c; c = t; } else if (r == most) { const Vec3 t = c; c = b; b = a; a = t; } const Vec3 m = (a + b) * 0.5f; self(self, a, m, c); self(self, m, b, c); return; } const Vec3 u = b - a, v = c - a; const int nu = (int)ceilf(sqrtf(p) / GAP), nv = (int)ceilf(sqrtf(r) / GAP); left -= (i64)(nu + 1) * (nv + 1) / 2; for (int i = 0; i <= nu; i++) { const f32 e = (f32)i / (f32)mmax(1, nu); const int n1 = (int)ceilf((f32)nv * (1 - e)); for (int j = 0; j <= n1; j++) mark(a + u * e + v * ((1 - e) * (n1 ? (f32)j / (f32)n1 : 0))); } };
    struct Part { bool did = false; f32 sc = 0; Box3 box; std::vector<Vec3> dot, face, stem; std::vector<f32> r; }; std::vector<Part> part(S.models.size()); for (auto& t : S.items) if (f32& k = part[t.model].sc; t.mask & 1) k = mmax(k, len(t.xf.col(0)));
    for (auto& t : S.items) if (t.mask & 1) {                                 // 每一種模型先挑出要量的：小三角形只看頂點、大的整片、夠粗的枝。葉子細枝有幾百萬段，不能每一棵都從頭找
        const LiveSrcModel& M = S.models[t.model]; Part& q = part[t.model]; if (!q.did) {
            q.did = true; const Mesh& m = M.solid; const f32 big = sq(GAP / mmax(1e-6f, q.sc)); std::vector<u8> on(m.p.size(), 0); if (M.f.count() == 0 || m.tris() > 60) for (size_t i = 0; i < m.idx.size(); i += 3) {
                const u32 k = M.kinds[m.aux[m.idx[i]] & 255]; if (!liveStop(k)) continue; const Vec3 a = m.p[m.idx[i]], b = m.p[m.idx[i + 1]], c = m.p[m.idx[i + 2]]; if (mmax(len2(b - a), mmax(len2(c - b), len2(a - c))) > big) q.face.insert(q.face.end(), {a, b, c}); else for (size_t e = 0; e < 3; e++) if (u8& o = on[m.idx[i + e]]; !o) { o = 1; q.dot.push_back(m.p[m.idx[i + e]]); } }
            for (auto& s : M.f.stem) for (size_t i = 0; i + 1 < s.p.size(); i++) if (const f32 r = mmax(s.r[i], s.r[i + 1]); r * q.sc >= 0.03f) { q.stem.insert(q.stem.end(), {s.p[i], s.p[i + 1]}); q.r.push_back(r); }
            for (auto* l : {&q.dot, &q.face, &q.stem}) for (Vec3 v : *l) q.box.add(v); }
        if (!q.box.valid()) continue; Box3 w; for (int k = 0; k < 8; k++) w.add(t.xf.pt(Vec3(k & 1 ? q.box.hi.x : q.box.lo.x, k & 2 ? q.box.hi.y : q.box.lo.y, k & 4 ? q.box.hi.z : q.box.lo.z))); if (w.hi.x < x0 - 1 || w.hi.z < z0 - 1 || w.lo.x > x1 + 1 || w.lo.z > z1 + 1) continue;
        left -= (i64)(q.dot.size() + q.r.size()); if (left < 0) break; for (Vec3 v : q.dot) mark(t.xf.pt(v)); for (size_t i = 0; i < q.face.size(); i += 3) face(face, t.xf.pt(q.face[i]), t.xf.pt(q.face[i + 1]), t.xf.pt(q.face[i + 2]));
        const f32 sc = len(t.xf.col(0)); for (size_t i = 0; i < q.r.size(); i++) if (const f32 r = q.r[i] * sc; r >= 0.03f) { const Vec3 a = t.xf.pt(q.stem[i * 2]), b = t.xf.pt(q.stem[i * 2 + 1]); const int n1 = (int)mmin(1e6f, ceilf(dist(a, b) / GAP)); left -= n1 * 6; if (left < 0) break; for (int j = 0; j <= n1; j++) for (int e = 0; e < 6; e++) mark(a + (b - a) * (n1 ? (f32)j / (f32)n1 : 0) + Vec3(cosf((f32)e * TAU / 6), 0, sinf((f32)e * TAU / 6)) * r); }
    } B.widen();
}
bool Land::Walls::hit(D3 p) const { const f64 i = (p.x - x) / step, k = (p.z - z) / step; if (bit.empty() || !(i >= 0 && k >= 0 && i < nx && k < nz)) return false; const size_t c = (size_t)((int)k * nx + (int)i); const f64 h = (p.y - y[c]) * 10; return h >= 0 && h < 64 && (bit[c] >> (int)h & 1); }
void Land::Walls::widen() {
    const int mx = (nx + 3) / 4, mz = (nz + 3) / 4; low.assign((size_t)(mx * mz), 0); wide.assign(low.size(), 0); if (bit.empty()) return; for (int k = 0; k < mz; k++) for (int i = 0; i < mx; i++) {
        const int i0 = mmax(0, i * 4 - 5), i1 = mmin(nx, i * 4 + 9), k0 = mmax(0, k * 4 - 5), k1 = mmin(nz, k * 4 + 9); f32 b = 1e9f; u64 o = 0; for (int q = k0; q < k1; q++) for (int c = q * nx + i0; c < q * nx + i1; c++) if (bit[(size_t)c]) b = fminf(b, y[(size_t)c]);
        for (int q = k0; q < k1; q++) for (int c = q * nx + i0; c < q * nx + i1; c++) if (const u64 v = bit[(size_t)c]) { const int s = (int)ceilf((y[(size_t)c] - b) * 10 - 1e-3f); if (s < 64) o |= v << s; if (s > 0 && (s > 63 || v >> (64 - s))) o |= (u64)1 << 63; } for (int d = 0; d < 6; d++) o |= o << 1 | o >> 1; low[(size_t)(k * mx + i)] = b; wide[(size_t)(k * mx + i)] = o;
    }
}
bool Land::Walls::near(D3 p) const {                                          // 這一點四十公分內可能有東西（false：一定沒有）
    const f64 i = (p.x - x) / step, k = (p.z - z) / step; if (!(i >= 0 && k >= 0 && i < nx && k < nz)) return i > -5 && k > -5 && i < nx + 5 && k < nz + 5; const size_t c = (size_t)((int)k / 4 * ((nx + 3) / 4) + (int)i / 4); return wide[c] && wide[c] >> (int)clamp((p.y - low[c]) * 10, 0, 63) & 1;
}
bool Land::room(D3 p, f64 w) const { if (walls.hit(p)) return false; for (f64 r : {-w, -w / 2, w / 2, w}) if (walls.hit(D3(p.x + r, p.y, p.z)) || walls.hit(D3(p.x, p.y, p.z + r)) || walls.hit(D3(p.x, p.y + r * 0.8, p.z))) return false; return true; }
f64 Land::clear(D3 a, D3 b) const {
    const D3 d = b - a; const f64 l = len(d); if (walls.bit.empty() || l < 1e-6) return l; const D3 u = d * (1 / l); D3 s = cross(u, D3(0, 1, 0)); const f64 m = len(s); s = m > 1e-3 ? s * (0.05 / m) : D3(0.05, 0, 0); for (f64 x = 0.1; x < l; x += 0.05) { const D3 p = a + u * x; if (!walls.wide.empty() && !walls.near(p)) { x += 0.3; continue; } if (walls.hit(p) || walls.hit(p + s) || walls.hit(p - s)) return x; } return l;      // 前十公分不看：頭本來就可能靠在牆上
}
bool Land::crosses(D3 a, D3 b) const { if (walls.hit(b)) return true; const int n = (int)ceil(len(b - a) / 0.01); bool in = true; for (int i = 0; i < n; i++) { const bool h = walls.hit(a + (b - a) * ((f64)i / n)); if (h && !in) return true; in &= h; } return false; }
f64 Land::ground(f64 x, f64 z) const {
    const Grid& g = grid[0]; if (floor.empty() || g.n[0] < 2 || g.n[2] < 2) return 0; const f64 u = clamp((x - g.lo[0]) / g.step, 0, g.n[0] - 1.01), v = clamp((z - g.lo[1]) / g.step, 0, g.n[2] - 1.01), i = ::floor(u), k = ::floor(v), a = u - i, b = v - k;
    auto F = [&](f64 q, f64 r) { return (f64)floor[(size_t)(r * g.n[0] + q)]; }; return (F(i, k) * (1 - a) + F(i + 1, k) * a) * (1 - b) + (F(i, k + 1) * (1 - a) + F(i + 1, k + 1) * a) * b;
}
f64 Land::step(D3 p) const { const Grid& g = grid[0]; const f64 u = (p.x - g.lo[0]) / g.step, v = (p.z - g.lo[1]) / g.step; return u >= 0 && v >= 0 && u <= g.n[0] - 1 && v <= g.n[2] - 1 ? g.step : grid[1].step; }
f64 Land::dim(D3 p) const {
    size_t o = 0, f = 0; if (avg.empty()) return 1; for (int q = 0; q < 2; q++) {
        const Grid& g = grid[q]; const int nx = g.n[0], ny = g.n[1], nz = g.n[2]; const f64 u = (p.x - g.lo[0]) / g.step, v = (p.z - g.lo[1]) / g.step; if (nx < 1 || nz < 1 || (q == 0 && !(u >= 0 && v >= 0 && u <= nx - 1 && v <= nz - 1))) { o += (size_t)(nx * ny * nz); f += (size_t)(nx * nz); continue; }
        const int i = (int)clamp(round0(u), 0, nx - 1), k = (int)clamp(round0(v), 0, nz - 1), y = (int)clamp(round0(log2(fmax((p.y - floor[f + (size_t)(k * nx + i)] - g.up[2]) / g.up[0] + 1, 1e-3)) / log2(g.up[1])), 0, ny - 1); o += (size_t)((k * ny + y) * nx + i); break;
    }
    if (o * 3 + 2 >= avg.size()) return 1; const f32* d = &avg[o * 3]; return fmax(1e-5, 0.2126 * d[0] + 0.7152 * d[1] + 0.0722 * d[2]);
}

u32 wayOf(const std::vector<u32>& kinds, u32 first, u32 i) {
    if (i >= kinds.size()) return 0; u32 last = 0; bool cast = false; for (u32 k = 0; k < kinds.size(); k++) { if (!byHand(kinds[k])) last = k; cast |= kinds[k] == PK_PART; }
    u32 o = byHand(kinds[i]) ? WAY_HAND : 0; if (i + 1 == first || (i == last && last >= first)) o |= WAY_BUILD | (i < last ? 0 : cast ? WAY_FENCE | WAY_LEAFY : WAY_LEAFY); return o;
}
bool Crater::take(u32 kind, u32 index, const void* p, size_t n) {
    if (kind == PK_HEAD) head.assign((const char*)p, n); if (kind == PK_EXTRA) extra.assign((const char*)p, n); if (kind == PK_HEAD || kind == PK_EXTRA || kind == PK_GRID) light = true; return L.take(kind, index, p, n);
}
void Crater::build(u32 way) {
    L.build(O, way & WAY_LEAFY); u32 all = 0; out.clear();
    for (auto& t : O.items) { const LiveModel& M = O.models[t.model]; if ((all += M.at[LK_SOLID][1] - M.at[LK_LEAF][0]) > 1 << 21) return; }      // 擺出去幾叢。畫面那一邊每一格都要把看得到的一叢一叢排好，幾億叢就要兩 GB。真的場景最多三十五萬；超過六倍就什麼都不交，網頁會說場景太大（engine.mjs 的 build）
    Crate C; std::vector<std::vector<u8>> own(CR_COUNT); const void* src[CR_COUNT] = {}; auto put = [&](CrateSpan k, const auto& v) { src[k] = v.data(); C.bytes[k] = (u32)(v.size() * sizeof(v[0])); }; auto mine = [&](CrateSpan k, const auto& v) { own[k].assign((const u8*)v.data(), (const u8*)v.data() + v.size() * sizeof(v[0])); put(k, own[k]); };
    put(CR_LEAF, O.leaf); put(CR_STEM, O.stem); put(CR_BLADE, O.blade); put(CR_FUZZ, O.fuzz); put(CR_VTX, O.vtx); put(CR_IDX, O.idx); put(CR_CL, O.cl); put(CR_MODELS, O.models); put(CR_ITEMS, O.items); put(CR_GROUPS, O.groups); put(CR_LIMB, O.limb); mine(CR_RECS, O.itemRecs()); put(CR_LEAFY, O.field.v); for (int i = 0; i < 3; i++) { C.leafLo[i] = O.field.lo[i]; C.leafN[i] = O.field.n[i]; } C.leafCell = O.field.cell;
    { std::vector<u32> v; v.reserve(L.src.vert.size()); for (auto& q : L.src.vert) v.push_back(rgb9e5(q)); mine(CR_LIGHT, v); }
    { const size_t n = O.style.size() / 8, h = (n + 1023) / 1024; std::vector<f32> a(1024 * h * 8, 0); for (size_t i = 0; i < n; i++) { const size_t x = i & 1023, y = (i >> 10) * 2; memcpy(&a[(y * 1024 + x) * 4], &O.style[i * 8], 16); memcpy(&a[((y + 1) * 1024 + x) * 4], &O.style[i * 8 + 4], 16); } C.styleH = (i32)h * 2; mine(CR_STYLE, a); }      // 葉子的樣式：一筆上下兩格
    for (int k = 0; k < 2; k++) { const LiveGrid& g = L.src.grid[k]; C.grid[k] = {g.x, g.z, g.step, g.a, g.b, g.c, g.nx, g.ny, g.nz}; }
    if (light) {                                                              // 光點 → 三塊（紅、綠、藍，每塊四個係數）＋看得到多少天空＋地面多高；兩層疊在一起
        light = false; const LiveGrid *g = L.src.grid; const int W = mmax(g[0].nx, g[1].nx), H = mmax(g[0].ny, g[1].ny), Z = g[0].nz + g[1].nz; C.vw = W; C.vh = H; C.vz = Z; const size_t N = (size_t)W * (size_t)H * (size_t)Z; std::vector<u16> T[3], S(N * 2, 0), F((size_t)W * (size_t)Z * 2, 0); for (auto& t : T) t.assign(N * 4, 0); std::vector<f32> flo, avg; int z0 = 0;
        for (int k = 0; k < 2; k++) { size_t p = 0, q = 0; for (int z = 0; z < g[k].nz; z++) { for (int x = 0; x < g[k].nx; x++) { F[((size_t)(z + z0) * (size_t)W + (size_t)x) * 2] = toHalf(g[k].floor[q]); flo.push_back(g[k].floor[q++]); } for (int y = 0; y < g[k].ny; y++) for (int x = 0; x < g[k].nx; x++) { const size_t o = ((size_t)((z + z0) * H + y) * (size_t)W + (size_t)x) * 4; const f32* s = &g[k].sh[p]; S[o / 2] = toHalf(g[k].sky[p / 12]); for (int c = 0; c < 3; c++) { avg.push_back(s[c * 4]); for (int e = 0; e < 4; e++) T[c][o + (size_t)e] = toHalf(s[c * 4 + e]); } p += 12; } } z0 += g[k].nz; }
        for (int c = 0; c < 3; c++) mine((CrateSpan)(CR_VOL_R + c), T[c]); mine(CR_VOL_S, S); mine(CR_VOL_F, F); mine(CR_FLOOR, flo); mine(CR_AVG, avg); land.lay(C, std::move(flo)); put(CR_HEAD, head); put(CR_EXTRA, extra);
        if (sky.px.empty()) bakeSky(L.head.sky, sky); std::vector<u32> px(sky.px.size()); std::vector<u8> pa(px.size()); for (size_t i = 0; i < px.size(); i++) { px[i] = rgb9e5(sky.px[i].xyz()); pa[i] = (u8)(msat(sky.px[i].w) * 255 + 0.5f); } mine(CR_SKY, px); mine(CR_SKYA, pa);
        C.skyW = sky.w; C.skyH = sky.h; for (int e = 0; e < 3; e++) { C.sunDir[e] = sky.sunDir[e]; C.sunE[e] = sky.sunE[e]; C.skyAvg[e] = sky.avg[e]; } C.stars = sky.stars; C.disc = sky.disc;
    }
    if (way & WAY_FENCE && !land.floor.empty()) { land.survey(L.src); const Land::Walls& B = land.walls; C.walls = {(f32)B.x, (f32)B.z, (f32)B.step, B.nx, B.nz}; put(CR_WALL, B.bit); put(CR_WALLY, B.y); }
    size_t n = (sizeof(Crate) + 15) & ~(size_t)15; for (u32 k = 0; k < CR_COUNT; k++) { C.at[k] = (u32)n; n += (C.bytes[k] + 15u) & ~15u; } out.assign(n, 0); memcpy(out.data(), &C, sizeof C); for (u32 k = 0; k < CR_COUNT; k++) if (C.bytes[k]) memcpy(&out[C.at[k]], src[k], C.bytes[k]);
}

}  // namespace i2m
