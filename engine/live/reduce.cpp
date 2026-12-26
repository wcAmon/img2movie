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

struct Tri { u32 v[3]; f32 e[4]; Vec3 n; bool dead = false, dirty = false; i8 sg = 0; };      // sg：和頂點法線同向 1、反向 -1、看不出來 0
struct Vtx { D3 p, n; f64 err = 0; u32 start = 0, count = 0; bool border = false, hid = false; };
struct Ref { u32 t, k; };
}  // namespace

// 每個頂點的帳本 q（11 + 4K 個數）：[0..5] 二次項、[6..8] 一次項、[9] 常數、[10] 面積；之後每個屬性 (G, D)：面積加權的梯度和截距。
// 位置 p 的誤差＝pᵀAp + 2b·p + c − Σ(G·p + D)²/W，也就是「每個屬性都取最好的值」之後還差多少（Hoppe 1999 的寫法）
void reduceMesh(std::vector<Vec3>& P, std::vector<u32>& idx, std::vector<f32>& at, int K, std::vector<u32>& tag, const std::vector<f32>& imp, const ReduceOpt& o, const std::vector<u8>& hid) {
    const size_t nv = P.size(), S = 11 + 4 * (size_t)K, KK = (size_t)K; if (idx.size() / 3 <= o.least) return;
    Box3 bb; for (auto& v : P) bb.add(v); const D3 org(bb.center());
    std::vector<Vtx> V(nv); std::vector<Tri> T(idx.size() / 3); std::vector<Ref> R; std::vector<f64> Q(nv * S, 0.0);
    for (size_t i = 0; i < nv; i++) { V[i].p = D3(P[i]) - org; V[i].hid = !hid.empty() && hid[i]; }
    for (size_t i = 0; i < T.size(); i++) for (int k = 0; k < 3; k++) T[i].v[k] = idx[i * 3 + (size_t)k];
    auto refs = [&] { for (auto& v : V) v.start = v.count = 0; for (auto& t : T) for (u32 k : t.v) V[k].count++; u32 s = 0; for (auto& v : V) { v.start = s; s += v.count; v.count = 0; } R.resize(T.size() * 3); for (u32 i = 0; i < T.size(); i++) for (u32 k = 0; k < 3; k++) { Vtx& v = V[T[i].v[k]]; R[v.start + v.count++] = {i, k}; } };
    refs();
    auto addPlane = [&](f64* q, D3 n, f64 d, f64 w) { q[0] += w * n.x * n.x; q[1] += w * n.x * n.y; q[2] += w * n.x * n.z; q[3] += w * n.y * n.y; q[4] += w * n.y * n.z; q[5] += w * n.z * n.z; q[6] += w * n.x * d; q[7] += w * n.y * d; q[8] += w * n.z * d; q[9] += w * d * d; };
    // 每個頂點的屬性不可以超出「它代表的那些原始頂點」的範圍：最佳擬合是一條直線，資料太集中時會外推出離譜的法線或顏色
    std::vector<f32> lo(at.begin(), at.begin() + (std::ptrdiff_t)(nv * KK)), hi(lo); for (auto& t : T) for (u32 a : t.v) for (u32 b : t.v) if (a != b) for (size_t j = 0; j < KK; j++) { lo[a * KK + j] = mmin(lo[a * KK + j], at[b * KK + j]); hi[a * KK + j] = mmax(hi[a * KK + j], at[b * KK + j]); }
    std::vector<f64> tq(S);
    for (auto& t : T) {
        const D3 a = V[t.v[0]].p, e1 = V[t.v[1]].p - a, e2 = V[t.v[2]].p - a, N = cross(e1, e2); const f64 nn = dot(N, N), A = 0.5 * sqrt(nn); const D3 n = norm(N); t.n = Vec3((f32)n.x, (f32)n.y, (f32)n.z);
        if (A < 1e-14) continue; f64 w = A / 3; if (!imp.empty()) w *= (imp[t.v[0]] + imp[t.v[1]] + imp[t.v[2]]) / 3.0; if (w <= 0) w = 1e-14;
        std::fill(tq.begin(), tq.end(), 0.0); addPlane(tq.data(), n, -dot(n, a), w * o.wPos * o.wPos); tq[10] = w;
        const D3 u = cross(e2, N) * (1 / nn), v = cross(N, e1) * (1 / nn);
        for (size_t j = 0; j < KK; j++) { const f64 s0 = at[t.v[0] * KK + j], d1 = at[t.v[1] * KK + j] - s0, d2 = at[t.v[2] * KK + j] - s0; const D3 g = u * d1 + v * d2; const f64 d = s0 - dot(g, a); addPlane(tq.data(), g, d, w); f64* z = &tq[11 + 4 * j]; z[0] = w * g.x; z[1] = w * g.y; z[2] = w * g.z; z[3] = w * d; }
        for (u32 k : t.v) { f64* q = &Q[k * S]; for (size_t j = 0; j < S; j++) q[j] += tq[j]; }
    }
    // 三角形的方向要和頂點的法線一致（有些原模型的皮帶是反著繞的：記住原本是正還是反）
    if (o.nrm >= 0) { for (size_t i = 0; i < nv; i++) { const f32* z = &at[i * KK + (size_t)o.nrm]; V[i].n = norm(D3(z[0], z[1], z[2])); } for (auto& t : T) { const D3 m = V[t.v[0]].n + V[t.v[1]].n + V[t.v[2]].n; const f64 c = dot(D3(t.n), m), l = sqrt(dot(m, m)); t.sg = c > 0.3 * l ? 1 : c < -0.3 * l ? -1 : 0; } }
    // 邊緣（只屬於一個三角形的邊）：加一面垂直的牆，輪廓才不會縮
    { std::unordered_map<u64, i32> E; E.reserve(T.size() * 2); auto key = [](u32 a, u32 b) { return a < b ? (u64)a << 32 | b : (u64)b << 32 | a; }; for (auto& t : T) for (int k = 0; k < 3; k++) E[key(t.v[k], t.v[(k + 1) % 3])]++; for (auto& t : T) for (int k = 0; k < 3; k++) { const u32 a = t.v[k], b = t.v[(k + 1) % 3]; if (E[key(a, b)] != 1) continue; V[a].border = V[b].border = true; const D3 e = V[b].p - V[a].p, m = norm(cross(e, D3(t.n))); const f64 w = dot(e, e) * o.wPos * o.wPos * 0.5 * (V[a].hid && V[b].hid ? 0.001 : imp.empty() ? 1.0 : (imp[a] + imp[b]) * 0.5); addPlane(&Q[a * S], m, -dot(m, V[a].p), w); addPlane(&Q[b * S], m, -dot(m, V[a].p), w); } }
    // 把屬性最好的值代進去，變成只跟位置有關的二次式
    auto fold = [&](const f64* q, f64* r) { for (int j = 0; j < 10; j++) r[j] = q[j]; const f64 iw = q[10] > 0 ? 1 / q[10] : 0; for (size_t j = 0; j < KK; j++) { const f64 *z = q + 11 + 4 * j, x = z[0] * iw, y = z[1] * iw, c = z[2] * iw, d = z[3] * iw; r[0] -= x * z[0]; r[1] -= x * z[1]; r[2] -= x * z[2]; r[3] -= y * z[1]; r[4] -= y * z[2]; r[5] -= c * z[2]; r[6] -= x * z[3]; r[7] -= y * z[3]; r[8] -= c * z[3]; r[9] -= d * z[3]; } };
    auto errAt = [](const f64* r, D3 p) { return r[0] * p.x * p.x + 2 * r[1] * p.x * p.y + 2 * r[2] * p.x * p.z + r[3] * p.y * p.y + 2 * r[4] * p.y * p.z + r[5] * p.z * p.z + 2 * (r[6] * p.x + r[7] * p.y + r[8] * p.z) + r[9]; };
    auto cost = [&](u32 a, u32 b, D3& p) -> f32 {
        f64 q[11 + 4 * 24], r[10]; const f64 *qa = &Q[a * S], *qb = &Q[b * S]; for (size_t j = 0; j < S; j++) q[j] = qa[j] + qb[j]; fold(q, r);
        const D3 pa = V[a].p, pb = V[b].p, mid = (pa + pb) * 0.5; const f64 base = V[a].err + V[b].err; f64 best = 1e300;
        auto tryP = [&](D3 x) { const f64 e = errAt(r, x); if (e < best) { best = e; p = x; } };
        const f64 c0 = r[3] * r[5] - r[4] * r[4], c1 = r[2] * r[4] - r[1] * r[5], c2 = r[1] * r[4] - r[2] * r[3], det = r[0] * c0 + r[1] * c1 + r[2] * c2, tr = r[0] + r[3] + r[5];
        if (V[a].border == V[b].border && !(V[a].border && V[a].hid && V[b].hid) && fabs(det) > 1e-9 * tr * tr * tr) { const f64 k = -1 / det; const D3 x((c0 * r[6] + c1 * r[7] + c2 * r[8]) * k, (c1 * r[6] + (r[0] * r[5] - r[2] * r[2]) * r[7] + (r[1] * r[2] - r[0] * r[4]) * r[8]) * k, (c2 * r[6] + (r[1] * r[2] - r[0] * r[4]) * r[7] + (r[0] * r[3] - r[1] * r[1]) * r[8]) * k); const D3 d = x - mid, l = pa - pb; if (dot(d, d) < dot(l, l) * 2.0) tryP(x); }
        tryP(pa); tryP(pb); tryP(mid); return (f32)mmax(0.0, best - base);
    };
    auto tErr = [&](Tri& t) { D3 p; for (int k = 0; k < 3; k++) { const u32 a = t.v[k], b = t.v[(k + 1) % 3]; t.e[k] = tag[a] != tag[b] || (V[a].border != V[b].border && !(V[a].hid && V[b].hid)) ? 1e30f : cost(a, b, p); } t.e[3] = mmin(t.e[0], mmin(t.e[1], t.e[2])); };
    parallelFor((T.size() + 511) / 512, [&](size_t i) { for (size_t j = i * 512, e = mmin(T.size(), j + 512); j < e; j++) tErr(T[j]); });
    size_t live = T.size(); std::vector<u8> d0, d1;
    D3 mn; auto flips = [&](D3 p, u32 a, u32 b, std::vector<u8>& del) {             // 收合後三角形會不會翻面或變成細條
        const Vtx& v = V[a]; for (u32 k = 0; k < v.count; k++) { const Ref& r = R[v.start + k]; const Tri& t = T[r.t]; del[k] = 0; if (t.dead) continue; const u32 x = t.v[(r.k + 1) % 3], y = t.v[(r.k + 2) % 3]; if (x == b || y == b) { del[k] = 1; continue; } const D3 e = norm(V[x].p - p), f = norm(V[y].p - p); if (fabs(dot(e, f)) > 0.9995) return true; const D3 g = norm(cross(e, f)); if (dot(g, D3(t.n)) < 0.45) return true; if (t.sg) { const D3 m = mn + V[x].n + V[y].n; if (dot(g, m) * t.sg < 0.25 * sqrt(dot(m, m))) return true; } } return false; };
    // 連結條件：兩端共同的鄰居，只能是這條邊兩側三角形的頂點；不然收合後會有兩片疊在一起。兩端都在開口上時，這條邊自己也要是開口
    std::vector<u32> mark(nv, 0); u32 stamp = 0;
    auto pinch = [&](u32 a, u32 b) {
        const u32 m = (stamp += 3) - 2; u32 both = 0, side = 0, tris = 0; { const Vtx& v = V[a]; for (u32 k = 0; k < v.count; k++) { const Ref& r = R[v.start + k]; const Tri& t = T[r.t]; if (t.dead) continue; for (u32 x : t.v) if (x != a) mark[x] = m; } }
        const Vtx& v = V[b]; for (u32 k = 0; k < v.count; k++) { const Ref& r = R[v.start + k]; const Tri& t = T[r.t]; if (t.dead) continue; const bool on = t.v[0] == a || t.v[1] == a || t.v[2] == a; tris += on; for (u32 x : t.v) if (x != b && x != a && mark[x] >= m) { if (mark[x] == m) both++, mark[x] = m + 1; if (on && mark[x] == m + 1) side++, mark[x] = m + 2; } }
        return both != side || (V[a].border && V[b].border && tris != 1); };
    auto move = [&](u32 to, u32 start, u32 count, const std::vector<u8>& del) { for (u32 k = 0; k < count; k++) { const Ref r = R[start + k]; Tri& t = T[r.t]; if (t.dead) continue; if (del[k]) { t.dead = true; live--; continue; } t.v[r.k] = to; t.dirty = true; const D3 n = norm(cross(V[t.v[1]].p - V[t.v[0]].p, V[t.v[2]].p - V[t.v[0]].p)); t.n = Vec3((f32)n.x, (f32)n.y, (f32)n.z); R.push_back(r); } };
    const int STEPS = 22;
    for (int it = 0; it < 60 && live > o.least; it++) {
        if (it && it % 3 == 0) { std::vector<Tri> k; k.reserve(live); for (auto& t : T) if (!t.dead) k.push_back(t); T.swap(k); refs(); }
        for (auto& t : T) t.dirty = false;
        const f32 th = o.rate * (it >= STEPS ? 1.0f : powf(2.0f, (it - STEPS) * 0.6f)); const size_t before = live;
        for (size_t i = 0; i < T.size() && live > o.least; i++) {
            if (T[i].dead || T[i].dirty || T[i].e[3] > th) continue;
            for (int k = 0; k < 3; k++) {
                if (T[i].e[k] > th) continue; const u32 a = T[i].v[k], b = T[i].v[(k + 1) % 3]; D3 p; cost(a, b, p); if (pinch(a, b)) continue; if (o.nrm >= 0) mn = norm(V[a].n * mmax(1e-12, Q[a * S + 10]) + V[b].n * mmax(1e-12, Q[b * S + 10]));
                d0.assign(V[a].count, 0); d1.assign(V[b].count, 0); if (flips(p, a, b, d0) || flips(p, b, a, d1)) continue;
                V[a].p = p; V[a].border |= V[b].border; V[a].hid &= V[b].hid; f64 *qa = &Q[a * S], *qb = &Q[b * S]; for (size_t j = 0; j < S; j++) qa[j] += qb[j]; if (o.nrm >= 0) V[a].n = mn; for (size_t j = 0; j < KK; j++) { lo[a * KK + j] = mmin(lo[a * KK + j], lo[b * KK + j]); hi[a * KK + j] = mmax(hi[a * KK + j], hi[b * KK + j]); } f64 r[10]; fold(qa, r); V[a].err = errAt(r, p);
                const u32 s = (u32)R.size(), sa = V[a].start, ca = V[a].count, sb = V[b].start, cb = V[b].count; move(a, sa, ca, d0); move(a, sb, cb, d1); V[a].start = s; V[a].count = (u32)R.size() - s;
                for (u32 q = 0; q < V[a].count; q++) tErr(T[R[s + q].t]);
                break;
            }
        }
        if (it > STEPS && (before - live) * 400 < before) break;
    }
    // 收拾：只留還在用的頂點；屬性取帳本裡最好的值
    std::vector<Vec3> np; std::vector<f32> na; std::vector<u32> nt, ni, map(nv, ~0u); ni.reserve(live * 3);
    for (auto& t : T) { if (t.dead) continue; for (u32 v : t.v) { if (map[v] == ~0u) { map[v] = (u32)np.size(); const D3 q = V[v].p, w = q + org; np.push_back(Vec3((f32)w.x, (f32)w.y, (f32)w.z)); nt.push_back(tag[v]); const f64* z = &Q[v * S]; for (size_t j = 0; j < KK; j++) na.push_back(z[10] > 1e-13 ? mclamp((f32)((z[11 + 4 * j] * q.x + z[12 + 4 * j] * q.y + z[13 + 4 * j] * q.z + z[14 + 4 * j]) / z[10]), lo[v * KK + j], hi[v * KK + j]) : at[v * KK + j]); } ni.push_back(map[v]); } }
    P.swap(np); idx.swap(ni); at.swap(na); tag.swap(nt);
}

