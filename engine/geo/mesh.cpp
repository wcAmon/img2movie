#include "mesh.h"

namespace i2m {

Vec2 octEnc(Vec3 n) {
    f32 s = fabsf(n.x) + fabsf(n.y) + fabsf(n.z);
    if (s < 1e-12f) return {0, 0};
    f32 x = n.x / s, y = n.y / s;
    if (n.z < 0) { f32 ox = x; x = (1 - fabsf(y)) * (ox >= 0 ? 1.0f : -1.0f); y = (1 - fabsf(ox)) * (y >= 0 ? 1.0f : -1.0f); }
    return {x, y};
}
Vec3 octDec(Vec2 e) {
    Vec3 v(e.x, e.y, 1 - fabsf(e.x) - fabsf(e.y));
    if (v.z < 0) { f32 ox = v.x; v.x = (1 - fabsf(v.y)) * (ox >= 0 ? 1.0f : -1.0f); v.y = (1 - fabsf(ox)) * (v.y >= 0 ? 1.0f : -1.0f); }
    return norm(v);
}

void Mesh::append(const Mesh& o, const Mat34& m) {
    u32 b = (u32)p.size();
    bool flipT = m.det() < 0;
    p.reserve(p.size() + o.p.size()); n.reserve(p.capacity()); idx.reserve(idx.size() + o.idx.size());
    for (size_t i = 0; i < o.p.size(); i++) { p.push_back(m.pt(o.p[i])); n.push_back(m.nrm(o.n[i])); }
    c.insert(c.end(), o.c.begin(), o.c.end()); aux.insert(aux.end(), o.aux.begin(), o.aux.end()); uv.insert(uv.end(), o.uv.begin(), o.uv.end());
    if (!o.skin.empty() || !skin.empty()) { skin.resize(b); skin.insert(skin.end(), o.skin.begin(), o.skin.end()); skin.resize(p.size()); }
    for (size_t i = 0; i + 2 < o.idx.size(); i += 3) { idx.push_back(b + o.idx[i]); idx.push_back(b + o.idx[i + (flipT ? 2 : 1)]); idx.push_back(b + o.idx[i + (flipT ? 1 : 2)]); }
}
void Mesh::append(const Mesh& o, const Mat34& m, u32 mat) { size_t a = aux.size(); append(o, m); for (size_t i = a; i < aux.size(); i++) aux[i] = (aux[i] & ~255u) | (mat & 255); }
void Mesh::transform(const Mat34& m) {
    for (auto& v : p) v = m.pt(v);
    for (auto& v : n) v = m.nrm(v);
    if (m.det() < 0) for (size_t i = 0; i + 2 < idx.size(); i += 3) std::swap(idx[i + 1], idx[i + 2]);
}
void Mesh::smoothNormals() {
    n.assign(p.size(), Vec3());
    for (size_t i = 0; i + 2 < idx.size(); i += 3) { u32 a = idx[i], b = idx[i + 1], d = idx[i + 2]; Vec3 k = cross(p[b] - p[a], p[d] - p[a]); n[a] += k; n[b] += k; n[d] += k; }
    for (auto& v : n) v = norm(v);
}
void Mesh::flatShade(f32 deg) {
    // 每個角：把相鄰面裡夾角小於 deg 的加起來；結果相同的角共用一個頂點
    size_t nt = tris();
    f32 ct = cosf(deg * DEG);
    std::vector<Vec3> fn(nt);
    for (size_t t = 0; t < nt; t++) fn[t] = cross(p[idx[t * 3 + 1]] - p[idx[t * 3]], p[idx[t * 3 + 2]] - p[idx[t * 3]]);
    std::vector<std::vector<u32>> at(p.size());
    for (size_t t = 0; t < nt; t++) for (int k = 0; k < 3; k++) at[idx[t * 3 + (size_t)k]].push_back((u32)t);
    Mesh o;
    std::vector<std::vector<std::pair<Vec3, u32>>> made(p.size());
    std::vector<u32> ni(idx.size());
    for (size_t t = 0; t < nt; t++) for (int k = 0; k < 3; k++) {
        u32 v = idx[t * 3 + (size_t)k];
        Vec3 f0 = norm(fn[t]), s;
        for (u32 u : at[v]) if (dot(norm(fn[u]), f0) >= ct) s += fn[u];
        s = norm(s);
        u32 id = ~0u;
        for (auto& m : made[v]) if (dot(m.first, s) > 0.9999f) { id = m.second; break; }
        if (id == ~0u) { id = o.vert(p[v], s, uv[v], c[v], aux[v]); if (!skin.empty()) o.skin.push_back(skin[v]); made[v].push_back({s, id}); }
        ni[t * 3 + (size_t)k] = id;
    }
    o.idx = std::move(ni);
    *this = std::move(o);
}
void Mesh::weld(f32 eps) {
    std::unordered_map<u64, std::vector<u32>> g;
    std::vector<u32> to(p.size());
    Mesh o;
    f32 inv = 1 / (eps * 2);
    for (size_t i = 0; i < p.size(); i++) {
        i64 X = (i64)floorf(p[i].x * inv), Y = (i64)floorf(p[i].y * inv), Z = (i64)floorf(p[i].z * inv);
        u32 f = ~0u;
        for (i64 a = -1; a <= 1 && f == ~0u; a++) for (i64 b = -1; b <= 1 && f == ~0u; b++) for (i64 d = -1; d <= 1 && f == ~0u; d++) {
            auto it = g.find((u64)((X + a) * 73856093LL ^ (Y + b) * 19349663LL ^ (Z + d) * 83492791LL));
            if (it != g.end()) for (u32 v : it->second) if (dist(o.p[v], p[i]) <= eps) { f = v; break; }
        }
        if (f == ~0u) { f = o.vert(p[i], n[i], uv[i], c[i], aux[i]); if (!skin.empty()) o.skin.push_back(skin[i]); g[(u64)(X * 73856093LL ^ Y * 19349663LL ^ Z * 83492791LL)].push_back(f); }
        to[i] = f;
    }
    for (size_t i = 0; i + 2 < idx.size(); i += 3) { u32 a = to[idx[i]], b = to[idx[i + 1]], d = to[idx[i + 2]]; if (a != b && b != d && a != d) o.tri(a, b, d); }
    o.smoothNormals();
    *this = std::move(o);
}
void Mesh::flip() { for (size_t i = 0; i + 2 < idx.size(); i += 3) std::swap(idx[i + 1], idx[i + 2]); for (auto& v : n) v = -v; }
void Mesh::compact() {
    std::vector<u32> to(p.size(), ~0u);
    Mesh o;
    for (u32 i : idx) if (to[i] == ~0u) { to[i] = o.vert(p[i], n[i], uv[i], c[i], aux[i]); if (!skin.empty()) o.skin.push_back(skin[i]); }
    o.idx.resize(idx.size());
    for (size_t i = 0; i < idx.size(); i++) o.idx[i] = to[idx[i]];
    *this = std::move(o);
}
void Mesh::removeTris(const std::function<bool(Vec3, Vec3)>& kill) {
    std::vector<u32> k;
    k.reserve(idx.size());
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        Vec3 a = p[idx[i]], b = p[idx[i + 1]], d = p[idx[i + 2]];
        if (!kill((a + b + d) / 3, norm(cross(b - a, d - a)))) { k.push_back(idx[i]); k.push_back(idx[i + 1]); k.push_back(idx[i + 2]); }
    }
    if (k.size() != idx.size()) { idx = std::move(k); compact(); }
}
Box3 Mesh::bounds() const { Box3 b; for (auto& v : p) b.add(v); return b; }

