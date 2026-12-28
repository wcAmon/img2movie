#include "cast.h"
#include "coder.h"
#include "meshcodec.h"
#include <array>
#include <map>
#include <memory>

namespace i2m {
namespace {
inline i32 rnd(f32 x) { return (i32)floorf(x + 0.5f); }
template <class C> f64 sizeNow(C& c) { if constexpr (C::W) return (f64)(c.out.size() + c.pend) + (32 - __builtin_clz(c.range | 1)) * -0.125; else return 0; }
template <class C> void f32IO(C& c, f32& v) { u32 b; memcpy(&b, &v, 4); b = raw32(c, b); memcpy(&v, &b, 4); }
template <class C> void vecIO(C& c, Vec3& v) { f32IO(c, v.x); f32IO(c, v.y); f32IO(c, v.z); }
template <class C> void textIO(C& c, std::string& s) { u32 n = c.raw(mmin((u32)s.size(), 255u), 8); s.resize(n); for (u32 i = 0; i < n; i++) s[i] = (char)c.raw((u8)s[i], 8); }
inline int magOf(i32 v) { v = v < 0 ? -v : v; return v == 0 ? 0 : v < 3 ? 1 : v < 9 ? 2 : 3; }

// ── 曲線 ──
const int BLK = 64;
const std::vector<f32>& cosTable(int n) {                                     // 一次全部建好：打包時很多條執行緒同時會用到，「用到才建」會互相踩到
    static const std::vector<std::vector<f32>> T = [] { std::vector<std::vector<f32>> a((size_t)BLK + 1); for (int n = 1; n <= BLK; n++) { auto& t = a[(size_t)n]; t.resize((size_t)n * n); for (int k = 0; k < n; k++) for (int i = 0; i < n; i++) t[(size_t)k * n + i] = cosf(PI * (f32)k * ((f32)i + 0.5f) / (f32)n) * sqrtf((k ? 2.0f : 1.0f) / (f32)n); } return a; }(); return T[(size_t)n];
}
struct TrackModels { Sym<7> last[3]; Num v[8][4]; bool bad = false; };         // bad：一格的大小不像話（NaN、好幾公里）
template <class C> void trackIO(C& c, TrackModels& M, Track& t, int n) {
    f32IO(c, t.step); if (!C::W && !(t.step <= 1e3f)) { M.bad = true; t.step = 0; } if (t.step <= 0) return; t.q.resize((size_t)n, 0); int prev = 0;
    for (int at = 0; at < n; at += BLK) {
        const int N = mmin(BLK, n - at); i32* q = &t.q[(size_t)at]; int L = 0; if constexpr (C::W) for (int i = 0; i < N; i++) if (q[i]) L = i + 1;
        L = (int)M.last[prev < 6 ? 0 : prev < 20 ? 1 : 2].io(c, (u32)L); if (L > N) L = N; prev = L; i32 m = 0;
        for (int i = L - 1; i >= 0; i--) { const int b = i == 0 ? 0 : i < 3 ? 1 : i < 6 ? 2 : i < 10 ? 3 : i < 16 ? 4 : i < 26 ? 5 : i < 42 ? 6 : 7; q[i] = M.v[b][magOf(m)].io(c, q[i]); m = (m + 2 * (q[i] < 0 ? -q[i] : q[i]) + 1) / 3; }
    }
}
}  // namespace
Track trackOf(const f32* v, int n, int stride, f32 step) {
    Track t; t.step = step; t.q.assign((size_t)n, 0); if (step <= 0) return t; bool any = false;
    for (int at = 0; at < n; at += BLK) { const int N = mmin(BLK, n - at); const auto& T = cosTable(N); for (int k = 0; k < N; k++) { f64 s = 0; for (int i = 0; i < N; i++) s += (f64)v[(size_t)(at + i) * stride] * T[(size_t)k * N + i]; any |= (t.q[(size_t)(at + k)] = (i32)floor(s / step + 0.5)) != 0; } }
    if (!any) t.step = 0; return t;
}
void trackTo(const Track& t, f32* v, int n, int stride) {
    for (int at = 0; at < n; at += BLK) { const int N = mmin(BLK, n - at); const auto& T = cosTable(N); f32 o[BLK] = {}; if (t.step > 0) for (int k = 0; k < N; k++) if (const i32 q = t.q[(size_t)(at + k)]) { const f32 a = (f32)q * t.step; for (int i = 0; i < N; i++) o[i] += a * T[(size_t)k * N + i]; } for (int i = 0; i < N; i++) v[(size_t)(at + i) * stride] = o[i]; }
}
Vec3 turnLog(Quat q) { if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w}; const f32 s = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z), k = s < 1e-6f ? 2.0f : 2 * atan2f(s, q.w) / s; return Vec3(q.x, q.y, q.z) * k; }
Quat turnExp(Vec3 r) { const f32 a = len(r), k = a < 1e-6f ? 0.5f : sinf(a * 0.5f) / a; return norm(Quat(r.x * k, r.y * k, r.z * k, cosf(a * 0.5f))); }

