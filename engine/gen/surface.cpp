#include "surface.h"

namespace i2m {

std::vector<Vec3> meshNormals(const std::vector<Vec3>& p, const std::vector<u32>& idx) {
    std::vector<Vec3> n(p.size()); for (size_t t = 0; t + 2 < idx.size(); t += 3) { const u32* f = &idx[t]; Vec3 c = cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]); f32 l = len(c); if (l < 1e-14f) continue; c = c / l; for (int k = 0; k < 3; k++) { Vec3 a = p[f[(k + 1) % 3]] - p[f[k]], b = p[f[(k + 2) % 3]] - p[f[k]]; n[f[k]] += c * acosf(mclamp(dot(a, b) / mmax(1e-12f, len(a) * len(b)), -1.0f, 1.0f)); } }
    for (auto& v : n) v = norm(v); return n;
}
void MeshField::build(std::vector<Vec3> P, std::vector<u32> I) {
    p = std::move(P); idx = std::move(I); n = meshNormals(p, idx); bvh.build(p, idx); h = 0; fine.clear(); coarse.clear(); block.clear();
    std::vector<std::pair<u64, u32>> e(idx.size()); for (size_t i = 0; i < idx.size(); i++) { u32 a = idx[i], b = idx[i % 3 == 2 ? i - 2 : i + 1]; e[i] = {(u64)mmin(a, b) << 32 | mmax(a, b), (u32)i}; } std::sort(e.begin(), e.end()); en.assign(idx.size(), Vec3());
    for (size_t i = 0; i < e.size();) { size_t k = i; Vec3 s; while (k < e.size() && e[k].first == e[i].first) { const u32* f = &idx[e[k].second / 3 * 3]; s += norm(cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]])); k++; } for (; i < k; i++) en[e[i].second] = s; }
}
f32 MeshField::exact(Vec3 x, f32 maxD, u32* tri, Vec3* bary) const {
    Vec3 q; u32 t = ~0u; f32 d = bvh.closest(x, maxD, &q, nullptr, &t); if (t == ~0u) { if (tri) *tri = ~0u; return maxD; } t = bvh.order[t];
    const u32* f = &idx[t * 3]; Vec3 a = p[f[0]], e1 = p[f[1]] - a, e2 = p[f[2]] - a, r = q - a; f32 d00 = dot(e1, e1), d01 = dot(e1, e2), d11 = dot(e2, e2), d20 = dot(r, e1), d21 = dot(r, e2), dn = d00 * d11 - d01 * d01, v = dn > 1e-20f ? (d11 * d20 - d01 * d21) / dn : 0, w = dn > 1e-20f ? (d00 * d21 - d01 * d20) / dn : 0; v = msat(v); w = mclamp(w, 0.0f, 1 - v);
    if (tri) *tri = t; if (bary) *bary = Vec3(1 - v - w, v, w);
    const f32 b[3] = {1 - v - w, v, w}, E = 1e-4f; Vec3 N = cross(e1, e2); for (int k = 0; k < 3; k++) { if (b[k] > 1 - E) { N = n[f[k]]; break; } if (b[k] < E) N = en[t * 3 + (size_t)((k + 1) % 3)]; } return dot(x - q, N) < 0 ? -d : d;
}
void MeshField::bake(f32 hh, f32 band, f32 margin) {
    h = hh; Box3 b; for (u32 i : idx) b.add(p[i]); b = b.grow(margin); org = b.lo; const f32 S = h * B; for (int k = 0; k < 3; k++) { nb[k] = (int)ceilf((b.hi[k] - b.lo[k]) / S); nc[k] = nb[k] + 1; }      // 粗格的點就是方塊的角
    const size_t N = (size_t)nb[0] * nb[1] * nb[2]; coarse.resize((size_t)nc[0] * nc[1] * nc[2]); parallelFor((size_t)nc[1] * nc[2], [&](size_t r) { int y = (int)(r % (size_t)nc[1]), z = (int)(r / (size_t)nc[1]); f32 last = 1e9f; for (int x = 0; x < nc[0]; x++) { f32 d = exact(org + Vec3((f32)x, (f32)y, (f32)z) * S, fabsf(last) + S * 1.01f); coarse[r * (size_t)nc[0] + (size_t)x] = last = d; } }, 2);      // 沿著一排走：鄰居的距離加一格就是上限，找起來快很多
    block.assign(N, -1); std::vector<u32> todo; const f32 R = S * 0.8661f + band; for (size_t i = 0; i < N; i++) { int x = (int)(i % (size_t)nb[0]), y = (int)(i / (size_t)nb[0] % (size_t)nb[1]), z = (int)(i / (size_t)nb[0] / (size_t)nb[1]); f32 m = 1e9f; for (int k = 0; k < 8; k++) m = mmin(m, fabsf(coarse[(size_t)(x + (k & 1)) + (size_t)nc[0] * ((size_t)(y + ((k >> 1) & 1)) + (size_t)nc[1] * (size_t)(z + (k >> 2)))])); if (m < R) { block[i] = (i32)todo.size(); todo.push_back((u32)i); } }
    fine.resize(todo.size() * C * C * C); parallelFor(todo.size(), [&](size_t t) { u32 i = todo[t]; Vec3 o = org + Vec3((f32)(i % (u32)nb[0]), (f32)(i / (u32)nb[0] % (u32)nb[1]), (f32)(i / (u32)nb[0] / (u32)nb[1])) * S; f32* v = &fine[t * C * C * C]; for (int z = 0; z < C; z++) for (int y = 0; y < C; y++) { f32 last = 1e9f; for (int x = 0; x < C; x++) *v++ = last = exact(o + Vec3((f32)x, (f32)y, (f32)z) * h, fabsf(last) + h * 1.01f); } }, 4);
}
f32 MeshField::operator()(Vec3 x) const {
    if (h == 0) return exact(x); const f32 S = h * B; Vec3 q = (x - org) / S, c = vmax(Vec3(0), vmin(q, Vec3((f32)nb[0] - 1e-4f, (f32)nb[1] - 1e-4f, (f32)nb[2] - 1e-4f))); const f32 out = len(q - c) * S; const int X = (int)c.x, Y = (int)c.y, Z = (int)c.z; const i32 bi = block[(size_t)X + (size_t)nb[0] * ((size_t)Y + (size_t)nb[1] * (size_t)Z)];
    const f32* v; int sx, sy; Vec3 f(c.x - X, c.y - Y, c.z - Z); if (bi >= 0) { f = f * (f32)B; int i = mmin((int)f.x, B - 1), j = mmin((int)f.y, B - 1), k = mmin((int)f.z, B - 1); f -= Vec3((f32)i, (f32)j, (f32)k); v = &fine[(size_t)bi * C * C * C + (size_t)(i + C * (j + C * k))]; sx = C; sy = C * C; } else { v = &coarse[(size_t)X + (size_t)nc[0] * ((size_t)Y + (size_t)nc[1] * (size_t)Z)]; sx = nc[0]; sy = nc[0] * nc[1]; }
    auto lx = [&](const f32* a) { return a[0] + (a[1] - a[0]) * f.x; }; f32 a = mlerp(lx(v), lx(v + sx), f.y), b = mlerp(lx(v + sy), lx(v + sy + sx), f.y); return mlerp(a, b, f.z) + out;
}