size_t closeHoles(Mesh& m, std::vector<u8>& hid, std::vector<f32>& imp, f32 most) {
    std::unordered_map<u64, i32> E; E.reserve(m.idx.size()); auto key = [](u32 a, u32 b) { return a < b ? (u64)a << 32 | b : (u64)b << 32 | a; }; for (size_t i = 0; i < m.idx.size(); i += 3) for (size_t e = 0; e < 3; e++) E[key(m.idx[i + e], m.idx[i + (e + 1) % 3])]++;
    std::unordered_multimap<u32, u32> next; for (size_t i = 0; i < m.idx.size(); i += 3) for (size_t e = 0; e < 3; e++) { const u32 a = m.idx[i + e], b = m.idx[i + (e + 1) % 3]; if (E[key(a, b)] == 1) next.emplace(b, a); }      // 洞的邊和旁邊的三角形反著走
    size_t done = 0; while (!next.empty()) {
        std::vector<u32> L; u32 v = next.begin()->first; const u32 v0 = v; bool ok = false; for (;;) { auto it = next.find(v); if (it == next.end()) break; L.push_back(v); v = it->second; next.erase(it); if (v == v0) { ok = true; break; } }
        if (!ok || L.size() < 3) continue; Box3 b; bool dark = true; for (u32 x : L) { b.add(m.p[x]); dark &= hid[x] != 0; } const Vec3 s = b.hi - b.lo; if (!dark || mmax(s.x, mmax(s.y, s.z)) > most) continue;
        done++; if (L.size() == 3) { m.tri(L[0], L[1], L[2]); continue; } Vec3 p, n; for (u32 x : L) { p += m.p[x]; n += m.n[x]; } const u32 c = (u32)m.p.size(), like = L[0]; m.p.push_back(p / (f32)L.size()); m.n.push_back(norm(n)); m.c.push_back(m.c[like]); m.aux.push_back(m.aux[like]); if (!m.uv.empty()) m.uv.push_back(m.uv[like]); hid.push_back(1); imp.push_back(imp[like]); for (size_t i = 0; i < L.size(); i++) m.tri(L[i], L[(i + 1) % L.size()], c);
    }
    return done;
}