// ───────────────────────────── 播放 ─────────────────────────────
void LiveCast::solve() {
    const size_t B = bones.size(), N = (size_t)frames; turn.assign(N * B, Quat()); slide.assign(N * B, Vec3()); std::vector<f32> v(N * 4);
    for (size_t b = 0; b < B; b++) {
        const BoneTrack& k = track[b]; if (k.way) for (u32 e = 0; e < k.way + 2; e++) trackTo(k.a[e], &v[e], frames, 4);
        for (size_t f = 0; f < N; f++) { const f32* x = &v[f * 4]; turn[f * B + b] = k.way == 0 ? k.mean : k.way == 1 ? norm(k.mean * turnExp(Vec3(x[0], x[1], x[2]))) : norm(Quat(x[0], x[1], x[2], x[3])); }
        if (bones[b].slide) { for (u32 e = 0; e < 3; e++) trackTo(k.e[e], &v[e], frames, 4); for (size_t f = 0; f < N; f++) slide[f * B + b] = Vec3(v[f * 4], v[f * 4 + 1], v[f * 4 + 2]); }
    }
    comps = (u32)curve.size(); coef.assign(N * comps, 0); for (u32 k = 0; k < comps; k++) trackTo(curve[k], &coef[k], frames, (int)comps);
    const int T = glowCount(), G = (int)glows * 3; glow.assign((size_t)T * (size_t)G, 0); for (int k = 0; k < G; k++) trackTo(glowCurve[(size_t)k], &glow[(size_t)k], T, G);
}
void LiveCast::light(f32 t, f32* o) const {
    const int T = glowCount(), G = (int)glows * 3; if (!G) return; const f32 x = mclamp(t * fps / (f32)glowEvery, 0.0f, (f32)(T - 1)); const int i = mmin((int)x, mmax(0, T - 2)), j = mmin(i + 1, T - 1); const f32 f = x - (f32)i;
    for (int k = 0; k < G; k++) o[k] = mlerp(glow[(size_t)(i * G + k)], glow[(size_t)(j * G + k)], f);
}
// 三角形法線的平均（面積加權），只算 0..n-1 這些頂點
static void faceSum(const std::vector<u32>& tri, const Vec3* P, u32 n, const std::vector<Vec3>& rest, Vec3* N) {
    for (u32 v = 0; v < n; v++) N[v] = Vec3(); auto Q = [&](u32 v) { return v < n ? P[v] : rest[v]; };
    for (size_t k = 0; k < tri.size(); k += 3) { const u32 a = tri[k], b = tri[k + 1], d = tri[k + 2]; const Vec3 A = Q(a), m = cross(Q(b) - A, Q(d) - A); if (a < n) N[a] += m; if (b < n) N[b] += m; if (d < n) N[d] += m; }
    for (u32 v = 0; v < n; v++) N[v] = norm(N[v]);
}
void CastPart::ready() {
    tri.clear(); g0.clear(); if (!moving) return; for (size_t k = 0; k < mesh.idx.size(); k += 3) if (mesh.idx[k] < moving || mesh.idx[k + 1] < moving || mesh.idx[k + 2] < moving) tri.insert(tri.end(), &mesh.idx[k], &mesh.idx[k] + 3);
    if (!cloth) { g0.resize(moving); faceSum(tri, mesh.p.data(), moving, mesh.p, g0.data()); }
}
void LiveCast::stand(f32 t, CastFrame& o) const {
    const f32 x = mclamp(t * fps, 0.0f, (f32)mmax(0, frames - 1)); const int i = mmax(0, mmin((int)x, frames - 2)), j = mmin(i + 1, frames - 1); const f32 f = x - (f32)i; const size_t B = bones.size();
    o.bone.resize(B); std::vector<Xf> W(B);                                   // W：x → p + 轉 x × s
    for (size_t b = 0; b < B; b++) {
        const CastBone& k = bones[b]; const Quat q = nlerp(turn[(size_t)i * B + b], turn[(size_t)j * B + b], f); Vec3 at = k.d; if (k.slide) at += lerp(slide[(size_t)i * B + b], slide[(size_t)j * B + b], f);
        Xf w; if (k.parent >= 0) { const Xf& p = W[(size_t)k.parent]; w.q = norm(p.q * q); w.s = p.s * k.s; w.p = p.pt(at); } else { w.q = q; w.s = k.s; w.p = at; } w.p -= rot(w.q, k.c) * w.s; W[b] = w; o.bone[b] = mat34(w);
    }
    o.root.resize(actors.size()); for (size_t a = 0; a < actors.size(); a++) { const Xf &u = path[(size_t)i * actors.size() + a], &v = path[(size_t)j * actors.size() + a]; o.root[a] = Xf(lerp(u.p, v.p, f), nlerp(u.q, v.q, f)); }
}
void LiveCast::eval(f32 t, CastFrame& o) const {
    stand(t, o); const f32 x = mclamp(t * fps, 0.0f, (f32)mmax(0, frames - 1)); const int i = mmax(0, mmin((int)x, frames - 2)), j = mmin(i + 1, frames - 1); const f32 f = x - (f32)i;
    size_t nv = 0, ng = 0; for (auto& p : parts) nv += p.moving; for (auto& h : hairs) ng += h.rest.size(); o.p.resize(nv); o.n.resize(nv); o.guide.resize(ng); nv = ng = 0;
    auto bend = [&](const Vec3* rest, const f32* D, size_t n, u32 c0, u32 K, Vec3* out) { memcpy((void*)out, rest, n * sizeof(Vec3)); f32* w = &out[0].x; const size_t m = n * 3; for (u32 k = 0; k < K; k++, D += m) { const f32 a = mlerp(coef[(size_t)i * comps + c0 + k], coef[(size_t)j * comps + c0 + k], f); if (a > 1e-4f || a < -1e-4f) for (size_t v = 0; v < m; v++) w[v] += a * D[v]; } };
    for (auto& p : parts) {
        if (!p.moving) continue; Vec3 *P = &o.p[nv], *N = &o.n[nv]; nv += p.moving; { const f32* D = p.basis.data(); for (auto& b : p.band) { bend(&p.mesh.p[b.first], D, b.count, b.comp, b.comps, P + b.first); D += (size_t)b.count * b.comps * 3; } }
        if (p.cloth) for (u32 v = 0; v < p.moving; v++) { const Skin4& s = p.mesh.skin[v]; Vec3 q; for (int e = 0; e < 4; e++) if (s.w[e] > 0) q += o.bone[s.j[e]].pt(P[v]) * s.w[e]; P[v] = q; }      // 布：先跟著骨頭到世界，再算法線
        faceSum(p.tri, P, p.moving, p.mesh.p, N); if (!p.cloth) for (u32 v = 0; v < p.moving; v++) N[v] = norm(p.mesh.n[v] + N[v] - p.g0[v]);      // 表情：原本的法線＋三角形的朝向變了多少
    }
    for (auto& h : hairs) { Vec3* G = &o.guide[ng]; ng += h.rest.size(); bend(h.rest.data(), h.basis.data(), h.rest.size(), h.comp, h.comps, G); const Mat34& M = o.bone[h.bone]; for (size_t v = 0; v < h.rest.size(); v++) G[v] = M.pt(G[v]); }
}
CastCam LiveCast::camera(f32 t, int* shot) const {
    if (shots.empty()) { if (shot) *shot = -1; return CastCam(); } size_t s = 0; while (s + 1 < shots.size() && t >= shots[s + 1].from) s++; if (shot) *shot = (int)s;
    const CastShot& S = shots[s]; const f32 x = mclamp(t * fps - floorf(S.from * fps + 1e-3f), 0.0f, (f32)mmax(0, (i32)S.n - 1)); const u32 i = mmin((u32)x, S.n > 1 ? S.n - 2 : 0u), j = mmin(i + 1, S.n - 1); const f32 f = x - (f32)i; const CastCam &a = cam[S.first + i], &b = cam[S.first + j];
    CastCam c; c.p = lerp(a.p, b.p, f); c.q = nlerp(a.q, b.q, f); c.fov = mlerp(a.fov, b.fov, f); c.lens = mlerp(a.lens, b.lens, f); c.focus = mlerp(a.focus, b.focus, f); c.exposure = mlerp(a.exposure, b.exposure, f); return c;
}
void CastHair::roll(u32 n, std::vector<CastStrand>& out) const {
    out.clear(); if (tuft.empty() || !count) return; out.reserve(n); u64 steps = 0; std::vector<u32> cum, by; u32 tot = 0; for (auto& t : tuft) { cum.push_back(tot); tot += t.n; } auto Q = [&](int k, f32 u) { const f32 x = msat(u) * 16; const int i = mmin((int)x, 15); return mlerp(q[k][i], q[k][i + 1], x - (f32)i); };
    const bool real = pull && !seed.empty(); std::vector<u32> kind[2], nb; std::vector<f32> rim, as; std::vector<Vec3> pt = seed; u32 used[2] = {0, 0}; const u32 NB = 10; const bool fuzz = q[5][0] < 0.2f; if (real) {      // fuzz：長髮，髮際線上混著很短的細毛；短髮和瀏海是越靠邊越短
        for (u32 k = 0; k < (u32)tuft.size(); k++) by.insert(by.end(), tuft[k].n, k); if (by.size() < seed.size()) return; for (u32 i = 0; i < (u32)seed.size(); i++) kind[tuft[by[i]].matte].push_back(i); for (auto& l : kind) std::sort(l.begin(), l.end(), [](u32 a, u32 b) { const u32 x = hash32(a * 3 + 5), y = hash32(b * 3 + 5); return x != y ? x < y : a < b; });
        // 旁邊的同類髮根：分格子找
        f32 cell = 0; std::vector<std::pair<u64, u32>> g; auto key = [&](i32 x, i32 y, i32 z, bool m) { return ((u64)(u32)(x & 0xfffff) << 41 | (u64)(u32)(y & 0xfffff) << 21 | (u64)(u32)(z & 0xfffff) << 1 | (u64)m); }; auto at3 = [&](const Vec3& p, i32* c) { for (int e = 0; e < 3; e++) c[e] = (i32)floorf(p[e] / cell); };
        auto grid = [&](f32 size) { cell = size; g.clear(); for (u32 i = 0; i < (u32)seed.size(); i++) { i32 c[3]; at3(seed[i], c); g.push_back({key(c[0], c[1], c[2], tuft[by[i]].matte), i}); } std::sort(g.begin(), g.end()); };
        auto around = [&](u32 i, auto see) { i32 c[3]; at3(seed[i], c); for (i32 z = -1; z <= 1; z++) for (i32 y = -1; y <= 1; y++) for (i32 x = -1; x <= 1; x++) { const u64 q = key(c[0] + x, c[1] + y, c[2] + z, tuft[by[i]].matte); for (auto it = std::lower_bound(g.begin(), g.end(), std::pair<u64, u32>(q, 0u)); it != g.end() && it->first == q; ++it) { if (++steps > 1u << 27) return; if (it->second != i) see(it->second); } } };      // 髮根全擠在一點的話會是個數的平方：到這裡就不找了
        // 離髮際線多近：十二公釐內（鬍子窄，六公釐內）的髮根都偏在同一側的，就在邊上（包裡只存了長短的分布，沒存哪裡短）
        rim.assign(seed.size(), 0); std::vector<Vec3> in(seed.size()); grid(0.012f); for (u32 i = 0; i < (u32)seed.size(); i++) { const f32 far = tuft[by[i]].matte ? 0.006f : 0.012f; Vec3 m; f32 c = 0; around(i, [&](u32 j) { const Vec3 d = seed[j] - seed[i]; if (len2(d) < far * far) { m += d; c++; } }); const Vec3& N = this->n[tuft[by[i]].g[0]]; m -= N * dot(m, N); const f32 q = sqrtf(len2(m)); rim[i] = c > 3 ? q / (c * far) : 1; in[i] = q > 0 ? m / q : Vec3(); }
        // 最近的十個。存下來的髮根是亂抽的，有的地方擠、有的地方空；一個髮根旁邊再長出好幾根，就變成一束一束、中間露出大縫。先互相推開，疏密才和影片一樣（髮際線、嘴唇旁只沿著邊推，不往外推）
        nb.assign(seed.size() * NB, ~0u); std::vector<std::pair<f32, u32>> l; grid(mmax(spread * 3, 1e-4f)); for (u32 i = 0; i < (u32)seed.size(); i++) { l.clear(); around(i, [&](u32 j) { l.push_back({len2(seed[j] - seed[i]), j}); }); const size_t m = mmin(l.size(), (size_t)NB); std::partial_sort(l.begin(), l.begin() + (long)m, l.end()); for (size_t e = 0; e < m; e++) nb[(size_t)i * NB + e] = l[e].second; }
        std::vector<Vec3> to; for (int it = 0; it < 6; it++) { to = pt; for (u32 i = 0; i < (u32)seed.size(); i++) { const f32 R = spread * 4.5f; Vec3 f; for (u32 e = 0; e < NB; e++) { const u32 j = nb[(size_t)i * NB + e]; if (j == ~0u) break; const Vec3 d = pt[i] - pt[j]; const f32 q = len2(d); if (q < R * R && q > 1e-14f) f += d * (R / sqrtf(q) - 1); } const Vec3& N = this->n[tuft[by[i]].g[0]]; f -= N * dot(f, N); f -= in[i] * (mmin(0.0f, dot(f, in[i])) * msmooth(0.12f, 0.30f, rim[i])); to[i] = pt[i] + f * 0.15f; } pt.swap(to); }
    }
    for (u32 i = 0; i < n; i++) {
        const u32 h = hash32(i * 7 + 1); auto R = [&](u32 k) { return hashf(hash3(i, k, 0x4a1fu)); }; u32 k, at, again = 0; if (real) { const int c = kind[1].empty() ? 0 : kind[0].empty() ? 1 : floor((f64)(i + 1) * beard) > floor((f64)i * beard); const u32 j = used[c]++, m = (u32)kind[c].size(); at = kind[c][j % m]; again = j / m; k = by[at]; } else { const f64 g = (f64)i * 0.6180339887498949 + 0.37; at = mmin((u32)((g - floor(g)) * tot), tot - 1); k = (u32)(std::upper_bound(cum.begin(), cum.end(), at) - cum.begin()) - 1; } const Tuft& t = tuft[k];
        CastStrand s; Vec3 G[3], rt; for (int e = 0; e < 3; e++) { s.g[e] = t.g[e]; G[e] = rest[(size_t)t.g[e] * pts]; }
        if (real) {
            rt = pt[at]; const u32* q = &nb[(size_t)at * NB]; u32 m = 0; while (m < NB && q[m] != ~0u) m++; if (again && m >= 3) { const u32 a = mmin((u32)(R(1) * (f32)m), m - 1), b = (a + 1 + mmin((u32)(R(2) * (f32)(m - 1)), m - 2)) % m; const f32 x = sqrtf(R(12)), y = R(13); rt = rt * (1 - x) + pt[q[a]] * (x * (1 - y)) + pt[q[b]] * (x * y); }
            else if (again) { const Vec3 N = this->n[t.g[0]], X = perp(N), Y = cross(N, X); const f32 a = R(1) * TAU, d = spread * sqrtf(-2 * logf(mmax(1e-4f, R(2)))); rt += X * (cosf(a) * d) + Y * (sinf(a) * d); }
            f32 w[3], sum = 0; for (int e = 0; e < 3; e++) { w[e] = hairPull(len2(rt - G[e]), pull == 2 && !t.matte); sum += w[e]; } for (int e = 0; e < 3; e++) s.w[e] = w[e] / sum; s.off = rt - G[0] * s.w[0] - G[1] * s.w[1] - G[2] * s.w[2];
        } else {
            s.w[1] = Q(0, R(1)); s.w[2] = s.w[1] * Q(1, R(2)); if (s.w[1] + s.w[2] > 0.98f) { const f32 k2 = 0.98f / (s.w[1] + s.w[2]); s.w[1] *= k2; s.w[2] *= k2; } s.w[0] = 1 - s.w[1] - s.w[2]; s.off = Vec3(Q(2, R(3)), Q(3, R(4)), Q(4, R(5))); rt = G[0] * s.w[0] + G[1] * s.w[1] + G[2] * s.w[2] + s.off;
        }
        // 長短的名次（影片的寫法：outfit.cpp 的 s.len）：一成五短一截，髮際線上的再短（鬍子不會）
        { const f32 u = R(6), e = real && !t.matte ? rim[at] : 0; f32 k = u < 0.15f ? 0.5f + 2 * u : 0.85f + 0.2353f * (u - 0.15f); if (!fuzz) k *= 1 - 0.5f * msmooth(0.14f, 0.50f, e); else if (R(14) < 0.45f * msmooth(0.14f, 0.34f, e)) k *= 0.1f; as.push_back(k); }
        s.wave = Q(6, R(7)); s.fz = Q(7, R(8)); s.curl = R(9) * TAU; s.tw = R(10) * TAU; s.wp = 5.0f * gnoise((clump > 1 ? G[0] : rt) * 11.0f, 3) + 0.45f * (hashf(h) - 0.5f); s.rnd = (u32)(R(11) * 255 + 0.5f) | (t.matte ? 255u << 8 : 0u); out.push_back(s);
    }
    std::vector<f32> by1 = as; std::sort(by1.begin(), by1.end()); for (u32 i = 0; i < n; i++) out[i].len = Q(5, (f32)(std::lower_bound(by1.begin(), by1.end(), as[i]) - by1.begin()) / (f32)n);      // 照名次換回存著的分布：整叢的長短一根也沒變，只決定誰短
}

