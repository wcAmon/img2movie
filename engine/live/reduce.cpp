#include "reduce.h"

namespace i2m {
namespace {
struct D3 { f64 x = 0, y = 0, z = 0; D3() {} D3(f64 a, f64 b, f64 c) : x(a), y(b), z(c) {} explicit D3(Vec3 v) : x(v.x), y(v.y), z(v.z) {} };
inline D3 operator-(D3 a, D3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline D3 operator+(D3 a, D3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline D3 operator*(D3 a, f64 s) { return {a.x * s, a.y * s, a.z * s}; }
inline f64 dot(D3 a, D3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline D3 cross(D3 a, D3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline D3 norm(D3 a) { const f64 l = sqrt(dot(a, a)); return l > 1e-30 ? a * (1 / l) : D3(0, 1, 0); }

struct Tri { u32 v[3]; f32 e[4]; Vec3 n; bool dead = false, dirty = false; };
struct Vtx { D3 p; f64 err = 0; u32 start = 0, count = 0; bool border = false; };
struct Ref { u32 t, k; };
}  // namespace

// 每個頂點的帳本 q（11 + 4K 個數）：[0..5] 二次項、[6..8] 一次項、[9] 常數、[10] 面積；之後每個屬性 (G, D)：面積加權的梯度和截距。
// 位置 p 的誤差＝pᵀAp + 2b·p + c − Σ(G·p + D)²/W，也就是「每個屬性都取最好的值」之後還差多少（Hoppe 1999 的寫法）
void reduceMesh(std::vector<Vec3>& P, std::vector<u32>& idx, std::vector<f32>& at, int K, std::vector<u32>& tag, const std::vector<f32>& imp, const ReduceOpt& o) {
    const size_t nv = P.size(), S = 11 + 4 * (size_t)K, KK = (size_t)K; if (idx.size() / 3 <= o.least) return;
    Box3 bb; for (auto& v : P) bb.add(v); const D3 org(bb.center());
    std::vector<Vtx> V(nv); std::vector<Tri> T(idx.size() / 3); std::vector<Ref> R; std::vector<f64> Q(nv * S, 0.0);
    for (size_t i = 0; i < nv; i++) V[i].p = D3(P[i]) - org;
    for (size_t i = 0; i < T.size(); i++) for (int k = 0; k < 3; k++) T[i].v[k] = idx[i * 3 + (size_t)k];
    auto refs = [&] { for (auto& v : V) v.start = v.count = 0; for (auto& t : T) for (u32 k : t.v) V[k].count++; u32 s = 0; for (auto& v : V) { v.start = s; s += v.count; v.count = 0; } R.resize(T.size() * 3); for (u32 i = 0; i < T.size(); i++) for (u32 k = 0; k < 3; k++) { Vtx& v = V[T[i].v[k]]; R[v.start + v.count++] = {i, k}; } };
    refs();
    auto addPlane = [&](f64* q, D3 n, f64 d, f64 w) { q[0] += w * n.x * n.x; q[1] += w * n.x * n.y; q[2] += w * n.x * n.z; q[3] += w * n.y * n.y; q[4] += w * n.y * n.z; q[5] += w * n.z * n.z; q[6] += w * n.x * d; q[7] += w * n.y * d; q[8] += w * n.z * d; q[9] += w * d * d; };
    std::vector<f64> tq(S);
    for (auto& t : T) {
        const D3 a = V[t.v[0]].p, e1 = V[t.v[1]].p - a, e2 = V[t.v[2]].p - a, N = cross(e1, e2); const f64 nn = dot(N, N), A = 0.5 * sqrt(nn); const D3 n = norm(N); t.n = Vec3((f32)n.x, (f32)n.y, (f32)n.z);
        if (A < 1e-14) continue; f64 w = A / 3; if (!imp.empty()) w *= (imp[t.v[0]] + imp[t.v[1]] + imp[t.v[2]]) / 3.0; if (w <= 0) w = 1e-14;
        std::fill(tq.begin(), tq.end(), 0.0); addPlane(tq.data(), n, -dot(n, a), w * o.wPos * o.wPos); tq[10] = w;
        const D3 u = cross(e2, N) * (1 / nn), v = cross(N, e1) * (1 / nn);
        for (size_t j = 0; j < KK; j++) { const f64 s0 = at[t.v[0] * KK + j], d1 = at[t.v[1] * KK + j] - s0, d2 = at[t.v[2] * KK + j] - s0; const D3 g = u * d1 + v * d2; const f64 d = s0 - dot(g, a); addPlane(tq.data(), g, d, w); f64* z = &tq[11 + 4 * j]; z[0] = w * g.x; z[1] = w * g.y; z[2] = w * g.z; z[3] = w * d; }
        for (u32 k : t.v) { f64* q = &Q[k * S]; for (size_t j = 0; j < S; j++) q[j] += tq[j]; }
    }
    // 邊緣（只屬於一個三角形的邊）：加一面垂直的牆，輪廓才不會縮
    { std::unordered_map<u64, i32> E; E.reserve(T.size() * 2); auto key = [](u32 a, u32 b) { return a < b ? (u64)a << 32 | b : (u64)b << 32 | a; }; for (auto& t : T) for (int k = 0; k < 3; k++) E[key(t.v[k], t.v[(k + 1) % 3])]++; for (auto& t : T) for (int k = 0; k < 3; k++) { const u32 a = t.v[k], b = t.v[(k + 1) % 3]; if (E[key(a, b)] != 1) continue; V[a].border = V[b].border = true; const D3 e = V[b].p - V[a].p, m = norm(cross(e, D3(t.n))); const f64 w = dot(e, e) * o.wPos * o.wPos * 0.5; addPlane(&Q[a * S], m, -dot(m, V[a].p), w); addPlane(&Q[b * S], m, -dot(m, V[a].p), w); } }
    // 把屬性最好的值代進去，變成只跟位置有關的二次式
    auto fold = [&](const f64* q, f64* r) { for (int j = 0; j < 10; j++) r[j] = q[j]; const f64 iw = q[10] > 0 ? 1 / q[10] : 0; for (size_t j = 0; j < KK; j++) { const f64 *z = q + 11 + 4 * j, x = z[0] * iw, y = z[1] * iw, c = z[2] * iw, d = z[3] * iw; r[0] -= x * z[0]; r[1] -= x * z[1]; r[2] -= x * z[2]; r[3] -= y * z[1]; r[4] -= y * z[2]; r[5] -= c * z[2]; r[6] -= x * z[3]; r[7] -= y * z[3]; r[8] -= c * z[3]; r[9] -= d * z[3]; } };
    auto errAt = [](const f64* r, D3 p) { return r[0] * p.x * p.x + 2 * r[1] * p.x * p.y + 2 * r[2] * p.x * p.z + r[3] * p.y * p.y + 2 * r[4] * p.y * p.z + r[5] * p.z * p.z + 2 * (r[6] * p.x + r[7] * p.y + r[8] * p.z) + r[9]; };
    auto cost = [&](u32 a, u32 b, D3& p) -> f32 {
        f64 q[11 + 4 * 24], r[10]; const f64 *qa = &Q[a * S], *qb = &Q[b * S]; for (size_t j = 0; j < S; j++) q[j] = qa[j] + qb[j]; fold(q, r);
        const D3 pa = V[a].p, pb = V[b].p, mid = (pa + pb) * 0.5; const f64 base = V[a].err + V[b].err; f64 best = 1e300;
        auto tryP = [&](D3 x) { const f64 e = errAt(r, x); if (e < best) { best = e; p = x; } };
        const f64 c0 = r[3] * r[5] - r[4] * r[4], c1 = r[2] * r[4] - r[1] * r[5], c2 = r[1] * r[4] - r[2] * r[3], det = r[0] * c0 + r[1] * c1 + r[2] * c2, tr = r[0] + r[3] + r[5];
        if (V[a].border == V[b].border && fabs(det) > 1e-9 * tr * tr * tr) { const f64 k = -1 / det; const D3 x((c0 * r[6] + c1 * r[7] + c2 * r[8]) * k, (c1 * r[6] + (r[0] * r[5] - r[2] * r[2]) * r[7] + (r[1] * r[2] - r[0] * r[4]) * r[8]) * k, (c2 * r[6] + (r[1] * r[2] - r[0] * r[4]) * r[7] + (r[0] * r[3] - r[1] * r[1]) * r[8]) * k); const D3 d = x - mid, l = pa - pb; if (dot(d, d) < dot(l, l) * 2.0) tryP(x); }
        tryP(pa); tryP(pb); tryP(mid); return (f32)mmax(0.0, best - base);
    };
    auto tErr = [&](Tri& t) { D3 p; for (int k = 0; k < 3; k++) { const u32 a = t.v[k], b = t.v[(k + 1) % 3]; t.e[k] = tag[a] != tag[b] || V[a].border != V[b].border ? 1e30f : cost(a, b, p); } t.e[3] = mmin(t.e[0], mmin(t.e[1], t.e[2])); };
    parallelFor((T.size() + 511) / 512, [&](size_t i) { for (size_t j = i * 512, e = mmin(T.size(), j + 512); j < e; j++) tErr(T[j]); });
    size_t live = T.size(); std::vector<u8> d0, d1;
    auto flips = [&](D3 p, u32 a, u32 b, std::vector<u8>& del) {             // 收合後三角形會不會翻面或變成細條
        const Vtx& v = V[a]; for (u32 k = 0; k < v.count; k++) { const Ref& r = R[v.start + k]; const Tri& t = T[r.t]; del[k] = 0; if (t.dead) continue; const u32 x = t.v[(r.k + 1) % 3], y = t.v[(r.k + 2) % 3]; if (x == b || y == b) { del[k] = 1; continue; } const D3 e = norm(V[x].p - p), f = norm(V[y].p - p); if (fabs(dot(e, f)) > 0.9995) return true; if (dot(norm(cross(e, f)), D3(t.n)) < 0.45) return true; } return false; };
    auto move = [&](u32 to, u32 start, u32 count, const std::vector<u8>& del) { for (u32 k = 0; k < count; k++) { const Ref r = R[start + k]; Tri& t = T[r.t]; if (t.dead) continue; if (del[k]) { t.dead = true; live--; continue; } t.v[r.k] = to; t.dirty = true; const D3 n = norm(cross(V[t.v[1]].p - V[t.v[0]].p, V[t.v[2]].p - V[t.v[0]].p)); t.n = Vec3((f32)n.x, (f32)n.y, (f32)n.z); R.push_back(r); } };
    const int STEPS = 22;
    for (int it = 0; it < 60 && live > o.least; it++) {
        if (it && it % 3 == 0) { std::vector<Tri> k; k.reserve(live); for (auto& t : T) if (!t.dead) k.push_back(t); T.swap(k); refs(); }
        for (auto& t : T) t.dirty = false;
        const f32 th = o.rate * (it >= STEPS ? 1.0f : powf(2.0f, (it - STEPS) * 0.6f)); const size_t before = live;
        for (size_t i = 0; i < T.size() && live > o.least; i++) {
            if (T[i].dead || T[i].dirty || T[i].e[3] > th) continue;
            for (int k = 0; k < 3; k++) {
                if (T[i].e[k] > th) continue; const u32 a = T[i].v[k], b = T[i].v[(k + 1) % 3]; D3 p; cost(a, b, p);
                d0.assign(V[a].count, 0); d1.assign(V[b].count, 0); if (flips(p, a, b, d0) || flips(p, b, a, d1)) continue;
                V[a].p = p; f64 *qa = &Q[a * S], *qb = &Q[b * S]; for (size_t j = 0; j < S; j++) qa[j] += qb[j]; f64 r[10]; fold(qa, r); V[a].err = errAt(r, p);
                const u32 s = (u32)R.size(), sa = V[a].start, ca = V[a].count, sb = V[b].start, cb = V[b].count; move(a, sa, ca, d0); move(a, sb, cb, d1); V[a].start = s; V[a].count = (u32)R.size() - s;
                for (u32 q = 0; q < V[a].count; q++) tErr(T[R[s + q].t]);
                break;
            }
        }
        if (it > STEPS && (before - live) * 400 < before) break;
    }
    // 收拾：只留還在用的頂點；屬性取帳本裡最好的值
    std::vector<Vec3> np; std::vector<f32> na; std::vector<u32> nt, ni, map(nv, ~0u); ni.reserve(live * 3);
    for (auto& t : T) { if (t.dead) continue; for (u32 v : t.v) { if (map[v] == ~0u) { map[v] = (u32)np.size(); const D3 q = V[v].p, w = q + org; np.push_back(Vec3((f32)w.x, (f32)w.y, (f32)w.z)); nt.push_back(tag[v]); const f64* z = &Q[v * S]; for (size_t j = 0; j < KK; j++) na.push_back(z[10] > 1e-13 ? (f32)((z[11 + 4 * j] * q.x + z[12 + 4 * j] * q.y + z[13 + 4 * j] * q.z + z[14 + 4 * j]) / z[10]) : at[v * KK + j]); } ni.push_back(map[v]); } }
    P.swap(np); idx.swap(ni); at.swap(na); tag.swap(nt);
}

// 每一項的重要性：法線、顏色、髒、苔、縫
void lookReduce(Mesh& m, f32 rate, f32 imp) {
    const f32 wn = 0.55f, wc = 1.0f, wa = 0.45f, wm = 0.7f, wj = 0.4f; const int K = 9; std::vector<f32> at; at.reserve(m.p.size() * K); std::vector<u32> tag; auto S = [](u32 v, int s) { return ((v >> s) & 255) / 255.0f; };
    for (size_t i = 0; i < m.p.size(); i++) { const u32 c = m.c[i], a = m.aux[i]; const f32 v[K] = {m.n[i].x * wn, m.n[i].y * wn, m.n[i].z * wn, S(c, 0) * wc * 0.4f, S(c, 8) * wc, S(c, 16) * wc * 0.4f, S(c, 24) * wa, S(a, 8) * wm, S(a, 16) * wj}; at.insert(at.end(), v, v + K); tag.push_back(a & 255); }
    ReduceOpt o; o.rate = rate / imp; std::vector<Vec3> p = m.p; std::vector<u32> idx = m.idx; reduceMesh(p, idx, at, K, tag, {}, o); Mesh r; r.p = p; r.idx = idx; auto B = [](f32 x) { return (u32)(msat(x) * 255 + 0.5f); };
    for (size_t i = 0; i < p.size(); i++) { const f32* v = &at[i * K]; r.n.push_back(norm(Vec3(v[0], v[1], v[2]))); r.c.push_back(B(v[3] / wc / 0.4f) | B(v[4] / wc) << 8 | B(v[5] / wc / 0.4f) << 16 | B(v[6] / wa) << 24); r.aux.push_back(tag[i] | B(v[7] / wm) << 8 | B(v[8] / wj) << 16); r.uv.push_back(Vec2()); }
    m = std::move(r);
}

}  // namespace i2m
