#include "rig.h"

#include "simhash.inc"

namespace i2m {

void Rig::solve(Pose& p, size_t from) const {
    p.w.resize(s->b.size());
    for (size_t i = from; i < s->b.size(); i++) {
        const Bone& b = s->b[i];
        if (b.parent < 0) p.w[i] = Xf(root.pt(b.at + off[i]), norm(root.q * r[i]), 1);
        else { const Xf& q = p.w[(size_t)b.parent]; p.w[i] = Xf(q.pt(b.at - s->b[(size_t)b.parent].at + off[i]), norm(q.q * r[i]), 1); }
    }
}
f32 Follow::dist(f32 t) const {
    f32 d = start; if (speed.empty()) return d;
    if (t <= speed[0].x) return d + (t - speed[0].x) * speed[0].y + speed[0].x * speed[0].y;
    d += speed[0].x * speed[0].y; f32 x = speed[0].x;
    for (size_t i = 1; i < speed.size() && x < t; i++) { f32 e = mmin(t, speed[i].x), v0 = lut(speed, x), v1 = lut(speed, e); d += (v0 + v1) * 0.5f * (e - x); x = e; }
    if (t > x) d += (t - x) * speed.back().y;
    return d;
}
// 高度取前後一段路的平均。取樣的點固定在路上，只有權重跟著走：點跟著走的話，每越過一次台階的邊緣，高度就會跳一下
Xf Follow::at(const World& w, f32 d, f32 sm) const {
    Vec3 p = on(d, side); f32 h = 0, k = 0; if (w.ground) { const f32 r = 1.4f * sm, st = mmin(0.10f, r / 6); for (int i = (int)ceilf((d - r) / st); i * st < d + r; i++) { const Vec3 q = on(i * st, side) * sc; const f32 g = sq(1 - sq((i * st - d) / r)); h += g * w.floor(q.x, q.z, w.ground->height(q.x, q.z) + 0.15f) / sc; k += g; } }
    p.y = k > 0 ? h / k : 0; return Xf(p, qlook(dir(d)), 1);
}
void PointCache::sample(f32 t, std::vector<Vec3>& o) const {
    o.resize(n); f32 x = mclamp((t - t0) * fps, 0.0f, (f32)(frames - 1)); int i = mmin((int)x, frames - 2); f32 u = x - i; const Vec3 *a = &p[(size_t)i * n], *b = a + n;
    parallelFor((n + 4095) / 4096, [&](size_t k) { for (size_t q = k * 4096; q < mmin(n, (k + 1) * 4096); q++) o[q] = lerp(a[q], b[q], u); });
}
bool PointCache::save(const std::string& path) const { return writeFile(path, p.data(), p.size() * sizeof(Vec3)); }
bool PointCache::load(const std::string& path, size_t n_, const World& w) { init(n_, w); FILE* f = fopen(path.c_str(), "rb"); if (!f) return false; size_t g = fread(p.data(), sizeof(Vec3), p.size(), f); bool ok = g == p.size() && fgetc(f) == EOF; fclose(f); return ok; }
std::string cacheKey(const World& w, const std::string& what, const std::string& deps0) { std::string deps = deps0 + strf("|%.3f %.3f|%08x", w.simT0(), w.simSpan(), SIM_HASH); std::string f = strf("%s/%s-%08x%08x.pts", w.cacheDir.c_str(), what.c_str(), hashStr(deps), hashStr("k" + deps + "k")); touchFile(f); return f; }

std::string hashOf(const void* p, size_t n) { u64 h = 1469598103934665603ull; const u8* b = (const u8*)p; for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull; return strf("|%016llx", (unsigned long long)h); }
std::string motionKey(const World& w, f32 preroll, const std::function<void(f32, Pose&)>& pose) {
    const f32 t0 = w.simT0() - preroll; const size_t N = (size_t)((w.simSpan() + preroll) * 10) + 3; std::vector<std::vector<i32>> h(N);
    parallelFor(N, [&](size_t i) { Pose q; pose(t0 + 0.1f * i, q); for (auto& x : q.w) for (f32 v : {x.p.x, x.p.y, x.p.z, x.q.x, x.q.y, x.q.z, x.q.w}) h[i].push_back((i32)lrintf(v * 1e4f)); }, 4);
    std::string all; for (auto& x : h) all += hashOf(x.data(), x.size() * sizeof(i32)); return hashOf(all.data(), all.size());
}

void simHair(const HairSet& h, const Skeleton& sk, const World& W, const std::function<void(f32, Pose&)>& poseAt, const std::function<void(const Pose&, Vec3&)>& collide, const HairSimOpt& o, PointCache& C, const std::function<void(const Pose&, f32, Vec3&)>& cover) {
    size_t G = h.guides.size(); int P = h.pts; C.init(G * (size_t)P, W); const f32 T0 = C.t0;
    int sub = o.sub, pre = (int)(o.preroll * W.fps); f32 dt = 1.0f / (W.fps * sub);
    // 姿勢先算好（每個子步一個），髮束之間互不相干，可以各自一條執行緒
    int total = (pre + C.frames) * sub + 1; std::vector<Pose> ps((size_t)total); parallelFor((size_t)total, [&](size_t i) { f32 t = T0 + ((f32)i / sub - pre) / W.fps; poseAt(t, ps[i]); }, 16);
    parallelFor(G, [&](size_t g) {
        const HairRoot& r = h.guides[g]; f32 seg = r.len / (P - 1); std::vector<Vec3> x((size_t)P), v((size_t)P); size_t b = (size_t)r.bone; Vec3 rp = r.p - sk.b[b].at;
        const Xf& w0 = ps[0].w[b]; const Vec3* R = r.fix > 0 ? &h.rest[g * (size_t)P] : nullptr; const Vec3 at = sk.b[b].at;
        for (int k = 0; k < P; k++) x[(size_t)k] = R ? w0.pt(R[k] - at) : w0.pt(rp + (r.dir * (1 - 0.5f * k / P) + Vec3(0, -0.3f * k / P, 0)) * (seg * k));
        std::vector<Vec3> q((size_t)P);
        for (int f = -pre; f < C.frames; f++) {
            if (f >= 0) memcpy(C.frame(f) + g * (size_t)P, x.data(), sizeof(Vec3) * (size_t)P);      // 先存再往前算：第 f 格存的是第 f 格那一刻
            for (int s = 0; s < sub; s++) {
                const Pose& pp = ps[(size_t)((f + pre) * sub + s + 1)]; const Xf& w = pp.w[b]; f32 t = T0 + (f + (s + 1.0f) / sub) / W.fps; Vec3 rt = w.pt(rp), d0 = w.dir(r.dir), rv = (rt - x[0]) / dt;
                Vec3 wind = W.windAt(rt, t) * (1.9f * o.wind) + Vec3(noise1(t * 2.9f + g * 0.37f, 5), 0.5f * noise1(t * 2.3f + g * 0.31f, 6), noise1(t * 3.1f + g * 0.43f, 7)) * (0.55f * o.wind);
                for (int k = 1; k < P; k++) { size_t i = (size_t)k; Vec3 a(0, -o.gravity, 0); a += (wind - v[i]) * o.damp; v[i] += a * dt; q[i] = x[i] + v[i] * dt; }
                int F = 1; q[0] = rt;
                if (R) { F = r.fix; for (int k = 0; k < F; k++) q[(size_t)k] = w.pt(R[k] - at); if (F < P) q[(size_t)F] = lerp(q[(size_t)F], q[(size_t)F - 1] + w.dir(R[F] - R[F - 1]), 0.35f); if (o.shape > 0) for (int k = F; k < mmin(P, F + o.shapeN); k++) q[(size_t)k] = lerp(q[(size_t)k], q[(size_t)k - 1] + w.dir(R[k] - R[k - 1]), o.shape * sq(1 - (f32)(k - F) / o.shapeN)); }
                else { q[1] = lerp(q[1], rt + d0 * seg, msat(r.stiff * 1.6f)); if (P > 2) q[2] = lerp(q[2], q[1] + norm(d0 * 1.0f + Vec3(0, -0.35f, 0)) * seg, r.stiff * 0.45f); }
                for (int it = 0; it < 3; it++) {
                    for (int k = F; k < P; k++) { Vec3 d = q[(size_t)k] - q[(size_t)k - 1]; f32 l = len(d); q[(size_t)k] = q[(size_t)k - 1] + d * (l > 1e-6f ? seg / l : 0); }     // 由根往梢，長度不變
                    if (o.bend > 0) for (int k = mmax(2, F); k + 1 < P; k++) { Vec3 m = (q[(size_t)k - 1] + q[(size_t)k + 1]) * 0.5f; q[(size_t)k] = lerp(q[(size_t)k], m, o.bend * 0.3f); }
                    for (int k = F; k < P; k++) { collide(pp, q[(size_t)k]); if (cover) cover(pp, t, q[(size_t)k]); }
                }
                for (int k = 1; k < P; k++) { size_t i = (size_t)k; v[i] = (q[i] - x[i]) / dt; f32 l = len(v[i]); if (l > 12) v[i] = v[i] * (12 / l); x[i] = q[i]; } x[0] = rt; v[0] = rv;
            }
        }
    }, 2);
}
// 模擬出了 NaN 就整條退回固定的形狀，並且講出來（不要默默少一塊頭髮）
size_t badHair(const PointCache& C, int P) { size_t G = C.n / (size_t)P, bad = 0; for (size_t g = 0; g < G; g++) { bool b = false; for (int f = 0; f < C.frames && !b; f++) for (int k = 0; k < P; k++) { const Vec3& q = C.p[(size_t)f * C.n + g * (size_t)P + (size_t)k]; if (!(fabsf(q.x) < 1e6f && fabsf(q.y) < 1e6f && fabsf(q.z) < 1e6f)) { b = true; break; } } if (b) bad++; } return bad; }      // NaN 檢查
Mesh hairMesh(const HairSet& h) {
    Mesh m; size_t S = h.strands.size(), V = (size_t)(h.segs + 1) * 2; m.p.assign(S * V, Vec3()); m.n.assign(S * V, Vec3(0, 1, 0)); m.uv.assign(S * V, Vec2()); m.c.assign(S * V, 0xffffffff); m.aux.resize(S * V); m.idx.resize(S * (size_t)h.segs * 6);
    for (size_t s = 0; s < S; s++) { u32 b = (u32)(s * V); for (int k = 0; k <= h.segs; k++) for (int e = 0; e < 2; e++) { size_t i = b + (size_t)(k * 2 + e); m.aux[i] = packAux(h.matOf(h.strands[s]), (f32)k / h.segs, h.strands[s].rnd, h.strands[s].matte); m.p[i] = Vec3((f32)s * 1e-3f, k * 0.01f, e * 0.001f); } for (int k = 0; k < h.segs; k++) { u32 a = b + (u32)k * 2; u32* q = &m.idx[(s * (size_t)h.segs + (size_t)k) * 6]; q[0] = a; q[1] = a + 1; q[2] = a + 3; q[3] = a; q[4] = a + 3; q[5] = a + 2; } }
    return m;
}
void writeHair(const HairSet& h, const std::vector<Vec3>& G, const Skeleton& sk, const Pose& pose, SkinOut o) {
    (void)sk; size_t S = h.strands.size(), V = (size_t)(h.segs + 1) * 2; int P = h.pts;
    parallelFor((S + 127) / 128, [&](size_t bl) {
        for (size_t s = bl * 128; s < mmin(S, (bl + 1) * 128); s++) {
            const HairStrand& t = h.strands[s]; const Vec3 *a = &G[t.g[0] * (size_t)P], *b = &G[t.g[1] * (size_t)P], *c = &G[t.g[2] * (size_t)P]; const Quat& rq = pose.w[(size_t)h.guides[t.g[0]].bone].q; Vec3 off = rot(rq, t.off);
            u32 id = hash32((u32)s * 7 + 1); f32 ph = t.curl, ph2 = hashf(id) * TAU, fz = h.frizzOf(t) * (0.3f + 1.5f * sq(hashf(hash32(id)))), wv = h.waveOf(t); Vec3 pp[40]; int K = h.segs;
            Vec3 nr = norm(rot(rq, h.guides[t.g[0]].n)), sx = norm(cross(nr, Vec3(0.31f, 0.9f, 0.27f))), sy = nr * 0.65f; Vec3 rt = h.guides[t.g[0]].p * t.w[0] + h.guides[t.g[1]].p * t.w[1] + h.guides[t.g[2]].p * t.w[2] + t.off; f32 wp = 5.0f * gnoise(rt * 11.0f, 3) + 0.45f * (ph2 / TAU - 0.5f);
            for (int k = 0; k <= K; k++) {
                f32 u = (f32)k / K * t.len, x = mmin(u, 1.0f) * (P - 1); int i = mmin((int)x, P - 2); f32 f = x - i; auto cr = [&](const Vec3* g) { return catmull(g[mmax(i - 1, 0)], g[i], g[i + 1], g[mmin(i + 2, P - 1)], f); };
                Vec3 q = cr(a) * t.w[0] + cr(b) * t.w[1]; if (t.w[2] > 0) q += cr(c) * t.w[2]; if (u > 1) q += (q - pp[k - 1]) * ((u - 1) * 0.5f);
                f32 cl = 1 - h.clump * ease(u * 1.4f), L = h.guides[t.g[0]].len * u, w = TAU * L / h.waveLen; f32 am = wv * ease((u - 0.10f) * 2.4f), fr = fz * u * (0.6f + u);
                q += off * (0.35f + 0.65f * cl) * (1 + 0.8f * u) + sx * (am * sinf(w + wp) + fr * sinf(w * 1.7f + ph)) + sy * (am * cosf(w + wp) + fr * cosf(w * 1.3f + ph * 2)); pp[k] = q;
            }
            f32 tw = hashf(id + 9) * TAU;
            for (int k = 0; k <= K; k++) { Vec3 T = norm(pp[mmin(k + 1, K)] - pp[mmax(k - 1, 0)]); Vec3 X = norm(cross(T, nr)), Y = cross(T, X); f32 an = tw + k * 0.55f; Vec3 sd = X * cosf(an) + Y * sinf(an); f32 w = h.width * 0.5f * (k == K ? 0.12f : 1 - h.taper * (f32)k / K); size_t i = s * V + (size_t)k * 2; o.p[i] = pp[k] - sd * w; o.p[i + 1] = pp[k] + sd * w; u32 n = packSnorm2(octEnc(norm(cross(sd, T)))), uv = packHalf2(octEnc(T)); f32 u = (f32)k / K; u32 ax = packAux(h.matOf(t), u, t.rnd, t.matte); o.a[i] = {n, 0xffffffff, uv, ax}; o.a[i + 1] = {n, 0xffffffff, uv, ax}; }
        }
    });
}

HairDesc hairDesc(const HairSet& h) {
    HairDesc d; d.guides = (u32)h.guides.size(); d.pts = (u32)h.pts; d.segs = (u32)h.segs; d.mat = h.mat; d.mat2 = h.mat2; d.clump = h.clump; d.waveLen = h.waveLen; d.width = h.width; d.taper = h.taper; d.strands.resize(h.strands.size());
    parallelFor(h.strands.size(), [&](size_t s) {
        const HairStrand& t = h.strands[s]; HairStrandGpu& o = d.strands[s]; u32 id = hash32((u32)s * 7 + 1); for (int k = 0; k < 3; k++) { o.g[k] = t.g[k]; o.w[k] = t.w[k]; } o.off = t.off; o.len = t.len; o.curl = t.curl; const f32 ph2 = hashf(id) * TAU; o.wave = h.waveOf(t); o.fz = h.frizzOf(t) * (0.3f + 1.5f * sq(hashf(hash32(id))));
        Vec3 rt = h.guides[t.g[0]].p * t.w[0] + h.guides[t.g[1]].p * t.w[1] + h.guides[t.g[2]].p * t.w[2] + t.off; o.wp = 5.0f * gnoise(rt * 11.0f, 3) + 0.45f * (ph2 / TAU - 0.5f); o.tw = hashf(id + 9) * TAU; o.rnd = (u32)(msat(t.rnd) * 255 + 0.5f) | (t.matte ? 255u << 8 : 0u);
    }, 512);
    return d;
}
void hairGuides(const HairSet& h, const std::vector<Vec3>& G, const Pose& pose, HairMap o) {
    if (G.size() < h.guides.size() * (size_t)h.pts) return;
    memcpy((void*)o.pts, G.data(), h.guides.size() * (size_t)h.pts * sizeof(Vec3)); for (size_t i = 0; i < h.guides.size(); i++) { const Quat& q = pose.w[(size_t)h.guides[i].bone].q; o.roots[i] = {q, norm(rot(q, h.guides[i].n)), h.guides[i].len}; }
}

}  // namespace i2m