// ───────────────────────────── 打包：時間軸 ─────────────────────────────
namespace {
const u32 CAST_VER = 1;
struct TimeModels { TrackModels turn, slide, curve, cam, path, glow; Num par; };
template <class C> bool timeIO(C& c, LiveCast& L, CastTimeCost* cost) {
    std::unique_ptr<TimeModels> M(new TimeModels); if (c.raw(CAST_VER, 8) != CAST_VER) return false; f32IO(c, L.fps); L.frames = (int)raw32(c, (u32)L.frames); if (L.frames < 1 || L.frames > 1 << 20 || !(L.fps >= 1 && L.fps <= 1000)) return false; const int F = L.frames;
    u32 n[5] = {(u32)L.bones.size(), (u32)L.curve.size(), (u32)L.shots.size(), (u32)L.actors.size(), 0}; for (int k = 0; k < 4; k++) n[k] = c.raw(n[k], 16); if ((u64)F * (n[0] * 7ull + n[1] + n[3] * 7ull) > 1ull << 26 || c.dry()) return false;      // 真的場景最多五百萬
    L.bones.resize(n[0]); L.track.resize(n[0]); L.curve.resize(n[1]); L.shots.resize(n[2]); L.actors.resize(n[3]);
    for (u32 b = 0; b < n[0]; b++) {
        CastBone& k = L.bones[b]; BoneTrack& t = L.track[b]; k.parent = (i32)b - 1 - M->par.io(c, (i32)b - 1 - k.parent); if (k.parent >= (i32)b || k.parent < -1) return false; vecIO(c, k.c); vecIO(c, k.d); f32IO(c, k.s); k.slide = c.raw(k.slide, 1); t.way = c.raw(t.way, 2); if (t.way > 2 || c.dry()) return false;
        if (t.way < 2) { f32* q = &t.mean.x; for (int e = 0; e < 4; e++) f32IO(c, q[e]); } if constexpr (!C::W) { for (f32 v : {k.c.x, k.c.y, k.c.z, k.d.x, k.d.y, k.d.z, k.s}) if (!sane(v, 1e5f)) return false; if (t.way < 2 && !(dot(t.mean, t.mean) > 0.01f && dot(t.mean, t.mean) < 100)) return false; } const f64 t0 = sizeNow(c); if (t.way) for (u32 e = 0; e < t.way + 2; e++) trackIO(c, M->turn, t.a[e], F); const f64 t1 = sizeNow(c); if (k.slide) for (int e = 0; e < 3; e++) trackIO(c, M->slide, t.e[e], F); if (cost) cost->turn += t1 - t0, cost->slide += sizeNow(c) - t1;
    }
    const f64 c0 = sizeNow(c); for (auto& t : L.curve) { if (c.dry()) return false; trackIO(c, M->curve, t, F); }
    L.glows = c.raw(L.glows, 8); L.glowEvery = (int)c.raw((u32)L.glowEvery, 8); if (L.glowEvery < 1 || (!C::W && (L.glows > CAST_GLOWS || (u64)L.glows * (u64)L.glowCount() > 1u << 24))) return false; L.glowCurve.resize((size_t)L.glows * 3); const f64 g0 = sizeNow(c); for (auto& t : L.glowCurve) trackIO(c, M->glow, t, L.glowCount()); if (cost) cost->glow = sizeNow(c) - g0;
    const f64 c1 = sizeNow(c);
    for (auto& a : L.actors) { textIO(c, a.id); a.bone = (i32)c.raw((u32)a.bone, 16); vecIO(c, a.at); if (!C::W && ((u32)a.bone >= n[0] || !sane(a.at.x, 1e5f) || !sane(a.at.y, 1e5f) || !sane(a.at.z, 1e5f) || c.dry())) return false; }
    // 每個角色在路上：位置＋四元數；鏡頭：每一個鏡頭自己一段
    std::vector<f32> v; auto seg = [&](TrackModels& m, f32* x, int cnt, int stride, f32 step) { Track t; if constexpr (C::W) t = trackOf(x, cnt, stride, step); trackIO(c, m, t, cnt); if constexpr (!C::W) trackTo(t, x, cnt, stride); };
    L.path.resize((size_t)F * n[3]); for (u32 a = 0; a < n[3]; a++) { v.assign((size_t)F * 7, 0); if constexpr (C::W) for (int f = 0; f < F; f++) { const Xf& p = L.path[(size_t)f * n[3] + a]; Quat q = p.q; if (f && dot(q, Quat(v[(size_t)f * 7 - 4], v[(size_t)f * 7 - 3], v[(size_t)f * 7 - 2], v[(size_t)f * 7 - 1])) < 0) q = {-q.x, -q.y, -q.z, -q.w}; const f32 e[7] = {p.p.x, p.p.y, p.p.z, q.x, q.y, q.z, q.w}; memcpy(&v[(size_t)f * 7], e, sizeof e); } for (int k = 0; k < 7; k++) seg(M->path, &v[(size_t)k], F, 7, k < 3 ? 0.004f : 0.002f); if constexpr (!C::W) for (int f = 0; f < F; f++) { const f32* e = &v[(size_t)f * 7]; L.path[(size_t)f * n[3] + a] = Xf(Vec3(e[0], e[1], e[2]), norm(Quat(e[3], e[4], e[5], e[6]))); } }
    const f64 c2 = sizeNow(c); u32 at = 0; for (auto& s : L.shots) {
        textIO(c, s.name); f32IO(c, s.from); f32IO(c, s.to); s.n = raw32(c, s.n); s.first = at; at += s.n; if (s.n > 1u << 20 || at > 1u << 20 || (!C::W && (s.n < 1 || !sane(s.from) || !sane(s.to) || c.dry()))) return false; if constexpr (!C::W) L.cam.resize(at); const int N = (int)s.n; v.assign((size_t)N * 11, 0);
        if constexpr (C::W) for (int f = 0; f < N; f++) { const CastCam& k = L.cam[s.first + (u32)f]; Quat q = k.q; if (f && dot(q, Quat(v[(size_t)f * 11 - 8], v[(size_t)f * 11 - 7], v[(size_t)f * 11 - 6], v[(size_t)f * 11 - 5])) < 0) q = {-q.x, -q.y, -q.z, -q.w}; const f32 e[11] = {k.p.x, k.p.y, k.p.z, q.x, q.y, q.z, q.w, k.fov, k.lens * 1000, log2f(mmax(0.01f, k.focus)), log2f(mmax(0.01f, k.exposure))}; memcpy(&v[(size_t)f * 11], e, sizeof e); }
        static const f32 ST[11] = {0.0006f, 0.0006f, 0.0006f, 0.00012f, 0.00012f, 0.00012f, 0.00012f, 0.01f, 0.05f, 0.004f, 0.01f}; for (int k = 0; k < 11; k++) seg(M->cam, &v[(size_t)k], N, 11, ST[k]);
        if constexpr (!C::W) for (int f = 0; f < N; f++) { const f32* e = &v[(size_t)f * 11]; CastCam& k = L.cam[s.first + (u32)f]; k.p = Vec3(e[0], e[1], e[2]); k.q = norm(Quat(e[3], e[4], e[5], e[6])); k.fov = e[7]; k.lens = mmax(0.0f, e[8] / 1000); k.focus = exp2f(mclamp(e[9], -40.0f, 40.0f)); k.exposure = exp2f(mclamp(e[10], -40.0f, 40.0f)); }
    }
    if (cost) cost->curve = c1 - c0 - cost->glow, cost->path = c2 - c1, cost->cam = sizeNow(c) - c2;
    for (const TrackModels* m : {&M->turn, &M->slide, &M->curve, &M->cam, &M->path, &M->glow}) if (m->bad) return false; return !c.dry();
}

// ───────────────────────────── 打包：一塊表面 ─────────────────────────────
// 每個頂點先猜：解開網格的時候，它是接在哪兩個已經解開的頂點旁邊
void besides(const std::vector<u32>& idx, size_t nv, std::vector<u32>& pa, std::vector<u32>& pb) {
    pa.assign(nv, ~0u); pb.assign(nv, ~0u); std::vector<u8> seen(nv, 0); u32 last = ~0u;
    for (size_t k = 0; k < idx.size(); k += 3) for (int e = 0; e < 3; e++) { const u32 v = idx[k + (size_t)e]; if (seen[v]) continue; for (int g = 1; g < 3; g++) { const u32 u = idx[k + (size_t)((e + g) % 3)]; if (seen[u]) (pa[v] == ~0u ? pa : pb)[v] = u; } if (pa[v] == ~0u) pa[v] = last; if (pb[v] == ~0u) pb[v] = pa[v]; seen[v] = 1; last = v; }
}
const int CH = 9; const int WQ = CAST_WEIGHTS;                                // 顏色 3（不捨入：一張臉的顏色都差不多，捨入會整張偏同一邊）、髒 1、苔縫乾 3、材質 1、會不會動 1
struct PartModels { Bit same[4]; Num set, w[4], uv[2], v[24][5]; };
struct JointSet { u16 j[4]; };
// 身上的光：先猜成兩個鄰居的平均。n：幾個點；G：每點幾個係數；thin：這幾個點不存（眉毛、睫毛），解開之後抄旁邊皮膚的
struct GlowModels { Num v[10][5]; };
template <class C> void glowIO(C& c, GlowModels& M, i16* L, size_t n, u32 G, const std::vector<u32>& pa, const std::vector<u32>& pb, const std::vector<u8>* thin = nullptr) {
    for (size_t v = 0; v < n; v++) { if (thin && (*thin)[v]) { std::fill_n(L + v * G, G, (i16)0); continue; } const i16 *x = pa[v] == ~0u ? nullptr : L + (size_t)pa[v] * G, *y = pb[v] == ~0u ? x : L + (size_t)pb[v] * G; if (thin && x && (*thin)[pa[v]]) x = nullptr; if (thin && y && pb[v] != ~0u && (*thin)[pb[v]]) y = nullptr; if (!x) x = y; if (!y) y = x; i32 m = 0; i16* o = L + v * G; for (u32 k = 0; k < G; k++) { const int g = k < 6 ? (int)k : mmin(9, 6 + (int)(k - 6) / 4); const i32 p = x ? ((i32)x[k] + y[k] + 1) >> 1 : 0, d = M.v[g][x ? magOf(m) : 4].io(c, (i32)o[k] - p); o[k] = (i16)(p + d); m = (m * 3 + 4 * (d < 0 ? -d : d) + 2) >> 2; } }
}
template <class C> void uvIO(C& c, PartModels& M, std::vector<i32>& uv, const std::vector<u32>& pa, const std::vector<u32>& pb) { for (size_t v = 0; v < uv.size() / 2; v++) for (size_t e = 0; e < 2; e++) { const i32 p = pa[v] == ~0u ? 0 : (uv[pa[v] * 2 + e] + uv[pb[v] * 2 + e]) >> 1; i32& q = uv[v * 2 + e]; q = sum(p, M.uv[e].io(c, q - p)); } }
template <class C> bool skinIO(C& c, PartModels& M, std::vector<JointSet>& S, std::vector<u32>& set, std::vector<u8>& w, const std::vector<u32>& pa, const std::vector<u32>& pb) {
    for (auto& s : S) for (u16& j : s.j) j = (u16)c.raw(j, 12); const int bits = S.size() > 1 ? 32 - __builtin_clz((u32)S.size() - 1) : 0;
    for (size_t v = 0; v < set.size(); v++) {
        const u32 a = pa[v], b = pb[v]; if (a != ~0u && c.bit(M.same[0], set[v] == set[a])) set[v] = set[a]; else if (b != ~0u && b != a && c.bit(M.same[1], set[v] == set[b])) set[v] = set[b]; else set[v] = c.raw(set[v], bits); if (set[v] >= S.size()) return false;
        const u8 *x = a != ~0u && set[a] == set[v] ? &w[a * 4] : nullptr, *y = b != ~0u && set[b] == set[v] ? &w[b * 4] : x; if (!x) x = y; int left = WQ; for (int e = 0; e < 3; e++) { const u16 j = S[set[v]].j[e + 1]; if (j == 0xfff) { w[v * 4 + (size_t)e + 1] = 0; continue; } const i32 p = x ? ((i32)x[e + 1] + y[e + 1] + 1) >> 1 : 0; const i32 q = p + M.w[x ? 0 : 1].io(c, (i32)w[v * 4 + (size_t)e + 1] - p); if (q < 0 || q > left) return false; w[v * 4 + (size_t)e + 1] = (u8)q; left -= q; } w[v * 4] = (u8)left;
    }
    return true;
}
// 變形：第 k 條曲線在頂點 v 上往哪動；先猜成兩個鄰居的平均
template <class C> void basisIO(C& c, PartModels& M, std::vector<i32>& B, u32 K, const std::vector<u32>& row, const std::vector<u32>& pa, const std::vector<u32>& pb) {      // row[v]：B 的第幾列（~0：不會動）
    if (K) for (size_t v = 0; v < row.size(); v++) {
        if (row[v] == ~0u) continue; const u32 a = pa[v] == ~0u ? ~0u : row[pa[v]], b = pb[v] == ~0u ? ~0u : row[pb[v]]; i32* o = &B[(size_t)row[v] * K * 3]; const i32 *x = a != ~0u ? &B[(size_t)a * K * 3] : b != ~0u ? &B[(size_t)b * K * 3] : nullptr, *y = b != ~0u ? &B[(size_t)b * K * 3] : x; i32 m = 0;
        for (u32 k = 0; k < K; k++) { const int g = k < 8 ? (int)k : k < 16 ? 8 + (int)(k - 8) / 2 : k < 32 ? 12 + (int)(k - 16) / 4 : mmin(23, 16 + (int)(k - 32) / 8); for (int e = 0; e < 3; e++) { i32& q = o[k * 3 + (u32)e]; const i32 s = x ? x[k * 3 + (u32)e] + y[k * 3 + (u32)e] : 0, p = s >= 0 ? (s + 1) >> 1 : -((-s + 1) >> 1), d = M.v[g][x ? magOf(m) : 4].io(c, q - p); q = sum(p, d); m = (m * 3 + 4 * (d < 0 ? -d : d) + 2) >> 2; } }
    }
}
// 會變形的頂點屬於哪一塊：多半和鄰居同一塊
template <class C> bool bandIO(C& c, PartModels& M, std::vector<u32>& bd, u32 n, const std::vector<u32>& pa, const std::vector<u32>& pb) {      // bd[v]：~0 是不會動的
    const int bits = n > 1 ? 32 - __builtin_clz(n - 1) : 0; if (bits) for (size_t v = 0; v < bd.size(); v++) {
        if (bd[v] == ~0u) continue; const u32 a = pa[v] == ~0u ? ~0u : bd[pa[v]], b = pb[v] == ~0u ? ~0u : bd[pb[v]]; if (a != ~0u && c.bit(M.same[2], bd[v] == a)) bd[v] = a; else if (b != ~0u && b != a && c.bit(M.same[3], bd[v] == b)) bd[v] = b; else bd[v] = c.raw(bd[v], bits); if (bd[v] >= n) return false;
    }
    return true;
}
// 眼睛一帶：一根睫毛只有 0.1 公釐寬，一格 0.5 公釐會把它壓碎。細帶子（眉毛、睫毛）範圍裡的頂點，連同眼皮和眼珠，每個方向多存 4 個位元
const int FINE = 16;
std::vector<u8> eyeZone(const GeoQ& d, const CastPart& P) {
    const size_t N = d.verts(); std::vector<u8> in(N, 0); i32 lo[3] = {1 << 30, 1 << 30, 1 << 30}, hi[3] = {-(1 << 30), -(1 << 30), -(1 << 30)}; for (size_t v = 0; v < N; v++) if (P.isThin(d.at[v * CH + 7])) for (size_t e = 0; e < 3; e++) { lo[e] = mmin(lo[e], d.x[v * 3 + e]); hi[e] = mmax(hi[e], d.x[v * 3 + e]); }
    for (size_t v = 0; v < N; v++) { bool k = true; for (size_t e = 0; e < 3; e++) k &= d.x[v * 3 + e] >= lo[e] - 12 && d.x[v * 3 + e] <= hi[e] + 12; in[v] = k; } return in;
}
// 布：每個頂點各自四捨五入，布面會起細皺（相鄰兩面的夾角差了快一倍）。在四捨五入的範圍內往鄰居的平均靠：不多花位元組，皺紋就不見了
void ironOut(std::vector<f32>& X, const std::vector<i32>& Q, size_t K, const std::vector<u32>& row, size_t n, const GeoQ& d) {      // X、Q：頂點 × K × 3，單位是一格
    struct E { u32 a, b; f32 w; }; std::vector<E> es; std::vector<f32> tot(n, 0); for (size_t i = 0; i < d.idx.size(); i += 3) for (size_t e = 0; e < 3; e++) { const u32 a = d.idx[i + e], b = d.idx[i + (e + 1) % 3], x = row[a], y = row[b]; if (x == ~0u || y == ~0u) continue; f32 l = 0; for (size_t q = 0; q < 3; q++) l += sq((f32)(d.x[a * 3 + q] - d.x[b * 3 + q])); const f32 w = 1 / (sqrtf(l) * d.step + 0.002f); es.push_back({x, y, w}); tot[x] += w; tot[y] += w; }
    const size_t D = K * 3; std::vector<f32> S(X.size()); for (int it = 0; it < 3; it++) { std::fill(S.begin(), S.end(), 0.0f); for (auto& e : es) { const f32 *a = &X[e.a * D], *b = &X[e.b * D]; f32 *p = &S[e.a * D], *q = &S[e.b * D]; for (size_t k = 0; k < D; k++) p[k] += b[k] * e.w, q[k] += a[k] * e.w; } for (size_t v = 0; v < n; v++) if (tot[v] > 0) { const f32 r = 1 / tot[v]; f32* x = &X[v * D]; const f32* s = &S[v * D]; const i32* q = &Q[v * D]; for (size_t k = 0; k < D; k++) x[k] = mclamp(s[k] * r, (f32)q[k] - 0.5f, (f32)q[k] + 0.5f); } }
}
}  // namespace
// 眉毛、睫毛那種細帶子：光抄離它最近的皮膚的
void CastPart::borrow(u32 G) {
    const Mesh& m = mesh; const size_t N = m.verts(); const f32 cell = 0.004f; std::map<std::array<i32, 3>, std::vector<u32>> at; auto key = [&](Vec3 p) { return std::array<i32, 3>{(i32)floorf(p.x / cell), (i32)floorf(p.y / cell), (i32)floorf(p.z / cell)}; }; Box3 b; for (size_t v = 0; v < N; v++) if (isThin(m.aux[v])) b.add(m.p[v]); b.lo -= Vec3(0.03f); b.hi += Vec3(0.03f);
    std::vector<u32> all; for (u32 v = 0; v < (u32)N; v++) { const Vec3 p = m.p[v]; if (isThin(m.aux[v]) || p.x < b.lo.x || p.y < b.lo.y || p.z < b.lo.z || p.x > b.hi.x || p.y > b.hi.y || p.z > b.hi.z) continue; at[key(p)].push_back(v); all.push_back(v); } if (all.empty()) return; u64 steps = 0;      // 全部擠在一點的話會是個數的平方：太久就不找了
    for (size_t v = 0; v < N; v++) if (isThin(m.aux[v])) { const Vec3 p = m.p[v]; const auto k = key(p); f32 d = 1e9f; u32 best = ~0u; for (int R = 1; R <= 2 && best == ~0u; R++) for (int z = -R; z <= R; z++) for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) { const auto it = at.find({k[0] + x, k[1] + y, k[2] + z}); if (it != at.end()) { steps += it->second.size(); for (u32 q : it->second) if (const f32 l = len2(m.p[q] - p); l < d) d = l, best = q; } } if (best == ~0u) { steps += all.size(); for (u32 q : all) if (const f32 l = len2(m.p[q] - p); l < d) d = l, best = q; } if (best == ~0u || steps > 1u << 27) return; std::copy_n(&glow[(size_t)best * G], G, &glow[v * G]); }
}
std::string packCastTime(const LiveCast& L, CastTimeCost* cost) { LiveCast c = L; Enc e; timeIO(e, c, cost); return e.done(); }
bool unpackCastTime(const void* d, size_t n, LiveCast& L) { Dec c(d, n); if (!timeIO(c, L, nullptr) || L.glows > CAST_GLOWS) return false; L.solve(); return true; }

