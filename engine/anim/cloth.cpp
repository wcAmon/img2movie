#include "cloth.h"

#include <map>
#include <queue>

namespace i2m {

std::vector<int> Cloth::grid(const std::string& name, u32 mat, int nu, int nv, bool wrap, const std::function<Vec3(int, int)>& pos, const std::function<Vec2(int, int)>& pattern, const std::function<bool(int, int)>& keep, f32 dragK, f32 shear, f32 bend, f32 off, int subdiv, const std::function<f32(int, int, int, int)>& rest) {
    std::vector<int> id((size_t)(nu * nv), -1); ClothPiece P; P.name = name; P.mat = mat; P.v0 = x.size(); P.subdiv = subdiv; P.drag = dragK; P.nu = nu; P.nv = nv; int pi = (int)pieces.size(); auto I = [&](int i, int j) -> int& { return id[(size_t)(j * nu + i)]; };
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) if (!keep || keep(i, j)) { I(i, j) = (int)x.size(); x.push_back(pos(i, j)); w.push_back(1); drag.push_back(dragK); thick.push_back(gap); pat.push_back(pattern(i, j)); piece.push_back(pi); torsoOff.push_back(off); nocol.push_back(0); }
    auto at = [&](int i, int j) -> int { if (wrap) i = (i % nu + nu) % nu; if (i < 0 || j < 0 || i >= nu || j >= nv) return -1; return I(i, j); };
    // 裁片上相鄰兩點的距離；接起來的那一圈用平均寬度
    auto L = [&](int i, int j, int i2, int j2) { if (rest) return rest(i, j, i2, j2); Vec2 a = pattern(i, j), b; if (wrap && i2 >= nu) { Vec2 e0 = pattern(nu - 2, j2), e1 = pattern(nu - 1, j2); b = e1 + (e1 - e0) * (f32)(i2 - nu + 1); } else if (wrap && i2 < 0) { Vec2 e0 = pattern(0, j2), e1 = pattern(1, j2); b = e0 + (e1 - e0) * (f32)i2; } else b = pattern(i2, j2); return len(b - a); };
    auto con = [&](int i, int j, int i2, int j2, f32 c) { int a = at(i, j), b = at(i2, j2); if (a >= 0 && b >= 0) dist.push_back({(u32)a, (u32)b, L(i, j, i2, j2), c}); };
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { if (at(i, j) < 0) continue; con(i, j, i + 1, j, 0); con(i, j, i, j + 1, 0); con(i, j, i + 1, j + 1, shear); con(i, j, i - 1, j + 1, shear); if (at(i + 1, j) >= 0) con(i, j, i + 2, j, bend); if (at(i, j + 1) >= 0) con(i, j, i, j + 2, bend); }
    for (int j = 0; j + 1 < nv; j++) for (int i = 0; i < nu; i++) {
        int a = at(i, j), b = at(i + 1, j), c = at(i + 1, j + 1), d = at(i, j + 1); if (!wrap && i + 1 >= nu) continue; u32 v0 = (u32)P.v0; auto T = [&](int p, int q2, int r) { if (p < 0 || q2 < 0 || r < 0) return; P.tri.push_back((u32)p - v0); P.tri.push_back((u32)q2 - v0); P.tri.push_back((u32)r - v0); };
        if ((i + j) & 1) { T(a, d, c); T(a, c, b); if (a < 0) T(b, d, c); if (c < 0) T(a, d, b); } else { T(a, d, b); T(b, d, c); if (b < 0) T(a, d, c); if (d < 0) T(a, c, b); }
    }
    P.vn = x.size() - P.v0; P.uv.assign(pat.begin() + (i64)P.v0, pat.end()); pieces.push_back(P); return id;
}
// Loop 細分，記成「細頂點＝粗頂點的加權和」
static void subdivide(ClothPiece& P) {
    typedef std::vector<std::pair<u32, f32>> Row; std::vector<Row> S(P.vn); for (size_t i = 0; i < P.vn; i++) S[i] = {{(u32)i, 1.0f}}; std::vector<u32> tri = P.tri; std::vector<Vec2> uv = P.uv;
    for (int lv = 0; lv < P.subdiv; lv++) {
        size_t n = S.size(); std::map<std::pair<u32, u32>, u32> em; struct E { u32 a, b, o0, o1; int c; }; std::vector<E> es; auto edge = [&](u32 a, u32 b, u32 o) { auto k = std::minmax(a, b); auto it = em.find(k); if (it == em.end()) { em[k] = (u32)es.size(); es.push_back({k.first, k.second, o, 0, 1}); return (u32)es.size() - 1; } es[it->second].o1 = o; es[it->second].c++; return it->second; };
        std::vector<u32> te(tri.size()); for (size_t t = 0; t < tri.size(); t += 3) for (int k = 0; k < 3; k++) te[t + (size_t)k] = edge(tri[t + (size_t)k], tri[t + (size_t)(k + 1) % 3], tri[t + (size_t)(k + 2) % 3]);
        std::vector<std::vector<u32>> nb(n), bn(n); for (auto& e : es) { nb[e.a].push_back(e.b); nb[e.b].push_back(e.a); if (e.c == 1) { bn[e.a].push_back(e.b); bn[e.b].push_back(e.a); } }
        std::vector<Row> R(n + es.size()); std::vector<Vec2> U(n + es.size()); auto acc = [&](Row& r, const Row& s, f32 w) { for (auto& p : s) { bool f = false; for (auto& q : r) if (q.first == p.first) { q.second += p.second * w; f = true; break; } if (!f) r.push_back({p.first, p.second * w}); } };
        parallelFor(n, [&](size_t i) { U[i] = uv[i]; if (bn[i].size() == 2) { acc(R[i], S[i], 0.75f); for (u32 k : bn[i]) acc(R[i], S[k], 0.125f); } else if (!bn[i].empty()) R[i] = S[i]; else { f32 k = (f32)nb[i].size(), b = k == 3 ? 3.0f / 16 : 3.0f / (8 * k); acc(R[i], S[i], 1 - k * b); for (u32 q : nb[i]) acc(R[i], S[q], b); } }, 256);
        parallelFor(es.size(), [&](size_t i) { auto& e = es[i]; Row& r = R[n + i]; U[n + i] = (uv[e.a] + uv[e.b]) * 0.5f; if (e.c == 2) { acc(r, S[e.a], 0.375f); acc(r, S[e.b], 0.375f); acc(r, S[e.o0], 0.125f); acc(r, S[e.o1], 0.125f); } else { acc(r, S[e.a], 0.5f); acc(r, S[e.b], 0.5f); } }, 256);
        std::vector<u32> nt; nt.reserve(tri.size() * 4); for (size_t t = 0; t < tri.size(); t += 3) { u32 a = tri[t], b = tri[t + 1], c = tri[t + 2], x = (u32)n + te[t], y = (u32)n + te[t + 1], z = (u32)n + te[t + 2]; for (u32 v : {a, x, z, x, b, y, z, y, c, x, y, z}) nt.push_back(v); }
        S.swap(R); uv.swap(U); tri.swap(nt);
    }
    // 接起來的那一圈 uv 會從頭跳到尾：跨過去的三角形另外複製頂點
    f32 lo = 1e9f, hi = -1e9f; for (auto& u : uv) { lo = mmin(lo, u.x); hi = mmax(hi, u.x); } (void)lo; (void)hi;
    P.so.assign(1, 0); for (auto& r : S) { for (auto& p : r) if (fabsf(p.second) > 1e-5f) { P.si.push_back(p.first); P.sw.push_back(p.second); } P.so.push_back((u32)P.si.size()); }
    Mesh& m = P.out; m.p.assign(S.size(), Vec3()); m.n.assign(S.size(), Vec3(0, 1, 0)); m.uv = uv; m.c.assign(S.size(), 0x00ffffff); m.aux.assign(S.size(), packAux(P.mat)); m.idx = tri; for (size_t i = 0; i < m.p.size(); i++) m.p[i] = Vec3(uv[i].x, uv[i].y, (f32)i * 1e-6f);
}
f32 Cloth::Grid::at(Vec3 p) const {
    Vec3 q = (p - lo) * (1 / h); if (q.x < 0 || q.y < 0 || q.z < 0 || q.x >= n[0] - 1 || q.y >= n[1] - 1 || q.z >= n[2] - 1) return 0.2f;
    int x = (int)q.x, y = (int)q.y, z = (int)q.z; f32 a = q.x - x, b = q.y - y, c = q.z - z; const f32* e = &d[(size_t)(x + n[0] * (y + n[1] * z))]; size_t Y = (size_t)n[0], Z = (size_t)n[0] * (size_t)n[1];
    return mlerp(mlerp(mlerp(e[0], e[1], a), mlerp(e[Y], e[Y + 1], a), b), mlerp(mlerp(e[Z], e[Z + 1], a), mlerp(e[Z + Y], e[Z + Y + 1], a), b), c);
}
void Cloth::finish() {
    size_t n = x.size(); hold.resize(n, 0); holdAt = x;
    if (torso) { tg_.lo = Vec3(-0.30f, 0.76f, -0.28f); tg_.h = 0.010f; tg_.n[0] = 61; tg_.n[1] = 82; tg_.n[2] = 57; tg_.d.resize((size_t)(tg_.n[0] * tg_.n[1] * tg_.n[2])); parallelFor((size_t)tg_.n[2], [&](size_t z) { for (int y = 0; y < tg_.n[1]; y++) for (int X = 0; X < tg_.n[0]; X++) tg_.d[(size_t)(X + tg_.n[0] * (y + tg_.n[1] * (int)z))] = torso(tg_.lo + Vec3((f32)X, (f32)y, (f32)z) * tg_.h); }); }
    // 著色：同一批的約束彼此不共用質點，可以平行解
    auto color = [n](const auto& in, auto& out) { std::vector<u64> used(n, 0); out.clear(); for (auto& d : in) { u64 u = used[d.a] | used[d.b]; int c = 0; while (c < 63 && (u >> c & 1)) c++; used[d.a] |= 1ull << c; used[d.b] |= 1ull << c; if ((size_t)c >= out.size()) out.resize((size_t)c + 1); out[(size_t)c].push_back(d); } };
    color(dist, batch_); color(struts, sbatch_);
    // 牽繩：沿著布走到最近釘點的距離
    std::vector<u8> pinned(n, 0); for (auto& p : pins) if (p.k >= 1) { pinned[p.i] = 1; w[p.i] = 0; } for (auto& p : skinPins) { pinned[p.i] = 1; w[p.i] = 0; }
    std::vector<std::vector<std::pair<u32, f32>>> g(n); for (auto& d : dist) { g[d.a].push_back({d.b, d.rest}); g[d.b].push_back({d.a, d.rest}); }
    std::vector<f32> D(n, 1e9f); std::vector<u32> from(n, ~0u); typedef std::pair<f32, u32> Q; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> pq; for (size_t i = 0; i < n; i++) if (pinned[i]) { D[i] = 0; from[i] = (u32)i; pq.push({0, (u32)i}); }
    while (!pq.empty()) { auto [d, i] = pq.top(); pq.pop(); if (d > D[i]) continue; for (auto& e : g[i]) if (d + e.second < D[e.first]) { D[e.first] = d + e.second; from[e.first] = from[i]; pq.push({D[e.first], e.first}); } }
    leash.clear(); for (size_t i = 0; i < n; i++) if (!pinned[i] && from[i] != ~0u) leash.push_back({(u32)i, from[i], D[i] * 1.01f});
    parallelFor(pieces.size(), [&](size_t i) { subdivide(pieces[i]); });
}
void Cloth::simulate(const Skeleton& sk, const World& W, const std::function<void(f32, Pose&)>& poseAt, f32 preroll, const std::function<Vec3(f32)>& origin) {
    size_t n = x.size(); fps = W.fps; t0 = W.simT0(); frames = (int)ceilf(W.simSpan() * fps) + 3; org.resize((size_t)frames); q.assign((size_t)frames * n * 3, 0);
    int pre = (int)ceilf(preroll * fps); const f32 dt = 1 / (fps * substeps); std::vector<Vec3> p(n), v(n), nr(n), dx(n); std::vector<u32> cellOf(n), sorted(n), msk(n); std::vector<f32> flr(n); std::vector<Vec3> wnd(n); std::vector<u32> npair, pairs, inn(n, ~0u); std::vector<Vec3> sn(n); std::vector<int> und(n); for (size_t i = 0; i < n; i++) und[i] = pieces[(size_t)piece[i]].under; std::vector<f32> out0(pieces.size(), 0); for (auto& pc : pieces) if (pc.under >= 0) out0[(size_t)pc.under] = 2;      // out0：2＝還不知道朝向、±1＝法向要不要反過來、0＝不用算
    const size_t BL = 1024; auto par = [&](size_t cnt, const std::function<void(size_t, size_t)>& fn) { size_t b = (cnt + BL - 1) / BL; if (b <= 1) { if (cnt) fn(0, cnt); return; } parallelFor(b, [&](size_t i) { fn(i * BL, mmin(cnt, (i + 1) * BL)); }); };
    std::vector<std::vector<u32>> adj(n); std::vector<u32> tris; for (auto& pc : pieces) for (u32 t : pc.tri) tris.push_back(t + (u32)pc.v0); for (size_t t = 0; t < tris.size(); t += 3) for (int k = 0; k < 3; k++) adj[tris[t + (size_t)k]].push_back((u32)t);
    auto xf = [&](const Pose& P, int b, Vec3 a) { return P.w[(size_t)b].pt(a - sk.b[(size_t)b].at); };
    int total = pre + frames; std::vector<Pose> ps((size_t)substeps + 1); const int hb0 = hipBone < 0 ? 0 : hipBone;
    for (int fr = 0; fr < total; fr++) {
        const f32 tf = t0 + (fr - pre) / fps; if (fr >= pre) { int k = fr - pre; org[(size_t)k] = origin(tf); i16* o = &q[(size_t)k * n * 3]; par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) for (int z = 0; z < 3; z++) o[i * 3 + (size_t)z] = (i16)mclamp((x[i][z] - org[(size_t)k][z]) * 12000.0f, -32767.0f, 32767.0f); }); }
        if (fr + 1 == total) break;
        parallelFor((size_t)substeps + 1, [&](size_t s) { poseAt(tf + (f32)s * dt, ps[s]); });
        // 鄰居表（每格一次，留一點餘裕）
        f32 tm = 0; for (f32 k : thick) tm = mmax(tm, k); const f32 R = (tm + gap) * 0.5f + 0.010f, cs = R; const u32 HS = 1u << 17; std::vector<u32> start(HS + 1, 0); auto H = [&](int a, int b, int c) { return ((u32)a * 73856093u ^ (u32)b * 19349663u ^ (u32)c * 83492791u) & (HS - 1); };
        par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) cellOf[i] = H((int)floorf(x[i].x / cs), (int)floorf(x[i].y / cs), (int)floorf(x[i].z / cs)); }); for (size_t i = 0; i < n; i++) start[cellOf[i] + 1]++; for (u32 i = 0; i < HS; i++) start[i + 1] += start[i]; { std::vector<u32> at(start.begin(), start.end() - 1); for (size_t i = 0; i < n; i++) sorted[at[cellOf[i]]++] = (u32)i; }
        // 每格先問一次：地面多高、風多大、可能碰到哪些膠囊（布一格最多移動幾公分）
        { const Pose& M = ps[(size_t)substeps / 2]; std::vector<Vec3> ca(caps.size()), cb(caps.size()); for (size_t k = 0; k < caps.size(); k++) { ca[k] = xf(M, caps[k].bone, caps[k].a); cb[k] = xf(M, caps[k].bone, caps[k].b); } Vec3 og = origin(tf); f32 ref = W.floor(og.x * sc, og.z * sc, og.y * sc) / sc;
          par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { flr[i] = x[i].y < ref + 0.45f ? W.floor(x[i].x * sc, x[i].z * sc, (x[i].y + 0.3f) * sc) / sc + 0.010f : -1e9f; wnd[i] = W.windAt(x[i], tf) * 1.9f; u32 m = 0; for (size_t k = 0; k < caps.size(); k++) { Vec3 ab = cb[k] - ca[k]; f32 u = msat(dot(x[i] - ca[k], ab) / len2(ab)); if (len(x[i] - ca[k] - ab * u) < mlerp(caps[k].ra, caps[k].rb, u) + 0.11f) m |= 1u << k; } msk[i] = m; } }); }
        const f32 R1 = gap + 0.009f; const int MX = 40; npair.assign(n, 0); pairs.resize(n * MX); par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { if (nocol[i]) continue; Vec3 c = x[i]; int X = (int)floorf(c.x / cs), Y = (int)floorf(c.y / cs), Z = (int)floorf(c.z / cs); u32 cnt = 0, seen[27]; int ns = 0; for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int ex = -1; ex <= 1; ex++) { u32 h = H(X + ex, Y + dy, Z + dz); bool dup = false; for (int k = 0; k < ns; k++) if (seen[k] == h) dup = true; if (dup) continue; seen[ns++] = h; for (u32 s = start[h]; s < start[h + 1] && cnt < (u32)MX; s++) { u32 j = sorted[s]; if (j == i || nocol[j]) continue; { f32 rr = thick[i] + thick[j] > gap * 2.1f ? R : R1; if (len2(x[j] - c) > rr * rr) continue; } if (und[i] == piece[j] || und[j] == piece[i]) continue; if (piece[i] == piece[j] && len2(Vec3(pat[i].x - pat[j].x, pat[i].y - pat[j].y, 0)) < sq(gap * 1.8f)) continue; pairs[i * MX + cnt++] = j; } } npair[i] = cnt; } });
        // 外層的每個質點：最近的內層質點是誰（之後用它的法向分裡外）
        par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { inn[i] = ~0u; if (und[i] < 0 || w[i] == 0) continue; Vec3 c = x[i]; int X = (int)floorf(c.x / cs), Y = (int)floorf(c.y / cs), Z = (int)floorf(c.z / cs); f32 best = R * R; for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int ex = -1; ex <= 1; ex++) { u32 h = H(X + ex, Y + dy, Z + dz); for (u32 s = start[h]; s < start[h + 1]; s++) { u32 j = sorted[s]; if (piece[j] != und[i]) continue; f32 q2 = len2(x[j] - c); if (q2 < best) { best = q2; inn[i] = j; } } } } });
        for (int s = 0; s < substeps; s++) {
            const Pose &A = ps[(size_t)s], &B = ps[(size_t)s + 1]; 
            if (s % 3 == 0) par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { Vec3 m; for (u32 T : adj[i]) m += cross(x[tris[T + 1]] - x[tris[T]], x[tris[T + 2]] - x[tris[T]]); nr[i] = norm(m); } });
            if (s % 3 == 0) for (size_t pi = 0; pi < pieces.size(); pi++) if (out0[pi] != 0) {
                const ClothPiece& pc = pieces[pi]; const int nu = pc.nu, nv = pc.nv; if (out0[pi] == 2) { f32 e = 0; int hb = hipBone < 0 ? 0 : hipBone; Vec3 o = xf(A, hb, sk.b[(size_t)hb].at); for (size_t i = pc.v0; i < pc.v0 + pc.vn; i++) e += dot(nr[i], xz(x[i] - o)); out0[pi] = e < 0 ? -1.0f : 1.0f; }
                const f32 sg = out0[pi]; const Vec3* a = &nr[pc.v0]; std::vector<Vec3> h(pc.vn);
                par(pc.vn, [&](size_t lo, size_t hi) { for (size_t q2 = lo; q2 < hi; q2++) { int i = (int)q2 % nu, k = (int)q2 / nu; Vec3 g; for (int e = -6; e <= 6; e++) g += a[k * nu + mclamp(i + e, 0, nu - 1)]; h[q2] = g; } });
                par(pc.vn, [&](size_t lo, size_t hi) { for (size_t q2 = lo; q2 < hi; q2++) { int i = (int)q2 % nu, k = (int)q2 / nu; Vec3 g; for (int e = -2; e <= 2; e++) g += h[(size_t)(mclamp(k + e, 0, nv - 1) * nu + i)]; sn[pc.v0 + q2] = norm(g) * sg; } });
            }
            par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { if (w[i] == 0) { p[i] = x[i]; continue; } Vec3 wd = wnd[i] - v[i]; f32 dn = dot(wd, nr[i]); v[i] += (Vec3(0, -gravity, 0) + nr[i] * (dn * drag[i]) + wd * (0.10f * drag[i])) * dt; if (hold[i] > 0) v[i] += (xf(A, hb0, holdAt[i]) - x[i]) * (hold[i] * dt); f32 l = len(v[i]); if (l > 9) v[i] = v[i] * (9 / l); p[i] = x[i] + v[i] * dt; } });
            for (auto& pn : pins) { Vec3 g = xf(B, pn.bone, pn.at); if (pn.k >= 1) p[pn.i] = g; else p[pn.i] = lerp(p[pn.i], g, pn.k); }
            for (auto& pn : skinPins) { Vec3 g; for (int k = 0; k < pn.n; k++) g += xf(B, pn.bone[k], pn.at[k]) * pn.w[k]; p[pn.i] = g; }
            const f32 idt2 = 1 / (dt * dt);
            for (int it = 0; it < 2; it++) for (auto& bt : batch_) par(bt.size(), [&](size_t a, size_t b) { for (size_t k = a; k < b; k++) { const Dist& d = bt[k]; f32 wa = w[d.a], wb = w[d.b], ws = wa + wb; if (ws == 0) continue; Vec3 e = p[d.b] - p[d.a]; f32 l = len(e); if (l < 1e-7f) continue; f32 c = (l - d.rest) / ((ws + d.comp * idt2) * l); p[d.a] += e * (c * wa); p[d.b] -= e * (c * wb); } });
            for (auto& bt : sbatch_) par(bt.size(), [&](size_t a, size_t b) { for (size_t k = a; k < b; k++) { const Strut& d = bt[k]; f32 wa = w[d.a], wb = w[d.b], ws = wa + wb; Vec3 e = p[d.b] - p[d.a]; f32 l2 = len2(e); if (ws == 0 || l2 >= d.min * d.min || l2 < 1e-10f) continue; f32 l = sqrtf(l2), c = 0.5f * (l - d.min) / (ws * l); p[d.a] += e * (c * wa); p[d.b] -= e * (c * wb); } });
            par(leash.size(), [&](size_t a, size_t b) { for (size_t k = a; k < b; k++) { const Leash& e = leash[k]; Vec3 d = p[e.i] - p[e.to]; f32 l = len(d); if (l > e.d) p[e.i] = p[e.to] + d * (e.d / l); } });
            // 布和布：每個質點只改自己（讀舊位置），平行也有確定的結果
            par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { dx[i] = Vec3(); if (w[i] == 0) continue; Vec3 m; int c = 0; for (u32 k = 0; k < npair[i]; k++) { u32 j = pairs[i * MX + k]; Vec3 d = p[i] - p[j]; f32 l2 = len2(d), r = (thick[i] + thick[j]) * 0.5f; if (l2 >= r * r || l2 < 1e-12f) continue; f32 l = sqrtf(l2); m += d * ((r - l) / l * (w[j] == 0 ? 1.0f : 0.5f)); m += ((p[j] - x[j]) - (p[i] - x[i])) * 0.06f; c++; } if (c) dx[i] = m * (1.0f / mmax(1.0f, c * 0.6f)); if (inn[i] != ~0u) { u32 j = inn[i]; Vec3 N = sn[j], d = p[i] - p[j]; f32 h = dot(d, N), g = (thick[i] + thick[j]) * 0.5f; if (h < g && h > -0.05f) { dx[i] += N * (g - h); dx[i] += ((p[j] - x[j]) - (p[i] - x[i])) * 0.05f; } } } });
            // 身體
            par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) {
                if (w[i] == 0) continue; Vec3 c = p[i] + dx[i]; const Vec3 pv = x[i];
                auto hit = [&](Vec3 nrm, f32 depth, int bone) { c += nrm * depth; const Xf &wa = A.w[(size_t)bone], &wb = B.w[(size_t)bone]; Vec3 mv = c - pv, body = wb.pt(wa.inv(pv)) - pv, rel = mv - body; Vec3 tg = rel - nrm * dot(rel, nrm); f32 tl = len(tg); if (tl > 1e-7f) c -= tg * mmin(1.0f, friction * mmax(depth, 0.0004f) / tl); };
                for (size_t ci = 0; ci < caps.size(); ci++) { if (!(msk[i] >> ci & 1)) continue; const ClothCollider& k = caps[ci]; const Xf& q2 = B.w[(size_t)k.bone]; Vec3 at = sk.b[(size_t)k.bone].at, l = q2.inv(c) + at, ab = k.b - k.a; f32 u = msat(dot(l - k.a, ab) / len2(ab)), r = mlerp(k.ra, k.rb, u) + thick[i] * 0.3f; Vec3 d = l - k.a - ab * u; f32 e = len(d); if (e < r && e > 1e-6f) hit(q2.dir(d * (1 / e)), r - e, k.bone); }
                if (torso && (len2(c - B.w[(size_t)spine.bone[0]].p) < sq(0.55f) || len2(c - B.w[(size_t)spine.bone[3]].p) < sq(0.50f))) {
                    Vec3 L[4], l; f32 sw[4]; for (int k = 0; k < 4; k++) L[k] = B.w[(size_t)spine.bone[k]].inv(c) + sk.b[(size_t)spine.bone[k]].at; l = L[1]; for (int e = 0; e < 2; e++) { spine.at(l.y, sw); l = L[0] * sw[0] + L[1] * sw[1] + L[2] * sw[2] + L[3] * sw[3]; }
                    const f32 d = tg_.at(l) - torsoOff[i]; if (d < 0) { const f32 e = 0.006f; const Vec3 g(tg_.at(l + Vec3(e, 0, 0)) - tg_.at(l - Vec3(e, 0, 0)), tg_.at(l + Vec3(0, e, 0)) - tg_.at(l - Vec3(0, e, 0)), tg_.at(l + Vec3(0, 0, e)) - tg_.at(l - Vec3(0, 0, e))); Vec3 dir; int mx = 0; for (int k = 0; k < 4; k++) { dir += B.w[(size_t)spine.bone[k]].dir(g) * sw[k]; if (sw[k] > sw[mx]) mx = k; } hit(norm(dir), -d, spine.bone[mx]); }
                }
                if (c.y < flr[i]) { c.y = flr[i]; c.x = mlerp(c.x, pv.x, 0.3f); c.z = mlerp(c.z, pv.z, 0.3f); }
                p[i] = c;
            } });
            f32 kd = 1 - 0.35f * dt; par(n, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) { v[i] = (p[i] - x[i]) * (kd / dt); x[i] = p[i]; } });
        }
    }
}
bool Cloth::save(const std::string& path) const { std::string s; s.append((const char*)org.data(), org.size() * sizeof(Vec3)); s.append((const char*)q.data(), q.size() * 2); return writeFile(path, s); }
bool Cloth::load(const std::string& path, const World& w) { std::string s; if (!readFile(path, s)) return false; fps = w.fps; t0 = w.simT0(); frames = (int)ceilf(w.simSpan() * fps) + 3; size_t a = (size_t)frames * sizeof(Vec3), b = (size_t)frames * x.size() * 6; if (s.size() != a + b) return false; org.resize((size_t)frames); q.resize(b / 2); memcpy(org.data(), s.data(), a); memcpy(q.data(), s.data() + a, b); return true; }
void Cloth::sample(f32 t, std::vector<Vec3>& o) const {
    size_t n = x.size(); o.resize(n); f32 u = mclamp((t - t0) * fps, 0.0f, (f32)(frames - 1)); int i = mmin((int)u, frames - 2); f32 f = u - i; int a[4] = {mmax(i - 1, 0), i, i + 1, mmin(i + 2, frames - 1)}; f32 k[4] = {-0.5f * f * f * f + f * f - 0.5f * f, 1.5f * f * f * f - 2.5f * f * f + 1, -1.5f * f * f * f + 2 * f * f + 0.5f * f, 0.5f * f * f * f - 0.5f * f * f};
    Vec3 og; for (int z = 0; z < 4; z++) og += org[(size_t)a[z]] * k[z];
    parallelFor((n + 2047) / 2048, [&](size_t b) { for (size_t v = b * 2048; v < mmin(n, (b + 1) * 2048); v++) { Vec3 s; for (int z = 0; z < 4; z++) { const i16* e = &q[((size_t)a[z] * n + v) * 3]; s += Vec3(e[0], e[1], e[2]) * k[z]; } o[v] = og + s * (1 / 12000.0f); } });
}
void Cloth::write(const ClothPiece& P, const std::vector<Vec3>& pts, SkinOut o) const {
    // o 指向顯示卡的上傳區：只能寫、不要讀（那裡讀回來慢上百倍），所以位置先放在自己的記憶體算完法向再寫出去
    static thread_local std::vector<Vec3> tp, tn; size_t n = P.out.p.size(); tp.resize(n); tn.assign(n, Vec3()); Vec3 *q = tp.data(), *np = tn.data(); const Vec3* src = &pts[P.v0];
    parallelFor((n + 4095) / 4096, [&](size_t b) { for (size_t i = b * 4096; i < mmin(n, (b + 1) * 4096); i++) { Vec3 s; for (u32 k = P.so[i]; k < P.so[i + 1]; k++) s += src[P.si[k]] * P.sw[k]; q[i] = s; } });
    const auto& ix = P.out.idx; for (size_t t = 0; t < ix.size(); t += 3) { Vec3 a = q[ix[t]], b = q[ix[t + 1]], c = q[ix[t + 2]], m = cross(b - a, c - a); np[ix[t]] += m; np[ix[t + 1]] += m; np[ix[t + 2]] += m; }
    parallelFor((n + 4095) / 4096, [&](size_t b) { for (size_t i = b * 4096; i < mmin(n, (b + 1) * 4096); i++) { o.p[i] = q[i]; o.a[i] = {packSnorm2(octEnc(norm(np[i]))), P.out.c[i], packHalf2(P.out.uv[i]), P.out.aux[i]}; } });
}
}  // namespace i2m