// ───────────────────────────── 基本形狀 ─────────────────────────────
Mesh mkBox(Vec3 s) {
    Mesh m; s = s * 0.5f;
    for (int ax = 0; ax < 3; ax++) for (int sg = -1; sg <= 1; sg += 2) {
        Vec3 n; n[ax] = (f32)sg;
        Vec3 u; u[(ax + 1) % 3] = 1; Vec3 v; v[(ax + 2) % 3] = 1;
        if (sg < 0) std::swap(u, v);
        u32 b = (u32)m.p.size();
        for (int k = 0; k < 4; k++) { f32 a = (k == 1 || k == 2) ? 1.0f : -1.0f, c = k >= 2 ? 1.0f : -1.0f; m.vert((n + u * a + v * c) * s, n, {(a + 1) / 2, (c + 1) / 2}); }
        m.quad(b, b + 1, b + 2, b + 3);
    }
    return m;
}
Mesh mkEllipsoid(Vec3 r, int seg, int rings) {
    Mesh m;
    for (int j = 0; j <= rings; j++) for (int i = 0; i <= seg; i++) {
        f32 th = PI * j / rings, ph = TAU * i / seg;
        Vec3 d(sinf(th) * cosf(ph), -cosf(th), -sinf(th) * sinf(ph));
        m.vert(d * r, norm(d / r), {(f32)i / seg, (f32)j / rings});
    }
    for (int j = 0; j < rings; j++) for (int i = 0; i < seg; i++) {
        u32 a = (u32)(j * (seg + 1) + i), b = a + 1, c = a + (u32)seg + 1, d = c + 1;
        if (j) m.tri(a, b, d);
        if (j < rings - 1) m.tri(a, d, c);
    }
    return m;
}
Mesh mkSphere(f32 r, int seg, int rings) { return mkEllipsoid(Vec3(r), seg, rings); }
Mesh mkGrid(f32 w, f32 d, int nx, int nz) {
    Mesh m;
    for (int j = 0; j <= nz; j++) for (int i = 0; i <= nx; i++) m.vert({w * ((f32)i / nx - 0.5f), 0, d * ((f32)j / nz - 0.5f)}, {0, 1, 0}, {w * i / nx, d * j / nz});
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { u32 a = (u32)(j * (nx + 1) + i), b = a + 1, c = a + (u32)nx + 1, e = c + 1; m.quad(a, c, e, b); }
    return m;
}
Mesh mkLathe(const std::vector<Vec2>& pr, int seg, f32 a0, f32 a1) {
    Mesh m;
    int n = (int)pr.size();
    f32 L = 0;
    for (int j = 0; j < n; j++) {
        if (j) L += len(pr[(size_t)j] - pr[(size_t)j - 1]);
        Vec2 t = pr[(size_t)mmin(j + 1, n - 1)] - pr[(size_t)mmax(j - 1, 0)];
        Vec2 nn = norm(Vec2(t.y, -t.x));
        for (int i = 0; i <= seg; i++) {
            f32 a = mlerp(a0, a1, (f32)i / seg), ca = cosf(a), sa = -sinf(a);
            m.vert({pr[(size_t)j].x * ca, pr[(size_t)j].y, pr[(size_t)j].x * sa}, {nn.x * ca, nn.y, nn.x * sa}, {(f32)i / seg, L});
        }
    }
    for (int j = 0; j + 1 < n; j++) for (int i = 0; i < seg; i++) { u32 a = (u32)(j * (seg + 1) + i), b = a + 1, c = a + (u32)seg + 1, d = c + 1; if (pr[(size_t)j].x > 1e-6f) m.tri(a, b, d); if (pr[(size_t)j + 1].x > 1e-6f) m.tri(a, d, c); }
    return m;
}
Mesh mkTube(const std::vector<Vec3>& path, const std::vector<f32>& rad, int side, bool cap, f32 flat, Vec3 up) {
    Mesh m;
    int n = (int)path.size();
    if (n < 2) return m;
    Vec3 t = norm(path[1] - path[0]), u = len2(up) > 0 ? norm(up - t * dot(up, t)) : perp(t);
    f32 L = 0;
    for (int j = 0; j < n; j++) {
        Vec3 nt = norm(path[(size_t)mmin(j + 1, n - 1)] - path[(size_t)mmax(j - 1, 0)]);
        if (len2(up) > 0) u = norm(up - nt * dot(up, nt)); else u = norm(rot(qbetween(t, nt), u));
        t = nt;
        Vec3 v = cross(t, u);
        f32 r = rad[(size_t)mmin(j, (int)rad.size() - 1)];
        if (j) L += dist(path[(size_t)j], path[(size_t)j - 1]);
        for (int i = 0; i <= side; i++) { f32 a = TAU * i / side; Vec3 d = u * (cosf(a) * flat) + v * sinf(a); Vec3 nn = norm(u * cosf(a) + v * (sinf(a) * flat)); m.vert(path[(size_t)j] + d * r, nn, {(f32)i / side, L}); }
    }
    u32 S = (u32)side + 1;
    for (int j = 0; j + 1 < n; j++) for (u32 i = 0; i < (u32)side; i++) { u32 a = (u32)j * S + i, b = a + 1, c = a + S, d = c + 1; m.quad(a, b, d, c); }
    if (cap) for (int e = 0; e < 2; e++) {
        int j = e ? n - 1 : 0;
        Vec3 nn = norm(path[(size_t)j] - path[(size_t)(e ? n - 2 : 1)]);
        u32 cc = m.vert(path[(size_t)j], nn, {0.5f, e ? L : 0}), b = (u32)m.p.size();
        for (u32 i = 0; i < S; i++) m.vert(m.p[(u32)j * S + i], nn, m.uv[(u32)j * S + i]);
        for (u32 i = 0; i < (u32)side; i++) { if (e) m.tri(cc, b + i, b + i + 1); else m.tri(cc, b + i + 1, b + i); }
    }
    return m;
}
Mesh mkSweep(const std::vector<Vec3>& path, const std::vector<Vec2>& sec, bool closed, Vec3 up, bool cap) {
    Mesh m;
    int n = (int)path.size(), k = (int)sec.size();
    f32 L = 0;
    std::vector<f32> sl((size_t)k + 1, 0);
    for (int i = 1; i <= k; i++) sl[(size_t)i] = sl[(size_t)i - 1] + len(sec[(size_t)(i % k)] - sec[(size_t)i - 1]);
    int kk = closed ? k + 1 : k;
    for (int j = 0; j < n; j++) {
        Vec3 t = norm(path[(size_t)mmin(j + 1, n - 1)] - path[(size_t)mmax(j - 1, 0)]), s = norm(cross(t, up)), u = cross(s, t);
        if (j) L += dist(path[(size_t)j], path[(size_t)j - 1]);
        for (int i = 0; i < kk; i++) { Vec2 q = sec[(size_t)(i % k)]; m.vert(path[(size_t)j] + s * q.x + u * q.y, u, {sl[(size_t)i], L}); }
    }
    for (int j = 0; j + 1 < n; j++) for (int i = 0; i + 1 < kk; i++) { u32 a = (u32)(j * kk + i), b = a + 1, c = a + (u32)kk, d = c + 1; m.quad(a, b, d, c); }
    if (cap && closed) {
        auto T = triangulate(sec);
        for (int e = 0; e < 2; e++) {
            u32 b = (u32)m.p.size(); int j = e ? n - 1 : 0;
            for (int i = 0; i < k; i++) m.vert(m.p[(size_t)(j * kk + i)], {0, 1, 0}, sec[(size_t)i]);
            for (size_t i = 0; i + 2 < T.size(); i += 3) { if (e) m.tri(b + T[i], b + T[i + 1], b + T[i + 2]); else m.tri(b + T[i], b + T[i + 2], b + T[i + 1]); }
        }
    }
    m.smoothNormals();
    m.flatShade(35);
    return m;
}
std::vector<u32> triangulate(const std::vector<Vec2>& P) {
    std::vector<u32> out, v;
    int n = (int)P.size();
    f32 A = 0;
    for (int i = 0; i < n; i++) A += cross(P[(size_t)i], P[(size_t)((i + 1) % n)]);
    for (int i = 0; i < n; i++) v.push_back((u32)(A > 0 ? i : n - 1 - i));
    int guard = n * n + 10;
    while (v.size() > 2 && guard-- > 0) {
        bool cut = false;
        for (size_t i = 0; i < v.size(); i++) {
            u32 a = v[(i + v.size() - 1) % v.size()], b = v[i], c = v[(i + 1) % v.size()];
            if (cross(P[b] - P[a], P[c] - P[b]) <= 1e-12f) continue;
            bool in = false;
            for (u32 q : v) if (q != a && q != b && q != c && cross(P[b] - P[a], P[q] - P[a]) >= 0 && cross(P[c] - P[b], P[q] - P[b]) >= 0 && cross(P[a] - P[c], P[q] - P[c]) >= 0) { in = true; break; }
            if (in) continue;
            out.push_back(a); out.push_back(b); out.push_back(c);
            v.erase(v.begin() + (long)i);
            cut = true;
            break;
        }
        if (!cut) { for (size_t i = 0; i < v.size(); i++) { u32 a = v[(i + v.size() - 1) % v.size()], b = v[i], c = v[(i + 1) % v.size()]; if (fabsf(cross(P[b] - P[a], P[c] - P[b])) < 1e-9f) { v.erase(v.begin() + (long)i); cut = true; break; } } if (!cut) break; }
    }
    return out;
}
Mesh mkExtrude(const std::vector<Vec2>& poly, f32 depth) {
    Mesh m;
    int n = (int)poly.size();
    f32 A = 0;
    for (int i = 0; i < n; i++) A += cross(poly[(size_t)i], poly[(size_t)((i + 1) % n)]);
    auto T = triangulate(poly);
    for (int e = 0; e < 2; e++) {
        u32 b = (u32)m.p.size(); f32 z = e ? depth / 2 : -depth / 2;
        for (auto& q : poly) m.vert({q.x, q.y, z}, {0, 0, e ? 1.0f : -1.0f}, q);
        for (size_t i = 0; i + 2 < T.size(); i += 3) { if (e) m.tri(b + T[i], b + T[i + 1], b + T[i + 2]); else m.tri(b + T[i], b + T[i + 2], b + T[i + 1]); }
    }
    for (int i = 0; i < n; i++) {
        Vec2 a = poly[(size_t)i], c = poly[(size_t)((i + 1) % n)];
        if (A < 0) std::swap(a, c);
        Vec2 d = norm(c - a); Vec3 nn(d.y, -d.x, 0);
        u32 b = (u32)m.p.size();
        m.vert({a.x, a.y, -depth / 2}, nn); m.vert({c.x, c.y, -depth / 2}, nn); m.vert({c.x, c.y, depth / 2}, nn); m.vert({a.x, a.y, depth / 2}, nn);
        m.quad(b, b + 1, b + 2, b + 3);
    }
    return m;
}

