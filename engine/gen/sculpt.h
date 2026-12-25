// 雕塑工具：把身體寫成一堆融在一起的「肌肉」（距離場零件），每個零件記得自己跟著哪根骨頭。
// 取出網格之後，每個頂點的骨頭權重就從「離哪些零件最近」算出來，不需要手畫權重。
#pragma once
#include "model.h"

namespace i2m {

struct Sculpt {
    struct P { u8 type, op; Vec3 a, b, r; Quat q; f32 ra, rb, k; i16 j0, j1; f32 sig; Vec3 bc; f32 br; };
    std::vector<P> v;
    f32 mirror = 1;                                                           // 1：右邊（+X；角色面向 -Z）；-1：左邊。零件座標的 x 會乘上它
    f32 sigma = 0.030f;                                                       // 權重過渡的寬度（公尺）

    P& push(P p) {
        p.a.x *= mirror; p.b.x *= mirror; if (mirror < 0) { p.q.y = -p.q.y; p.q.z = -p.q.z; }
        if (p.type == 0) { p.bc = (p.a + p.b) * 0.5f; p.br = len(p.b - p.a) * 0.5f + mmax(p.ra, p.rb); } else { p.bc = p.a; p.br = p.type == 1 ? mmax(p.r.x, mmax(p.r.y, p.r.z)) : len(p.r); }
        v.push_back(p); return v.back();
    }
    // 圓錐膠囊：從 a（半徑 ra，骨頭 j0）到 b（半徑 rb，骨頭 j1）
    P& cone(Vec3 a, Vec3 b, f32 ra, f32 rb, f32 k, int j0, int j1 = -1) { P p{}; p.type = 0; p.a = a; p.b = b; p.ra = ra; p.rb = rb; p.k = k; p.j0 = (i16)j0; p.j1 = (i16)(j1 < 0 ? j0 : j1); p.sig = sigma; return push(p); }
    P& ell(Vec3 c, Vec3 r, f32 k, int j, Quat q = Quat()) { P p{}; p.type = 1; p.a = p.b = c; p.r = r; p.q = q; p.k = k; p.j0 = p.j1 = (i16)j; p.sig = sigma; return push(p); }
    P& box(Vec3 c, Vec3 h, f32 rd, f32 k, int j, Quat q = Quat()) { P p{}; p.type = 2; p.a = p.b = c; p.r = h; p.ra = rd; p.q = q; p.k = k; p.j0 = p.j1 = (i16)j; p.sig = sigma; return push(p); }
    void cut() { v.back().op = 1; }                                           // 把剛剛加的那個改成「挖掉」

