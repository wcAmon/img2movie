#include "pack.h"
#include "coder.h"
#include "meshcodec.h"
#include <array>
#include <memory>

namespace i2m {
namespace {

inline f32 lum(Vec3 c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }
inline i32 rnd(f32 x) { return (i32)floorf(x + 0.5f); }
template <class C> f64 sizeNow(C& c) { if constexpr (C::W) return (f64)(c.out.size() + c.pend) + (32 - __builtin_clz(c.range | 1)) * -0.125; else return 0; }
// 顏色存成：多亮（對數）、偏紅、偏藍（也是對數，和亮度的比）
struct Hue { i32 y, r, b; };
Hue hueOf(Vec3 c, f32 qy, f32 qc) { const f32 l = mmax(lum(c), 1e-5f); return {rnd(log2f(l) * qy), rnd(log2f(mmax(c.x, l * 0.02f) / l) * qc), rnd(log2f(mmax(c.z, l * 0.02f) / l) * qc)}; }
Vec3 colOf(Hue h, f32 qy, f32 qc) { const f32 l = exp2f((f32)h.y / qy), r = l * exp2f((f32)h.r / qc), b = l * exp2f((f32)h.b / qc); return Vec3(r, mmax(0.0f, (l - r * 0.2126f - b * 0.0722f) / 0.7152f), b); }

// ── 光點 ──
const f32 GY = 5, GC = 6, GD = 8, GE = 6, GS = 20; const int GN = 13;         // 亮度一檔分五格；顏色；方向（和平均亮度的比）；紅和藍各自偏離亮度多少（天空那邊藍、地面那邊黃）；看得到多少天空（開根號）
struct GridModels { Num fl[3], y[4], v[GN][3]; };
template <class C> bool gridIO(C& c, LiveGrid& g, std::vector<i32>& F, std::vector<i32>& V, PackCost* k) {
    std::unique_ptr<GridModels> M(new GridModels); const f64 t0 = sizeNow(c); f32* h[6] = {&g.x, &g.z, &g.step, &g.a, &g.b, &g.c}; for (f32* p : h) { u32 b; memcpy(&b, p, 4); b = raw32(c, b); memcpy(p, &b, 4); }
    if (!C::W && (!sane(g.x) || !sane(g.z) || !(g.step >= 1e-3f && g.step <= 1e4f) || !(g.a >= 1e-4f && g.a <= 1e3f) || !(g.b >= 1.01f && g.b <= 16) || !sane(g.c, 1e3f))) return false;
    g.nx = (int)c.raw((u32)g.nx, 8); g.ny = (int)c.raw((u32)g.ny, 8); g.nz = (int)c.raw((u32)g.nz, 8); if (g.nx < 2 || g.nz < 2 || g.ny < 1 || g.ny > 32 || g.nx * g.ny * g.nz > 1 << 20 || !sane(g.up(g.ny - 1))) return false;      // 真的場景最大六十乘九乘六十四
    const size_t A = (size_t)g.nx * g.nz, N = A * g.ny; F.resize(A); V.resize(N * GN);
    for (int z = 0; z < g.nz; z++) for (int x = 0; x < g.nx; x++) { i32& v = F[(size_t)z * g.nx + x]; const i32 L = x ? (&v)[-1] : 0, B = z ? (&v)[-g.nx] : 0, D = x && z ? (&v)[-g.nx - 1] : 0, p = x && z ? L + B - D : x ? L : B; v = p + M->fl[(x > 0) + (z > 0)].io(c, v - p); if (v > 10000000 || v < -10000000) return false; }      // 地面離原點一百公里以內
    const f64 t1 = sizeNow(c);
    for (int j = 0; j < g.ny; j++) for (int z = 0; z < g.nz; z++) for (int x = 0; x < g.nx; x++) {
        if (x == 0 && c.dry()) return false; i32* v = &V[g.id(x, j, z) * GN]; const i32* nb[4]; int n = 0; if (x) nb[n++] = v - GN; if (z) nb[n++] = v - GN * g.nx * g.ny; if (j) nb[n++] = v - GN * g.nx; if (z && x + 1 < g.nx) nb[n++] = v - GN * (g.nx * g.ny - 1);
        i32 lo = 1 << 20, hi = -(1 << 20); for (int q = 0; q < n; q++) { lo = mmin(lo, nb[q][0]); hi = mmax(hi, nb[q][0]); } const int busy = n ? (hi - lo < 3 ? 0 : hi - lo < 7 ? 1 : hi - lo < 14 ? 2 : 3) : 3;
        for (int k2 = 0; k2 < GN; k2++) { i32 s = 0; for (int q = 0; q < n; q++) s += nb[q][k2]; const i32 p = n ? (s >= 0 ? (s + n / 2) / n : -((-s + n / 2) / n)) : 0; Num& m = k2 == 0 ? M->y[busy] : M->v[k2][mmin(2, busy)]; v[k2] = p + m.io(c, v[k2] - p); if (v[k2] > 256 || v[k2] < -256) return false; }      // 真的場景都在八十三以內
    }
    if (k) { k->a += t1 - t0; k->b += sizeNow(c) - t1; } return true;
}

// ── 擺放 ──
// 三種寫法：一件一件精準放的（柱子、牆）；幾十到幾百件的（樹、灌木）；到處撒的（草）：位置照格子存，轉幾度、多大、多傾自己擲
const int TN = 16; const u32 FEW = 100, LOTS = 300; const f32 CELL = 0.25f; const u32 PUT_MOST = 1 << 19, CELL_MOST = 1 << 22;      // 一件一件放的、撒的各最多幾件（真的場景一千八、兩萬一）；格子最多幾格（五十九萬）
struct Table { i32 q[TN + 1] = {}; f32 val(f32 u) const { const f32 x = msat(u) * TN; const int i = mmin((int)x, TN - 1); return (f32)q[i] + (f32)(q[i + 1] - q[i]) * (x - (f32)i); } void fit(std::vector<f32> v) { std::sort(v.begin(), v.end()); for (int k = 0; k <= TN && !v.empty(); k++) { const f32 u = mclamp((f32)k / TN, 0.004f, 0.996f) * (f32)(v.size() - 1); const size_t i = (size_t)u; q[k] = rnd(v[i] + (v[mmin(i + 1, v.size() - 1)] - v[i]) * (u - (f32)i)); } } };
struct Kind { u32 way = 0, n = 0, mask = 7; i32 wind = 0, cal[2] = {64, 64}; Table size, asp, tone; };      // way：0 精準（種子也存：樹皮的青苔、葉子的枯黃和影片長在同一個地方；以前植物放三次以上就不存，樹幹的花紋和影片不一樣）、1 中等、2 撒的
struct Fine { u32 model = 0, seed = 0; i32 p[3] = {0, 0, 0}, q[4] = {0, 0, 0, 0}, s[3] = {0, 0, 0}, t[3] = {0, 0, 0}; };
struct Spot { u32 kind = 0, x = 0, z = 0; i32 y = 0, tx = 0, tz = 0; };
struct Items { std::vector<Kind> kind; std::vector<Fine> fine; std::vector<u32> lots; i32 cx = 0, cz = 0; u32 nx = 0, nz = 0; std::vector<std::vector<Spot>> cell; };
struct ItemModels { Num way, n, mask, wind, cal, tab[3][2], fp[2][3], fq[2][4], fs[2][3], ft[2][3], hd[4], more[3], y, tilt[2]; Bit any[5]; Sym<4> kind[17]; };
template <class C> bool itemsIO(C& c, Items& I, PackCost* cost) {
    std::unique_ptr<ItemModels> M(new ItemModels); const f64 t0 = sizeNow(c); { const i32 n = M->hd[0].io(c, (i32)I.kind.size()); if (n < 0 || n > 1 << 16) return false; I.kind.resize((size_t)n); }
    for (auto& k : I.kind) { k.way = c.raw(k.way, 2); k.n = (u32)M->n.io(c, (i32)k.n); if (k.n > 1u << 20) return false; k.mask = (u32)M->mask.io(c, (i32)k.mask - 7) + 7; k.wind = M->wind.io(c, k.wind); for (i32& q : k.cal) q = 64 + M->cal.io(c, q - 64); if (k.way == 2) { int j = 0; for (Table* t : {&k.size, &k.asp, &k.tone}) { i32 p = 0; for (int i = 0; i <= TN; i++) { t->q[i] = p + M->tab[j][i > 0].io(c, t->q[i] - p); p = t->q[i]; } j++; } } }
    u64 all = 0; for (auto& k : I.kind) if (k.way < 2 && (all += k.n) > PUT_MOST) return false; if (c.dry()) return false;
    const f64 t1 = sizeNow(c); if constexpr (!C::W) { I.fine.clear(); for (u32 m = 0; m < I.kind.size(); m++) if (I.kind[m].way < 2) for (u32 i = 0; i < I.kind[m].n; i++) { Fine f; f.model = m; I.fine.push_back(f); } I.lots.clear(); for (u32 m = 0; m < I.kind.size(); m++) if (I.kind[m].way == 2) I.lots.push_back(m); if (I.lots.size() > 16) return false; }
    u32 last = ~0u; i32 p[3] = {0, 0, 0}; for (auto& f : I.fine) { const u32 w = I.kind[f.model].way; if (f.model != last) { last = f.model; if (w) p[0] = p[1] = p[2] = 0; } for (int k = 0; k < 3; k++) { if (!w) p[k] = 0; f.p[k] = p[k] = sum(p[k], M->fp[w][k].io(c, f.p[k] - p[k])); } for (int k = 0; k < 4; k++) f.q[k] = M->fq[w][k].io(c, f.q[k]); for (int k = 0; k < 3; k++) f.s[k] = M->fs[w][k].io(c, f.s[k]); for (int k = 0; k < 3; k++) f.t[k] = M->ft[w][k].io(c, f.t[k]); if (!w) f.seed = c.raw(f.seed, 16); }
    const f64 t2 = sizeNow(c); I.cx = M->hd[1].io(c, I.cx); I.cz = M->hd[1].io(c, I.cz); I.nx = (u32)M->hd[2].io(c, (i32)I.nx); I.nz = (u32)M->hd[2].io(c, (i32)I.nz); if (I.nx > CELL_MOST || I.nz > CELL_MOST || (u64)I.nx * I.nz > CELL_MOST || c.dry()) return false; I.cell.resize((size_t)I.nx * I.nz); all = 0;
    std::vector<i32> dy(I.cell.size(), 0); std::vector<u8> kd(I.cell.size(), 16); u32 lk = 16;
    for (u32 z = 0; z < I.nz; z++) for (u32 x = 0; x < I.nx; x++) {
        if (x == 0 && c.dry()) return false; const size_t at = (size_t)z * I.nx + x; auto& v = I.cell[at]; const u32 a = x ? (u32)I.cell[at - 1].size() : 0, b = z ? (u32)I.cell[at - I.nx].size() : 0, e = z && x + 1 < I.nx ? (u32)I.cell[at - I.nx + 1].size() : 0, w = (a > 0) + (b > 0) + (e > 0) + (a + b + e > 5); dy[at] = a ? dy[at - 1] : b ? dy[at - I.nx] : x ? dy[at - 1] : 0; if (z && !a) lk = kd[at - I.nx]; kd[at] = (u8)lk;
        u32 n = c.bit(M->any[w], !v.empty()); if (n) n += (u32)M->more[mmin(w, 2u)].io(c, (i32)v.size() - 1); if (n > 4096 || (all += n) > PUT_MOST) return false; v.resize(n);
        for (auto& s : v) { s.kind = M->kind[lk].io(c, s.kind); lk = s.kind; kd[at] = (u8)lk; if (s.kind >= I.lots.size()) return false; s.x = c.raw(s.x, 3); s.z = c.raw(s.z, 3); const i32 d = M->y.io(c, s.y - dy[at]); s.y = sum(dy[at], d); if (d < 30 && d > -30) dy[at] = s.y; s.tx = M->tilt[0].io(c, s.tx); s.tz = M->tilt[1].io(c, s.tz); }
    }
    if (cost) { cost->a += t1 - t0; cost->b += t2 - t1; cost->c += sizeNow(c) - t2; } return true;
}
f32 floorAt(const LiveSrc& S, f32 x, f32 z) { const LiveGrid& g = S.grid[S.grid[0].has(Vec3(x, 0, z), 0.5f) ? 0 : 1]; if (g.nx < 2) return 0; const f32 u = mclamp((x - g.x) / g.step, 0.0f, g.nx - 1.001f), w = mclamp((z - g.z) / g.step, 0.0f, g.nz - 1.001f); const int i = (int)u, k = (int)w; auto F = [&](int q, int r) { return g.floor[(size_t)r * g.nx + q]; }; return mlerp(mlerp(F(i, k), F(i + 1, k), u - (f32)i), mlerp(F(i, k + 1), F(i + 1, k + 1), u - (f32)i), w - (f32)k); }
const f32 PSTEP[2] = {0.0005f, 0.01f}; const f32 QSTEP[2] = {16383, 127}, SSTEP[2] = {1024, 32};      // 位置（公尺）、四元數、縮放（對數）的一格
inline f32 dice(u32 i, u32 k) { return hashf(hash3(i, k, 0x7a11u)); }
Mat34 basis(Vec3 X, Vec3 Y, Vec3 Z, Vec3 p) { Mat34 m; for (int r = 0; r < 3; r++) { m.m[r][0] = X[r]; m.m[r][1] = Y[r]; m.m[r][2] = Z[r]; m.m[r][3] = p[r]; } return m; }

}  // namespace

std::string packGrid(const LiveGrid& G, PackCost* k) {
    LiveGrid g; g.x = G.x; g.z = G.z; g.step = G.step; g.a = G.a; g.b = G.b; g.c = G.c; g.nx = G.nx; g.ny = G.ny; g.nz = G.nz; std::vector<i32> F, V; for (f32 h : G.floor) F.push_back(rnd(h * 100));
    for (size_t i = 0; i < G.sh.size() / 12; i++) { const f32* s = &G.sh[i * 12]; const Vec3 a(s[0], s[4], s[8]); const Hue h = hueOf(a, GY, GC); V.push_back(h.y); V.push_back(h.r); V.push_back(h.b); const f32 l = mmax(lum(a), 1e-5f); f32 d[3]; for (int q = 1; q < 4; q++) V.push_back(rnd((d[q - 1] = mclamp(lum(Vec3(s[q], s[4 + q], s[8 + q])) / l, -2.0f, 2.0f)) * GD)); for (int c = 0; c < 9; c += 8) for (int q = 1; q < 4; q++) V.push_back(rnd(mclamp(s[c + q] / mmax(s[c], 1e-5f) - d[q - 1], -2.0f, 2.0f) * GE)); V.push_back(rnd(sqrtf(i < G.sky.size() ? mclamp(G.sky[i], 0.0f, 4.0f) : 0.3f) * GS)); }
    Enc c; gridIO(c, g, F, V, k); return c.done();
}
bool unpackGrid(const void* d, size_t n, LiveGrid& g) {
    Dec c(d, n); std::vector<i32> F, V; if (!gridIO(c, g, F, V, nullptr)) return false; g.floor.clear(); for (i32 h : F) g.floor.push_back((f32)h * 0.01f); g.sh.resize(V.size() / GN * 12); g.sky.resize(V.size() / GN);
    for (size_t i = 0; i < V.size() / GN; i++) { const i32* v = &V[i * GN]; g.sky[i] = sq((f32)v[12] / GS); const Vec3 a = colOf({v[0], v[1], v[2]}, GY, GC); const f32 l = lum(a); f32* s = &g.sh[i * 12]; s[0] = a.x; s[4] = a.y; s[8] = a.z; for (int q = 1; q < 4; q++) { const f32 k = (f32)v[2 + q] / GD; s[q] = a.x * (k + (f32)v[5 + q] / GE); s[8 + q] = a.z * (k + (f32)v[8 + q] / GE); s[4 + q] = (l * k - s[q] * 0.2126f - s[8 + q] * 0.0722f) / 0.7152f; } } return true;
}
std::string packItems(const LiveSrc& S, PackCost* cost) {
    Items I; I.kind.resize(S.models.size()); std::vector<std::vector<const LiveSrcItem*>> of(S.models.size()); for (auto& i : S.items) of[i.model].push_back(&i);
    for (u32 m = 0; m < of.size(); m++) {
        Kind& k = I.kind[m]; k.n = (u32)of[m].size(); if (!k.n) continue; const LiveSrcModel& M = S.models[m]; k.way = M.f.count() == 0 || k.n <= FEW ? 0 : k.n > LOTS && I.lots.size() < 16 ? 2 : 1; k.mask = of[m][0]->mask; k.wind = rnd(of[m][0]->wind * 1000); for (auto* i : of[m]) k.cal[S.grid[0].has(i->xf.col(3), 0.5f) ? 0 : 1] = rnd(i->cal * 64); if (k.way == 2) { I.lots.push_back(m); std::vector<f32> a, b, c; for (auto* i : of[m]) { const f32 y = len(i->xf.col(1)); a.push_back(y * 128); b.push_back(len(i->xf.col(0)) / y * 128); c.push_back(i->tint.y * 255); } k.size.fit(a); k.asp.fit(b); k.tone.fit(c); }
    }
    auto fine = [&](u32 m, const LiveSrcItem& i) { const u32 w = I.kind[m].way; Fine f; f.model = m; f.seed = i.seed & 0xffff; const Vec3 X = i.xf.col(0), Y = i.xf.col(1), Z = i.xf.col(2), p = i.xf.col(3); for (int k = 0; k < 3; k++) f.p[k] = rnd(p[k] / PSTEP[w]); const Quat q = qbasis(norm(X), norm(Y), norm(cross(X, Y)) * (dot(cross(X, Y), Z) < 0 ? 1.0f : 1.0f)); const f32 s = q.w < 0 ? -QSTEP[w] : QSTEP[w]; f.q[0] = rnd(q.x * s); f.q[1] = rnd(q.y * s); f.q[2] = rnd(q.z * s); f.q[3] = rnd(q.w * s); f.s[1] = rnd(log2f(len(Y)) * SSTEP[w]); f.s[0] = rnd(log2f(len(X)) * SSTEP[w]) - f.s[1]; f.s[2] = rnd(log2f(len(Z)) * SSTEP[w]) - f.s[1]; f.t[1] = rnd((i.tint.y - 0.9f) * 100); f.t[0] = rnd((i.tint.x - i.tint.y) * 100); f.t[2] = rnd((i.tint.z - i.tint.y) * 100); return f; };
    auto near2 = [](const LiveSrcItem* a, const LiveSrcItem* b) { auto K = [](Vec3 p) { u32 k = 0; const u32 x = (u32)(p.x + 512), z = (u32)(p.z + 512); for (int i = 0; i < 10; i++) k |= (x >> i & 1) << (2 * i) | (z >> i & 1) << (2 * i + 1); return k; }; return K(a->xf.col(3)) < K(b->xf.col(3)); };
    for (u32 m = 0; m < of.size(); m++) if (I.kind[m].way == 0) for (auto* i : of[m]) I.fine.push_back(fine(m, *i)); else if (I.kind[m].way == 1) { std::stable_sort(of[m].begin(), of[m].end(), near2); for (auto* i : of[m]) I.fine.push_back(fine(m, *i)); }
    Box3 b; for (u32 m : I.lots) for (auto* i : of[m]) b.add(i->xf.col(3)); if (!I.lots.empty()) { I.cx = (i32)floorf(b.lo.x / CELL); I.cz = (i32)floorf(b.lo.z / CELL); I.nx = (u32)((i32)floorf(b.hi.x / CELL) - I.cx + 1); I.nz = (u32)((i32)floorf(b.hi.z / CELL) - I.cz + 1); I.cell.resize((size_t)I.nx * I.nz); }
    for (u32 l = 0; l < I.lots.size(); l++) for (auto* i : of[I.lots[l]]) { const Vec3 p = i->xf.col(3), Y = i->xf.col(1); Spot s; s.kind = l; const f32 x = p.x / CELL - (f32)I.cx, z = p.z / CELL - (f32)I.cz; const u32 X = mmin((u32)x, I.nx - 1), Z = mmin((u32)z, I.nz - 1); s.x = (u32)mclamp((int)((x - (f32)X) * 8), 0, 7); s.z = (u32)mclamp((int)((z - (f32)Z) * 8), 0, 7); s.y = rnd((p.y - floorAt(S, p.x, p.z)) * 100); s.tx = rnd(Y.x / mmax(Y.y, 1e-3f) * 10); s.tz = rnd(Y.z / mmax(Y.y, 1e-3f) * 10); I.cell[(size_t)Z * I.nx + X].push_back(s); }
    for (auto& v : I.cell) std::stable_sort(v.begin(), v.end(), [](const Spot& a, const Spot& c) { return a.kind != c.kind ? a.kind < c.kind : a.y < c.y; });
    Enc c; itemsIO(c, I, cost); return c.done();
}
bool unpackItems(const void* d, size_t n, LiveSrc& S) {
    Items I; Dec c(d, n); if (!itemsIO(c, I, nullptr) || I.kind.size() > S.models.size()) return false; S.items.clear(); bool ok = true;
    auto put = [&](const LiveSrcItem& t) { for (auto& r : t.xf.m) for (f32 v : r) ok = ok && sane(v, 1e5f); for (int k = 0; k < 3; k++) ok = ok && sane(t.tint[k]); S.items.push_back(t); };      // 放在哪裡、多大：都在一百公里以內
    auto base = [&](u32 m, Vec3 p) { const Kind& k = I.kind[m]; LiveSrcItem t; t.model = m; t.mask = k.mask; t.wind = (f32)k.wind * 0.001f; t.cal = (f32)k.cal[S.grid[0].has(p, 0.5f) ? 0 : 1] / 64; t.seed = hash2((u32)S.items.size(), 77) & 0xffff; return t; };
    for (auto& f : I.fine) { const u32 w = I.kind[f.model].way; const Vec3 p = Vec3((f32)f.p[0], (f32)f.p[1], (f32)f.p[2]) * PSTEP[w]; const Quat q = norm(Quat{(f32)f.q[0], (f32)f.q[1], (f32)f.q[2], (f32)f.q[3]}); auto e = [&](int k) { return exp2f((f32)(f.s[1] + (k == 1 ? 0 : f.s[k])) / SSTEP[w]); }; LiveSrcItem t = base(f.model, p); if (!w) t.seed = f.seed; t.xf = basis(rot(q, Vec3(1, 0, 0)) * e(0), rot(q, Vec3(0, 1, 0)) * e(1), rot(q, Vec3(0, 0, 1)) * e(2), p); const f32 g = 0.9f + (f32)f.t[1] * 0.01f; t.tint = Vec3(g + (f32)f.t[0] * 0.01f, g, g + (f32)f.t[2] * 0.01f); put(t); }
    u32 at = 0; for (u32 z = 0; z < I.nz; z++) for (u32 x = 0; x < I.nx; x++) for (auto& s : I.cell[(size_t)z * I.nx + x]) {
        const Kind& k = I.kind[I.lots[s.kind]]; const u32 i = at++; Vec3 p((f32)(I.cx + (i32)x) * CELL + ((f32)s.x + dice(i, 0)) * (CELL / 8), 0, (f32)(I.cz + (i32)z) * CELL + ((f32)s.z + dice(i, 1)) * (CELL / 8)); p.y = floorAt(S, p.x, p.z) + (f32)s.y * 0.01f;
        const Vec3 Y = norm(Vec3(((f32)s.tx + dice(i, 2) - 0.5f) * 0.1f, 1, ((f32)s.tz + dice(i, 3) - 0.5f) * 0.1f)); const f32 a = dice(i, 4) * TAU; const Vec3 X = norm(cross(Vec3(cosf(a), 0, sinf(a)), Y)), Z = cross(X, Y); const f32 h = k.size.val(dice(i, 5)) / 128, w = h * k.asp.val(dice(i, 6)) / 128; LiveSrcItem t = base(I.lots[s.kind], p); t.xf = basis(X * w, Y * h, Z * w, p); t.tint = Vec3(k.tone.val(dice(i, 7)) / 255); put(t);
    }
    if (!ok) S.items.clear(); return ok;
}

// ── 每片葉子的亮度 ── 同一段莖上相鄰的幾片差不多亮，用前兩片猜
template <class C> void litIO(C& c, std::vector<LeafRec>& v, f32& back) {
    std::unique_ptr<Sym<5>[]> S(new Sym<5>[8]); back = (f32)c.raw((u32)mclamp(back * 100 + 0.5f, 1.0f, 255.0f), 8) / 100; u32 a = 8, b = 8, st = ~0u;
    for (auto& l : v) { if (l.stem != st) { st = l.stem; b = a; } l.lit = (u8)S[(a + b) >> 3].io(c, l.lit); b = a; a = l.lit; }
}
std::string packLit(const Foliage& f, f32 back) { std::vector<LeafRec> v = f.leaf; Enc c; litIO(c, v, back); return c.done(); }
bool unpackLit(const void* d, size_t n, Foliage& f, f32& back) { Dec c(d, n); litIO(c, f.leaf, back); return true; }

// ── 固定網格 ──
// 頂點帶的小整數：髒、苔、縫、（材質槽不只一種時）槽、乾、枝；接著每一次擺放三個：亮度、偏紅、偏藍
const f32 LY = 6, LC = 6;
// 一個頂點的四個位元組（source.h 的 LiveCode）
static bool anyFlat(const std::vector<u32>& kinds) { for (u32 k : kinds) if (liveCode(k) == LC_FLAT) return true; return false; }
static void codeOf(LiveCode c, const Mesh& m, size_t i, f32 flat, u8 o[4]) {
    const u32 x = m.aux[i], a[3] = {x >> 8 & 255, x >> 16 & 255, x >> 24}; const Vec2 uv = m.uv.empty() ? Vec2() : m.uv[i]; auto s8 = [](f32 v) { return (u8)(i8)rnd(mclamp(v, -1.0f, 1.0f) * 127); }; auto s16 = [&](f32 v) { return (u32)(u16)(i16)mclamp(rnd(v / flat), -32767, 32767); };
    if (c == LC_GRAIN) { o[0] = s8(uv.x); o[1] = (u8)mmin(255u, a[0] + (a[1] >= 128)); o[2] = s8(uv.y); o[3] = (u8)a[2]; } else if (c == LC_FUR) { o[0] = s8(uv.x); o[1] = (u8)a[0]; o[2] = s8(uv.y); o[3] = (u8)a[2]; } else if (c == LC_LEAF) { o[0] = s8(uv.x); o[1] = (u8)rnd(msat(uv.y) * 255); o[2] = (u8)a[1]; o[3] = (u8)a[2]; }
    else if (c == LC_FLAT) { const u32 u = s16(uv.x), v = s16(uv.y); o[0] = (u8)u; o[1] = (u8)(u >> 8); o[2] = (u8)v; o[3] = (u8)(v >> 8); } else { o[0] = (u8)(((m.c[i] >> 24) + 4) / 8); o[1] = (u8)((a[0] + 4) / 8); o[2] = (u8)((a[1] + 8) / 16); o[3] = (u8)((a[2] + 8) / 16); }      // 髒和苔 5 位元、縫和乾 4 位元
}
std::string packSolid(const Mesh& m, const std::vector<u8>& limb, const std::vector<u32>& kinds, const std::vector<const Vec3*>& light, f32 step, std::vector<u32>* order) {
    GeoQ g; Box3 b; for (auto& p : m.p) b.add(p); g.org = b.lo; g.step = step; g.nbits = 7; const size_t N = m.verts(); std::vector<std::vector<u8>> ch; std::vector<u8> meta;
    auto take = [&](auto fn) { std::vector<u8> v(N); bool same = true; for (size_t i = 0; i < N; i++) { v[i] = fn(i); same &= v[i] == v[0]; } meta.push_back(same); meta.push_back(N ? v[0] : 0); if (!same) ch.push_back(std::move(v)); };
    const bool fl = anyFlat(kinds); f32 flat = 0; if (fl) { f32 far = 1e-3f; for (size_t i = 0; i < N; i++) if (liveCode(kinds[m.aux[i] & 255]) == LC_FLAT) far = mmax(far, mmax(fabsf(m.uv[i].x), fabsf(m.uv[i].y))); flat = mmax(far / 32000, 0.0005f); } std::vector<std::array<u8, 4>> cd(N); for (size_t i = 0; i < N; i++) codeOf(liveCode(kinds[m.aux[i] & 255]), m, i, flat, cd[i].data());
    for (int k = 0; k < 4; k++) take([&](size_t i) { return (u8)(k < 3 ? ((m.c[i] >> (8 * k) & 255) + 2) / 4 : cd[i][0]); });      // 顏色三個（6 位元）、四個位元組的第一個
    take([&](size_t i) { return (u8)(m.aux[i] & 255); }); for (size_t k = 1; k < 4; k++) take([&](size_t i) { return cd[i][k]; }); take([&](size_t i) { return (u8)(limb.empty() ? 0 : limb[i]); });
    for (const Vec3* L : light) for (int k = 0; k < 3; k++) take([&](size_t i) { const Hue h = hueOf(L[i], LY, LC); return (u8)mclamp((k == 0 ? h.y + 72 : (k == 1 ? h.r : h.b) + 32), 0, 255); });
    g.chans = (int)ch.size(); g.x.resize(N * 3); g.n.resize(N * 2); g.at.resize(N * ch.size()); g.idx = m.idx; for (size_t i = 0; i < N; i++) { const Vec3 q = (m.p[i] - b.lo) / step; for (int k = 0; k < 3; k++) g.x[i * 3 + (size_t)k] = rnd(q[k]); const Vec2 e = octEnc(m.n[i]); g.n[i * 2] = (i8)rnd(e.x * 63); g.n[i * 2 + 1] = (i8)rnd(e.y * 63); for (size_t k = 0; k < ch.size(); k++) g.at[i * ch.size() + k] = ch[k][i]; }
    std::string o; o.push_back((char)light.size()); for (u8 x : meta) o.push_back((char)x); if (fl) o.append((const char*)&flat, 4); return o + encodeGeo(std::move(g), order);
}
bool unpackSolid(const void* d, size_t n, const std::vector<u32>& kinds, Mesh& m, std::vector<u8>& limb, f32& flat, std::vector<std::vector<Vec3>>& light) {
    const u8* p = (const u8*)d; if (n < 1) return false; const size_t L = p[0], K = 9 + L * 3, H = 1 + K * 2 + (anyFlat(kinds) ? 4 : 0); if (n < H) return false; flat = 0; if (H > 1 + K * 2) memcpy(&flat, p + 1 + K * 2, 4); GeoQ g; if (!sane(flat, 1e3f) || !decodeGeo(p + H, n - H, g) || L * g.verts() > 1 << 23) return false;      // 每一次擺放、每個頂點各有自己的光
    const size_t N = g.verts(); std::vector<int> at(K, -1); int c = 0; for (size_t k = 0; k < K; k++) if (!p[1 + k * 2]) at[k] = c++; if (c != g.chans) return false; auto ch = [&](size_t i, size_t k) -> u32 { return at[k] < 0 ? p[2 + k * 2] : g.at[i * (size_t)g.chans + (size_t)at[k]]; }; m = Mesh(); m.p.resize(N); m.n.resize(N); m.c.resize(N); m.aux.resize(N); m.uv.resize(N); m.idx = std::move(g.idx); limb.assign(at[8] < 0 && !p[2 + 8 * 2] ? 0 : N, 0); light.assign(L, std::vector<Vec3>(N));
    for (size_t i = 0; i < N; i++) {
        m.p[i] = g.org + Vec3((f32)g.x[i * 3], (f32)g.x[i * 3 + 1], (f32)g.x[i * 3 + 2]) * g.step; m.n[i] = octDec(Vec2((f32)g.n[i * 2] / 63, (f32)g.n[i * 2 + 1] / 63)); auto up = [](u32 v, u32 s) { return mmin(255u, v * s); };
        const u32 slot = ch(i, 4); if (slot >= kinds.size()) return false; const bool wear = liveCode(kinds[slot]) == LC_WEAR; const u32 q[4] = {ch(i, 3), ch(i, 5), ch(i, 6), ch(i, 7)}; m.c[i] = up(ch(i, 0), 4) | up(ch(i, 1), 4) << 8 | up(ch(i, 2), 4) << 16 | (wear ? up(q[0], 8) : q[0]) << 24; m.aux[i] = slot | (wear ? up(q[1], 8) : q[1]) << 8 | (wear ? up(q[2], 16) : q[2]) << 16 | (wear ? up(q[3], 16) : q[3]) << 24; if (!limb.empty()) limb[i] = (u8)ch(i, 8);
        for (size_t l = 0; l < L; l++) light[l][i] = colOf({(i32)ch(i, 9 + l * 3) - 72, (i32)ch(i, 10 + l * 3) - 32, (i32)ch(i, 11 + l * 3) - 32}, LY, LC);
    }
    return true;
}

}  // namespace i2m