// ───────────────────────────── BVH ─────────────────────────────
void Bvh::build(const Mesh& m) { build(m.p, m.idx); }
void Bvh::build(const std::vector<Vec3>& p, const std::vector<u32>& idx) {
    u32 nt = (u32)(idx.size() / 3);
    nodes.clear(); order.resize(nt); tv.clear();
    if (!nt) return;
    std::vector<Vec3> cen(nt); std::vector<Box3> bb(nt);
    for (u32 i = 0; i < nt; i++) { for (int k = 0; k < 3; k++) bb[i].add(p[idx[i * 3 + (u32)k]]); cen[i] = bb[i].center(); order[i] = i; }
    nodes.reserve(nt);
    nodes.push_back({});
    struct Job { u32 node, a, n; };
    std::vector<Job> st{{0, 0, nt}};
    while (!st.empty()) {
        Job j = st.back(); st.pop_back();
        Box3 b, cb;
        for (u32 i = j.a; i < j.a + j.n; i++) { b.add(bb[order[i]]); cb.add(cen[order[i]]); }
        nodes[j.node].lo = b.lo; nodes[j.node].hi = b.hi;
        Vec3 e = cb.size();
        int ax = e.x > e.y && e.x > e.z ? 0 : e.y > e.z ? 1 : 2;
        if (j.n <= 4 || e[ax] <= 0) { nodes[j.node].left = j.a; nodes[j.node].count = j.n; continue; }
        // 12 格的 SAH
        const int B = 12;
        Box3 bx[B]; u32 bn[B] = {};
        f32 k = B * 0.9999f / e[ax];
        for (u32 i = j.a; i < j.a + j.n; i++) { int s = (int)((cen[order[i]][ax] - cb.lo[ax]) * k); bn[s]++; bx[s].add(bb[order[i]]); }
        auto area = [](const Box3& q) { if (!q.valid()) return 0.0f; Vec3 s = q.size(); return s.x * s.y + s.y * s.z + s.z * s.x; };
        f32 best = 1e30f; int bs = -1;
        f32 rc[B]; Box3 r; u32 rn = 0;
        for (int i = B - 1; i > 0; i--) { r.add(bx[i]); rn += bn[i]; rc[i] = area(r) * (f32)rn; }
        Box3 l; u32 ln = 0;
        for (int i = 0; i < B - 1; i++) { l.add(bx[i]); ln += bn[i]; f32 c = area(l) * (f32)ln + rc[i + 1]; if (ln && ln < j.n && c < best) { best = c; bs = i; } }
        u32 mid;
        if (bs < 0) { mid = j.a + j.n / 2; std::nth_element(order.begin() + j.a, order.begin() + mid, order.begin() + j.a + j.n, [&](u32 a, u32 c) { return cen[a][ax] < cen[c][ax]; }); }
        else mid = (u32)(std::partition(order.begin() + j.a, order.begin() + j.a + j.n, [&](u32 a) { return (int)((cen[a][ax] - cb.lo[ax]) * k) <= bs; }) - order.begin());
        u32 L = (u32)nodes.size();
        nodes[j.node].left = L; nodes[j.node].count = 0;
        nodes.push_back({}); nodes.push_back({});
        st.push_back({L, j.a, mid - j.a}); st.push_back({L + 1, mid, j.a + j.n - mid});
    }
    tv.resize((size_t)nt * 3);
    for (u32 i = 0; i < nt; i++) for (u32 k = 0; k < 3; k++) tv[i * 3 + k] = p[idx[order[i] * 3 + k]];
}
Hit Bvh::ray(Vec3 o, Vec3 d, f32 tmax) const {
    Hit h; h.t = tmax;
    if (nodes.empty()) return h;
    Vec3 id(1 / (fabsf(d.x) > 1e-12f ? d.x : 1e-12f), 1 / (fabsf(d.y) > 1e-12f ? d.y : 1e-12f), 1 / (fabsf(d.z) > 1e-12f ? d.z : 1e-12f));
    auto box = [&](const Node& n) { Vec3 a = (n.lo - o) * id, b = (n.hi - o) * id, lo = vmin(a, b), hi = vmax(a, b); f32 t0 = mmax(mmax(lo.x, lo.y), mmax(lo.z, 0.0f)), t1 = mmin(mmin(hi.x, hi.y), mmin(hi.z, h.t)); return t0 <= t1 ? t0 : 1e30f; };
    u32 st[64]; int sp = 0; st[sp++] = 0;
    while (sp) {
        const Node& n = nodes[st[--sp]];
        if (box(n) >= 1e30f) continue;
        if (n.count) {
            for (u32 i = n.left; i < n.left + n.count; i++) {
                Vec3 a = tv[i * 3], e1 = tv[i * 3 + 1] - a, e2 = tv[i * 3 + 2] - a, P = cross(d, e2);
                f32 det = dot(e1, P);
                if (fabsf(det) < 1e-14f) continue;
                f32 iv = 1 / det; Vec3 T = o - a; f32 u = dot(T, P) * iv;
                if (u < 0 || u > 1) continue;
                Vec3 Q = cross(T, e1); f32 v = dot(d, Q) * iv;
                if (v < 0 || u + v > 1) continue;
                f32 t = dot(e2, Q) * iv;
                if (t > 1e-6f && t < h.t) { h.t = t; h.tri = i; h.u = u; h.v = v; }
            }
        } else {
            f32 a = box(nodes[n.left]), b = box(nodes[n.left + 1]);
            if (a <= b) { if (b < 1e30f) st[sp++] = n.left + 1; if (a < 1e30f) st[sp++] = n.left; } else { if (a < 1e30f) st[sp++] = n.left; st[sp++] = n.left + 1; }
        }
    }
    return h;
}
f32 Bvh::closest(Vec3 q, f32 maxD, Vec3* out, Vec3* nn, u32* triOut) const {
    f32 best = maxD * maxD; bool any = false;
    if (nodes.empty()) return maxD;
    auto bd = [&](const Node& n) { Vec3 d = vmax(vmax(n.lo - q, q - n.hi), Vec3(0)); return len2(d); };
    u32 st[64]; int sp = 0; st[sp++] = 0;
    while (sp) {
        const Node& n = nodes[st[--sp]];
        if (bd(n) >= best) continue;
        if (n.count) {
            for (u32 i = n.left; i < n.left + n.count; i++) {
                Vec3 a = tv[i * 3], b = tv[i * 3 + 1], c = tv[i * 3 + 2], ab = b - a, ac = c - a, ap = q - a, r;
                f32 d1 = dot(ab, ap), d2 = dot(ac, ap);
                if (d1 <= 0 && d2 <= 0) r = a;
                else {
                    Vec3 bp = q - b; f32 d3 = dot(ab, bp), d4 = dot(ac, bp);
                    if (d3 >= 0 && d4 <= d3) r = b;
                    else {
                        f32 vc = d1 * d4 - d3 * d2;
                        if (vc <= 0 && d1 >= 0 && d3 <= 0) r = a + ab * (d1 / (d1 - d3));
                        else {
                            Vec3 cp = q - c; f32 d5 = dot(ab, cp), d6 = dot(ac, cp);
                            if (d6 >= 0 && d5 <= d6) r = c;
                            else {
                                f32 vb = d5 * d2 - d1 * d6;
                                if (vb <= 0 && d2 >= 0 && d6 <= 0) r = a + ac * (d2 / (d2 - d6));
                                else {
                                    f32 va = d3 * d6 - d5 * d4;
                                    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) r = b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
                                    else { f32 dn = 1 / (va + vb + vc); r = a + ab * (vb * dn) + ac * (vc * dn); }
                                }
                            }
                        }
                    }
                }
                f32 dd = len2(q - r);
                if (dd < best) { best = dd; any = true; if (out) *out = r; if (nn) *nn = norm(cross(ab, ac)); if (triOut) *triOut = i; }
            }
        } else {
            f32 a = bd(nodes[n.left]), b = bd(nodes[n.left + 1]);
            if (a <= b) { if (b < best) st[sp++] = n.left + 1; if (a < best) st[sp++] = n.left; } else { if (a < best) st[sp++] = n.left; if (b < best) st[sp++] = n.left + 1; }
        }
    }
    return any ? sqrtf(best) : maxD;
}

}  // namespace i2m
