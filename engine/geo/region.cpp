#include "region.h"

namespace i2m {
namespace {
struct P2 { i64 x, y; };
inline i64 orient(P2 a, P2 b, P2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }
inline int sgn(i64 v) { return (v > 0) - (v < 0); }
bool inCircle(P2 a, P2 b, P2 c, P2 d) {                                       // d 在 abc（逆時針）的外接圓裡面
    const i64 ax = a.x - d.x, ay = a.y - d.y, bx = b.x - d.x, by = b.y - d.y, cx = c.x - d.x, cy = c.y - d.y;
    return (__int128)(ax * ax + ay * ay) * (bx * cy - by * cx) + (__int128)(bx * bx + by * by) * (cx * ay - cy * ax) + (__int128)(cx * cx + cy * cy) * (ax * by - ay * bx) > 0;
}
const u32 NO = ~0u;
inline u64 key(u32 a, u32 b) { return a < b ? (u64)a << 32 | b : (u64)b << 32 | a; }

// 德勞內三角化，再把輪廓的每一條邊翻出來
struct Net {
    struct T { u32 v[3], n[3]; };                                             // n[k]：v[k] → v[k+1] 這條邊隔壁的三角形
    std::vector<P2> p; std::vector<T> t; std::vector<u32> at, mark, cav, from; u32 stamp = 0, last = 0, base = 0;
    explicit Net(const std::vector<P2>& q, i64 R) : p(q), base((u32)q.size()) {       // 外面先圍一個很大的方框
        p.push_back({-2 * R, -2 * R}); p.push_back({3 * R, -2 * R}); p.push_back({3 * R, 3 * R}); p.push_back({-2 * R, 3 * R}); const u32 b = base; t.push_back({{b, b + 1, b + 2}, {NO, NO, 1}}); t.push_back({{b, b + 2, b + 3}, {0, NO, NO}}); at.assign(p.size(), 0); from.assign(p.size(), NO); mark.assign(2, 0); at[b + 3] = 1;
        for (u32 i = 0; i < base; i++) add(i);
    }
    int side(u32 i, u32 v) const { for (int k = 0; k < 3; k++) if (t[i].v[k] == v) return k; return 0; }
    void relink(u32 i, u32 was, u32 now) { if (i != NO) for (u32& n : t[i].n) if (n == was) { n = now; return; } }
    void add(u32 q) {
        u32 s = last; for (size_t guard = 0;; guard++) { int k = 0; while (k < 3 && orient(p[t[s].v[k]], p[t[s].v[(k + 1) % 3]], p[q]) >= 0) k++; if (k == 3 || t[s].n[k] == NO || guard > t.size() * 4) break; s = t[s].n[k]; }
        cav.assign(1, s); stamp++; mark[s] = stamp; for (size_t i = 0; i < cav.size(); i++) for (u32 o : t[cav[i]].n) if (o != NO && mark[o] != stamp && inCircle(p[t[o].v[0]], p[t[o].v[1]], p[t[o].v[2]], p[q])) { mark[o] = stamp; cav.push_back(o); }
        struct E { u32 a, b, o, c; }; std::vector<E> e; for (u32 c : cav) for (int k = 0; k < 3; k++) { const u32 o = t[c].n[k]; if (o == NO || mark[o] != stamp) e.push_back({t[c].v[k], t[c].v[(k + 1) % 3], o, c}); }
        std::vector<u32> id(e.size()); for (size_t i = 0; i < e.size(); i++) { if (i < cav.size()) id[i] = cav[i]; else { id[i] = (u32)t.size(); t.push_back({}); mark.push_back(0); } from[e[i].a] = id[i]; }
        for (size_t i = 0; i < e.size(); i++) if (e[i].o != NO) for (int k = 0; k < 3; k++) if (t[e[i].o].v[k] == e[i].b && t[e[i].o].v[(k + 1) % 3] == e[i].a) t[e[i].o].n[k] = id[i];
        for (size_t i = 0; i < e.size(); i++) t[id[i]] = {{e[i].a, e[i].b, q}, {e[i].o, from[e[i].b], NO}}; for (size_t i = 0; i < e.size(); i++) { t[from[e[i].b]].n[2] = id[i]; at[e[i].a] = id[i]; } at[q] = last = id[0];
    }
    bool find(u32 a, u32 b, u32& i, int& k) const {                           // 繞著 a 找 a → b 這條邊
        const u32 s = at[a]; u32 c = s; for (size_t g = 0; g < t.size() + 8; g++) { const int e = side(c, a); if (t[c].v[(e + 1) % 3] == b) { i = c; k = e; return true; } c = t[c].n[(e + 2) % 3]; if (c == NO || c == s) return false; } return false;
    }
    void flip(u32 i, int k) {
        const u32 j = t[i].n[k]; const int q = [&] { for (int e = 0; e < 3; e++) if (t[j].v[e] == t[i].v[(k + 1) % 3]) return e; return 0; }(); const u32 u = t[i].v[k], w = t[i].v[(k + 1) % 3], x = t[i].v[(k + 2) % 3], y = t[j].v[(q + 2) % 3], nwx = t[i].n[(k + 1) % 3], nxu = t[i].n[(k + 2) % 3], nuy = t[j].n[(q + 1) % 3], nyw = t[j].n[(q + 2) % 3];
        t[i] = {{x, u, y}, {nxu, nuy, j}}; t[j] = {{y, w, x}, {nyw, nwx, i}}; relink(nuy, j, i); relink(nwx, i, j); at[u] = at[x] = at[y] = i; at[w] = j;
    }
    bool convex(u32 i, int k) const { const u32 j = t[i].n[k], u = t[i].v[k], w = t[i].v[(k + 1) % 3], x = t[i].v[(k + 2) % 3]; u32 y = u; for (u32 v : t[j].v) if (v != u && v != w) y = v; return orient(p[x], p[u], p[y]) > 0 && orient(p[y], p[w], p[x]) > 0; }
    void force(u32 a, u32 b) {
        u32 i; int k; if (find(a, b, i, k) || find(b, a, i, k)) return; std::vector<std::pair<u32, u32>> q; const u32 s = at[a]; u32 c = s; bool ok = false;
        for (size_t g = 0; g < t.size() + 8 && !ok; g++) { const int e = side(c, a); const u32 u = t[c].v[(e + 1) % 3], w = t[c].v[(e + 2) % 3]; if (orient(p[a], p[b], p[u]) < 0 && orient(p[a], p[b], p[w]) > 0) { ok = true; q.push_back({u, w}); i = c; k = (e + 1) % 3; break; } c = t[c].n[(e + 2) % 3]; if (c == NO || c == s) break; } if (!ok) return;
        for (size_t g = 0; g < t.size() + 8; g++) { const u32 u = t[i].v[k], w = t[i].v[(k + 1) % 3], j = t[i].n[k]; if (j == NO) return; const int e = side(j, u); const u32 x = t[j].v[(e + 1) % 3]; if (x == b) break; const i64 o = orient(p[a], p[b], p[x]); if (o == 0) return; i = j; if (o > 0) { k = e; q.push_back({u, x}); } else { k = (e + 1) % 3; q.push_back({x, w}); } }
        for (size_t g = 0, most = q.size() * q.size() * 4 + 64, at0 = 0; at0 < q.size() && g < most; g++) { const auto [u, w] = q[at0++]; if (!find(u, w, i, k)) continue; if (!convex(i, k)) { q.push_back({u, w}); continue; } flip(i, k); const u32 x = t[i].v[0], y = t[i].v[2]; const int f = sgn(orient(p[a], p[b], p[x])) * sgn(orient(p[a], p[b], p[y])); if (f < 0) { if (orient(p[a], p[b], p[x]) < 0) q.push_back({x, y}); else q.push_back({y, x}); } }
    }
};
}  // namespace

Region region(const Rings& solid, const Rings& holes) {
    Region R; Box3 b; size_t n = 0; for (const Rings* g : {&solid, &holes}) for (auto& r : *g) { n += r.size(); for (Vec2 v : r) if (!isfinite(v.x) || !isfinite(v.y)) return R; else b.add(Vec3(v.x, v.y, 0)); } if (n < 3 || n > 400000 || !b.valid()) return R;
    const Vec3 sz = b.size(); const f64 big = mmax(sz.x, sz.y); if (!(big > 0)) return R; const i64 GRID = 1 << 20; const f64 K = (f64)GRID / big;
    std::vector<P2> P; std::vector<Vec2> org; std::unordered_map<u64, u32> id; auto point = [&](i64 x, i64 y, Vec2 v) { const u64 h = (u64)(u32)(i32)x << 32 | (u32)(i32)y; const auto it = id.emplace(h, (u32)P.size()); if (it.second) { P.push_back({x, y}); org.push_back(v); } return it.first->second; };
    struct E { u32 a, b; bool hole; }; std::vector<E> L; for (int h = 0; h < 2; h++) for (auto& r : h ? holes : solid) { std::vector<u32> v; for (Vec2 q : r) { const u32 i = point(llround(((f64)q.x - b.lo.x) * K), llround(((f64)q.y - b.lo.y) * K), q); if (v.empty() || v.back() != i) v.push_back(i); } while (v.size() > 1 && v.back() == v[0]) v.pop_back(); if (v.size() > 2) for (size_t i = 0; i < v.size(); i++) L.push_back({v[i], v[(i + 1) % v.size()], h == 1}); }
    // 交叉的、頂點落在別人邊上的，都從那裡切開。交點貼回格子時會偏一點點，可能又碰到別的邊，所以做到沒有為止
    for (int pass = 0; pass < 12; pass++) {
        auto lo = [&](const E& e) { return mmin(P[e.a].x, P[e.b].x); }; auto hi = [&](const E& e) { return mmax(P[e.a].x, P[e.b].x); }; std::sort(L.begin(), L.end(), [&](const E& a, const E& c) { return lo(a) < lo(c); }); std::vector<std::vector<u32>> cut(L.size()); bool any = false; size_t cuts = 0;
        auto on = [&](size_t i, u32 v) { const P2 a = P[L[i].a], c = P[L[i].b], q = P[v]; if (v == L[i].a || v == L[i].b || (q.x - a.x) * (q.x - c.x) + (q.y - a.y) * (q.y - c.y) >= 0) return; cut[i].push_back(v); any = true; cuts++; };
        for (size_t i = 0; i < L.size(); i++) {
            if (cuts > 100000) return R;                                      // 亂畫一通的（壞掉的字型）：不做
            for (size_t j = i + 1; j < L.size() && lo(L[j]) <= hi(L[i]); j++) {
            const P2 a = P[L[i].a], c = P[L[i].b], d = P[L[j].a], e = P[L[j].b]; if (mmax(d.y, e.y) < mmin(a.y, c.y) || mmin(d.y, e.y) > mmax(a.y, c.y)) continue; const i64 o1 = orient(a, c, d), o2 = orient(a, c, e), o3 = orient(d, e, a), o4 = orient(d, e, c);
            if (!o1) on(i, L[j].a); if (!o2) on(i, L[j].b); if (!o3) on(j, L[i].a); if (!o4) on(j, L[i].b); if (sgn(o1) * sgn(o2) >= 0 || sgn(o3) * sgn(o4) >= 0) continue;
            const f64 s = (f64)o3 / ((f64)o3 - (f64)o4), x = (f64)a.x + (f64)(c.x - a.x) * s, y = (f64)a.y + (f64)(c.y - a.y) * s; const u32 v = point(llround(x), llround(y), Vec2((f32)(b.lo.x + x / K), (f32)(b.lo.y + y / K))); if (v != L[i].a && v != L[i].b) cut[i].push_back(v); if (v != L[j].a && v != L[j].b) cut[j].push_back(v); any = true; cuts += 2;
        } }
        if (!any) break; std::vector<E> M; for (size_t i = 0; i < L.size(); i++) { const P2 a = P[L[i].a], c = P[L[i].b]; auto far = [&](u32 v) { return (P[v].x - a.x) * (c.x - a.x) + (P[v].y - a.y) * (c.y - a.y); }; std::sort(cut[i].begin(), cut[i].end(), [&](u32 x, u32 y) { return far(x) < far(y); }); u32 u = L[i].a; for (u32 v : cut[i]) if (v != u) { M.push_back({u, v, L[i].hole}); u = v; } if (u != L[i].b) M.push_back({u, L[i].b, L[i].hole}); } L.swap(M); if (L.size() > 2000000) return R;
    }
    // 走過一條邊，「被圍了幾圈」變多少：實心的和洞分開數
    std::unordered_map<u64, std::pair<i32, i32>> turn; for (auto& e : L) { auto& m = turn[key(e.a, e.b)]; (e.hole ? m.second : m.first) += e.a < e.b ? 1 : -1; } std::vector<u32> used(P.size(), NO); std::vector<P2> q; std::vector<Vec2> qo; for (auto it = turn.begin(); it != turn.end();) if (!it->second.first && !it->second.second) it = turn.erase(it); else ++it;
    std::vector<std::pair<u32, u32>> C; { std::vector<u64> ks; for (auto& m : turn) ks.push_back(m.first); std::sort(ks.begin(), ks.end()); for (u64 k : ks) { u32 v[2] = {(u32)(k >> 32), (u32)k}; for (u32& i : v) { if (used[i] == NO) { used[i] = (u32)q.size(); q.push_back(P[i]); qo.push_back(org[i]); } i = used[i]; } C.push_back({v[0], v[1]}); } } if (C.size() < 3) return R;
    std::unordered_map<u64, std::pair<i32, i32>> w; for (auto& m : turn) { const u32 a = used[(u32)(m.first >> 32)], c = used[(u32)m.first]; w[key(a, c)] = a < c ? m.second : std::make_pair(-m.second.first, -m.second.second); }
    Net N(q, GRID); for (auto& c : C) N.force(c.first, c.second);
    for (int pass = 0; pass < 8; pass++) { bool any = false; for (u32 i = 0; i < N.t.size(); i++) for (int k = 0; k < 3; k++) { const u32 j = N.t[i].n[k]; if (j == NO || w.count(key(N.t[i].v[k], N.t[i].v[(k + 1) % 3]))) continue; u32 y = 0; for (u32 v : N.t[j].v) if (v != N.t[i].v[k] && v != N.t[i].v[(k + 1) % 3]) y = v; if (inCircle(N.p[N.t[i].v[0]], N.p[N.t[i].v[1]], N.p[N.t[i].v[2]], N.p[y]) && N.convex(i, k)) { N.flip(i, k); any = true; } } if (!any) break; }
    std::vector<std::pair<i32, i32>> in(N.t.size()); std::vector<u8> seen(N.t.size(), 0); std::vector<u32> st; for (u32 i = 0; i < N.t.size() && st.empty(); i++) for (u32 v : N.t[i].v) if (v >= N.base) { st.assign(1, i); seen[i] = 1; break; }
    while (!st.empty()) { const u32 i = st.back(); st.pop_back(); for (int k = 0; k < 3; k++) { const u32 j = N.t[i].n[k], a = N.t[i].v[k], c = N.t[i].v[(k + 1) % 3]; if (j == NO || seen[j]) continue; seen[j] = 1; in[j] = in[i]; const auto it = w.find(key(a, c)); if (it != w.end()) { const int s = a < c ? 1 : -1; in[j].first -= s * it->second.first; in[j].second -= s * it->second.second; } st.push_back(j); } }
    auto full = [&](u32 i) { return i != NO && in[i].first != 0 && in[i].second == 0 && N.t[i].v[0] < N.base && N.t[i].v[1] < N.base && N.t[i].v[2] < N.base; };      // 後半：亂到有邊翻不出來時，外面的方框也可能被算進去
    std::vector<u32> to(q.size(), NO); auto put = [&](u32 v) { if (to[v] == NO) { to[v] = (u32)R.p.size(); R.p.push_back(qo[v]); } return to[v]; };
    for (u32 i = 0; i < N.t.size(); i++) if (full(i)) for (int k = 0; k < 3; k++) { const u32 a = put(N.t[i].v[k]); R.tri.push_back(a); if (!full(N.t[i].n[k])) R.edge.push_back({a, put(N.t[i].v[(k + 1) % 3])}); }
    R.lo = Vec2(1e30f, 1e30f); R.hi = Vec2(-1e30f, -1e30f); for (Vec2 v : R.p) { R.lo = Vec2(mmin(R.lo.x, v.x), mmin(R.lo.y, v.y)); R.hi = Vec2(mmax(R.hi.x, v.x), mmax(R.hi.y, v.y)); } return R;
}
f32 Region::area() const { f64 s = 0; for (size_t i = 0; i < tri.size(); i += 3) { const Vec2 a = p[tri[i]], b = p[tri[i + 1]] - a, c = p[tri[i + 2]] - a; s += 0.5 * ((f64)b.x * c.y - (f64)b.y * c.x); } return (f32)s; }
f32 Region::sd(Vec2 q, f32 far) const {
    const f32 bx = mmax(0.0f, mmax(lo.x - q.x, q.x - hi.x)), by = mmax(0.0f, mmax(lo.y - q.y, q.y - hi.y)); if (bx * bx + by * by > far * far) return far; f32 d = 1e30f; bool in = false;
    for (auto& e : edge) { const Vec2 a = p[e.first], b = p[e.second], v = b - a, w = q - a, o = w - v * msat(dot(w, v) / mmax(1e-20f, dot(v, v))); d = mmin(d, dot(o, o)); if ((a.y > q.y) != (b.y > q.y) && q.x < a.x + (q.y - a.y) / (b.y - a.y) * (b.x - a.x)) in = !in; } return in ? -sqrtf(d) : sqrtf(d);
}

Mesh mkPrism(const Region& r, f32 z0, f32 z1, f32 round, int sides, f32 deg) {
    Mesh m; if (r.empty() || !(z1 > z0)) return m; const u32 n = (u32)r.p.size(); const f32 ct = cosf(deg * DEG);
    // 每個邊界頂點：進來的邊、出去的邊。碰在一點的兩塊會有不只一進一出，那裡不磨圓、不當曲面
    std::vector<int> in(n, -1), out(n, -1); std::vector<u8> many(n, 0); std::vector<Vec2> N(r.edge.size()); std::vector<f32> L(r.edge.size()); for (size_t i = 0; i < r.edge.size(); i++) { const auto [a, b] = r.edge[i]; const Vec2 d = r.p[b] - r.p[a]; L[i] = len(d); N[i] = L[i] > 0 ? Vec2(d.y, -d.x) * (1 / L[i]) : Vec2(); many[a] |= out[a] >= 0; many[b] |= in[b] >= 0; out[a] = in[b] = (int)i; }
    std::vector<Vec2> q = r.p; round = mmin(round, (z1 - z0) * 0.45f); if (sides != 1) round = mmin(round, (z1 - z0) * 0.3f);
    if (round > 0) {                                                          // 往裡縮。筆畫太細的地方縮少一點，三角形才不會翻過來
        std::vector<f32> k(n, 1); std::vector<Vec2> mv(n); for (u32 v = 0; v < n; v++) if (!many[v] && in[v] >= 0 && out[v] >= 0) { const Vec2 a = N[(size_t)in[v]], b = N[(size_t)out[v]]; mv[v] = (a + b) * (-round / mmax(0.35f, 1 + dot(a, b))); }
        for (int pass = 0; pass < 12; pass++) { bool bad = false; for (u32 v = 0; v < n; v++) q[v] = r.p[v] + mv[v] * k[v]; for (size_t i = 0; i < r.tri.size(); i += 3) { const u32* t = &r.tri[i]; auto area = [&](const std::vector<Vec2>& p) { return cross(p[t[1]] - p[t[0]], p[t[2]] - p[t[0]]); }; if (area(q) > area(r.p) * 0.12f) continue; bad = true; for (int e = 0; e < 3; e++) k[t[e]] *= pass < 8 ? 0.6f : 0.0f; } if (!bad) break; }
    }
    const f32 e0 = sides & 1 ? round : 0, e1 = sides & 2 ? round : 0; for (int s = 0; s < 2; s++) { const u32 b = (u32)m.p.size(); const auto& c = (s ? e1 : e0) > 0 ? q : r.p; for (Vec2 v : c) m.vert({v.x, v.y, s ? z1 : z0}, {0, 0, s ? 1.0f : -1.0f}, v); for (size_t i = 0; i < r.tri.size(); i += 3) if (s) m.tri(b + r.tri[i], b + r.tri[i + 1], b + r.tri[i + 2]); else m.tri(b + r.tri[i], b + r.tri[i + 2], b + r.tri[i + 1]); }
    // 側面。長的邊算得重：直線接到弧的地方，法線聽直線的，平的那一段才不會有漸層
    std::vector<u32> made(n, NO); f32 along = 0; auto wall = [&](u32 v, size_t e, bool first) { const int o = first ? in[v] : out[v]; const bool soft = !many[v] && o >= 0 && dot(N[(size_t)o], N[e]) > ct; if (soft && made[v] != NO) return made[v]; const Vec2 g = soft ? norm(N[e] * L[e] + N[(size_t)o] * L[(size_t)o]) : N[e]; const u32 i = m.vert({r.p[v].x, r.p[v].y, z0 + e0}, {g.x, g.y, 0}, {along, 0}); m.vert({r.p[v].x, r.p[v].y, z1 - e1}, {g.x, g.y, 0}, {along, z1 - z0}); if (soft) made[v] = i; return i; };
    for (size_t e = 0; e < r.edge.size(); e++) {
        const auto [a, b] = r.edge[e]; const u32 i = wall(a, e, true); along += L[e]; const u32 j = wall(b, e, false); m.quad(i, j, j + 1, i + 1); if (e0 > 0) m.quad(a, b, j, i); if (e1 > 0) m.quad(i + 1, j + 1, n + b, n + a);
    }
    return m;
}

}  // namespace i2m
