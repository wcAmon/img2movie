#include "plantcodec.h"
#include "coder.h"
#include <map>
#include <memory>

namespace i2m {
namespace {

// 讀的時候怎麼拆，只看整數（各家的 sin、log 差最後一位也不會讀錯）；浮點數只用在還原位置。
const Vec3 UP(0, 1, 0);
struct Axes { Vec3 s, u; };                                                   // 一個方向 e 的旁邊兩軸：s 水平、u 偏上
Axes axes(Vec3 e) { Vec3 s = cross(e, UP); f32 l = len(s); if (l < 0.02f) { s = cross(e, Vec3(0, 0, 1)); l = len(s); } s = s / l; return {s, cross(s, e)}; }
Vec3 flat(Vec3 v, Vec3 ax) { return v - ax * dot(v, ax); }
Vec3 slide(Vec3 n, Vec3 ax) { const Vec3 q = flat(n, ax); const f32 l = len(q); return l > 1e-3f ? q / l : axes(ax).u; }      // 把旁邊的方向順著莖帶過去

struct Line {                                                                 // 還原出來的一段莖：每一節一樣長
    std::vector<Vec3> p, nn; f32 r0 = 0, r1 = 0, L = 0;                        // nn：每個節點的「旁邊」參考方向
    int seg() const { return (int)p.size() - 1; }
    Vec3 at(f32 t) const { const f32 x = msat(t) * (f32)seg(); const size_t i = (size_t)mmin((int)x, seg() - 1); return p[i] + (p[i + 1] - p[i]) * (x - (f32)i); }
    Vec3 node(size_t k) const { const Vec3 a = k ? p[k] - p[k - 1] : p[1] - p[0], b = k + 1 < p.size() ? p[k + 1] - p[k] : a; const Vec3 s = a + b; return len2(s) > 1e-14f ? norm(s) : norm(a); }
    Vec3 ax(f32 t) const { const f32 x = msat(t) * (f32)seg(); const size_t i = (size_t)mmin((int)x, seg() - 1); return norm(node(i) * (1 - (x - (f32)i)) + node(i + 1) * (x - (f32)i)); }
    Vec3 side(f32 t, Vec3 a) const { const f32 x = msat(t) * (f32)seg(); const size_t i = (size_t)mmin((int)x, seg() - 1); return slide(nn[i] * (1 - (x - (f32)i)) + nn[i + 1] * (x - (f32)i), a); }
};
enum Comp { C_AZ, C_TILT, C_ROLL, C_OFFN, C_OFFS, C_LEN, C_ASP, C_FOLD, C_CURL, C_TINT, C_RND, C_DRY, C_N, C_SIDE = C_N, C_UP, C_ALL };
const f32 RES[C_ALL] = {1 / 256.0f, 1 / 128.0f, 1 / 256.0f, 2e-4f, 2e-4f, 1 / 128.0f, 1 / 128.0f, 1 / 64.0f, 1 / 64.0f, 1, 1, 1, 1 / 256.0f, 1 / 256.0f};
const int BITS[C_N] = {5, 5, 5, 4, 4, 5, 3, 3, 3, 3, 0, 3};                    // 逐片存的時候，每個量分成幾段（位元）
const int TN = 16;
struct Table {                                                                // 一顆骰子：第 k 個十六分位數
    i32 q[TN + 1] = {};
    bool flat() const { return q[0] == q[TN]; }
    f32 val(f32 u) const { const f32 x = msat(u) * TN; const int i = mmin((int)x, TN - 1); return (f32)q[i] + (f32)(q[i + 1] - q[i]) * (x - (f32)i); }
    f32 inv(f32 v) const { if (v <= (f32)q[0]) return 0; for (int i = 0; i < TN; i++) if (v < (f32)q[i + 1]) return ((f32)i + (v - (f32)q[i]) / (f32)(q[i + 1] - q[i])) / TN; return 1; }
    void fit(std::vector<f32> v, f32 res) { if (v.empty()) return; std::sort(v.begin(), v.end()); for (int k = 0; k <= TN; k++) { const f32 u = mclamp((f32)k / TN, 0.004f, 0.996f) * (f32)(v.size() - 1); const size_t i = (size_t)u; const f32 a = v[i], b = v[mmin(i + 1, v.size() - 1)]; q[k] = (i32)floorf((a + (b - a) * (u - (f32)i)) / res + 0.5f); } }
};
const int LK = 8;
struct Curve { i32 q[LK + 1] = {}; f32 at(f32 t) const { const f32 x = msat(t) * LK; const int i = mmin((int)x, LK - 1); return (f32)q[i] + (f32)(q[i + 1] - q[i]) * (x - (f32)i); } };
struct LeafSty {                                                              // 一種葉子怎麼長在莖上
    u32 shape = 0, mat = 0, flat = 0, mode = 0, byStem = 0, base = 0, zero = 0;      // mode：0 照固定角度繞著莖轉、1 看牆在哪一邊、2 自由。base：葉面跟著 0 葉子長出去的方向、1 牆
    i32 delta = 0, grav = 0, phi = 0, unit = 0; Curve len, tilt; Table T[C_N];   // delta：每片多轉多少（1/1024 圈）；grav：往下垂多少（1/32）；phi：葉面有多朝上（1/64 圈）；unit：蕨的裂片一節多長（10 微米）
};
struct StemSty { u32 col = 0, aux = 0, side = 3, own = 0; f32 v = -1; Table T[2]; };      // own：末梢的彎法自己擲
struct GroupQ { u32 style = 0, reg = 1, a0 = 0; i32 n = 0, ta = 0, tb = 0; std::vector<i32> ts; std::vector<u8> u; };      // 同一種葉子的一串；u：每片 C_N 個代碼
struct StemQ { u32 style = 0, az = 0, th = 0; i32 seg = 1, r0 = 0, tp = 0, len = 0, limb = 0, root[3] = {0, 0, 0}, dt = 0, nch = 0; std::vector<i32> dir, wall; std::vector<GroupQ> g; };
struct LooseQ { u32 style = 0; i32 p[3] = {0, 0, 0}; u32 q = 0; i32 len = 0; u8 u[C_N] = {}; };
struct BladeQ { i32 p[3] = {0, 0, 0}, h = 0; u32 mat = 0; u8 u[8] = {}; };
struct FuzzQ { i32 c[3] = {0, 0, 0}, n = 0; u32 o[3] = {0, 0, 0}, nq[2] = {0, 0}; };
struct Plant {
    std::vector<StemSty> ss; std::vector<LeafSty> ls; std::vector<StemQ> st; u32 roots = 0, exact = 0;
    std::vector<LooseQ> loose; std::vector<BladeQ> blade; std::vector<Table> bt; std::vector<FuzzQ> fuzz; std::vector<Table> ft; u32 fuzzMat = 0;
};
const f32 RQ = 0.002f, FCELL = 0.03f;                                         // 根部位置的一格；苔絨分格子的大小
inline f32 lenOf(i32 q) { return 0.001f * exp2f((f32)q / 32); }
inline i32 lenTo(f32 l) { return (i32)floorf(log2f(mmax(l, 1e-4f) / 0.001f) * 32 + 0.5f); }
inline f32 radOf(i32 q) { return 0.0001f * exp2f((f32)q / 8); }
inline i32 radTo(f32 r) { return (i32)floorf(log2f(mmax(r, 1e-5f) / 0.0001f) * 8 + 0.5f); }
inline f32 stepOf(f32 l) { return mclamp(0.006f / l, 0.02f, 0.10f); }          // 每一節轉彎的一格：節越長、角度要越細

struct Bendy { const StemSty* s; u32 seq; };                                  // 末梢細枝的彎法：自己擲
inline f32 dice(u32 seq, u32 comp) { return hashf(hash3(seq, comp, 0x51ed27u)); }
Vec3 turn(Vec3 e, f32 a, f32 b) { const Axes q = axes(e); return norm(e + q.s * a + q.u * b); }
Vec3 firstDir(Vec3 ax, bool root, u32 az, u32 th) { const Axes q = root ? Axes{Vec3(1, 0, 0), Vec3(0, 0, 1)} : axes(ax); const f32 a = (f32)az * (TAU / 64), t = ((f32)th + 0.5f) * (PI / 32); return norm(ax * cosf(t) + (q.u * cosf(a) + q.s * sinf(a)) * sinf(t)); }
void sides(Line& l, const std::vector<i32>& wall) {                            // 參考方向：第一個節點用偏上的那一軸，之後順著莖帶；牆的方向再轉一點
    l.nn.resize(l.p.size()); Vec3 n; for (size_t k = 0; k < l.p.size(); k++) { const Vec3 a = l.node(k); n = k ? slide(n, a) : axes(a).u; if (!wall.empty()) { const f32 w = (f32)wall[k] * (TAU / 32); n = n * cosf(w) + cross(a, n) * sinf(w); } l.nn[k] = n; }
}
Line grow(const StemQ& s, const StemSty& y, const Line* par, const std::vector<Vec4>& limbs, u32 seq, bool own) {
    Line l; l.r0 = radOf(s.r0); l.r1 = l.r0 * (f32)s.tp / 32; l.L = lenOf(s.len); const f32 h = l.L / (f32)s.seg, dq = stepOf(h); Vec3 p, a = UP;
    if (par) { const f32 t = (f32)s.dt / 128; p = par->at(t); a = par->ax(t); } else { const Vec4 v = (size_t)s.limb < limbs.size() ? limbs[(size_t)s.limb] : Vec4(); p = Vec3(v.x + (f32)s.root[0] * RQ, v.y + (f32)s.root[1] * RQ, v.z + (f32)s.root[2] * RQ); }
    Vec3 e = firstDir(a, !par, s.az, s.th); l.p.push_back(p); p += e * h; l.p.push_back(p);
    for (int k = 1; k < s.seg; k++) { if (own) e = turn(e, y.T[0].val(dice(seq, (u32)k * 2 + 100)) * RES[C_SIDE], y.T[1].val(dice(seq, (u32)k * 2 + 101)) * RES[C_UP]); else e = turn(e, (f32)s.dir[(size_t)(k - 1) * 2] * dq, (f32)s.dir[(size_t)(k - 1) * 2 + 1] * dq); p += e * h; l.p.push_back(p); }
    sides(l, s.wall); return l;
}
inline f32 slotT(const GroupQ& g, int i) { return g.reg ? (g.n > 1 ? (f32)g.ta + (f32)(g.tb - g.ta) * (f32)i / (f32)(g.n - 1) : (f32)g.ta) / 128 : (f32)g.ts[(size_t)i] / 1024; }      // 第 i 片長在莖的幾成處

// 一片葉子：骰子 → 位置和朝向
struct Sat { Vec3 ax, N, B, up; };                                            // 葉子著生點的座標軸：莖的方向、參考方向、另一側
inline Sat sat(const Line& l, f32 t, const LeafSty& s) { Sat q; q.ax = l.ax(t); q.N = s.mode == 2 ? axes(q.ax).u : l.side(t, q.ax); q.B = cross(q.ax, q.N); return q; }
Vec3 faceBase(const LeafSty& s, const Sat& a, Vec3 o, Vec3 Y) { const f32 f = (f32)s.phi * (TAU / 64); const Vec3 P = UP * cosf(f) + (s.base ? a.N : o) * sinf(f); Vec3 z = flat(P, Y); return len2(z) > 1e-6f ? norm(z) : axes(Y).u; }
void body(LeafRec& r, const LeafSty& s, const f32* v) {                        // 和莖無關的部分
    r.shape = (u8)s.shape; r.mat = (u8)s.mat; r.flat = (u8)s.flat; r.W = r.L * v[C_ASP] * RES[C_ASP]; r.curl = v[C_CURL] * RES[C_CURL]; r.fold = s.shape == 4 ? (f32)(int)mclamp(r.L / mmax(1e-7f, (f32)s.unit * 1e-5f), 3.0f, 16.0f) : v[C_FOLD] * RES[C_FOLD];
    auto b = [](f32 x) { return (u8)mclamp(x + 0.5f, 0.0f, 255.0f); }; r.tint = b(v[C_TINT]); r.rnd = b(v[C_RND]); r.dry = b(v[C_DRY]);
}
LeafRec put(const Line& l, f32 t, int i, u32 a0, const LeafSty& s, const f32* v) {
    const Sat a = sat(l, t, s); f32 az = v[C_AZ] * RES[C_AZ]; if (s.mode == 0) az += (f32)a0 * (TAU / 32) + (f32)((i64)s.delta * i % 1024) * (TAU / 1024);
    const Vec3 o = a.N * cosf(az) + a.B * sinf(az), Y = norm(a.ax * ((s.tilt.at(t) + v[C_TILT]) * RES[C_TILT]) + o - UP * ((f32)s.grav / 32)); const Vec3 z0 = faceBase(s, a, o, Y); const f32 rl = v[C_ROLL] * RES[C_ROLL]; const Vec3 Z = z0 * cosf(rl) + cross(Y, z0) * sinf(rl);
    LeafRec r; r.q = qbasis(cross(Y, Z), Y, Z); r.p = l.at(t) + a.N * (v[C_OFFN] * RES[C_OFFN]) + a.B * (v[C_OFFS] * RES[C_OFFS] * (sinf(az) < 0 ? -1.0f : 1.0f)); r.L = 0.001f * exp2f(s.len.at(t) / 16 + v[C_LEN] * RES[C_LEN]) * (s.byStem ? l.L : 1); body(r, s, v); return r;
}
// 每個量的骰子點數：逐片存的用代碼、其餘自己擲
void rolls(const LeafSty& s, const u8* u, u32 seq, bool exact, f32* v) {
    for (int c = 0; c < C_N; c++) { const Table& T = s.T[c]; f32 x; if (exact && BITS[c] && u) x = ((f32)u[c] + 0.5f) / (f32)(1 << BITS[c]); else x = dice(seq, (u32)c);
        if (c == C_DRY) { if (exact && u) { if (u[c] == 255) { v[c] = 0; continue; } } else { const f32 z = (f32)s.zero / 255; if (x < z || s.zero == 255) { v[c] = 0; continue; } x = (x - z) / (1 - z); } }
        v[c] = T.val(x); }
}

// ── 位元流：同一段程式寫和讀 ──
// 一包最多幾段莖、一共幾節、幾片葉、幾根草、幾格苔、幾根絨（真的場景最多的是九千、四萬五千、十萬、一千三、三千、四萬七千）；多的當作壞掉
const u32 STEMS = 1 << 17, SEGS = 1 << 20, LEAVES = 1 << 20, BLADES = 1 << 20, MOSS = 1 << 17, FUZZES = 1 << 20;
inline bool lenOk(i32 q) { return q >= -640 && q <= 640; }                    // lenOf 的指數：一公里以內
struct Models {
    Num tab[C_ALL + 16][2], gen[24], nseg[16], r0[16], tp[16], len[16], nch[16], dt[16][2], dir[16][2], wall, limb, root[3], gn[32], ta[32], tb[32], ts[32], lp[3], llen, bp[4], fc[3], fn; Sym<4> sty[17]; Sym<5> th[17], gsty[17], lsty; Sym<2> ng[16]; Bit reg[32], dry[32]; Sym<4> fo[3], fq[2];
};
template <class C> struct Flow {
    C& c; Models& m;
    void i(Num& n, i32& v) { v = n.io(c, v); }
    void u(Num& n, u32& v) { v = (u32)n.io(c, (i32)v); }
    void table(Table& T, int k) { i32 p = 0; for (int j = 0; j <= TN; j++) { T.q[j] = sum(p, m.tab[k][j > 0].io(c, T.q[j] - p)); p = T.q[j]; } }
    void curve(Curve& T, Num& n) { i32 p = 0; for (int j = 0; j <= LK; j++) { T.q[j] = sum(p, n.io(c, T.q[j] - p)); p = T.q[j]; } }
    template <class V> bool size(std::vector<V>& v, Num& n, u32 most) { const i32 k = n.io(c, (i32)v.size()); if (k < 0 || (u32)k > most || c.dry()) return false; if constexpr (!C::W) v.resize((size_t)k); return true; }
};
struct Meter { PlantCost* k = nullptr; f64 last = 0; template <class C> void add(C& c, f64 PlantCost::* f) { if constexpr (C::W) { const f64 b = (f64)(c.out.size() + c.pend) + (32 - __builtin_clz(c.range | 1)) * -0.125; if (k) k->*f += b - last; last = b; } } };

template <class C> bool flow(C& c, Plant& P, PlantCost* cost) {
    std::unique_ptr<Models> M(new Models); Flow<C> f{c, *M}; Meter w; w.k = cost; w.add(c, &PlantCost::table);
    if (!f.size(P.ss, M->gen[0], 16) || !f.size(P.ls, M->gen[0], 32)) return false;
    f.u(M->gen[1], P.roots); P.exact = c.raw(P.exact, 1);
    for (auto& s : P.ss) { s.col = raw32(c, s.col); s.aux = raw32(c, s.aux); s.side = c.raw(s.side, 4); u32 b; memcpy(&b, &s.v, 4); b = raw32(c, b); memcpy(&s.v, &b, 4); s.own = c.raw(s.own, 1); if (s.own) for (int k = 0; k < 2; k++) f.table(s.T[k], C_SIDE + k); }
    for (auto& s : P.ls) { s.shape = c.raw(s.shape, 3); if (s.shape > 4) return false; s.flat = c.raw(s.flat, 1); s.mat = c.raw(s.mat, 8); s.mode = c.raw(s.mode, 2); s.byStem = c.raw(s.byStem, 1); s.base = c.raw(s.base, 1); s.zero = c.raw(s.zero, 8); f.i(M->gen[2], s.delta); f.i(M->gen[3], s.grav); f.i(M->gen[4], s.phi); if (s.shape == 4) f.i(M->gen[5], s.unit); f.curve(s.len, M->gen[6]); f.curve(s.tilt, M->gen[7]); for (int k = 0; k < C_N; k++) f.table(s.T[k], k); }
    w.add(c, &PlantCost::table);
    if (!f.size(P.st, M->gen[8], STEMS)) return false; u64 segs = 0, leaves = 0;
    struct Up { size_t at; i32 left, t; }; std::vector<Up> stack; i32 lSeg[16], lTp[16], lR[16], lLen[16]; for (int k = 0; k < 16; k++) { lSeg[k] = 5; lTp[k] = 10; lR[k] = 0; lLen[k] = 0; } i32 limb = 0, rp[3] = {0, 0, 0}; std::vector<i32> seen(32 * 64, -1); i32 lTa[32], lTb[32]; for (int k = 0; k < 32; k++) { lTa[k] = 0; lTb[k] = 128; } u32 roots = 0;
    for (size_t at = 0; at < P.st.size(); at++) {
        StemQ& s = P.st[at]; while (!stack.empty() && stack.back().left == 0) stack.pop_back(); if (c.dry()) return false;
        const bool root = stack.empty(); const StemQ* par = root ? nullptr : &P.st[stack.back().at]; s.style = M->sty[root ? 16 : par->style & 15].io(c, s.style); const u32 y = s.style; if (y >= P.ss.size()) return false;
        if (root) { if (++roots > P.roots) return false; const i32 d = M->limb.io(c, s.limb - limb); if (d) { rp[0] = rp[1] = rp[2] = 0; } s.limb = limb = sum(limb, d); for (int k = 0; k < 3; k++) s.root[k] = rp[k] = sum(rp[k], M->root[k].io(c, s.root[k] - rp[k])); }
        else { Up& u = stack.back(); u.left--; const bool first = u.t < 0; const i32 b = first ? 0 : u.t; s.dt = sum(b, M->dt[y][first].io(c, s.dt - b)); u.t = s.dt; s.limb = par->limb; }
        s.az = c.raw(s.az, 6); s.th = M->th[root ? 16 : y].io(c, s.th);
        s.seg = lSeg[y] += M->nseg[y].io(c, s.seg - lSeg[y]); if (s.seg < 1 || s.seg > 4096 || (segs += (u32)s.seg) > SEGS) return false;
        { const i32 b = (root ? 0 : par->r0) + lR[y], d = M->r0[y].io(c, s.r0 - b); s.r0 = b + d; lR[y] = sum(lR[y], d); if (s.r0 < -160 || s.r0 > 160) return false; } s.tp = lTp[y] += M->tp[y].io(c, s.tp - lTp[y]); if (s.tp < 0 || s.tp > 127) return false;
        { const i32 b = (root ? 0 : par->len) + (lLen[y] >> 4), d = M->len[y].io(c, s.len - b); s.len = b + d; lLen[y] = sum(lLen[y], d * 2); if (!lenOk(s.len)) return false; }      // 慢慢跟上平均
        s.nch = M->nch[y].io(c, s.nch); if (s.nch < 0 || (u32)s.nch > STEMS) return false;
        const bool own = P.ss[y].own && s.nch == 0; if (!own) { if constexpr (!C::W) s.dir.resize((size_t)(s.seg - 1) * 2); for (size_t k = 0; k < s.dir.size(); k++) f.i(M->dir[y][k & 1], s.dir[k]); }
        w.add(c, &PlantCost::stem);
        u32 ng = M->ng[y].io(c, (u32)mmin<size_t>(3, s.g.size())); if constexpr (!C::W) s.g.resize(ng); bool wall = false;
        for (u32 j = 0; j < ng; j++) {
            GroupQ& g = s.g[j]; g.style = M->gsty[y].io(c, g.style); const u32 z = g.style; if (z >= P.ls.size()) return false; const LeafSty& L = P.ls[z]; wall |= L.mode == 1;
            i32& last = seen[z * 64 + (u32)mclamp(s.len >> 3, 0, 63)]; const i32 b = last < 0 ? 8 : last; g.n = b + M->gn[z].io(c, g.n - b); last = g.n; if (g.n < 1 || (leaves += (u64)g.n) > LEAVES) return false;
            g.reg = c.bit(M->reg[z], g.reg); if (g.reg) { g.ta = lTa[z] = sum(lTa[z], M->ta[z].io(c, g.ta - lTa[z])); g.tb = lTb[z] = sum(lTb[z], M->tb[z].io(c, g.tb - lTb[z])); } else { if constexpr (!C::W) g.ts.resize((size_t)g.n); i32 p = 0; for (auto& t : g.ts) { t = sum(p, M->ts[z].io(c, t - p)); p = t; } }
            if (L.mode == 0) g.a0 = c.raw(g.a0, 5);
            if (P.exact) { if constexpr (!C::W) g.u.assign((size_t)g.n * C_N, 0); for (size_t k = 0; k < g.u.size(); k++) { const int q = (int)(k % C_N); if (!BITS[q] || (L.T[q].flat() && q != C_DRY)) continue; if (q == C_DRY) { if (L.zero == 255) { g.u[k] = 255; continue; } if (c.bit(M->dry[z], g.u[k] == 255)) { g.u[k] = 255; continue; } } g.u[k] = (u8)c.raw(g.u[k], BITS[q]); } }
        }
        if (wall) { if constexpr (!C::W) s.wall.resize((size_t)s.seg + 1); for (size_t k = 0; k < s.wall.size(); k++) { if (k == 0) s.wall[0] = (i32)c.raw((u32)s.wall[0], 5); else f.i(M->wall, s.wall[k]); } }
        w.add(c, &PlantCost::leaf); if (s.nch) stack.push_back({at, s.nch, -1});
    }
    if (!f.size(P.loose, M->gen[9], LEAVES)) return false; { i32 p[3] = {0, 0, 0}, ll = 0; for (auto& l : P.loose) { l.style = M->lsty.io(c, l.style); if (l.style >= P.ls.size()) return false; for (int k = 0; k < 3; k++) l.p[k] = p[k] = sum(p[k], M->lp[k].io(c, l.p[k] - p[k])); { const u32 h = c.raw(l.q >> 10, 10); l.q = h << 10 | c.raw(l.q & 1023, 10); } l.len = ll += M->llen.io(c, l.len - ll); if (!lenOk(l.len) || c.dry()) return false; const LeafSty& L = P.ls[l.style]; for (int q = C_ASP; q < C_N; q++) { if (!BITS[q] || q == C_DRY || L.T[q].flat()) continue; l.u[q] = (u8)c.raw(l.u[q], BITS[q]); } if (L.zero != 255) { if (c.bit(M->dry[l.style], l.u[C_DRY] == 255)) l.u[C_DRY] = 255; else l.u[C_DRY] = (u8)c.raw(l.u[C_DRY], 3); } else l.u[C_DRY] = 255; } }
    w.add(c, &PlantCost::loose);
    if (!f.size(P.blade, M->gen[10], BLADES)) return false; if (!P.blade.empty()) { static const int B[7] = {5, 3, 5, 3, 4, 3, 0}; if constexpr (!C::W) P.bt.resize(7); for (int k = 0; k < 7; k++) f.table(P.bt[(size_t)k], C_ALL + k); i32 p[3] = {0, 0, 0}, mt = 0; for (auto& b : P.blade) { for (int k = 0; k < 3; k++) b.p[k] = p[k] = sum(p[k], M->bp[k].io(c, b.p[k] - p[k])); if (c.dry()) return false; const i32 d = M->bp[3].io(c, (i32)b.mat - mt); b.mat = (u32)(mt += d); if (mt < 0 || mt > 255) return false; for (int k = 0; k < 7; k++) if (B[k] && !P.bt[(size_t)k].flat()) b.u[k] = (u8)c.raw(b.u[k], B[k]); } }
    w.add(c, &PlantCost::blade);
    u64 hairs = 0; if (!f.size(P.fuzz, M->gen[11], MOSS)) return false; if (!P.fuzz.empty()) { if constexpr (!C::W) P.ft.resize(7); for (int k = 0; k < 7; k++) f.table(P.ft[(size_t)k], C_ALL + 8 + k); f.u(M->gen[12], P.fuzzMat); i32 p[3] = {0, 0, 0}, ln = 0; for (auto& b : P.fuzz) { for (int k = 0; k < 3; k++) b.c[k] = p[k] = sum(p[k], M->fc[k].io(c, b.c[k] - p[k])); b.n = ln += M->fn.io(c, b.n - ln); if (b.n < 0 || b.n > 1 << 16 || (hairs += (u32)b.n) > FUZZES || c.dry()) return false; for (int k = 0; k < 3; k++) b.o[k] = M->fo[k].io(c, b.o[k]); for (int k = 0; k < 2; k++) b.nq[k] = M->fq[k].io(c, b.nq[k]); } }
    w.add(c, &PlantCost::fuzz); return true;
}
Quat quatOf(u32 q) { f32 v[4]; const u32 k = q >> 18 & 3; f32 s = 0; u32 at = 0; for (u32 i = 0; i < 4; i++) if (i != k) { v[i] = ((f32)(q >> at & 63) - 31.5f) / 31.5f * 0.70710678f; s += v[i] * v[i]; at += 6; } v[k] = sqrtf(mmax(0.0f, 1 - s)); return norm(Quat{v[0], v[1], v[2], v[3]}); }
u32 quatTo(Quat q) { const f32 v[4] = {q.x, q.y, q.z, q.w}; int k = 0; for (int i = 1; i < 4; i++) if (fabsf(v[i]) > fabsf(v[k])) k = i; const f32 s = v[k] < 0 ? -1.0f : 1.0f; u32 o = (u32)k << 18, at = 0; for (int i = 0; i < 4; i++) if (i != k) { o |= (u32)mclamp(floorf(v[i] * s * 1.41421356f * 31.5f + 32), 0.0f, 63.0f) << at; at += 6; } return o; }

void unfold(const Plant& P, const std::vector<Vec4>& limbs, Foliage& F, std::vector<Line>* keep) {      // 代碼 → 紀錄
    std::vector<Line> G; G.reserve(P.st.size()); struct Up { size_t at; i32 left; }; std::vector<Up> stack; u32 seq = 0;
    for (size_t at = 0; at < P.st.size(); at++) {
        const StemQ& s = P.st[at]; while (!stack.empty() && stack.back().left == 0) stack.pop_back();
        const Line* par = nullptr; if (!stack.empty()) { par = &G[stack.back().at]; stack.back().left--; } const StemSty& y = P.ss[s.style]; Line l = grow(s, y, par, limbs, (u32)at, y.own && s.nch == 0);
        StemRec r; r.p = l.p; r.col = y.col; r.aux = y.aux; r.side = (u8)y.side; r.v = y.v; r.limb = (u16)s.limb; for (size_t k = 0; k < l.p.size(); k++) r.r.push_back(mlerp(l.r0, l.r1, (f32)k / (f32)l.seg())); F.stem.push_back(std::move(r));
        for (auto& g : s.g) { const LeafSty& L = P.ls[g.style]; for (int i = 0; i < g.n; i++) { f32 v[C_N]; rolls(L, P.exact ? &g.u[(size_t)i * C_N] : nullptr, seq++, P.exact, v); LeafRec q = put(l, slotT(g, i), i, g.a0, L, v); q.limb = (u16)s.limb; q.stem = (u32)at + 1; F.leaf.push_back(q); } }
        G.push_back(std::move(l)); if (s.nch) stack.push_back({at, s.nch});
    }
    for (auto& l : P.loose) { const LeafSty& L = P.ls[l.style]; f32 v[C_N]; rolls(L, l.u, seq++, true, v); LeafRec r; r.p = Vec3((f32)l.p[0], (f32)l.p[1], (f32)l.p[2]) * 0.001f; r.q = quatOf(l.q); r.L = lenOf(l.len); body(r, L, v); F.leaf.push_back(r); }
    for (size_t n = 0; n < P.blade.size(); n++) { static const int B[7] = {5, 3, 5, 3, 4, 3, 0}; static const f32 R[7] = {1.0f / 64, 1.0f / 64, 1.0f / 64, 1.0f / 128, 1.0f / 128, 1, 1}; const BladeQ& b = P.blade[n]; f32 v[7]; for (int k = 0; k < 7; k++) v[k] = P.bt[(size_t)k].val(B[k] ? ((f32)b.u[k] + 0.5f) / (f32)(1 << B[k]) : dice((u32)n, (u32)k + 40)) * R[k]; BladeRec g; g.p = Vec3((f32)b.p[0], (f32)b.p[1], (f32)b.p[2]) * 0.001f; g.h = 0.001f * exp2f(v[0]); g.w = 0.0001f * exp2f(v[1]); g.yaw = v[2]; g.e0 = v[3]; g.bend = v[4]; g.tint = (u8)mclamp(v[5] + 0.5f, 0.0f, 255.0f); g.rnd = (u8)mclamp(v[6] + 0.5f, 0.0f, 255.0f); g.mat = (u8)b.mat; F.blade.push_back(g); }
    u32 fs = 0; for (auto& b : P.fuzz) {                                      // 一格苔：中心、法線，裡面的絨自己撒
        const Vec3 n = octDec(Vec2((f32)b.nq[0] / 7.5f - 1, (f32)b.nq[1] / 7.5f - 1)), o = Vec3((f32)b.c[0] + ((f32)b.o[0] + 0.5f) / 16, (f32)b.c[1] + ((f32)b.o[1] + 0.5f) / 16, (f32)b.c[2] + ((f32)b.o[2] + 0.5f) / 16) * FCELL; const Vec3 s = perp(n), t = cross(n, s);
        for (int i = 0; i < b.n; i++) { const u32 q = fs++; f32 v[7]; for (int k = 0; k < 7; k++) v[k] = P.ft[(size_t)k].val(dice(q, (u32)k + 60)); const f32 a = dice(q, 70) * TAU, R = sqrtf(dice(q, 71)) * v[6] * 1e-4f, A = dice(q, 72) * TAU; FuzzRec z; z.p = o + (s * cosf(a) + t * sinf(a)) * R; const f32 c = v[2] / 256, sn = sqrtf(mmax(0.0f, 1 - c * c)); z.d = (n * c + (s * cosf(A) + t * sinf(A)) * sn) * (v[0] * 1e-4f); z.w = v[1] * 1e-5f; auto byte = [](f32 x) { return (u8)mclamp(x, 0.0f, 255.0f); }; z.c0 = byte(v[3]); z.c1[0] = byte(v[4]); z.c1[1] = byte(v[5]); z.c1[2] = 231; z.mat = (u8)P.fuzzMat; z.n = n; F.fuzz.push_back(z); }
    }
    if (keep) *keep = std::move(G);
}
// 長出來的東西都在合理的地方、合理的大小（NaN 也擋下來）
bool sound(const Foliage& F) {
    auto at = [](Vec3 p) { return sane(p.x, 1e5f) && sane(p.y, 1e5f) && sane(p.z, 1e5f); };
    for (auto& s : F.stem) for (auto& p : s.p) if (!at(p)) return false; for (auto& l : F.leaf) if (!at(l.p) || !sane(l.L, 1e3f) || !sane(l.W, 1e3f) || !sane(l.fold) || !sane(l.curl) || !sane(l.q.x + l.q.y + l.q.z + l.q.w)) return false;
    for (auto& b : F.blade) if (!at(b.p) || !sane(b.h, 1e3f) || !sane(b.w, 1e3f) || !sane(b.yaw) || !sane(b.e0) || !sane(b.bend)) return false; for (auto& z : F.fuzz) if (!at(z.p) || !at(z.d) || !sane(z.w, 1e3f)) return false; return true;
}

// ───────────────────────────── 打包端：從紀錄找出規律 ─────────────────────────────
u32 spread(u32 x) { x &= 1023; x = (x | x << 16) & 0x30000ff; x = (x | x << 8) & 0x300f00f; x = (x | x << 4) & 0x30c30c3; x = (x | x << 2) & 0x9249249; return x; }
template <class T, class FN> void byPlace(std::vector<T>& v, FN pos) { Box3 b; for (auto& q : v) b.add(pos(q)); const f32 e = mmax(1e-6f, mmax(b.hi.x - b.lo.x, mmax(b.hi.y - b.lo.y, b.hi.z - b.lo.z))); auto K = [&](const T& q) { const Vec3 p = (pos(q) - b.lo) / e * 1023.0f; return spread((u32)p.x) | spread((u32)p.y) << 1 | spread((u32)p.z) << 2; }; std::stable_sort(v.begin(), v.end(), [&](const T& a, const T& c) { return K(a) < K(c); }); }
f32 segDist(Vec3 p, Vec3 a, Vec3 b, f32& t) { const Vec3 d = b - a; t = msat(dot(p - a, d) / mmax(1e-14f, len2(d))); return dist(p, a + d * t); }
std::vector<Vec3> even(const std::vector<Vec3>& p, int n) {                   // 照長度平均切成 n 節
    std::vector<f32> s{0}; for (size_t k = 1; k < p.size(); k++) s.push_back(s.back() + dist(p[k], p[k - 1])); std::vector<Vec3> o; size_t k = 0;
    for (int i = 0; i <= n; i++) { const f32 x = s.back() * (f32)i / (f32)n; while (k + 2 < s.size() && s[k + 1] < x) k++; o.push_back(p[k] + (p[k + 1] - p[k]) * msat((x - s[k]) / mmax(1e-9f, s[k + 1] - s[k]))); } return o;
}
std::vector<Vec3> fewer(const std::vector<Vec3>& p, f32 tol) {                // 用最少的節數，走線不差超過 tol
    for (int n = 1;; n = mmin((int)p.size() - 1, n < 8 ? n + 1 : n + n / 8)) { auto q = even(p, n); if (n >= (int)p.size() - 1) return q; bool ok = true; for (size_t i = 0; i < p.size() && ok; i++) { f32 b = 1e9f, t; for (size_t k = 0; k + 1 < q.size(); k++) b = mmin(b, segDist(p[i], q[k], q[k + 1], t)); ok = b <= tol; } if (ok) return q; }
}
struct Seen { u32 rec; f32 t; const Line* l; Sat a; Vec3 o; f32 az, tilt; };      // 一片葉子相對於莖的樣子
Vec3 outward(const Sat& a, Vec3 Y, f32 grav, f32& tilt) { const Vec3 y = flat(Y, a.ax), u = flat(UP, a.ax) * -grav; const f32 A = len2(y), B = dot(y, u), D = B * B - A * (len2(u) - 1); f32 k = A > 1e-4f && D >= 0 ? (B + sqrtf(D)) / A : 8; k = mclamp(k, 0.0f, 8.0f); Vec3 o = y * k - u; tilt = mclamp(k * dot(Y, a.ax) + grav * a.ax.y, -4.0f, 4.0f); const f32 l = len(o); return l > 1e-4f ? o / l : a.N; }      // 解出「往外長的方向」和「沿著莖傾多少」
f32 median(std::vector<f32> v) { if (v.empty()) return 0; std::nth_element(v.begin(), v.begin() + (long)(v.size() / 2), v.end()); return v[v.size() / 2]; }
void curveFit(Curve& c, const std::vector<std::pair<f32, f32>>& v) { bool on[LK + 1]; for (int k = 0; k <= LK; k++) { f64 s = 0, w = 0; for (auto& q : v) { const f32 d = fabsf(q.first * LK - (f32)k); if (d < 0.5f) { s += q.second; w++; } } on[k] = w > 0; if (w > 0) c.q[k] = (i32)floor(s / w + 0.5); } for (int k = 0; k <= LK; k++) if (!on[k]) { int b = -1; for (int j = 0; j <= LK; j++) if (on[j] && (b < 0 || abs(j - k) < abs(b - k))) b = j; if (b >= 0) c.q[k] = c.q[b]; } }

}  // namespace

std::string encodePlant(const Foliage& F, const std::vector<Vec4>& limbs, const PlantOpt& o, PlantCost* cost) {
    Plant P; P.exact = F.leaf.size() <= o.exact; const size_t N = F.stem.size(); PlantCost dummy; if (!cost) cost = &dummy;
    // 一、莖：誰長在誰上面
    std::vector<std::vector<Vec3>> S(N); for (size_t i = 0; i < N; i++) S[i] = fewer(F.stem[i].p, mmax(o.tol, F.stem[i].r[0] * 0.5f));
    struct Bin { std::unordered_map<i64, std::vector<std::pair<u32, u32>>> g; static i64 key(int x, int y, int z) { return ((i64)x * 73856093) ^ ((i64)y * 19349663) ^ ((i64)z * 83492791); } }; const f32 CE = 0.05f; Bin bin; auto cell = [&](f32 x) { return (int)floorf(x / CE); };
    for (size_t i = 0; i < N; i++) { auto& p = F.stem[i].p; for (size_t k = 0; k + 1 < p.size(); k++) { const int q = (int)(dist(p[k], p[k + 1]) / (CE * 0.5f)) + 1; i64 last = 0; for (int j = 0; j <= q; j++) { const Vec3 x = p[k] + (p[k + 1] - p[k]) * ((f32)j / (f32)q); const i64 h = Bin::key(cell(x.x), cell(x.y), cell(x.z)); if (j && h == last) continue; bin.g[h].push_back({(u32)i, (u32)k}); last = h; } } }
    auto tOf = [&](size_t i, size_t k, f32 f) { const auto& p = F.stem[i].p; f32 s = 0, all = 0; for (size_t j = 0; j + 1 < p.size(); j++) { const f32 d = dist(p[j], p[j + 1]); all += d; if (j < k) s += d; else if (j == k) s += d * f; } return all > 0 ? s / all : 0; };
    auto nearest = [&](Vec3 p, u32 limb, u32 before, f32& d, f32& t) { i64 at = -1; size_t bk = 0; f32 bf = 0; d = 1e9f; for (int q = 0; q < 27; q++) { auto it = bin.g.find(Bin::key(cell(p.x) + q % 3 - 1, cell(p.y) + q / 3 % 3 - 1, cell(p.z) + q / 9 - 1)); if (it == bin.g.end()) continue; for (auto& e : it->second) { if (e.first >= before || F.stem[e.first].limb != limb) continue; f32 f; const f32 x = segDist(p, F.stem[e.first].p[e.second], F.stem[e.first].p[e.second + 1], f); if (x < d) { d = x; at = e.first; bk = e.second; bf = f; } } } t = at >= 0 ? tOf((size_t)at, bk, bf) : 0; return at; };
    std::vector<i64> par(N, -1); std::vector<f32> pt(N, 0); std::vector<std::vector<u32>> kids(N); std::vector<u32> roots;
    for (u32 i = 0; i < N; i++) { f32 d, t; const i64 a = nearest(F.stem[i].p[0], F.stem[i].limb, i, d, t); if (a >= 0 && d < mmax(0.006f, F.stem[(size_t)a].r[0] * 1.5f)) { par[i] = a; pt[i] = t; kids[(size_t)a].push_back(i); cost->parents++; } else roots.push_back(i); }
    for (auto& k : kids) std::stable_sort(k.begin(), k.end(), [&](u32 a, u32 b) { return pt[a] < pt[b]; }); std::stable_sort(roots.begin(), roots.end(), [&](u32 a, u32 b) { return F.stem[a].limb < F.stem[b].limb; });
    for (size_t a = 0; a < roots.size();) { size_t e = a; while (e < roots.size() && F.stem[roots[e]].limb == F.stem[roots[a]].limb) e++; std::vector<u32> v(roots.begin() + (long)a, roots.begin() + (long)e); byPlace(v, [&](u32 i) { return F.stem[i].p[0]; }); std::copy(v.begin(), v.end(), roots.begin() + (long)a); a = e; }
    P.roots = (u32)roots.size();
    // 二、葉子長在哪一段莖上
    std::map<u32, u32> lid; auto styleOf = [&](const LeafRec& l) { const u32 k = l.shape | (u32)l.flat << 3 | (u32)l.mat << 4 | (l.limb ? 1u : 0u) << 12; auto it = lid.find(k); if (it != lid.end()) return it->second; if (P.ls.size() >= 32) return 31u; LeafSty s; s.shape = l.shape; s.flat = l.flat; s.mat = l.mat; P.ls.push_back(s); return lid[k] = (u32)P.ls.size() - 1; };
    std::vector<std::map<u32, std::vector<std::pair<f32, u32>>>> on(N); std::vector<u32> loose;
    { std::vector<f32> dn(F.leaf.size()), tn(F.leaf.size()); std::vector<i64> an(F.leaf.size()); u32 close = 0; parallelFor(F.leaf.size(), [&](size_t i) { an[i] = nearest(F.leaf[i].p, F.leaf[i].limb, ~0u, dn[i], tn[i]); }, 256); for (f32 d : dn) close += d < 0.008f; const bool off = close * 2 < F.leaf.size();
      for (u32 i = 0; i < F.leaf.size(); i++) { const LeafRec& l = F.leaf[i]; i64 a = an[i]; f32 d = dn[i], t = tn[i]; if (l.stem && F.stem[l.stem - 1].limb == l.limb) { const size_t r = l.stem - 1; f32 rd = 1e9f, rf = 0; size_t rk = 0; for (size_t k = 0; k + 1 < F.stem[r].p.size(); k++) { f32 f; const f32 x = segDist(l.p, F.stem[r].p[k], F.stem[r].p[k + 1], f); if (x < rd) { rd = x; rk = k; rf = f; } } if (off ? rd < 0.08f : (rd < 0.012f && rd <= d + 0.004f)) { a = (i64)r; d = rd; t = tOf(r, rk, rf); } }
          const u32 y = styleOf(l); if (a >= 0 && d < (off ? 0.08f : 0.016f)) { on[(size_t)a][y].push_back({t, i}); cost->on++; } else { loose.push_back(i); cost->free++; } } }
    for (auto& m : on) for (auto& q : m) std::stable_sort(q.second.begin(), q.second.end(), [](auto& a, auto& b) { return a.first < b.first; });
    // 三、照順序一段一段量化；每一節都從「解開之後的位置」瞄準原本的下一點，誤差不會累積
    std::map<std::tuple<u32, u32, u32, f32>, u32> sid; std::vector<Line> G(N); std::vector<u32> order; std::vector<f32> bend[16][2];
    auto stemSty = [&](const StemRec& r) { const auto key = std::make_tuple(r.col, r.aux, (u32)r.side, r.v); auto it = sid.find(key); if (it == sid.end()) { if (P.ss.size() >= 16) return 0u; StemSty y; y.col = r.col; y.aux = r.aux; y.side = r.side; y.v = r.v; P.ss.push_back(y); it = sid.emplace(key, (u32)P.ss.size() - 1).first; } return it->second; };
    if (o.twig && !P.exact) {                                                 // 末梢的彎法能不能重擲：短短的、大致往前長的才行（樹的細枝可以，貼著牆爬的藤不行）
        std::vector<f32> off[16]; for (u32 i = 0; i < N; i++) { const u32 y = stemSty(F.stem[i]); if (!kids[i].empty()) continue; const auto& p = S[i]; const Vec3 d = norm(p[1] - p[0]); f32 L = 0, w = 0; for (size_t k = 1; k < p.size(); k++) { L += dist(p[k], p[k - 1]); w = mmax(w, dist(p[k], p[0] + d * L)); } off[y].push_back(w / mmax(L, 1e-4f)); }
        for (size_t y = 0; y < P.ss.size(); y++) if (off[y].size() > 40) { std::sort(off[y].begin(), off[y].end()); P.ss[y].own = off[y][off[y].size() / 2] < 0.4f; }
    }
    std::vector<u32> todo(roots.rbegin(), roots.rend());
    while (!todo.empty()) {
        const u32 i = todo.back(); todo.pop_back(); order.push_back(i); for (size_t k = kids[i].size(); k-- > 0;) todo.push_back(kids[i][k]);
        const StemRec& r = F.stem[i]; StemQ q; q.style = stemSty(r); q.limb = r.limb; q.nch = (i32)kids[i].size(); const auto& p = S[i]; f32 L = 0; for (size_t k = 1; k < p.size(); k++) L += dist(p[k], p[k - 1]); q.seg = (i32)p.size() - 1; q.len = lenTo(L); q.r0 = radTo(r.r[0]); q.tp = (i32)mclamp(floorf(r.r.back() / mmax(1e-6f, r.r[0]) * 32 + 0.5f), 0.0f, 127.0f);
        const Line* pl = par[i] >= 0 ? &G[(size_t)par[i]] : nullptr; if (pl) q.dt = (i32)floorf(pt[i] * 128 + 0.5f); else { const Vec4 v = r.limb < limbs.size() ? limbs[r.limb] : Vec4(); const Vec3 d = p[0] - Vec3(v.x, v.y, v.z); for (int k = 0; k < 3; k++) q.root[k] = (i32)floorf(d[k] / RQ + 0.5f); }
        const Vec3 a = pl ? pl->ax((f32)q.dt / 128) : UP; Line g; { StemQ one = q; one.seg = 1; g = grow(one, P.ss[q.style], pl, limbs, 0, false); } const Vec3 st = g.p[0]; const f32 h = lenOf(q.len) / (f32)q.seg, dq = stepOf(h);
        { const Vec3 w = norm(p[1] - st); const Axes x = pl ? axes(a) : Axes{Vec3(1, 0, 0), Vec3(0, 0, 1)}; f32 best = -2; const f32 az = atan2f(dot(w, x.s), dot(w, x.u)); q.az = (u32)((i32)floorf(az / TAU * 64 + 0.5f) & 63); const f32 th = acosf(mclamp(dot(w, a), -1.0f, 1.0f)); q.th = (u32)mclamp(floorf(th / PI * 32), 0.0f, 31.0f); (void)best; }
        Vec3 e = firstDir(a, !pl, q.az, q.th), c = st + e * h; const bool own = P.ss[q.style].own && q.nch == 0;
        for (int k = 1; k < q.seg; k++) { const Vec3 w = norm(p[(size_t)k + 1] - c); const Axes x = axes(e); const f32 f = mmax(0.15f, dot(w, e)); if (own) { const Vec3 e0 = norm(p[(size_t)k] - p[(size_t)k - 1]), e1 = norm(p[(size_t)k + 1] - p[(size_t)k]); const Axes y = axes(e0); const f32 g2 = mmax(0.15f, dot(e1, e0)); bend[q.style][0].push_back(dot(e1, y.s) / g2); bend[q.style][1].push_back(dot(e1, y.u) / g2); continue; } const i32 da = (i32)floorf(dot(w, x.s) / f / dq + 0.5f), db = (i32)floorf(dot(w, x.u) / f / dq + 0.5f); q.dir.push_back(da); q.dir.push_back(db); e = turn(e, (f32)da * dq, (f32)db * dq); c += e * h; }
        P.st.push_back(std::move(q)); if (!own) G[i] = grow(P.st.back(), P.ss[P.st.back().style], pl, limbs, 0, false);
    }
    for (size_t y = 0; y < P.ss.size(); y++) for (int k = 0; k < 2; k++) P.ss[y].T[k].fit(bend[y][k], RES[C_SIDE + k]);
    for (size_t n = 0; n < order.size(); n++) if (P.ss[P.st[n].style].own && P.st[n].nch == 0) { const u32 i = order[n]; G[i] = grow(P.st[n], P.ss[P.st[n].style], par[i] >= 0 ? &G[(size_t)par[i]] : nullptr, limbs, (u32)n, true); }
    // 葉子的統計要對著「原本的莖」量（細枝重擲過了），所以另外留一份原本的走線
    std::vector<Line> O(N); for (size_t i = 0; i < N; i++) { O[i].p = S[i]; if (O[i].p.size() < 2) O[i].p.push_back(O[i].p[0] + UP * 1e-3f); O[i].L = 0; for (size_t k = 1; k < O[i].p.size(); k++) O[i].L += dist(O[i].p[k], O[i].p[k - 1]); sides(O[i], {}); }
    // 四、每一種葉子找出它的規律
    std::vector<std::vector<Seen>> of(P.ls.size()); std::vector<std::vector<std::pair<u32, u32>>> runs(P.ls.size());      // runs：of 裡哪一段是同一根莖上的
    for (u32 i : order) for (auto& q : on[i]) { const u32 a = (u32)of[q.first].size(); for (auto& x : q.second) { Seen s; s.rec = x.second; s.t = x.first; s.l = &O[i]; of[q.first].push_back(s); } runs[q.first].push_back({a, (u32)of[q.first].size()}); }
    std::vector<std::vector<Vec3>> wallN(N);                                  // 每段莖每個節點：牆在哪一邊（附近葉子的平均朝向）
    for (u32 i : order) { const Line& l = O[i]; std::vector<Vec3> w(l.p.size()); for (auto& q : on[i]) for (auto& x : q.second) { const LeafRec& r = F.leaf[x.second]; const Vec3 a = l.ax(x.first); Vec3 z = flat(rot(r.q, Vec3(0, 0, 1)), a), d = flat(r.p - l.at(x.first), a); if (len(d) > 0.004f) z = z + norm(d) * 0.7f; const f32 u = x.first * (f32)l.seg(); for (size_t k = 0; k < w.size(); k++) { const f32 g = 1 - fabsf(u - (f32)k) / 2; if (g > 0) w[k] += z * g; } } Vec3 last; for (size_t k = 0; k < w.size(); k++) { const Vec3 a = l.node(k); w[k] = len(w[k]) > 0.05f ? slide(w[k], a) : len2(last) > 0 ? slide(last, a) : axes(a).u; last = w[k]; } wallN[i] = w; }
    std::vector<i32> wantWall(N, 0);
    for (size_t y = 0; y < P.ls.size(); y++) {
        LeafSty& s = P.ls[y]; auto& V = of[y]; if (V.empty()) { std::vector<f32> z[C_N]; u32 zero = 0, n = 0; for (u32 i : loose) if (styleOf(F.leaf[i]) == y) { const LeafRec& l = F.leaf[i]; n++; z[C_ASP].push_back(l.W / l.L); z[C_FOLD].push_back(l.fold); z[C_CURL].push_back(l.curl); z[C_TINT].push_back(l.tint); z[C_RND].push_back(l.rnd); if (l.dry) z[C_DRY].push_back(l.dry); else zero++; } for (int k = 0; k < C_N; k++) s.T[k].fit(z[k], RES[k]); s.zero = zero == n ? 255 : (u32)mmin(254.0f, floorf(255.0f * (f32)zero / (f32)mmax(1u, n) + 0.5f)); s.mode = 2; continue; }
        const size_t step = mmax<size_t>(1, V.size() / 3000);
        for (auto& q : V) { q.a.ax = q.l->ax(q.t); q.a.N = q.l->side(q.t, q.a.ax); q.a.B = cross(q.a.ax, q.a.N); }
        // 往下垂多少：讓「沿著莖傾多少」最整齊的那個值
        f32 bg = 1e9f; for (int g = -8; g <= 48; g += 2) { std::vector<f32> v; for (size_t k = 0; k < V.size(); k += step) { f32 e; outward(V[k].a, rot(F.leaf[V[k].rec].q, UP), (f32)g / 32, e); v.push_back(e); } const f32 m = median(v); for (auto& x : v) x = mmin(fabsf(x - m), 2.0f); f64 a = 0; for (f32 x : v) a += x; if (a < bg * 0.995f) { bg = (f32)a; s.grav = g; } }
        for (auto& q : V) { q.o = outward(q.a, rot(F.leaf[q.rec].q, UP), (f32)s.grav / 32, q.tilt); q.az = atan2f(dot(q.o, q.a.B), dot(q.o, q.a.N)); }
        // 是不是照固定角度繞著莖轉
        f32 Rg = 0; { f64 tot = 0; for (auto& r : runs[y]) if (r.second - r.first >= 3) tot += r.second - r.first; if (tot > 0) for (int d = 0; d < 1024; d += 2) { f64 g = 0, n = 0; for (auto& r : runs[y]) { if (r.second - r.first < 3) continue; if (n > 6000) break; f32 c = 0, z = 0; for (u32 k = r.first; k < r.second; k++) { const f32 a = V[k].az - (f32)d * (TAU / 1024) * (f32)(k - r.first); c += cosf(a); z += sinf(a); } g += sqrtf(c * c + z * z); n += r.second - r.first; } g /= n; if (g > Rg) { Rg = (f32)g; s.delta = d; } } }
        f32 Rw = 0, n2 = 0; for (auto& r : runs[y]) for (u32 k = r.first; k + 1 < r.second; k++) { const Vec3 a = flat(rot(F.leaf[V[k].rec].q, Vec3(0, 0, 1)), V[k].a.ax), b = flat(rot(F.leaf[V[k + 1].rec].q, Vec3(0, 0, 1)), V[k + 1].a.ax); if (len(a) > 0.1f && len(b) > 0.1f) { Rw += dot(norm(a), norm(b)); n2++; } } Rw = n2 > 0 ? Rw / n2 : 0;
        s.mode = Rg > 0.72f ? 0 : Rw > 0.35f && y < 32 ? 1 : 2;
        if (s.mode) { size_t at = 0; for (auto& r : runs[y]) { (void)at; const Line* l = V[r.first].l; const u32 i = (u32)(l - O.data()); if (s.mode == 1) wantWall[i] = 1; for (u32 k = r.first; k < r.second; k++) { Seen& q = V[k]; if (s.mode == 1) { const f32 u = msat(q.t) * (f32)l->seg(); const size_t j = (size_t)mmin((int)u, l->seg() - 1); q.a.N = slide(wallN[i][j] * (1 - (u - (f32)j)) + wallN[i][j + 1] * (u - (f32)j), q.a.ax); } else q.a.N = axes(q.a.ax).u; q.a.B = cross(q.a.ax, q.a.N); q.az = atan2f(dot(q.o, q.a.B), dot(q.o, q.a.N)); } } }
        // 葉面朝哪裡：往上和往外各佔多少
        f32 bf = -1; for (u32 b = 0; b < 2; b++) for (int f = -16; f <= 16; f += 1) { s.base = b; s.phi = f; f32 c = 0, z = 0, n = 0; for (size_t k = 0; k < V.size(); k += step) { const Quat Q = F.leaf[V[k].rec].q; const Vec3 Y = rot(Q, UP), Z = rot(Q, Vec3(0, 0, 1)), z0 = faceBase(s, V[k].a, V[k].o, Y); c += dot(Z, z0); z += dot(Z, cross(Y, z0)); n++; } const f32 g = sqrtf(c * c + z * z) / n; if (g > bf + 0.004f) { bf = g; P.ls[y].T[C_ROLL].q[0] = (i32)b; P.ls[y].T[C_ROLL].q[1] = f; } } s.base = (u32)s.T[C_ROLL].q[0]; s.phi = s.T[C_ROLL].q[1];
        // 大小隨位置怎麼變、和莖長有沒有關係；沿著莖傾多少也一樣
        std::vector<std::pair<f32, f32>> a, b, c; for (auto& q : V) { const f32 L = log2f(mmax(F.leaf[q.rec].L, 1e-5f) / 0.001f); a.push_back({q.t, L * 16}); b.push_back({q.t, (L - log2f(q.l->L)) * 16}); c.push_back({q.t, q.tilt / RES[C_TILT]}); }
        Curve ca, cb; curveFit(ca, a); curveFit(cb, b); f64 ea = 0, eb = 0; for (size_t k = 0; k < V.size(); k++) { ea += sq(a[k].second - ca.at(a[k].first)); eb += sq(b[k].second - cb.at(b[k].first)); } s.byStem = eb < ea * 0.5; s.len = s.byStem ? cb : ca; curveFit(s.tilt, c); if (s.shape == 4) { std::vector<f32> u; for (auto& q : V) { const LeafRec& l = F.leaf[q.rec]; if (l.fold > 3.5f && l.fold < 11.5f) u.push_back(l.L / (l.fold + 0.5f)); } s.unit = mmax(1, (i32)(median(u) * 1e5f + 0.5f)); }
        std::vector<f32> z[C_N]; std::vector<f32> azv; u32 zero = 0;
        for (auto& r : runs[y]) { f32 a0 = 0; if (s.mode == 0) { f32 p = 0, q = 0; for (u32 k = r.first; k < r.second; k++) { const f32 e = V[k].az - (f32)s.delta * (TAU / 1024) * (f32)(k - r.first); p += cosf(e); q += sinf(e); } a0 = floorf(atan2f(q, p) / TAU * 32 + 0.5f) * (TAU / 32); } for (u32 k = r.first; k < r.second; k++) { if (s.mode == 0) V[k].az = mwrapPi(V[k].az - a0 - (f32)s.delta * (TAU / 1024) * (f32)(k - r.first)); azv.push_back(V[k].az); } }
        { std::vector<f32> v = azv; std::sort(v.begin(), v.end()); f32 gap = v[0] + TAU - v.back(), cut = v[0]; if (s.mode) { int h[48] = {}; for (f32 x : v) h[mclamp((int)((x + PI) / TAU * 48), 0, 47)]++; int bi = 0; f32 bs = 1e9f; for (int k = 0; k < 48; k++) { const f32 q = (f32)(h[k] * 2 + h[(k + 1) % 48] + h[(k + 47) % 48]); if (q < bs) { bs = q; bi = k; } } cut = -PI + ((f32)bi + 0.5f) * (TAU / 48); for (auto& q : V) if (q.az < cut) q.az += TAU; } (void)gap; }      // 一圈的骰子從葉子最少的方向剪開
        for (auto& q : V) { const LeafRec& l = F.leaf[q.rec]; const Vec3 Y = rot(l.q, UP), Z = rot(l.q, Vec3(0, 0, 1)), z0 = faceBase(s, q.a, q.o, Y), d = l.p - q.l->at(q.t); const f32 sg = sinf(atan2f(dot(q.o, q.a.B), dot(q.o, q.a.N))) < 0 ? -1.0f : 1.0f;
            z[C_AZ].push_back(q.az); z[C_TILT].push_back(q.tilt - s.tilt.at(q.t) * RES[C_TILT]); z[C_ROLL].push_back(atan2f(dot(Z, cross(Y, z0)), dot(Z, z0))); z[C_OFFN].push_back(dot(d, q.a.N)); z[C_OFFS].push_back(dot(d, q.a.B) * sg); z[C_LEN].push_back(log2f(mmax(l.L, 1e-5f) / 0.001f) - (s.byStem ? log2f(q.l->L) : 0) - s.len.at(q.t) / 16);
            z[C_ASP].push_back(l.W / l.L); z[C_FOLD].push_back(l.shape == 4 ? 0 : l.fold); z[C_CURL].push_back(l.curl); z[C_TINT].push_back(l.tint); z[C_RND].push_back(l.rnd); if (l.dry) z[C_DRY].push_back(l.dry); else zero++; }
        for (u32 i : loose) if (styleOf(F.leaf[i]) == y) { const LeafRec& l = F.leaf[i]; z[C_ASP].push_back(l.W / l.L); z[C_CURL].push_back(l.curl); z[C_TINT].push_back(l.tint); if (l.dry) z[C_DRY].push_back(l.dry); }
        if (median(z[C_OFFN]) < 0.004f && median(z[C_OFFS]) < 0.004f) { z[C_OFFN].assign(1, 0); z[C_OFFS].assign(1, 0); }      // 直接長在莖上的：剩下的只是走線的誤差
        for (int k = 0; k < C_N; k++) s.T[k].fit(z[k], RES[k]); s.zero = zero == V.size() ? 255 : (u32)mmin(254.0f, floorf(255.0f * (f32)zero / (f32)V.size() + 0.5f));
    }
    // 五、每段莖上的葉子寫成代碼
    std::vector<size_t> cur(P.ls.size(), 0);
    for (size_t n = 0; n < order.size(); n++) {
        const u32 i = order[n]; StemQ& s = P.st[n]; if (wantWall[i]) { const Line& l = G[i]; std::vector<i32> w; Vec3 c; const Line& ol = O[i]; for (size_t k = 0; k < l.p.size(); k++) { const Vec3 a = l.node(k); c = k ? slide(c, a) : axes(a).u; const Vec3 t = slide(wallN[i][mmin(k, wallN[i].size() - 1)], ol.node(mmin(k, ol.p.size() - 1))); const Vec3 u = slide(t, a); i32 d = (i32)floorf(atan2f(dot(u, cross(a, c)), dot(u, c)) / TAU * 32 + 0.5f); if (!k) d &= 31; w.push_back(d); const f32 f = (f32)d * (TAU / 32); c = c * cosf(f) + cross(a, c) * sinf(f); } s.wall = w; }
        for (auto& q : on[i]) {
            const LeafSty& L = P.ls[q.first]; size_t& at = cur[q.first]; const auto& v = q.second; if (s.g.size() >= 3) { at += v.size(); continue; } GroupQ g; g.style = q.first; g.n = (i32)v.size(); f32 ml = 0; for (auto& x : v) ml += F.leaf[x.second].L; ml /= (f32)v.size();
            g.ta = (i32)floorf(v[0].first * 128 + 0.5f); g.tb = (i32)floorf(v.back().first * 128 + 0.5f); if (g.n == 1) g.tb = g.ta; f32 worst = 0; for (size_t k = 0; k < v.size(); k++) worst = mmax(worst, fabsf(v[k].first - slotT(g, (int)k)) * O[i].L); g.reg = worst <= (P.exact ? 0.004f : mmax(0.01f, ml * 2.5f)); if (!g.reg) { cost->irregular++; for (auto& x : v) g.ts.push_back((i32)floorf(x.first * 1024 + 0.5f)); }
            if (L.mode == 0) { f32 c = 0, z = 0; for (size_t k = 0; k < v.size(); k++) { const Seen& e = of[q.first][at + k]; const f32 az = atan2f(dot(e.o, e.a.B), dot(e.o, e.a.N)) - (f32)L.delta * (TAU / 1024) * (f32)k; c += cosf(az); z += sinf(az); } g.a0 = (u32)((i32)floorf(atan2f(z, c) / TAU * 32 + 0.5f) & 31); }
            if (P.exact) for (size_t k = 0; k < v.size(); k++) {
                const Seen& e = of[q.first][at + k]; const LeafRec& l = F.leaf[e.rec]; const Vec3 Y = rot(l.q, UP), Z = rot(l.q, Vec3(0, 0, 1)), z0 = faceBase(L, e.a, e.o, Y), d = l.p - e.l->at(e.t); const f32 sg = sinf(atan2f(dot(e.o, e.a.B), dot(e.o, e.a.N))) < 0 ? -1.0f : 1.0f;
                const f32 x[C_N] = {e.az, e.tilt - L.tilt.at(e.t) * RES[C_TILT], atan2f(dot(Z, cross(Y, z0)), dot(Z, z0)), dot(d, e.a.N), dot(d, e.a.B) * sg, log2f(mmax(l.L, 1e-5f) / 0.001f) - (L.byStem ? log2f(e.l->L) : 0) - L.len.at(e.t) / 16, l.W / l.L, l.shape == 4 ? 0 : l.fold, l.curl, (f32)l.tint, (f32)l.rnd, (f32)l.dry};
                for (int c = 0; c < C_N; c++) g.u.push_back(c == C_DRY && !l.dry ? 255 : (u8)mclamp((int)(L.T[c].inv(x[c] / RES[c]) * (f32)(1 << BITS[c])), 0, (1 << BITS[c]) - 1));
            }
            at += v.size(); s.g.push_back(std::move(g));
        }
    }
    // 六、散落的葉子、草葉、苔絨
    byPlace(loose, [&](u32 i) { return F.leaf[i].p; });
    for (u32 i : loose) { const LeafRec& l = F.leaf[i]; LooseQ q; q.style = styleOf(l); const LeafSty& L = P.ls[q.style]; for (int k = 0; k < 3; k++) q.p[k] = (i32)floorf(l.p[k] * 1000 + 0.5f); q.q = quatTo(l.q); q.len = lenTo(l.L); const f32 x[C_N] = {0, 0, 0, 0, 0, 0, l.W / l.L, l.fold, l.curl, (f32)l.tint, (f32)l.rnd, (f32)l.dry}; for (int c = C_ASP; c < C_N; c++) q.u[c] = c == C_DRY && !l.dry ? 255 : (u8)mclamp((int)(L.T[c].inv(x[c] / RES[c]) * (f32)(1 << BITS[c])), 0, (1 << BITS[c]) - 1); P.loose.push_back(q); }
    if (!F.blade.empty()) {
        static const int B[7] = {5, 3, 5, 3, 4, 3, 0}; auto val = [](const BladeRec& b, int k) { switch (k) { case 0: return log2f(b.h * 1000) * 64; case 1: return log2f(b.w * 10000) * 64; case 2: return mwrapPi(b.yaw) * 64; case 3: return b.e0 * 128; case 4: return b.bend * 128; case 5: return (f32)b.tint; default: return (f32)b.rnd; } };
        std::vector<BladeRec> v = F.blade; byPlace(v, [](const BladeRec& b) { return b.p; }); for (int k = 0; k < 7; k++) { std::vector<f32> x; for (auto& b : v) x.push_back(val(b, k)); Table T; T.fit(x, 1); P.bt.push_back(T); }
        for (auto& b : v) { BladeQ q; q.mat = b.mat; for (int k = 0; k < 3; k++) q.p[k] = (i32)floorf(b.p[k] * 1000 + 0.5f); for (int k = 0; k < 7; k++) if (B[k]) q.u[k] = (u8)mclamp((int)(P.bt[(size_t)k].inv(val(b, k)) * (f32)(1 << B[k])), 0, (1 << B[k]) - 1); P.blade.push_back(q); }
    }
    if (!F.fuzz.empty()) {
        P.fuzzMat = F.fuzz[0].mat; std::map<std::tuple<int, int, int>, std::vector<u32>> C; for (u32 i = 0; i < F.fuzz.size(); i++) { const Vec3 p = F.fuzz[i].p / FCELL; C[{(int)floorf(p.x), (int)floorf(p.y), (int)floorf(p.z)}].push_back(i); } std::vector<f32> v[7]; struct Cell { Vec3 at; FuzzQ q; }; std::vector<Cell> cs;
        for (auto& e : C) { Vec3 m, n; for (u32 i : e.second) { m += F.fuzz[i].p; n += F.fuzz[i].n; } const f32 k = 1.0f / (f32)e.second.size(); m = m * k; n = norm(n); Cell c; c.at = m; c.q.c[0] = std::get<0>(e.first); c.q.c[1] = std::get<1>(e.first); c.q.c[2] = std::get<2>(e.first); c.q.n = (i32)e.second.size(); f32 r2 = 0; for (int a = 0; a < 3; a++) c.q.o[a] = (u32)mclamp((int)((m[a] / FCELL - (f32)c.q.c[a]) * 16), 0, 15); const Vec2 o2 = octEnc(n); c.q.nq[0] = (u32)mclamp((int)((o2.x + 1) * 7.5f + 0.5f), 0, 15); c.q.nq[1] = (u32)mclamp((int)((o2.y + 1) * 7.5f + 0.5f), 0, 15);
            for (u32 i : e.second) r2 += len2(flat(F.fuzz[i].p - m, n)) * k; for (u32 i : e.second) { const FuzzRec& z = F.fuzz[i]; const f32 l = len(z.d); v[0].push_back(l * 1e4f); v[1].push_back(z.w * 1e5f); v[2].push_back(dot(z.d, z.n) / mmax(l, 1e-6f) * 256); v[3].push_back(z.c0); v[4].push_back(z.c1[0]); v[5].push_back(z.c1[1]); } if (e.second.size() > 3) v[6].push_back(sqrtf(2 * r2) * 1e4f); cs.push_back(c); }
        byPlace(cs, [](const Cell& c) { return c.at; }); for (int k = 0; k < 7; k++) { Table T; T.fit(v[k], 1); if (k == 6) for (auto& q : T.q) q = T.q[TN / 2]; P.ft.push_back(T); } for (auto& c : cs) P.fuzz.push_back(c.q);
    }
    Enc c; flow(c, P, cost); return c.done();
}
bool decodePlant(const void* d, size_t n, const std::vector<Vec4>& limbs, Foliage& out) { Plant P; Dec c(d, n); out = Foliage(); if (!flow(c, P, nullptr)) return false; unfold(P, limbs, out, nullptr); return sound(out); }

}  // namespace i2m