std::string packCastPart(const CastPart& P, f32 step, f32 bstep, CastCost* cost) {
    const Mesh& m = P.mesh; const size_t V = m.verts(); GeoQ g; Box3 bb; for (auto& p : m.p) bb.add(p); g.org = bb.center(); g.step = step; g.nbits = 8; g.chans = CH;
    for (size_t v = 0; v < V; v++) {
        for (int k = 0; k < 3; k++) g.x.push_back(rnd((m.p[v][k] - g.org[k]) / step)); const Vec2 o = octEnc(m.n[v]); g.n.push_back((i8)rnd(o.x * 127)); g.n.push_back((i8)rnd(o.y * 127)); const u32 c = m.c[v], a = m.aux[v]; auto q = [](u32 x, int s, int bits) { return (u8)((((x >> s) & 255) * ((1u << bits) - 1) + 127) / 255); };
        const u8 at[CH] = {(u8)c, (u8)(c >> 8), (u8)(c >> 16), q(c, 24, 4), q(a, 8, 5), q(a, 16, 5), q(a, 24, 5), (u8)(a & 255), (u8)(v < P.moving)}; g.at.insert(g.at.end(), at, at + CH);
    }
    g.idx = m.idx; std::vector<u32> ord; const std::string geo = encodeGeo(g, &ord); GeoQ d; if (!decodeGeo(geo.data(), geo.size(), d)) return ""; const size_t N = d.verts(); std::vector<u32> pa, pb; besides(d.idx, N, pa, pb);
    // 蒙皮：把出現過的骨頭組合列成表
    std::vector<JointSet> S; std::map<std::array<u16, 4>, u32> find; std::vector<u32> set(N); std::vector<u8> w(N * 4);
    for (size_t v = 0; v < N; v++) {
        Skin4 s = m.skin[ord[v]]; std::array<int, 4> q; int left = WQ, k0 = 0; for (int e = 0; e < 4; e++) { q[(size_t)e] = s.w[e] > 0 ? rnd(s.w[e] * WQ) : 0; left -= q[(size_t)e]; if (s.w[e] > s.w[k0]) k0 = e; } q[(size_t)k0] += left; std::array<std::pair<u16, int>, 4> z; int n = 0; for (int e = 0; e < 4; e++) if (q[(size_t)e] > 0) z[(size_t)n++] = {s.j[e], q[(size_t)e]};
        std::sort(z.begin(), z.begin() + n); std::array<u16, 4> j; for (int e = 0; e < 4; e++) j[(size_t)e] = e < n ? z[(size_t)e].first : 0xfff; auto it = find.find(j); if (it == find.end()) { it = find.emplace(j, (u32)S.size()).first; S.push_back({{j[0], j[1], j[2], j[3]}}); } set[v] = it->second; for (int e = 0; e < 4; e++) w[v * 4 + (size_t)e] = e < n ? (u8)z[(size_t)e].second : 0;
    }
    const u32 nb = (u32)P.band.size(); std::vector<u32> bd(N, ~0u); for (size_t v = 0; v < N; v++) if (ord[v] < P.moving) { u32 b = 0; while (b < nb && ord[v] >= P.band[b].first + P.band[b].count) b++; if (b == nb) return ""; bd[v] = b; }
    std::unique_ptr<PartModels> M(new PartModels); Enc c; f32 bs = bstep; u32 gl = (u32)geo.size(); raw32(c, gl); for (u32 x : {P.mat, nb, (u32)P.cloth, (u32)P.actor, (u32)S.size(), (u32)P.uvStep.size()}) c.raw(x, 16); for (auto& b : P.band) { c.raw(b.comp, 16); c.raw(b.comps, 16); } f32IO(c, bs); raw32(c, P.thin); for (f32 u : P.uvStep) f32IO(c, u);
    { const std::vector<u8> in = eyeZone(d, P); for (size_t v = 0; v < N; v++) if (in[v]) for (size_t e = 0; e < 3; e++) c.raw((u32)mclamp(rnd((m.p[ord[v]][(int)e] - g.org[(int)e]) / step * FINE) - d.x[v * 3 + e] * FINE + FINE / 2, 0, FINE - 1), 4); }
    std::vector<i32> uv(N * 2, 0); for (size_t v = 0; v < N; v++) { const u32 k = m.aux[ord[v]] & 255; const f32 st = k < P.uvStep.size() ? P.uvStep[k] : 0; if (st > 0) { uv[v * 2] = rnd(m.uv[ord[v]].x / st); uv[v * 2 + 1] = rnd(m.uv[ord[v]].y / st); } } uvIO(c, *M, uv, pa, pb);
    skinIO(c, *M, S, set, w, pa, pb); const f64 t = sizeNow(c); bandIO(c, *M, bd, nb, pa, pb);
    const f32* D = P.basis.data(); for (u32 b = 0; b < nb; b++) { const CastBand& q = P.band[b]; std::vector<u32> row(N, ~0u); std::vector<i32> B((size_t)q.count * q.comps * 3); u32 r = 0; for (size_t v = 0; v < N; v++) if (bd[v] == b) { for (u32 k = 0; k < q.comps; k++) for (u32 e = 0; e < 3; e++) B[((size_t)r * q.comps + k) * 3 + e] = rnd(D[((size_t)k * q.count + ord[v] - q.first) * 3 + e] / bstep); row[v] = r++; } basisIO(c, *M, B, q.comps, row, pa, pb); D += (size_t)q.count * q.comps * 3; }
    const f64 t2 = sizeNow(c);
    const u32 sides = P.cloth ? 2 : 1, G = V ? (u32)(P.glow.size() / (V * sides)) : 0; c.raw(G, 8); if (G) { std::vector<u8> th(N); for (size_t v = 0; v < N; v++) th[v] = P.isThin(m.aux[ord[v]]); std::unique_ptr<GlowModels> Q(new GlowModels); std::vector<i16> L(N * G); for (u32 sd = 0; sd < sides; sd++) { for (size_t v = 0; v < N; v++) memcpy(&L[v * G], &P.glow[(sd * V + ord[v]) * G], G * 2); glowIO(c, *Q, L.data(), N, G, pa, pb, &th); } }
    if (cost) { cost->mesh += (f64)geo.size(); cost->skin += t; cost->basis += t2 - t; cost->glow += sizeNow(c) - t2; } return geo + c.done() + std::string((const char*)&gl, 4);
}
bool unpackCastPart(const void* data, size_t n, CastPart& P) {
    if (n < 8) return false; u32 gl; memcpy(&gl, (const u8*)data + n - 4, 4); if (gl > n - 4) return false; GeoQ d; if (!decodeGeo(data, gl, d) || d.chans != CH) return false; Dec c((const u8*)data + gl, n - 4 - gl); if (raw32(c, 0) != gl) return false; u32 h[6]; for (u32& x : h) x = c.raw(0, 16); if (h[1] > 255) return false; std::vector<CastBand> band(h[1]); for (auto& b : band) { b = {0, 0, c.raw(0, 16), c.raw(0, 16)}; } f32 bs = 1; f32IO(c, bs); if (h[5] > 255) return false; P = CastPart(); P.thin = raw32(c, 0); std::vector<f32> us(h[5]); bool ok = sane(bs, 1e3f); for (f32& u : us) { f32IO(c, u); ok = ok && sane(u, 1e3f); } if (!ok || (u64)h[1] * d.verts() > 1u << 26) return false;
    const size_t N = d.verts(); if (!h[4]) return false; std::vector<Vec3> at(N); for (size_t v = 0; v < N; v++) at[v] = Vec3((f32)d.x[v * 3], (f32)d.x[v * 3 + 1], (f32)d.x[v * 3 + 2]); { const std::vector<u8> in = eyeZone(d, P); for (size_t v = 0; v < N; v++) if (in[v]) for (int e = 0; e < 3; e++) at[v][e] += (f32)((i32)c.raw(0, 4) - FINE / 2) / FINE; }
    for (auto& b : band) if (b.comps > 512) return false; std::vector<u32> pa, pb, set(N), to(N), bd(N, ~0u); besides(d.idx, N, pa, pb); std::vector<u8> w(N * 4); std::vector<JointSet> S(h[4]); std::unique_ptr<PartModels> M(new PartModels); std::vector<i32> uv(N * 2, 0); uvIO(c, *M, uv, pa, pb); if (!skinIO(c, *M, S, set, w, pa, pb)) return false;
    P.uvStep = us; P.mat = h[0]; P.cloth = (u8)h[2]; P.actor = (i32)h[3]; for (size_t v = 0; v < N; v++) if (d.at[v * CH + 8]) { bd[v] = 0; P.moving++; } if ((P.moving && band.empty()) || !bandIO(c, *M, bd, (u32)band.size(), pa, pb)) return false;
    // 會動的排前面，照塊排
    { u64 all = 0; u32 at = 0; for (u32 b = 0; b < (u32)band.size(); b++) { CastBand& q = band[b]; q.first = at; std::vector<u32> row(N, ~0u); for (size_t v = 0; v < N; v++) if (bd[v] == b) { row[v] = q.count++; to[v] = at++; } if ((all += (u64)q.count * q.comps) > 1u << 22 || c.dry()) return false; std::vector<i32> B((size_t)q.count * q.comps * 3); basisIO(c, *M, B, q.comps, row, pa, pb); std::vector<f32> X(B.begin(), B.end()); if (P.cloth) ironOut(X, B, q.comps, row, q.count, d); const size_t o = P.basis.size(); P.basis.resize(o + B.size()); for (size_t v = 0; v < q.count; v++) for (u32 k = 0; k < q.comps; k++) for (u32 e = 0; e < 3; e++) P.basis[o + (k * (size_t)q.count + v) * 3 + e] = X[(v * q.comps + k) * 3 + e] * bs; } P.band = band; for (size_t v = 0; v < N; v++) if (bd[v] == ~0u) to[v] = at++; }
    const u32 G = c.raw(0, 8), sides = P.cloth ? 2 : 1; std::vector<i16> L[2]; if ((u64)N * G * sides > 1u << 23 || c.dry()) return false; if (G) { std::vector<u8> th(N); for (size_t v = 0; v < N; v++) th[v] = P.isThin(d.at[v * CH + 7]); std::unique_ptr<GlowModels> Q(new GlowModels); for (u32 sd = 0; sd < sides; sd++) { L[sd].resize(N * G); glowIO(c, *Q, L[sd].data(), N, G, pa, pb, &th); } P.glow.resize(N * G * sides); }
    Mesh& m = P.mesh; m.p.resize(N); m.n.resize(N); m.c.resize(N); m.aux.resize(N); m.uv.resize(N); m.skin.resize(N); auto up = [](u32 v, int bits) { return v * 255 / ((1u << bits) - 1); };
    for (size_t v = 0; v < N; v++) { const u32 o = to[v]; const u8* a = &d.at[v * CH]; for (u32 sd = 0; G && sd < sides; sd++) memcpy(&P.glow[(sd * N + o) * G], &L[sd][v * G], G * 2); m.p[o] = d.org + at[v] * d.step; m.n[o] = octDec(Vec2((f32)d.n[v * 2] / 127, (f32)d.n[v * 2 + 1] / 127)); m.c[o] = (u32)a[0] | (u32)a[1] << 8 | (u32)a[2] << 16 | up(a[3], 4) << 24; m.aux[o] = a[7] | up(a[4], 5) << 8 | up(a[5], 5) << 16 | up(a[6], 5) << 24; const f32 st = a[7] < us.size() ? us[a[7]] : 0; m.uv[o] = Vec2((f32)uv[v * 2], (f32)uv[v * 2 + 1]) * st;
        Skin4 s; for (int e = 0; e < 4; e++) { const u16 j = S[set[v]].j[e]; s.j[e] = j == 0xfff ? 0 : j; s.w[e] = j == 0xfff ? 0 : (f32)w[v * 4 + (size_t)e] / WQ; } m.skin[o] = s; }
    m.idx.resize(d.idx.size()); for (size_t k = 0; k < d.idx.size(); k++) m.idx[k] = to[d.idx[k]];
    if (G && P.thin) P.borrow(G); P.ready(); return true;
}

