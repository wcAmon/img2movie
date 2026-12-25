// 減面：二次誤差邊收合。每個頂點記著「離原本那些平面的距離平方和」，收合後誤差小的邊先收。
// 做法是反覆掃過所有三角形、門檻慢慢放寬，不用優先佇列，幾十萬個三角形也只要零點幾秒。
#include "sdf.h"

namespace i2m {
namespace {
struct Quad {                                                                 // 對稱 4×4 矩陣的上三角
    f64 m[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    void plane(f64 a, f64 b, f64 c, f64 d, f64 w) { const f64 v[10] = {a * a, a * b, a * c, a * d, b * b, b * c, b * d, c * c, c * d, d * d}; for (int i = 0; i < 10; i++) m[i] += v[i] * w; }
    void add(const Quad& o) { for (int i = 0; i < 10; i++) m[i] += o.m[i]; }
    f64 det(int a, int b, int c, int d, int e, int f, int g, int h, int i) const { return m[a] * m[e] * m[i] + m[c] * m[d] * m[h] + m[b] * m[f] * m[g] - m[c] * m[e] * m[g] - m[a] * m[f] * m[h] - m[b] * m[d] * m[i]; }
    f64 err(Vec3 p) const { f64 x = p.x, y = p.y, z = p.z; return m[0] * x * x + 2 * m[1] * x * y + 2 * m[2] * x * z + 2 * m[3] * x + m[4] * y * y + 2 * m[5] * y * z + 2 * m[6] * y + m[7] * z * z + 2 * m[8] * z + m[9]; }
};
struct Tri { u32 v[3]; f32 err[4]; Vec3 n; bool dead = false, dirty = false; };
struct Vtx { Vec3 p, n; Quad q; f32 w = 0; u32 start = 0, count = 0; bool border = false; };
struct Ref { u32 t, k; };
}  // namespace

void simplify(Mesh& mesh, size_t target, f32 maxErr) {
    if (mesh.tris() <= target || maxErr <= 0) return;
    std::vector<Vtx> V(mesh.p.size()); std::vector<Tri> T(mesh.tris()); std::vector<Ref> R; const Vec3 org = mesh.bounds().center();
    for (size_t i = 0; i < V.size(); i++) { V[i].p = mesh.p[i] - org; V[i].n = mesh.n[i]; }
    for (size_t i = 0; i < T.size(); i++) for (int k = 0; k < 3; k++) T[i].v[k] = mesh.idx[i * 3 + (size_t)k];
    auto cost = [&](u32 a, u32 b, Vec3& p) {                                  // 收合 a、b 的誤差（平均距離平方）與最好的新位置
        Quad q = V[a].q; q.add(V[b].q); f32 w = mmax(1e-12f, V[a].w + V[b].w); f64 d = q.det(0, 1, 2, 1, 4, 5, 2, 5, 7), tr = q.m[0] + q.m[4] + q.m[7]; Vec3 mid = (V[a].p + V[b].p) * 0.5f;
        if (!(V[a].border || V[b].border) && fabs(d) > 1e-5 * tr * tr * tr) { p = Vec3((f32)(-1 / d * q.det(1, 2, 3, 4, 5, 6, 5, 7, 8)), (f32)(1 / d * q.det(0, 2, 3, 1, 5, 6, 2, 7, 8)), (f32)(-1 / d * q.det(0, 1, 3, 1, 4, 6, 2, 5, 8))); f32 e = dist(V[a].p, V[b].p); if (len(p - mid) < e * 1.5f) return (f32)(mmax(0.0, q.err(p)) / w); }
        f64 e0 = q.err(V[a].p), e1 = q.err(V[b].p), e2 = q.err(mid); if (e2 <= e0 && e2 <= e1) { p = mid; return (f32)(mmax(0.0, e2) / w); } p = e0 < e1 ? V[a].p : V[b].p; return (f32)(mmax(0.0, mmin(e0, e1)) / w);
    };
    auto tErr = [&](Tri& t) { Vec3 p; for (int k = 0; k < 3; k++) t.err[k] = cost(t.v[k], t.v[(k + 1) % 3], p); t.err[3] = mmin(t.err[0], mmin(t.err[1], t.err[2])); };
    auto refs = [&] { for (auto& v : V) v.start = v.count = 0; for (auto& t : T) for (u32 k : t.v) V[k].count++; u32 s = 0; for (auto& v : V) { v.start = s; s += v.count; v.count = 0; } R.resize(T.size() * 3); for (u32 i = 0; i < T.size(); i++) for (u32 k = 0; k < 3; k++) { Vtx& v = V[T[i].v[k]]; R[v.start + v.count++] = {i, k}; } };
    refs();
    { std::vector<u32> nb, ct; for (u32 i = 0; i < V.size(); i++) { nb.clear(); ct.clear(); for (u32 j = 0; j < V[i].count; j++) for (u32 o : T[R[V[i].start + j].t].v) { if (o == i) continue; size_t f = 0; while (f < nb.size() && nb[f] != o) f++; if (f == nb.size()) { nb.push_back(o); ct.push_back(1); } else ct[f]++; } for (size_t f = 0; f < nb.size(); f++) if (ct[f] == 1) V[i].border = V[nb[f]].border = true; } }
    for (auto& t : T) { Vec3 a = V[t.v[0]].p, c = cross(V[t.v[1]].p - a, V[t.v[2]].p - a); f32 A = len(c); t.n = A > 1e-20f ? c / A : Vec3(); f32 w = mmax(A, 1e-12f); for (u32 k : t.v) { V[k].q.plane(t.n.x, t.n.y, t.n.z, -dot(t.n, a), w); V[k].w += w; } }
    parallelFor(T.size(), [&](size_t i) { tErr(T[i]); }, 1024);
    const f32 lim = maxErr * maxErr; size_t live = T.size(); std::vector<u8> d0, d1;
    auto flips = [&](Vec3 p, u32 a, u32 b, std::vector<u8>& del) {            // 收合後三角形會不會翻面或變成細條
        const Vtx& v = V[a]; for (u32 k = 0; k < v.count; k++) { const Ref& r = R[v.start + k]; const Tri& t = T[r.t]; del[k] = 0; if (t.dead) continue; u32 x = t.v[(r.k + 1) % 3], y = t.v[(r.k + 2) % 3]; if (x == b || y == b) { del[k] = 1; continue; } Vec3 e = norm(V[x].p - p), f = norm(V[y].p - p); if (fabsf(dot(e, f)) > 0.997f) return true; if (dot(norm(cross(e, f)), t.n) < 0.35f) return true; } return false; };
    auto move = [&](u32 to, const Vtx& v, const std::vector<u8>& del) { for (u32 k = 0; k < v.count; k++) { Ref r = R[v.start + k]; Tri& t = T[r.t]; if (t.dead) continue; if (del[k]) { t.dead = true; live--; continue; } t.v[r.k] = to; t.dirty = true; Vec3 c = cross(V[t.v[1]].p - V[t.v[0]].p, V[t.v[2]].p - V[t.v[0]].p); f32 A = len(c); if (A > 1e-20f) t.n = c / A; tErr(t); R.push_back(r); } };
    for (int it = 0; it < 60 && live > target; it++) {
        if (it && it % 4 == 0) { std::vector<Tri> k; k.reserve(live); for (auto& t : T) if (!t.dead) k.push_back(t); T.swap(k); refs(); }
        for (auto& t : T) t.dirty = false; f32 th = lim * mmin(1.0f, powf((it + 1) / 24.0f, 3.0f)); size_t before = live;
        for (size_t i = 0; i < T.size() && live > target; i++) {
            if (T[i].dead || T[i].dirty || T[i].err[3] > th) continue;
            for (int k = 0; k < 3; k++) {
                if (T[i].err[k] > th) continue; u32 a = T[i].v[k], b = T[i].v[(k + 1) % 3]; if (V[a].border != V[b].border) continue;
                Vec3 p; cost(a, b, p); d0.assign(V[a].count, 0); d1.assign(V[b].count, 0); if (flips(p, a, b, d0) || flips(p, b, a, d1)) continue;
                V[a].p = p; V[a].n = norm(V[a].n + V[b].n); V[a].q.add(V[b].q); V[a].w += V[b].w; u32 s = (u32)R.size(); Vtx va = V[a], vb = V[b]; move(a, va, d0); move(a, vb, d1); V[a].start = s; V[a].count = (u32)R.size() - s; break;
            }
        }
        if (it > 26 && before == live) break;
    }
    // 收拾：只留還在用的頂點
    Mesh o; std::vector<u32> map(V.size(), ~0u); o.idx.reserve(live * 3);
    for (auto& t : T) { if (t.dead) continue; for (u32 v : t.v) { if (map[v] == ~0u) { map[v] = o.vert(V[v].p + org, V[v].n, mesh.uv[v], mesh.c[v], mesh.aux[v]); if (!mesh.skin.empty()) o.skin.push_back(mesh.skin[v]); } o.idx.push_back(map[v]); } }
    mesh = std::move(o);
}

}  // namespace i2m