// 每一項的重要性：法線、顏色、髒、苔、縫
void lookReduce(Mesh& m, f32 rate, const std::vector<f32>& imp, f32 paint, const std::vector<u8>& hid) {
    const f32 wn = 1.2f * paint, wc = 1.0f * paint, wa = 0.45f * paint, wm = 0.7f * paint, wj = 0.4f * paint; const int K = 9; std::vector<f32> at; at.reserve(m.p.size() * K); std::vector<u32> tag; auto S = [](u32 v, int s) { return ((v >> s) & 255) / 255.0f; };
    for (size_t i = 0; i < m.p.size(); i++) { const u32 c = m.c[i], a = m.aux[i]; const f32 v[K] = {m.n[i].x * wn, m.n[i].y * wn, m.n[i].z * wn, S(c, 0) * wc * 0.4f, S(c, 8) * wc, S(c, 16) * wc * 0.4f, S(c, 24) * wa, S(a, 8) * wm, S(a, 16) * wj}; at.insert(at.end(), v, v + K); tag.push_back(a & 255); }
    ReduceOpt o; o.rate = rate; o.nrm = 0; std::vector<Vec3> p = m.p; std::vector<u32> idx = m.idx; reduceMesh(p, idx, at, K, tag, imp, o, hid); Mesh r; r.p = p; r.idx = idx; auto B = [](f32 x) { return (u32)(msat(x) * 255 + 0.5f); };
    for (size_t i = 0; i < p.size(); i++) { const f32* v = &at[i * K]; r.n.push_back(norm(Vec3(v[0], v[1], v[2]))); r.c.push_back(B(v[3] / wc / 0.4f) | B(v[4] / wc) << 8 | B(v[5] / wc / 0.4f) << 16 | B(v[6] / wa) << 24); r.aux.push_back(tag[i] | B(v[7] / wm) << 8 | B(v[8] / wj) << 16); r.uv.push_back(Vec2()); }
    m = std::move(r);
}

}  // namespace i2m