// ───────────────────────────── 打包：頭髮 ─────────────────────────────
namespace {
struct HairModels { Num p[3][3], n[2], rank[2], cnt, gd, w[4], s[3]; PartModels b; Bit matte; GlowModels glow; };
const f32 HSTEP = 0.0005f, SSTEP = 0.0008f;                                    // 引導髮位置、髮根位置的一格
template <class C> bool hairIO(C& c, CastHair& h, std::vector<i32>& X, std::vector<i32>& B, std::vector<i32>& S, f32& bs) {
    std::unique_ptr<HairModels> M(new HairModels); u32 G = (u32)h.n.size(), T = (u32)h.tuft.size(); u32* u[] = {&h.mat, &h.mat2, &h.comp, &h.comps, &h.pts, &h.segs, &h.bone, &G}; for (u32* x : u) *x = c.raw(*x, 16); h.actor = (i32)c.raw((u32)h.actor, 16); for (f32* x : {&h.clump, &h.waveLen, &h.width, &h.taper, &h.bulge, &h.spread, &h.beard, &bs}) { f32IO(c, *x); if (!C::W && !sane(*x)) return false; } h.pull = c.raw(h.pull, 2); T = raw32(c, T); h.count = raw32(c, h.count);
    if (h.pts < 2 || h.pts > 64 || G > 20000 || h.comps > 512 || T > 1u << 20 || (u64)G * h.pts * h.comps > 1u << 22 || (!C::W && (h.segs < 1 || h.segs > 255 || h.count > 1u << 22 || (T && !G) || c.dry()))) return false; const u32 P = h.pts, K = h.comps; h.n.resize(G); h.len.resize(G); h.tuft.resize(T); X.resize((size_t)G * P * 3); B.resize((size_t)G * P * K * 3);
    for (auto& a : h.q) { f32IO(c, a[0]); f32IO(c, a[16]); if (!C::W && (!sane(a[0]) || !sane(a[16]))) return false; const f32 lo = a[0], sp = a[16] - a[0]; for (int i = 1; i < 16; i++) { u32 v = 0; if constexpr (C::W) v = sp > 0 ? (u32)mclamp(rnd((a[i] - lo) / sp * 255), 0, 255) : 0; a[i] = lo + sp * (f32)c.raw(v, 8) / 255; } }
    // 引導髮：根部和前一根比；往下每一點照前兩點直直延伸
    std::vector<u32> pa((size_t)G * P), pb((size_t)G * P), row((size_t)G * P);
    for (u32 g = 0; g < G; g++) {
        if (c.dry()) return false; for (u32 k = 0; k < P; k++) { i32* x = &X[((size_t)g * P + k) * 3]; for (u32 e = 0; e < 3; e++) { const i32 p = k == 0 ? (g ? X[(size_t)(g - 1) * P * 3 + e] : 0) : k == 1 ? x[(i32)e - 3] : 2 * x[(i32)e - 3] - x[(i32)e - 6]; x[e] = sum(p, M->p[e][mmin(k, 2u)].io(c, x[e] - p)); } }
        i32 near = -1; i64 nd = 1ll << 60; const i32* r = &X[(size_t)g * P * 3]; for (u32 o = 0; o < g; o++) { const i32* q = &X[(size_t)o * P * 3]; const i64 d = (i64)(r[0] - q[0]) * (r[0] - q[0]) + (i64)(r[1] - q[1]) * (r[1] - q[1]) + (i64)(r[2] - q[2]) * (r[2] - q[2]); if (d < nd) nd = d, near = (i32)o; }
        for (u32 k = 0; k < P; k++) { const size_t v = (size_t)g * P + k; row[v] = (u32)v; pa[v] = k ? (u32)v - 1 : near >= 0 ? (u32)near * P : ~0u; pb[v] = near >= 0 ? (u32)near * P + k : pa[v]; }
        Vec2 o = octEnc(h.n[g]); i32 a = 0, b = 0; if constexpr (C::W) { a = rnd(o.x * 63); b = rnd(o.y * 63); } a = M->n[0].io(c, a); b = M->n[1].io(c, b); h.n[g] = octDec(Vec2((f32)a / 63, (f32)b / 63)); h.len[g] = (f32)M->w[0].io(c, rnd(h.len[g] * 1000)) / 1000;
    }
    basisIO(c, M->b, B, K, row, pa, pb);
    { const u32 L = c.raw(G ? (u32)(h.glow.size() / ((size_t)G * P)) : 0, 8); if ((u64)G * P * L > 1u << 23 || c.dry()) return false; h.glow.resize((size_t)G * P * L); if (L) glowIO(c, M->glow, h.glow.data(), (size_t)G * P, L, pa, pb); }
    // 哪三根一組：第二、三根用「離第一根第幾近」說
    u64 sorts = 0, roots = 0; u32 last = 0; std::vector<u32> rk; u32 of = ~0u; auto sortBy = [&](u32 g) { if (g == of) return; of = g; std::vector<std::pair<i64, u32>> z; const i32* r = &X[(size_t)g * P * 3]; for (u32 o = 0; o < G; o++) { const i32* q = &X[(size_t)o * P * 3]; z.push_back({(i64)(r[0] - q[0]) * (r[0] - q[0]) + (i64)(r[1] - q[1]) * (r[1] - q[1]) + (i64)(r[2] - q[2]) * (r[2] - q[2]), o}); } std::sort(z.begin(), z.end()); rk.clear(); for (auto& e : z) rk.push_back(e.second); };
    for (auto& t : h.tuft) { t.g[0] = last + (u32)M->gd.io(c, (i32)(t.g[0] - last)); last = t.g[0]; if (last >= G || (last != of && (sorts += G) > 1u << 25) || c.dry()) return false; sortBy(last); for (int e = 1; e < 3; e++) { i32 r = 0; if constexpr (C::W) r = (i32)(std::find(rk.begin(), rk.end(), t.g[e]) - rk.begin()); r = M->rank[e - 1].io(c, r); if (r < 0 || r >= (i32)G) return false; t.g[e] = rk[(size_t)r]; } t.n = (u32)M->cnt.io(c, (i32)t.n - 1) + 1; if (!C::W && (t.n < 1 || (roots += t.n) > 1u << 20)) return false; t.matte = c.bit(M->matte, t.matte); }
    if (h.pull) {                                                          // 髮根：在第一根引導髮的切面上，從三根的重心（近的重一點）算起
        size_t ns = 0; for (auto& t : h.tuft) ns += t.n; if (ns > 1u << 20) return false; if constexpr (C::W) { if (h.seed.size() != ns) return false; } S.resize(ns * 3); h.seed.resize(ns); size_t at = 0;
        for (auto& t : h.tuft) {
            Vec3 G3[3]; for (int e = 0; e < 3; e++) { const i32* x = &X[(size_t)t.g[e] * P * 3]; G3[e] = Vec3((f32)x[0], (f32)x[1], (f32)x[2]) * HSTEP; } const Vec3 N = h.n[t.g[0]], X1 = perp(N), Y1 = cross(N, X1); const Vec3 o = G3[1] * 0.28f + G3[2] * 0.17f - G3[0] * 0.45f; const f32 oa = dot(o, X1), ob = dot(o, Y1);
            for (u32 i = 0; i < t.n; i++, at++) { i32* q = &S[at * 3]; if constexpr (C::W) { const Vec3 d = h.seed[at] - G3[0]; const f32 a = dot(d, X1), b = dot(d, Y1); q[0] = rnd((a - oa) / SSTEP); q[1] = rnd((b - ob) / SSTEP); q[2] = rnd((dot(d, N) + h.bulge * (a * a + b * b)) / SSTEP); } for (int e = 0; e < 3; e++) q[e] = M->s[e].io(c, q[e]); if constexpr (!C::W) { const f32 a = oa + (f32)q[0] * SSTEP, b = ob + (f32)q[1] * SSTEP; h.seed[at] = G3[0] + X1 * a + Y1 * b + N * ((f32)q[2] * SSTEP - h.bulge * (a * a + b * b)); } }
        }
    }
    return !c.dry();
}
}  // namespace
std::string packCastHair(const CastHair& H, f32 bs) {
    CastHair h = H; std::vector<i32> X, B, S; for (auto& p : h.rest) for (int e = 0; e < 3; e++) X.push_back(rnd(p[e] / HSTEP)); const size_t V = h.rest.size(); B.resize(V * h.comps * 3); for (size_t v = 0; v < V; v++) for (u32 k = 0; k < h.comps; k++) for (u32 e = 0; e < 3; e++) B[(v * h.comps + k) * 3 + e] = rnd(h.basis[((size_t)k * V + v) * 3 + e] / bs); Enc c; hairIO(c, h, X, B, S, bs); return c.done();
}
bool unpackCastHair(const void* d, size_t n, CastHair& h) {
    h = CastHair(); Dec c(d, n); std::vector<i32> X, B, S; f32 bs = 1; if (!hairIO(c, h, X, B, S, bs)) return false; for (i32 v : X) if (v > 20000000 || v < -20000000) return false; for (Vec3 p : h.seed) if (!sane(p.x, 1e4f) || !sane(p.y, 1e4f) || !sane(p.z, 1e4f)) return false;      // 離骨頭十公里以內
    const size_t V = X.size() / 3; h.rest.resize(V); for (size_t v = 0; v < V; v++) h.rest[v] = Vec3((f32)X[v * 3], (f32)X[v * 3 + 1], (f32)X[v * 3 + 2]) * HSTEP; h.basis.resize(B.size()); for (size_t v = 0; v < V; v++) for (u32 k = 0; k < h.comps; k++) for (u32 e = 0; e < 3; e++) h.basis[((size_t)k * V + v) * 3 + e] = (f32)B[(v * h.comps + k) * 3 + e] * bs; return true;
}
// 包和包之間的編號對不對得上：一包一包各自解得開，合起來還是可能指到沒有的骨頭、角色、材質
bool LiveCast::linked(const std::vector<f32>& mats, u32 castMat) const {
    if (parts.empty() && hairs.empty()) return true; const size_t B = bones.size(), M = mats.size() / 24; if (frames < 1 || !B || turn.size() != (size_t)frames * B || path.size() != (size_t)frames * actors.size() || castMat > M) return false;
    auto curves = [&](u32 a, u32 n) { return (u64)a + n <= comps; }; auto mat = [&](u32 k) { return (u64)castMat + k < M; }; auto who = [&](i32 a) { return a >= 0 && (size_t)a < actors.size(); };
    for (auto& p : parts) {
        if (!who(p.actor)) return false; for (auto& b : p.band) if (!curves(b.comp, b.comps)) return false;
        for (auto& s : p.mesh.skin) for (int e = 0; e < 4; e++) if (s.j[e] >= B) return false; for (u32 a : p.mesh.aux) if (!mat(p.mat + (a & 255))) return false;
    }
    for (auto& h : hairs) if (!who(h.actor) || h.bone >= B || !curves(h.comp, h.comps) || !mat(h.mat) || !mat(h.mat2)) return false; return true;
}
bool LiveCast::takeTime(const void* d, size_t n) { LiveCast t; if (!unpackCastTime(d, n, t)) return false; t.parts.swap(parts); t.hairs.swap(hairs); *this = std::move(t); return true; }

