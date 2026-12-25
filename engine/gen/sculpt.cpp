#include "sculpt.h"

namespace i2m {

Skin4 topWeights(f32* w, int nb) {
    Skin4 s; for (int k = 0; k < 4; k++) { int best = -1; for (int j = 0; j < nb; j++) if (w[j] > 1e-4f && (best < 0 || w[j] > w[best])) best = j; if (best < 0) { s.j[k] = s.j[0]; s.w[k] = 0; } else { s.j[k] = (u16)best; s.w[k] = w[best]; w[best] = 0; } }
    f32 t = s.w[0] + s.w[1] + s.w[2] + s.w[3]; if (t <= 0) { s.w[0] = 1; t = 1; } for (f32& x : s.w) x /= t; return s;
}
void setWeights(Mesh& m, int nb, const std::function<void(Vec3, f32*)>& fn) {
    m.skin.resize(m.p.size());
    parallelFor((m.p.size() + 255) / 256, [&](size_t b) {
        std::vector<f32> w((size_t)nb);
        for (size_t i = b * 256; i < mmin(m.p.size(), (b + 1) * 256); i++) {
            std::fill(w.begin(), w.end(), 0.0f); fn(m.p[i], w.data());
            m.skin[i] = topWeights(w.data(), nb);
        }
    });
}
void smoothWeights(Mesh& m, int iters) {
    size_t n = m.p.size(); std::vector<u32> off(n + 1, 0); std::vector<std::pair<u32, u32>> e; e.reserve(m.idx.size());
    for (size_t t = 0; t < m.idx.size(); t += 3) for (int k = 0; k < 3; k++) { u32 a = m.idx[t + (size_t)k], b = m.idx[t + (size_t)(k + 1) % 3]; e.push_back({a, b}); }
    for (auto& q : e) off[q.first + 1]++;
    for (size_t i = 0; i < n; i++) off[i + 1] += off[i];
    std::vector<u32> nb(e.size()), at(off.begin(), off.end() - 1);
    for (auto& q : e) nb[at[q.first]++] = q.second;
    for (int it = 0; it < iters; it++) {
        std::vector<Skin4> o(n);
        parallelFor((n + 1023) / 1024, [&](size_t bl) {
            for (size_t i = bl * 1024; i < mmin(n, (bl + 1) * 1024); i++) {
                struct E { u16 j; f32 w; } a[64]; int c = 0;
                auto add = [&](const Skin4& s, f32 k) { for (int q = 0; q < 4; q++) if (s.w[q] > 0) { int f = -1; for (int z = 0; z < c; z++) if (a[z].j == s.j[q]) { f = z; break; } if (f < 0 && c < 64) { f = c++; a[f] = {s.j[q], 0}; } if (f >= 0) a[f].w += s.w[q] * k; } };
                add(m.skin[i], 1); u32 d = off[i + 1] - off[i]; for (u32 q = off[i]; q < off[i + 1]; q++) add(m.skin[nb[q]], 1.0f / d);
                std::sort(a, a + c, [](const E& x, const E& y) { return x.w > y.w; }); Skin4 s; f32 t = 0; for (int q = 0; q < 4; q++) { s.j[q] = q < c ? a[q].j : a[0].j; s.w[q] = q < c ? a[q].w : 0; t += s.w[q]; } for (f32& x : s.w) x /= mmax(t, 1e-9f); o[i] = s;
            }
        });
        m.skin.swap(o);
    }
}
Vec3 sdfGrad(const SdfFn& f, Vec3 p, f32 e) { return Vec3(f(p + Vec3(e, 0, 0)) - f(p - Vec3(e, 0, 0)), f(p + Vec3(0, e, 0)) - f(p - Vec3(0, e, 0)), f(p + Vec3(0, 0, e)) - f(p - Vec3(0, 0, e))) / (2 * e); }
Vec3 toSurface(const SdfFn& f, Vec3 p, f32 off, int it) {
    for (int i = 0; i < it; i++) { f32 d = f(p) - off; if (fabsf(d) < 1e-5f) break; Vec3 g = sdfGrad(f, p); f32 gg = len2(g); if (gg < 1e-6f) break; Vec3 s = g * (-d / gg); f32 l = len(s); if (l > 0.06f) s = s * (0.06f / l); p += s; }
    return p;
}
Mesh strap(const SdfFn& body, const std::vector<Vec3>& in, const StrapOpt& o, std::vector<Vec3>* outPath) {
    Mesh m; if (in.size() < 2) return m;
    std::vector<Vec3> c = in; if (o.snap) for (auto& p : c) p = toSurface(body, p, o.off);
    size_t n0 = c.size(); std::vector<Vec3> d; size_t segs = o.closed ? n0 : n0 - 1;
    for (size_t i = 0; i < segs; i++) {
        auto g = [&](i64 k) { return o.closed ? c[(size_t)((k + (i64)n0) % (i64)n0)] : c[(size_t)mclamp<i64>(k, 0, (i64)n0 - 1)]; };
        Vec3 a = g((i64)i - 1), b = g((i64)i), e = g((i64)i + 1), f = g((i64)i + 2); int k = mmax(1, (int)(len(e - b) / o.step));
        for (int q = 0; q < k; q++) { Vec3 p = catmull(a, b, e, f, (f32)q / k); if (o.snap) p = toSurface(body, p, o.off, 5); d.push_back(p); }
    }
    if (!o.closed) d.push_back(c.back());
    size_t n = d.size(); if (n < 2) return m;
    if (outPath) *outPath = d;
    std::vector<Vec3> N(n), T(n);
    for (size_t i = 0; i < n; i++) { Vec3 a = o.closed ? d[(i + n - 1) % n] : d[i ? i - 1 : 0], b = o.closed ? d[(i + 1) % n] : d[mmin(i + 1, n - 1)]; T[i] = norm(b - a); Vec3 g = norm(sdfGrad(body, d[i], 0.004f)); N[i] = norm(g - T[i] * dot(g, T[i])); }
    for (int it = 0; it < 2; it++) { auto M = N; for (size_t i = 0; i < n; i++) { Vec3 a = o.closed ? M[(i + n - 1) % n] : M[i ? i - 1 : 0], b = o.closed ? M[(i + 1) % n] : M[mmin(i + 1, n - 1)]; Vec3 g = M[i] * 2 + a + b; N[i] = norm(g - T[i] * dot(g, T[i])); } }
    f32 w = o.width * 0.5f, t = o.thick, r = mmin(t * 0.5f, w * o.edge); u32 col = packRgba(o.color), ax0 = packAux(o.mat), ax1 = packAux(o.mat, 0.65f);
    // 截面八點：上面兩點、圓邊、下面
    const Vec2 S[8] = {{-w + r, t}, {w - r, t}, {w, t - r}, {w, r * 0.5f}, {w - r, 0}, {-w + r, 0}, {-w, r * 0.5f}, {-w, t - r}};
    const Vec2 Q[8] = {{-0.35f, 1}, {0.35f, 1}, {1, 0.35f}, {1, -0.2f}, {0.2f, -1}, {-0.2f, -1}, {-1, -0.2f}, {-1, 0.35f}};
    f32 L = 0; u32 b0 = 0;
    for (size_t i = 0; i < n + (o.closed ? 1 : 0); i++) {
        size_t k = i % n; if (i) L += len(d[k] - d[(i - 1) % n]); Vec3 X = norm(cross(T[k], N[k])); u32 b = (u32)m.p.size();
        for (int q = 0; q < 8; q++) m.vert(d[k] + X * S[q].x + N[k] * S[q].y, norm(X * Q[q].x + N[k] * Q[q].y), {L, S[q].x}, col, q == 0 || q == 1 || q == 4 || q == 5 ? ax0 : ax1);
        if (i) for (u32 q = 0; q < 8; q++) { u32 e = (q + 1) % 8; m.quad(b0 + q, b + q, b + e, b0 + e); }
        b0 = b;
    }
    if (!o.closed) for (int e = 0; e < 2; e++) { u32 b = e ? (u32)m.p.size() - 8 : 0; Vec3 nn = e ? T[n - 1] : -T[0]; u32 f = (u32)m.p.size(); for (u32 q = 0; q < 8; q++) m.vert(m.p[b + q], nn, m.uv[b + q], col, ax1); for (u32 q = 1; q + 1 < 8; q++) m.tri(f, f + q, f + q + 1); }
    return m;
}
Mesh patch(const SdfFn& body, int nu, int nv, const std::function<Vec3(f32, f32)>& fn, f32 off, f32 th, u32 mat, Vec3 color, const std::function<f32(f32, f32)>& puff) {
    Mesh m; size_t N = (size_t)(nu + 1) * (size_t)(nv + 1); std::vector<Vec3> a(N), b(N), g(N); std::vector<Vec2> uv(N);
    parallelFor(N, [&](size_t i) {
        f32 u = (f32)(i % (size_t)(nu + 1)) / nu, v = (f32)(i / (size_t)(nu + 1)) / nv; Vec3 p = toSurface(body, fn(u, v), off), n = norm(sdfGrad(body, p, 0.006f)); f32 e = mmin(mmin(u, 1 - u) * nu, mmin(v, 1 - v) * nv); f32 k = e < 0.5f ? 0.25f : e < 1.5f ? 0.85f : 1; f32 q = puff ? puff(u, v) : 0;
        a[i] = p; b[i] = p + n * (th * k + q * mmin(1.0f, e / 3.0f)); g[i] = n;
    });
    for (int j = 0; j <= nv; j++) for (int i = 0; i <= nu; i++) { size_t k = (size_t)j * (size_t)(nu + 1) + (size_t)i; uv[k] = {i ? uv[k - 1].x + len(b[k] - b[k - 1]) : 0, j ? uv[k - (size_t)(nu + 1)].y + len(b[k] - b[k - (size_t)(nu + 1)]) : 0}; }
    u32 col = packRgba(color);
    auto em = [&](const std::vector<Vec3>& P, f32 s) { u32 o = (u32)m.p.size(); for (size_t i = 0; i < N; i++) { size_t x = i % (size_t)(nu + 1), y = i / (size_t)(nu + 1); bool ed = x == 0 || y == 0 || x == (size_t)nu || y == (size_t)nv; m.vert(P[i], g[i] * s, uv[i], col, packAux(mat, ed ? 0.6f : 0)); } return o; };
    u32 o0 = em(b, 1), o1 = em(a, -1); auto V = [&](int i, int j) { return (u32)(j * (nu + 1) + i); };
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { m.quad(o0 + V(i, j), o0 + V(i + 1, j), o0 + V(i + 1, j + 1), o0 + V(i, j + 1)); m.quad(o1 + V(i, j), o1 + V(i, j + 1), o1 + V(i + 1, j + 1), o1 + V(i + 1, j)); }
    auto rim = [&](u32 p, u32 q) { m.quad(o0 + p, o0 + q, o1 + q, o1 + p); };
    for (int i = 0; i < nu; i++) { rim(V(i, 0), V(i + 1, 0)); rim(V(i, nv), V(i + 1, nv)); } for (int j = 0; j < nv; j++) { rim(V(0, j), V(0, j + 1)); rim(V(nu, j), V(nu, j + 1)); }
    // 上表面重算平滑法線
    Mesh t; t.p.assign(b.begin(), b.end()); t.n.assign(N, Vec3()); t.c.assign(N, 0); t.aux.assign(N, 0); t.uv = uv; for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) t.quad(V(i, j), V(i + 1, j), V(i + 1, j + 1), V(i, j + 1)); t.smoothNormals(); for (size_t i = 0; i < N; i++) m.n[i] = dot(t.n[i], g[i]) < 0 ? -t.n[i] : t.n[i];
    return m;
}

}  // namespace i2m