    static f32 one(const P& p, Vec3 x, f32* t = nullptr) {
        if (p.type == 0) return sd::cone(x, p.a, p.b, p.ra, p.rb, t);
        Vec3 l = rot(conj(p.q), x - p.a); if (t) *t = 0;
        return p.type == 1 ? sd::ell(l, p.r) : sd::box(l, p.r, p.ra);
    }
    f32 eval(Vec3 x, f32 d = 1e9f) const {
        for (auto& p : v) {
            f32 lb = len(x - p.bc) - p.br;
            if (p.op == 0) { if (lb > d + p.k) continue; d = sd::smin(d, one(p, x), p.k); }
            else { if (lb > p.k - d) continue; d = sd::smax(d, -one(p, x), p.k); }
        }
        return d;
    }
    // 權重：每根骨頭取「最近的零件」的 exp(-距離差/σ)。extra 可以加進自己的零件（軀幹、脖子的放樣）
    struct E { f32 d; int j0, j1; f32 t, sig; };
    void collect(Vec3 x, std::vector<E>& e) const { for (auto& p : v) if (!p.op && p.j0 >= 0) { f32 t; f32 d = one(p, x, &t); e.push_back({d, p.j0, p.j1, t, p.sig}); } }
    static void blend(const std::vector<E>& e, f32* w) { f32 dm = 1e9f; for (auto& q : e) dm = mmin(dm, q.d); for (auto& q : e) { f32 k = expf(-mmin(60.0f, (q.d - dm) / q.sig)); w[q.j0] += k * (1 - q.t); w[q.j1] += k * q.t; } }
    void weights(Vec3 x, f32* w) const { thread_local std::vector<E> e; e.clear(); collect(x, e); blend(e, w); }
};
// 沿一條軸變化的截面：上下左右各自的半徑，指數控制方圓
struct Loft {
    struct S { f32 t, top, bot, w, nu, nl; };                                 // t 位置；top／bot 上下緣；w 半寬；nu、nl 上下半部的指數（2 橢圓、>2 偏方、<2 偏尖）
    std::vector<S> s;
    S at(f32 t) const {
        size_t n = s.size(); if (t <= s[0].t) return s[0]; if (t >= s[n - 1].t) return s[n - 1];
        size_t i = 1; while (t > s[i].t) i++; const S &a = s[i ? i - 1 : 0], &b = s[i], &p = s[i > 1 ? i - 2 : 0], &q = s[mmin(i + 1, n - 1)]; f32 u = (t - a.t) / (b.t - a.t); S r; r.t = t;
        auto c = [&](f32 S::*m) { f32 d0 = i > 1 ? (b.*m - p.*m) / (b.t - p.t) : (b.*m - a.*m) / (b.t - a.t), d1 = i + 1 < n ? (q.*m - a.*m) / (q.t - a.t) : (b.*m - a.*m) / (b.t - a.t), h = b.t - a.t, u2 = u * u, u3 = u2 * u; return a.*m * (2 * u3 - 3 * u2 + 1) + d0 * h * (u3 - 2 * u2 + u) + b.*m * (3 * u2 - 2 * u3) + d1 * h * (u3 - u2); };
        r.top = c(&S::top); r.bot = c(&S::bot); r.w = c(&S::w); r.nu = c(&S::nu); r.nl = c(&S::nl); return r;
    }
    f32 dist(f32 t, f32 v, f32 x) const {                                     // t 沿軸、v 上下、x 左右
        S q = at(t); f32 yc = mlerp(q.bot, q.top, 0.52f), h = v > yc ? q.top - yc : yc - q.bot, n = v > yc ? q.nu : q.nl, a = fabsf(x) / mmax(q.w, 1e-4f), b = fabsf(v - yc) / mmax(h, 1e-4f), r = powf(powf(a, n) + powf(b, n), 1 / n), R = sqrtf(x * x + (v - yc) * (v - yc));
        f32 d = r > 0.05f ? R * (1 - 1 / r) : -mmin(q.w, h); f32 e = mmax(s[0].t - t, t - s.back().t);
        return e > 0 ? (d > 0 ? sqrtf(d * d + e * e) : e) : d;
    }
};
Skin4 topWeights(f32* w, int nb);                                           // 留最大的四個、加起來是 1（會清掉 w 裡用過的）
void setWeights(Mesh& m, int nb, const std::function<void(Vec3, f32*)>& fn);  // 每個頂點留最大的四個
void smoothWeights(Mesh& m, int iters);                                       // 沿著邊抹平權重

typedef std::function<f32(Vec3)> SdfFn;
Vec3 sdfGrad(const SdfFn& f, Vec3 p, f32 e = 0.002f);
Vec3 toSurface(const SdfFn& f, Vec3 p, f32 off = 0, int it = 8);              // 沿梯度走到距離＝off 的地方
struct StrapOpt { f32 width = 0.025f, thick = 0.004f, off = 0.002f; f32 step = 0.012f; bool closed = false; Vec3 color{1, 1, 1}; u32 mat = 0; bool snap = true; f32 edge = 0.25f; };
// 皮帶：控制點之間沿表面走（snap），有厚度與圓邊；uv＝（沿長度, 橫向）公尺
Mesh strap(const SdfFn& body, const std::vector<Vec3>& pts, const StrapOpt& o, std::vector<Vec3>* outPath = nullptr);
// 貼在表面上的一片：fn(u,v) 給大概的位置，投影到表面再加厚度；邊緣向內捲。u,v ∈ [0,1]
Mesh patch(const SdfFn& body, int nu, int nv, const std::function<Vec3(f32, f32)>& fn, f32 off, f32 thick, u32 mat, Vec3 color, const std::function<f32(f32, f32)>& puff = nullptr);

}  // namespace i2m
