#include "ground.h"

namespace i2m {

void Polyline::build(const std::vector<Vec3>& c) {
    p.clear(); s.clear();
    if (c.size() < 2) return;
    int n = (int)(c.size() - 1) * 24;
    for (int i = 0; i <= n; i++) p.push_back(sampleCurve(c, (f32)i / n));
    s.push_back(0);
    for (size_t i = 1; i < p.size(); i++) s.push_back(s.back() + len(xz(p[i] - p[i - 1])));
}
Vec3 Polyline::at(f32 d) const {
    if (p.size() < 2) return Vec3();
    if (d <= 0) return p[0] + dir(0) * d;
    if (d >= s.back()) return p.back() + dir(s.back()) * (d - s.back());
    size_t i = (size_t)(std::upper_bound(s.begin(), s.end(), d) - s.begin());
    return lerp(p[i - 1], p[i], (d - s[i - 1]) / mmax(1e-6f, s[i] - s[i - 1]));
}
Vec3 Polyline::dir(f32 d) const {
    if (p.size() < 2) return Vec3(0, 0, -1);
    d = mclamp(d, 0.0f, s.back());
    auto seg = [&](f32 x) { size_t i = mclamp((size_t)(std::upper_bound(s.begin(), s.end(), x) - s.begin()), (size_t)1, p.size() - 1); return norm(xz(p[i] - p[i - 1])); };
    f32 e = 0.25f;                                                            // 前後各看 25 公分，方向才不會一格一格跳
    return norm(seg(mmax(0.0f, d - e)) + seg(d) * 2 + seg(mmin(s.back(), d + e)));
}
f32 Polyline::dist(Vec3 q, f32* along) const {
    f32 b = 1e9f;
    for (size_t i = 1; i < p.size(); i++) {
        Vec3 a = xz(p[i - 1]), d = xz(p[i]) - a; f32 t = msat(dot(xz(q) - a, d) / mmax(1e-9f, len2(d))), l = len(xz(q) - a - d * t);
        if (l < b) { b = l; if (along) *along = mlerp(s[i - 1], s[i], t); }
    }
    return b;
}
void Ground::parse(const Json& j, GenCtx& c) {
    size = j.f("size", size); cell = j.f("cell", cell); inner = j.f("inner", inner); base = j.f("base", base); noiseH = j.f("noise", noiseH); noiseS = j.f("noiseScale", noiseS); seed = (u32)j.i("seed", 1);
    hillStart = j.f("hillStart", hillStart); hillH = j.f("hillHeight", hillH); material = j.str("material", material); pave = j.f("pave", pave);
    for (auto& b : j["bumps"].a) bumps.push_back({b.vec3("at", Vec3()), b.f("radius", 2), b.f("height", 0.2f)});
    for (auto& b : j["flats"].a) { Vec3 p = b.vec3("at", Vec3()); f32 r = b.f("radius", 2); flats.push_back({p.x, p.z, r, p.y, b.f("blend", r * 0.35f + 0.3f)}); }
    for (auto& r : j["roads"].a) {
        Road q; q.name = r.str("path", ""); q.width = r.f("width", 1.8f); q.blend = r.f("blend", 0.8f); q.sink = r.f("sink", 0);
        auto it = c.paths.find(q.name);
        if (it == c.paths.end()) { c.error("ground.roads", "沒有叫「" + q.name + "」的路線（寫在 paths 裡）"); continue; }
        q.line.build(it->second); roads.push_back(q);
    }
}
f32 Ground::roadDist(f32 x, f32 z) const { f32 b = 1e9f; for (auto& r : roads) b = mmin(b, r.line.dist(Vec3(x, 0, z)) - r.width / 2); return b; }
f32 Ground::height(f32 x, f32 z) const {
    f32 h = base;
    for (auto& b : bumps) h += b.h * expf(-(sq(x - b.at.x) + sq(z - b.at.z)) / sq(b.r));
    f32 n = noiseH * (fbm(Vec3(x / noiseS, 0.5f, z / noiseS), 4, seed) + 0.35f * gnoise(Vec3(x * 2.1f, 3.5f, z * 2.1f), seed + 7));
    f32 r = sqrtf(x * x + z * z);
    if (hillH != 0 && r > hillStart) h += hillH * msmooth(hillStart, hillStart * 2.0f, r) * (0.7f + 0.6f * fbm(Vec3(x / 14, 9.5f, z / 14), 3, seed + 3));
    if (!roads.empty()) { f32 d = 1e9f, bl = 1, sk = 0; for (auto& q : roads) { f32 e = q.line.dist(Vec3(x, 0, z)) - q.width / 2; if (e < d) { d = e; bl = q.blend; sk = q.sink; } } f32 k = msmooth(0, bl, d); n *= mlerp(0.25f, 1.0f, k); h -= sk * (1 - k); }
    h += n;
    for (auto& f : flats) { f32 d = sqrtf(sq(x - f.x) + sq(z - f.z)); h = mlerp(f.h + 0.3f * n, h, msmooth(f.r, f.r + f.blend, d)); }
    return h;
}
f32 Ground::walk(f32 x, f32 z) const { f32 h = height(x, z); return pave > 0 ? h + pave * (1 - msmooth(-0.15f, 0.1f, roadDist(x, z))) : h; }
Vec3 Ground::normal(f32 x, f32 z) const { const f32 e = 0.05f; return norm(Vec3(height(x - e, z) - height(x + e, z), 2 * e, height(x, z - e) - height(x, z + e))); }
void Ground::mesh(GenCtx& c, Model& m) const {
    u32 sl = c.slot(m, material, "ground");
    // 中間密、外圍疏的格線
    std::vector<f32> g;
    f32 half = size / 2, st = cell;
    for (f32 x = 0; x < half; x += st) { g.push_back(x); if (x > inner) st = mmin(st * 1.12f, 1.5f); }
    g.push_back(half);
    std::vector<f32> ax; for (size_t i = g.size(); i-- > 1;) ax.push_back(-g[i]); for (f32 v : g) ax.push_back(v);
    size_t N = ax.size();
    Mesh& M = m.mesh;
    M.p.resize(N * N); M.n.resize(N * N); M.c.resize(N * N); M.aux.assign(N * N, packAux(sl)); M.uv.resize(N * N);
    parallelFor(N, [&](size_t j) {
        for (size_t i = 0; i < N; i++) {
            f32 x = ax[i], z = ax[j], h = height(x, z);
            size_t k = j * N + i;
            M.p[k] = {x, h, z}; M.uv[k] = {x, z};
            f32 rd = roads.empty() ? 9 : roadDist(x, z);
            f32 green = msmooth(-0.5f, 0.9f, rd) * 0.75f + 0.2f * fbm(Vec3(x * 0.6f, 0, z * 0.6f), 3, seed + 21);
            f32 v = 1 + 0.18f * fbm(Vec3(x * 0.35f, 4, z * 0.35f), 3, seed + 5);
            M.c[k] = packRgba(Vec3(0.85f * v), msat(green));
        }
    }, 4);
    M.idx.reserve((N - 1) * (N - 1) * 6);
    for (size_t j = 0; j + 1 < N; j++) for (size_t i = 0; i + 1 < N; i++) { u32 a = (u32)(j * N + i), b = a + 1, d = a + (u32)N, e = d + 1; M.quad(a, d, e, b); }
    M.smoothNormals();
}

}  // namespace i2m
