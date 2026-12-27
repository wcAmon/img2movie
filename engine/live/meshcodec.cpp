#include "meshcodec.h"

namespace i2m {
GeoCost gGeoCost;
namespace {

struct Gate { u32 a, b, o; i32 nOut, nIn; bool live; };                       // 還沒接上的邊：隔壁的三角形會是 (a, b, c)；o＝已知那一側的頂點
struct Models {
    Bit more, isNew[9][9], isL[9][9], isR[9][9], isE[4], old[3];
    Num first[3], ref, pos[3][4][10], nrm[2][5]; std::vector<Num> at;
};
struct Adj {                                                                  // 編碼端：有向邊 → 三角形
    std::unordered_map<u64, std::vector<u32>> m; std::vector<u8> done;
    static u64 key(u32 a, u32 b) { return (u64)a << 32 | b; }
};
// 猜下一個頂點用到浮點數，打包（原生程式）和解開（瀏覽器）一定要算出一模一樣的數，差最後一位後面就全部錯位。
// 所以這個檔案關掉「乘加合併」（CMakeLists.txt 的 -ffp-contract=off），而且同時有乘和加的運算用自己這一份，不和別的檔案共用
f32 dotX(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 crossX(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 unitX(Vec3 a) { const f32 l = sqrtf(dotX(a, a)); if (!(l > 1e-12f)) return Vec3(0, 1, 0); const f32 s = 1.0f / l; return {a.x * s, a.y * s, a.z * s}; }
Vec3 octX(f32 x, f32 y) { Vec3 v(x, y, 1 - fabsf(x) - fabsf(y)); if (v.z < 0) { const f32 ox = v.x; v.x = (1 - fabsf(v.y)) * (ox >= 0 ? 1.0f : -1.0f); v.y = (1 - fabsf(ox)) * (v.y >= 0 ? 1.0f : -1.0f); } return unitX(v); }
inline int angleClass(const i32* p, u32 at, u32 b, u32 x) {                    // at 這個角有多寬（用整數算，兩邊才會一樣）：0 很窄 … 6 快要攤平
    const i64 ux = p[b * 3] - p[at * 3], uy = p[b * 3 + 1] - p[at * 3 + 1], uz = p[b * 3 + 2] - p[at * 3 + 2], vx = p[x * 3] - p[at * 3], vy = p[x * 3 + 1] - p[at * 3 + 1], vz = p[x * 3 + 2] - p[at * 3 + 2];
    const f64 d = (f64)(ux * vx + uy * vy + uz * vz), l = (f64)(ux * ux + uy * uy + uz * uz) * (f64)(vx * vx + vy * vy + vz * vz), q = d * d * (d < 0 ? -1 : 1);
    return q > 0.75 * l ? 0 : q > 0.41 * l ? 1 : q > 0.117 * l ? 2 : q > 0 ? 3 : q > -0.117 * l ? 4 : q > -0.41 * l ? 5 : q > -0.75 * l ? 6 : 7;
}

constexpr i64 FAR = 1 << 27;                                                  // 位置最多離原點幾步
constexpr u32 NV_MOST = 1 << 20, NT_MOST = 1 << 21; constexpr u64 STEPS_MOST = 1 << 26;      // 一塊最多幾個頂點、幾個三角形（真的場景最大的一塊是八萬七千、十七萬）；找缺口總共走幾步（每個三角形都碰同一個頂點的話，步數是個數的平方）
#ifdef FUZZ_MAIN
constexpr bool CHECK = false;                                                 // 亂數測試（tools/fuzz.sh）：不看檢查碼，改壞的資料才走得到後面
#else
constexpr bool CHECK = true;
#endif
template <class C> bool geoIO(C& c, GeoQ& g, std::vector<u32>* order, u32 nv, u32 nt) {
    Models* M = new Models; std::unique_ptr<Models> hold(M); M->at.resize((size_t)g.chans * 3);
    GeoQ src; Adj A; std::vector<u32> ren; size_t scan = 0; f64 t0 = 0;
    auto bytes = [&]() -> f64 { if constexpr (C::W) return (f64)(c.out.size() + c.pend) + (32 - __builtin_clz(c.range | 1)) * -0.125; else return 0; };
    if constexpr (C::W) { src = std::move(g); g.x.clear(); g.n.clear(); g.at.clear(); g.idx.clear(); A.done.assign(nt, 0); ren.assign(nv, ~0u); A.m.reserve(nt * 3); for (u32 t = 0; t < nt; t++) for (int k = 0; k < 3; k++) A.m[Adj::key(src.idx[t * 3 + (u32)k], src.idx[t * 3 + (u32)(k + 1) % 3])].push_back(t); if (order) order->clear(); }
    g.x.reserve(nv * 3); g.n.reserve(nv * 2); g.at.reserve(nv * (size_t)g.chans); g.idx.reserve(nt * 3);
    std::vector<Gate> G; std::vector<i32> hOut(nv, -1), hIn(nv, -1); std::vector<u32> stack; const int NM = (1 << (g.nbits - 1)) - 1, K = g.chans; u32 have = 0; u64 steps = 0; bool wild = false;      // wild：位置跑到幾十公里外，這包資料壞了（擋在這裡，後面的整數運算就不會溢位）
    auto vecN = [&](u32 v) { return octX((f32)g.n[v * 2] / NM, (f32)g.n[v * 2 + 1] / NM); };
    // 新頂點：s＝原本的編號（只有編碼端知道）；a、b、o＝已知的鄰居（~0：沒有），pred＝猜的位置
    auto attrs = [&](u32 s, u32 a, u32 b, const i32* pred, int nctx, int len) {
        const u32 v = have++; if constexpr (C::W) { ren[s] = v; if (order) order->push_back(s); } (void)s;
        for (int k = 0; k < 3; k++) { i32 r = 0; if constexpr (C::W) r = src.x[s * 3 + (u32)k] - pred[k]; r = (a == ~0u ? M->first[k] : M->pos[k][(nctx >> (k * 2)) & 3][len]).io(c, r); const i64 x = (i64)pred[k] + r; wild |= x > FAR || x < -FAR; g.x.push_back(wild ? 0 : (i32)x); }
        if constexpr (C::W) { const f64 t = bytes(); gGeoCost.pos += t - t0; t0 = t; }
        Vec3 pn(0, 1, 0); int cur = 4;
        if (a != ~0u) { const i32 *pa = &g.x[a * 3], *pb = &g.x[b * 3], *pc = &g.x[v * 3]; const Vec3 e1((f32)(pb[0] - pa[0]), (f32)(pb[1] - pa[1]), (f32)(pb[2] - pa[2])), e2((f32)(pc[0] - pa[0]), (f32)(pc[1] - pa[1]), (f32)(pc[2] - pa[2])); const Vec3 na = vecN(a), nb = vecN(b), f = unitX(crossX(e1, e2)); pn = unitX(na + nb + f); const f32 d = dotX(f, unitX(na + nb)); cur = d > 0.985f ? 0 : d > 0.92f ? 1 : d > 0.7f ? 2 : 3; }
        const Vec2 pe = octEnc(pn);
        for (int k = 0; k < 2; k++) { const i32 q = (i32)floorf((k ? pe.y : pe.x) * NM + 0.5f), span = 2 * NM + 1; i32 r = 0; if constexpr (C::W) { r = src.n[s * 2 + (u32)k] - q; if (r > NM) r -= span; if (r < -NM) r += span; } r = M->nrm[k][cur].io(c, r) + q; if (r > NM) r -= span; if (r < -NM) r += span; g.n.push_back((i8)r); }
        if constexpr (C::W) { const f64 t = bytes(); gGeoCost.nrm += t - t0; t0 = t; }
        for (int k = 0; k < K; k++) { i32 q = 0, l = 0; if (a != ~0u) { const i32 qa = g.at[a * (u32)K + (u32)k], qb = g.at[b * (u32)K + (u32)k], w = qa > qb ? qa - qb : qb - qa; q = (qa + qb + 1) >> 1; l = w == 0 ? 0 : w < 4 ? 1 : 2; } i32 r = 0; if constexpr (C::W) r = src.at[s * (u32)K + (u32)k] - q; g.at.push_back((u8)(q + M->at[(size_t)(k * 3 + l)].io(c, r))); }
        if constexpr (C::W) { const f64 t = bytes(); gGeoCost.at += t - t0; t0 = t; }
        return v;
    };
    auto open = [&](u32 a, u32 b, u32 o) { G.push_back({a, b, o, hOut[a], hIn[b], true}); hOut[a] = hIn[b] = (i32)G.size() - 1; stack.push_back((u32)G.size() - 1); };
    auto outOf = [&](u32 v) { i32& h = hOut[v]; while (h >= 0 && !G[(size_t)h].live) h = G[(size_t)h].nOut; return h; };      // 每一格只會跳過一次，不必算步數
    auto into = [&](u32 v) { i32& h = hIn[v]; while (h >= 0 && !G[(size_t)h].live) h = G[(size_t)h].nIn; return h; };
    auto edge = [&](u32 u, u32 v, u32 o) { for (i32 h = outOf(u); h >= 0; h = G[(size_t)h].nOut, steps++) if (G[(size_t)h].live && G[(size_t)h].b == v) { G[(size_t)h].live = false; return; } open(v, u, o); };      // 新三角形的一條邊：剛好接上等著的就收掉，不然變成新的缺口
    auto oldRef = [&](u32 s) { i32 r = 0; if constexpr (C::W) r = (i32)(have - 1 - ren[s]); (void)s; r = M->ref.io(c, r); const u32 v = have - 1 - (u32)r; return v < have ? v : 0u; };
    if constexpr (C::W) t0 = bytes();
    while (g.idx.size() < (size_t)nt * 3) {
        if (!C::W && (steps > STEPS_MOST || c.dry())) return false;
        // 一塊新的：三個頂點直接寫
        u32 tri[3] = {0, 0, 0}, vs[3];
        if constexpr (C::W) { while (scan < nt && A.done[scan]) scan++; for (int k = 0; k < 3; k++) tri[k] = src.idx[scan * 3 + (size_t)k]; A.done[scan] = 1; }
        for (int k = 0; k < 3; k++) {
            u32 was = 0; if constexpr (C::W) was = ren[tri[k]] != ~0u; was = c.bit(M->old[k], was);
            if (was) { if (!have) return false; vs[k] = oldRef(tri[k]); } else { if (have >= nv) return false; const i32 zero[3] = {0, 0, 0}; vs[k] = attrs(tri[k], ~0u, ~0u, have ? &g.x[(have - 1) * 3] : zero, 0, 0); if (wild) return false; }
        }
        for (u32 v : vs) g.idx.push_back(v);
        edge(vs[2], vs[0], vs[1]); edge(vs[1], vs[2], vs[0]); edge(vs[0], vs[1], vs[2]);
        while (!stack.empty()) {
            if (!C::W && (steps > STEPS_MOST || c.dry())) return false; const u32 gi = stack.back(); stack.pop_back(); if (!G[gi].live) continue; const Gate q = G[gi]; G[gi].live = false;
            const i32 li = into(q.a), ri = outOf(q.b); const u32 L = li >= 0 ? G[(size_t)li].a : ~0u, R = ri >= 0 ? G[(size_t)ri].b : ~0u; const i32* P = g.x.data();
            const int cl = L == ~0u ? 8 : angleClass(P, q.a, q.b, L), cr = R == ~0u ? 8 : angleClass(P, q.b, q.a, R);
            u32 s = ~0u, t = ~0u;
            if constexpr (C::W) { const u32 oa = (*order)[q.a], ob = (*order)[q.b]; auto f = A.m.find(Adj::key(oa, ob)); if (f != A.m.end()) for (u32 k : f->second) if (!A.done[k]) { t = k; break; } if (t != ~0u) { A.done[t] = 1; for (int k = 0; k < 3; k++) { const u32 w = src.idx[t * 3 + (u32)k]; if (w != oa && w != ob) s = w; } } }
            u32 v; const bool isNew = s != ~0u && ren.size() && ren[s] == ~0u;
            if (c.bit(M->isNew[cl][cr], isNew)) {
                if (have >= nv) return false;
                // 猜位置：平行四邊形；左右兩邊的缺口剛好夠放一個頂點時，也參考那邊
                i32 pred[3]; const i32 *pa = &P[q.a * 3], *pb = &P[q.b * 3], *po = &P[q.o * 3], *pl = cl < 8 ? &P[L * 3] : nullptr, *pr = cr < 8 ? &P[R * 3] : nullptr; int wl = pl && cl >= 4 ? 1 : 0, wr = pr && cr >= 4 ? 1 : 0;
                for (int k = 0; k < 3; k++) { i32 sum = 2 * (pa[k] + pb[k] - po[k]), w = 2; if (wl) { sum += pl[k] + pb[k] - pa[k]; w++; } if (wr) { sum += pr[k] + pa[k] - pb[k]; w++; } pred[k] = sum >= 0 ? (sum + w / 2) / w : -((-sum + w / 2) / w); }
                // 這附近的表面朝哪：垂直表面的方向幾乎猜得中、沿著表面的方向猜不準，分開學；邊長也分開學
                const i64 e1x = pb[0] - pa[0], e1y = pb[1] - pa[1], e1z = pb[2] - pa[2], e2x = po[0] - pa[0], e2y = po[1] - pa[1], e2z = po[2] - pa[2]; const f64 nx = (f64)(e1y * e2z - e1z * e2y), ny = (f64)(e1z * e2x - e1x * e2z), nz = (f64)(e1x * e2y - e1y * e2x), nn = nx * nx + ny * ny + nz * nz;
                auto lv = [&](f64 a) { a = a * a; return a > 0.90 * nn ? 3 : a > 0.5 * nn ? 2 : a > 0.08 * nn ? 1 : 0; }; const int ctx = lv(nx) | lv(ny) << 2 | lv(nz) << 4;
                const u64 l2 = (u64)(e1x * e1x + e1y * e1y + e1z * e1z + e2x * e2x + e2y * e2y + e2z * e2z) | 1; const int len = mclamp((63 - __builtin_clzll(l2)) / 2 - 1, 0, 9);
                if constexpr (C::W) { const f64 tt = bytes(); gGeoCost.conn += tt - t0; t0 = tt; }
                v = attrs(s, q.a, q.b, pred, ctx, len); if (wild) return false;
            } else {
                if (L != ~0u && c.bit(M->isL[cl][cr], s != ~0u && ren.size() && ren[s] == L)) v = L;
                else if (R != ~0u && c.bit(M->isR[cl][cr], s != ~0u && ren.size() && ren[s] == R)) v = R;
                else if (c.bit(M->isE[(L != ~0u) + 2 * (R != ~0u)], s == ~0u)) { continue; }      // 到邊了
                else { v = oldRef(s); if constexpr (C::W) gGeoCost.split++; }
            }
            if (g.idx.size() >= (size_t)nt * 3) return false;
            g.idx.push_back(q.a); g.idx.push_back(q.b); g.idx.push_back(v);
            edge(q.b, v, q.a); edge(v, q.a, q.b);
        }
        if constexpr (C::W) { const f64 t = bytes(); gGeoCost.conn += t - t0; t0 = t; }
    }
    return have == nv;
}
inline u32 checkOf(const GeoQ& g) { u32 h = 0; for (i32 v : g.x) h = hash32(h ^ (u32)v); for (i8 v : g.n) h = hash32(h ^ (u32)(u8)v); for (u8 v : g.at) h = hash32(h ^ v); for (u32 v : g.idx) h = hash32(h ^ v); return h; }
struct Head { f32 org[3], step; u32 nv, nt; u8 nbits, chans, ver, pad; u32 check; };
}  // namespace

std::string encodeGeo(GeoQ g, std::vector<u32>* order) {
    std::vector<u32> tmp; if (!order) order = &tmp;
    { size_t n = 0; for (size_t i = 0; i < g.idx.size(); i += 3) { const u32 a = g.idx[i], b = g.idx[i + 1], c = g.idx[i + 2]; if (a == b || b == c || a == c) continue; g.idx[n++] = a; g.idx[n++] = b; g.idx[n++] = c; } g.idx.resize(n); }      // 兩個角是同一點的三角形沒有面積，往外長的走法也走不過去
    // 沒用到的頂點先丟掉（解碼端只看得到三角形用到的）
    std::vector<u32> map(g.verts(), ~0u), back; for (u32& i : g.idx) { if (map[i] == ~0u) { map[i] = (u32)back.size(); back.push_back(i); } i = map[i]; }
    if (back.size() != g.verts()) { GeoQ o = g; o.x.clear(); o.n.clear(); o.at.clear(); for (u32 v : back) { for (u32 k = 0; k < 3; k++) o.x.push_back(g.x[v * 3 + k]); for (u32 k = 0; k < 2; k++) o.n.push_back(g.n[v * 2 + k]); for (u32 k = 0; k < (u32)g.chans; k++) o.at.push_back(g.at[v * (u32)g.chans + k]); } g = std::move(o); } else { GeoQ o = g; for (size_t i = 0; i < back.size(); i++) { const u32 v = back[i]; for (u32 k = 0; k < 3; k++) o.x[i * 3 + k] = g.x[v * 3 + k]; for (u32 k = 0; k < 2; k++) o.n[i * 2 + k] = g.n[v * 2 + k]; for (u32 k = 0; k < (u32)g.chans; k++) o.at[i * (u32)g.chans + k] = g.at[v * (u32)g.chans + k]; } g = std::move(o); }
    Head h{{g.org.x, g.org.y, g.org.z}, g.step, (u32)g.verts(), (u32)g.tris(), (u8)g.nbits, (u8)g.chans, 1, 0, 0};
    Enc e; geoIO(e, g, order, h.nv, h.nt); h.check = checkOf(g); for (u32& v : *order) v = back[v];
    std::string s((const char*)&h, sizeof h); return s + e.done();
}
bool decodeGeo(const void* data, size_t n, GeoQ& g) {
    Head h; if (n < sizeof h) return false; memcpy(&h, data, sizeof h);
    if (h.ver != 1 || h.nbits < 4 || h.nbits > 8 || h.chans > 32 || h.nv > NV_MOST || h.nt > NT_MOST || !(h.step > 0 && h.step <= 1) || !sane(h.org[0]) || !sane(h.org[1]) || !sane(h.org[2])) return false;
    g = GeoQ(); g.org = Vec3(h.org[0], h.org[1], h.org[2]); g.step = h.step; g.nbits = h.nbits; g.chans = h.chans;
    Dec d((const u8*)data + sizeof h, n - sizeof h); if (!geoIO(d, g, nullptr, h.nv, h.nt) || (CHECK && checkOf(g) != h.check)) return false; i64 far = 0; for (i32 v : g.x) far = mmax(far, (i64)(v < 0 ? -v : v)); return (f32)far * h.step <= 1e5f;
}

}  // namespace i2m