void SurfaceWrap::build(const std::vector<Vec3>& a, const std::vector<Vec3>& b, const std::vector<u32>& idx, const std::vector<u8>& group) {
    std::vector<Vec3> na = meshNormals(a, idx), nb = meshNormals(b, idx); std::vector<f32> area(a.size(), 0); std::vector<Vec2> tw(a.size()); for (size_t t = 0; t + 2 < idx.size(); t += 3) { const u32* f = &idx[t]; f32 s = len(cross(a[f[1]] - a[f[0]], a[f[2]] - a[f[0]])) / 6; for (int k = 0; k < 3; k++) area[f[k]] += s; }
    // 每個頂點的剛體旋轉：先把法線轉過去，再繞著新法線轉到和周圍的邊對齊
    std::vector<Quat> q1(a.size()); for (size_t i = 0; i < a.size(); i++) if (area[i] > 0) q1[i] = qbetween(na[i], nb[i]);
    for (size_t t = 0; t + 2 < idx.size(); t += 3) for (int k = 0; k < 3; k++) for (int o = 1; o < 3; o++) { u32 i = idx[t + (size_t)k], j = idx[t + (size_t)((k + o) % 3)]; Vec3 x = rot(q1[i], a[j] - a[i]), y = b[j] - b[i], N = nb[i]; x -= N * dot(N, x); y -= N * dot(N, y); tw[i] = tw[i] + Vec2(dot(x, y), dot(N, cross(x, y))); }
    Box3 bx; std::vector<S> v; for (size_t i = 0; i < a.size(); i++) if (group[i] && area[i] > 0) { S e; e.a = a[i]; e.b = b[i]; e.q = norm(qaxis(nb[i], atan2f(tw[i].y, tw[i].x)) * q1[i]); e.w = area[i]; e.g = group[i]; v.push_back(e); bx.add(a[i]); }
    lo = bx.lo; for (int k = 0; k < 3; k++) n[k] = (int)((bx.hi[k] - bx.lo[k]) / h) + 1; auto id = [&](Vec3 p) { return (size_t)((p.x - lo.x) / h) + (size_t)n[0] * ((size_t)((p.y - lo.y) / h) + (size_t)n[1] * (size_t)((p.z - lo.z) / h)); };
    cell.assign((size_t)n[0] * n[1] * n[2] + 1, 0); for (auto& e : v) cell[id(e.a) + 1]++; for (size_t i = 1; i < cell.size(); i++) cell[i] += cell[i - 1]; s.resize(v.size()); std::vector<u32> at(cell.begin(), cell.end() - 1); for (auto& e : v) s[at[id(e.a)]++] = e;
}
Vec3 SurfaceWrap::pt(Vec3 x, u32 allow, Quat* turn) const {
    if (turn) *turn = Quat(); if (s.empty()) return x; int c[3], far = 0; for (int k = 0; k < 3; k++) { c[k] = (int)floorf((x[k] - lo[k]) / h); far = mmax(far, mmax(-c[k], c[k] - n[k] + 1)); }
    // 一圈一圈往外找最近的樣本；找到以後，把「最近距離＋一點寬度」以內的全部算進來
    auto shell = [&](int r, const auto& fn) { for (int z = mmax(0, c[2] - r); z <= mmin(n[2] - 1, c[2] + r); z++) for (int y = mmax(0, c[1] - r); y <= mmin(n[1] - 1, c[1] + r); y++) { const bool face = abs(z - c[2]) == r || abs(y - c[1]) == r; for (int xx = c[0] - r; xx <= c[0] + r; xx += face ? 1 : mmax(1, 2 * r)) if (xx >= 0 && xx < n[0]) { size_t i = (size_t)xx + (size_t)n[0] * ((size_t)y + (size_t)n[1] * (size_t)z); for (u32 e = cell[i]; e < cell[i + 1]; e++) if (s[e].g & allow) fn(s[e]); } } };
    f32 best = 1e9f; int r = mmax(0, far - 1); const int R = n[0] + n[1] + n[2] + far; for (; r <= R; r++) { shell(r, [&](const S& e) { best = mmin(best, len2(e.a - x)); }); if (best < sq(r * h)) break; } if (best > 1e8f) return x; const f32 d0 = sqrtf(best), wd = mclamp(0.020f + 0.30f * d0, 0.020f, 0.060f), lim = d0 + wd;
    Vec3 sum; f32 ws = 0; Quat qs(0, 0, 0, 0), q0; bool any = false; for (int k = mmax(0, far - 1); k <= (int)(lim / h) + 1; k++) shell(k, [&](const S& e) { Vec3 d = x - e.a; f32 l2 = len2(d); if (l2 >= lim * lim) return; f32 w = e.w * sq(1 - (sqrtf(l2) - d0) / wd); sum += (e.b + rot(e.q, d)) * w; ws += w; if (turn) { if (!any) { q0 = e.q; any = true; } f32 g = dot(q0, e.q) < 0 ? -w : w; qs = {qs.x + e.q.x * g, qs.y + e.q.y * g, qs.z + e.q.z * g, qs.w + e.q.w * g}; } });
    if (turn) *turn = norm(qs); return sum / ws;
}
void SurfaceWrap::apply(Mesh& m, const std::function<u32(Vec3)>& allow) const { parallelFor(m.p.size(), [&](size_t i) { Quat q; Vec3 x = m.p[i]; m.p[i] = pt(x, allow(x), &q); m.n[i] = norm(rot(q, m.n[i])); }, 64); }

}  // namespace i2m
