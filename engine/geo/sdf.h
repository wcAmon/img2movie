// 距離場：石頭、肌肉、臉、馬，都先寫成「空間中一點離表面多遠」，再取出表面變成網格。
// 取表面用 surface nets（每格一個頂點，四邊形為主），頂點沿梯度投影回真正的表面，法線直接取梯度。
#pragma once
#include <mutex>

#include "mesh.h"

namespace i2m {
namespace sd {

inline f32 smin(f32 a, f32 b, f32 k) { if (k <= 0) return mmin(a, b); f32 h = mmax(k - fabsf(a - b), 0.0f) / k; return mmin(a, b) - h * h * k * 0.25f; }   // k：接縫被抹圓的寬度
inline f32 smax(f32 a, f32 b, f32 k) { return -smin(-a, -b, k); }
inline f32 sphere(Vec3 p, Vec3 c, f32 r) { return len(p - c) - r; }
inline f32 box(Vec3 p, Vec3 h, f32 r = 0) { Vec3 q = vabs(p) - h + Vec3(r); return len(vmax(q, Vec3(0))) + mmin(mmax(q.x, mmax(q.y, q.z)), 0.0f) - r; }
inline f32 ell(Vec3 p, Vec3 r) { f32 a = len(p / r), b = len(p / (r * r)); return b < 1e-9f ? -mmin(r.x, mmin(r.y, r.z)) : a * (a - 1) / b; }
inline f32 capsule(Vec3 p, Vec3 a, Vec3 b, f32 r) { Vec3 pa = p - a, ba = b - a; f32 h = msat(dot(pa, ba) / dot(ba, ba)); return len(pa - ba * h) - r; }
inline f32 cone(Vec3 p, Vec3 a, Vec3 b, f32 ra, f32 rb, f32* t = nullptr) { Vec3 pa = p - a, ba = b - a; f32 h = msat(dot(pa, ba) / dot(ba, ba)); if (t) *t = h; return len(pa - ba * h) - mlerp(ra, rb, h); }
inline f32 cyl(Vec3 p, f32 r, f32 hh, f32 rd = 0) { Vec2 d(sqrtf(p.x * p.x + p.z * p.z) - r + rd, fabsf(p.y) - hh + rd); return mmin(mmax(d.x, d.y), 0.0f) + len(Vec2(mmax(d.x, 0.0f), mmax(d.y, 0.0f))) - rd; }
inline f32 torus(Vec3 p, f32 R, f32 r) { Vec2 q(sqrtf(p.x * p.x + p.z * p.z) - R, p.y); return len(q) - r; }

}  // namespace sd

struct SdfOpt {
    f32 h = 0.02f;                       // 格子大小（公尺）
    f32 lip = 1.0f;                      // 場的最大斜率：非等比或加了噪聲的場要寫大一點，才不會漏掉表面
    int project = 3;                     // 投影回表面的次數
    f32 nEps = 0;                        // 取梯度的間距，0＝h/2
};
// F：f32 operator()(Vec3)；負的在裡面
template <class F> Mesh meshSdf(const F& f, const Box3& bb, const SdfOpt& o) {
    const int B = 12;
    const f32 h = o.h;
    Vec3 org = bb.lo - Vec3(h);
    int nb[3]; for (int k = 0; k < 3; k++) nb[k] = (int)ceilf((bb.hi[k] - bb.lo[k] + 2 * h) / (h * B)) + 0;
    for (int k = 0; k < 3; k++) nb[k] = mmax(nb[k], 1);
    size_t N = (size_t)nb[0] * nb[1] * nb[2];
    struct Blk { std::vector<i32> cell; std::vector<Vec3> v; std::vector<u8> sg; u32 base = 0; };
    std::vector<std::unique_ptr<Blk>> blk(N);
    const f32 rad = h * B * 0.5f * 1.7320508f * o.lip + h;
    auto P = [&](int x, int y, int z) { return org + Vec3((f32)x, (f32)y, (f32)z) * h; };
    // 粗篩：大方塊的中心離表面太遠就整塊跳過
    const int C = 4;
    int cb[3]; for (int k = 0; k < 3; k++) cb[k] = (nb[k] + C - 1) / C;
    std::vector<u8> coarse((size_t)cb[0] * cb[1] * cb[2], 1);
    const f32 crad = h * B * C * 0.5f * 1.7320508f * o.lip + h;
    if (N > 64) parallelFor(coarse.size(), [&](size_t i) { int x = (int)(i % (size_t)cb[0]), y = (int)(i / (size_t)cb[0] % (size_t)cb[1]), z = (int)(i / (size_t)cb[0] / (size_t)cb[1]); f32 s = B * (C * 0.5f); coarse[i] = fabsf(f(org + Vec3(x * B * C + s, y * B * C + s, z * B * C + s) * h)) <= crad; }, 8);
    parallelFor(N, [&](size_t bi) {
        int bx = (int)(bi % (size_t)nb[0]), by = (int)(bi / (size_t)nb[0] % (size_t)nb[1]), bz = (int)(bi / (size_t)nb[0] / (size_t)nb[1]);
        if (!coarse[(size_t)(bx / C) + (size_t)cb[0] * ((size_t)(by / C) + (size_t)cb[1] * (size_t)(bz / C))]) return;
        if (fabsf(f(org + Vec3(bx * B + B * 0.5f, by * B + B * 0.5f, bz * B + B * 0.5f) * h)) > rad) return;
        const int S = B + 1;
        f32 val[S * S * S];
        bool neg = false, pos = false;
        for (int z = 0; z < S; z++) for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) { f32 d = f(P(bx * B + x, by * B + y, bz * B + z)); val[x + S * (y + S * z)] = d; (d < 0 ? neg : pos) = true; }
        if (!neg || !pos) return;
        auto b = std::make_unique<Blk>();
        b->cell.assign(B * B * B, -1);
        b->sg.resize(S * S * S);
        for (int i = 0; i < S * S * S; i++) b->sg[(size_t)i] = val[i] < 0;
        for (int z = 0; z < B; z++) for (int y = 0; y < B; y++) for (int x = 0; x < B; x++) {
            f32 c[8]; int m = 0;
            for (int k = 0; k < 8; k++) { c[k] = val[(x + (k & 1)) + S * ((y + ((k >> 1) & 1)) + S * (z + (k >> 2)))]; if (c[k] < 0) m |= 1 << k; }
            if (m == 0 || m == 255) continue;
            Vec3 s; int cnt = 0;
            static const u8 E[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            for (auto& e : E) if (((m >> e[0]) & 1) != ((m >> e[1]) & 1)) {
                f32 t = c[e[0]] / (c[e[0]] - c[e[1]]);
                Vec3 a((f32)(e[0] & 1), (f32)((e[0] >> 1) & 1), (f32)(e[0] >> 2)), d((f32)(e[1] & 1), (f32)((e[1] >> 1) & 1), (f32)(e[1] >> 2));
                s += lerp(a, d, t); cnt++;
            }
            b->cell[(size_t)(x + B * (y + B * z))] = (i32)b->v.size();
            b->v.push_back(P(bx * B + x, by * B + y, bz * B + z) + s * (h / cnt));
        }
        blk[bi] = std::move(b);
    }, 4);
    Mesh m;
    u32 tot = 0;
    for (auto& b : blk) if (b) { b->base = tot; tot += (u32)b->v.size(); }
    m.p.resize(tot); m.n.resize(tot); m.c.assign(tot, 0x00ffffff); m.aux.assign(tot, 0); m.uv.assign(tot, Vec2());
    const f32 e = o.nEps > 0 ? o.nEps : h * 0.5f;
    auto grad = [&](Vec3 p, f32 ee) { return Vec3(f(p + Vec3(ee, 0, 0)) - f(p - Vec3(ee, 0, 0)), f(p + Vec3(0, ee, 0)) - f(p - Vec3(0, ee, 0)), f(p + Vec3(0, 0, ee)) - f(p - Vec3(0, 0, ee))) / (2 * ee); };
    std::vector<std::vector<u32>> qi(N);
    parallelFor(N, [&](size_t bi) {
        if (!blk[bi]) return;
        Blk& b = *blk[bi];
        for (size_t i = 0; i < b.v.size(); i++) {
            Vec3 p = b.v[i], p0 = p;
            for (int k = 0; k < o.project; k++) { f32 d = f(p); Vec3 g = grad(p, h * 0.25f); f32 gg = len2(g); if (gg < 1e-6f) break; Vec3 st = g * (-d / gg); f32 l = len(st); if (l > h * 0.5f) st = st * (h * 0.5f / l); p += st; }
            Vec3 off = p - p0; f32 l = len(off);
            if (l > h * 0.9f) p = p0 + off * (h * 0.9f / l);
            m.p[b.base + i] = p; m.n[b.base + i] = norm(grad(p, e));
        }
        int bx = (int)(bi % (size_t)nb[0]), by = (int)(bi / (size_t)nb[0] % (size_t)nb[1]), bz = (int)(bi / (size_t)nb[0] / (size_t)nb[1]);
        auto cell = [&](int x, int y, int z) -> u32 {
            int X = bx, Y = by, Z = bz;
            if (x < 0) { x += B; X--; } if (y < 0) { y += B; Y--; } if (z < 0) { z += B; Z--; }
            if (X < 0 || Y < 0 || Z < 0) return ~0u;
            auto& q = blk[(size_t)X + (size_t)nb[0] * ((size_t)Y + (size_t)nb[1] * (size_t)Z)];
            if (!q) return ~0u;
            i32 v = q->cell[(size_t)(x + B * (y + B * z))];
            return v < 0 ? ~0u : q->base + (u32)v;
        };
        const int S = B + 1;
        auto& Q = qi[bi];
        for (int z = 0; z < B; z++) for (int y = 0; y < B; y++) for (int x = 0; x < B; x++) {
            u8 s0 = b.sg[(size_t)(x + S * (y + S * z))];
            for (int ax = 0; ax < 3; ax++) {
                int d[3] = {ax == 0, ax == 1, ax == 2};
                u8 s1 = b.sg[(size_t)((x + d[0]) + S * ((y + d[1]) + S * (z + d[2])))];
                if (s0 == s1) continue;
                u32 v[4];
                if (ax == 0) { v[0] = cell(x, y - 1, z - 1); v[1] = cell(x, y, z - 1); v[2] = cell(x, y, z); v[3] = cell(x, y - 1, z); }
                else if (ax == 1) { v[0] = cell(x - 1, y, z - 1); v[1] = cell(x - 1, y, z); v[2] = cell(x, y, z); v[3] = cell(x, y, z - 1); }
                else { v[0] = cell(x - 1, y - 1, z); v[1] = cell(x, y - 1, z); v[2] = cell(x, y, z); v[3] = cell(x - 1, y, z); }
                if (v[0] == ~0u || v[1] == ~0u || v[2] == ~0u || v[3] == ~0u) continue;
                if (!s0) std::swap(v[1], v[3]);
                Q.push_back(v[0]); Q.push_back(v[1]); Q.push_back(v[2]); Q.push_back(v[3]);
            }
        }
    }, 4);
    size_t nq = 0; for (auto& q : qi) nq += q.size() / 4;
    m.idx.reserve(nq * 6);
    for (auto& q : qi) for (size_t i = 0; i < q.size(); i += 4) {
        // 挑比較短的對角線切
        if (len2(m.p[q[i]] - m.p[q[i + 2]]) <= len2(m.p[q[i + 1]] - m.p[q[i + 3]])) { m.tri(q[i], q[i + 1], q[i + 2]); m.tri(q[i], q[i + 2], q[i + 3]); }
        else { m.tri(q[i + 1], q[i + 2], q[i + 3]); m.tri(q[i + 1], q[i + 3], q[i]); }
    }
    return m;
}

// 減面（二次誤差邊收合）。target：目標三角形數；maxErr：最大偏移（公尺）。平的地方會被收掉，稜角與細節留著
void simplify(Mesh& m, size_t target, f32 maxErr);

}  // namespace i2m