// 代表點通常就在兩眼中間往前四公分；有的人不是（打包時是從全場的骨頭裡挑一根最跟得住頭的來記，挑到的不一定是頭骨），那就從嘴唇往回推。頭怎麼動也看嘴唇的骨頭
CastFace faceOf(const Mesh& M, const std::vector<u8>& skin, Vec3 at) {
    CastFace f; if (M.skin.size() != M.p.size()) return f; Vec3 lo(9, 9, 9), hi(-9, -9, -9); std::map<u32, int> on; std::vector<u32> up, low;
    for (u32 v = 0; v < (u32)M.p.size(); v++) if (skin[v] && (M.aux[v] >> 16 & 255) > 100) { lo = vmin(lo, M.p[v]); hi = vmax(hi, M.p[v]); on[M.skin[v].j[0]]++; if (fabsf(M.p[v].x) < 0.012f) { if (M.n[v].y < -0.2f) up.push_back(v); else if (M.n[v].y > 0.2f) low.push_back(v); } }
    if (on.empty()) return f; int most = 0; for (auto& k : on) if (k.second > most) { most = k.second; f.bone = (i32)k.first; }
    const Vec3 c = (lo + hi) * 0.5f, d = at - c; f.eye = fabsf(d.x) > 0.015f || d.y < 0.05f || d.y > 0.11f || d.z < 0.03f || d.z > 0.11f ? c + Vec3(0, 0.077f, 0.068f) : at;
    f32 best = 0.02f; for (u32 a : up) for (u32 b : low) { const Vec3 e = M.p[a] - M.p[b]; const f32 s = len(e) + 0.3f * (fabsf(M.p[a].x) + fabsf(e.x)); if (e.y > -0.002f && s < best) { best = s; f.up = (i32)a; f.low = (i32)b; f.shut = len(e); } }
    return f;
}

}  // namespace i2m
