#include "things.h"

namespace i2m {

bool Lumper::step(const LiveCast& C) {                                        // 第一輪量每根骨頭帶的那一塊多大，第二輪記哪幾格有表面
    std::vector<Lump>& o = out; const size_t N = C.parts.size(); if (!at) o.assign(C.bones.size(), Lump()); if (at >= 2 * N) return true; const bool turn = at >= N; const CastPart& p = C.parts[at++ % N]; if (!p.cloth) { const Mesh& M = p.mesh; for (size_t t = 0; t + 2 < M.idx.size(); t += 3) {
        const u32* i = &M.idx[t]; const Skin4& k = M.skin[i[0]]; int b = 0; for (int e = 1; e < 4; e++) if (k.w[e] > k.w[b]) b = e; Lump& q = o[k.j[b]]; const Vec3 v[3] = {M.p[i[0]], M.p[i[1]], M.p[i[2]]}; if (!turn) { q.actor = p.actor; for (Vec3 x : v) { q.lo = vmin(q.lo, x); q.hi = vmax(q.hi, x); } continue; }
        const Vec3 w = q.hi - q.lo; Vec3 c[3]; f32 far = 0; for (int e = 0; e < 3; e++) for (int j = 0; j < 3; j++) c[e][j] = w[j] > 1e-6f ? (v[e][j] - q.lo[j]) / w[j] * 4 : 0; for (int e = 0; e < 3; e++) { const Vec3 d = c[(e + 1) % 3] - c[e]; far = mmax(far, mmax(fabsf(d.x), mmax(fabsf(d.y), fabsf(d.z)))); }
        const int n = mclamp((int)ceilf(far * 2), 1, 8); for (int x = 0; x <= n; x++) for (int y = 0; x + y <= n; y++) { const Vec3 g = c[0] + (c[1] - c[0]) * ((f32)x / (f32)n) + (c[2] - c[0]) * ((f32)y / (f32)n); q.has |= (u64)1 << (mmin((int)g.x, 3) + mmin((int)g.y, 3) * 4 + mmin((int)g.z, 3) * 16); }
    } } return at >= 2 * N;
}

f64 Block::deep(f64 x, f64 z, Spot* out) const {
    f64 in = -1e9, best = 1e9; Spot n, q; const size_t N = pt.size(); if (N < 3) { q = N ? pt[0] : mid; best = 0; } else for (size_t i = 0; i < N; i++) {
        const Spot a = pt[i], b = pt[(i + 1) % N]; const f64 ex = b.x - a.x, ez = b.z - a.z, l = sqrt(ex * ex + ez * ez); if (l < 1e-9) continue; const f64 nx = ez / l, nz = -ex / l, d = (x - a.x) * nx + (z - a.z) * nz; if (d > in) { in = d; n = {nx, nz}; }
        const f64 k = clamp(((x - a.x) * ex + (z - a.z) * ez) / (l * l), 0, 1), px = a.x + ex * k, pz = a.z + ez * k, s = (x - px) * (x - px) + (z - pz) * (z - pz); if (s < best) { best = s; q = {px, pz}; }
    }
    if (N >= 3 && in <= 0) { if (out) *out = n; return w - in; }               // 在多邊形裡面：從最近的那一邊出去
    const f64 dx = x - q.x, dz = z - q.z, d = sqrt(dx * dx + dz * dz); if (out) *out = d > 1e-9 ? Spot{dx / d, dz / d} : Spot{1, 0}; return w - d;
}

static void hull(std::vector<Spot>& p) {                                      // 凸包，逆時針（x 往右、z 往上看）
    std::sort(p.begin(), p.end(), [](Spot a, Spot b) { return a.x < b.x || (a.x == b.x && a.z < b.z); }); const size_t n = p.size(); if (n < 3) return; std::vector<Spot> h(2 * n); size_t k = 0;
    auto left = [](Spot a, Spot b, Spot c) { return (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x); }; for (size_t i = 0; i < n; i++) { while (k >= 2 && left(h[k - 2], h[k - 1], p[i]) <= 1e-9) k--; h[k++] = p[i]; }
    for (size_t i = n - 1, t = k + 1; i > 0; i--) { while (k >= t && left(h[k - 2], h[k - 1], p[i - 1]) <= 1e-9) k--; h[k++] = p[i - 1]; } h.resize(k > 1 ? k - 1 : k); p.swap(h);
}
void blocksAt(const LiveCast& C, const CastFrame& F, const std::vector<Lump>& L, const std::vector<u8>& make, D3 foot, f64 far, std::vector<Block>& o) {
    o.clear(); const f64 lo = foot.y + 0.35, hi = foot.y + 1.65; const size_t A = mmin(C.actors.size(), F.root.size());      // 比一階高、比頭低的才會撞到
    auto put = [&](Block& b) { if (b.pt.empty()) return; if (b.pt.size() > 2) hull(b.pt); Spot a = b.pt[0], c = a; for (Spot q : b.pt) { a.x = fmin(a.x, q.x); a.z = fmin(a.z, q.z); c.x = fmax(c.x, q.x); c.z = fmax(c.z, q.z); } b.mid = {(a.x + c.x) / 2, (a.z + c.z) / 2}; b.r = 0; for (Spot q : b.pt) b.r = fmax(b.r, sqrt((q.x - b.mid.x) * (q.x - b.mid.x) + (q.z - b.mid.z) * (q.z - b.mid.z))); const f64 dx = b.mid.x - foot.x, dz = b.mid.z - foot.z; if (sqrt(dx * dx + dz * dz) < far + b.r + b.w) o.push_back(b); };
    auto cells = [&](const Lump& q, const Mat34& M, std::vector<Spot>& to) {      // 有表面的那幾格，和這個高度碰得到的
        const Vec3 w = (q.hi - q.lo) * 0.25f; const f64 tall = 0.5 * (fabs(M.m[1][0] * w.x) + fabs(M.m[1][1] * w.y) + fabs(M.m[1][2] * w.z)); for (int c = 0; c < 64; c++) if (q.has >> c & 1) { const Vec3 a = q.lo + Vec3((f32)(c & 3) * w.x, (f32)(c >> 2 & 3) * w.y, (f32)(c >> 4) * w.z); const f64 y = M.pt(a + w * 0.5f).y; if (y + tall < lo || y - tall > hi) continue; for (int e = 0; e < 8; e++) { const Vec3 v = M.pt(a + Vec3(e & 1 ? w.x : 0, e & 2 ? w.y : 0, e & 4 ? w.z : 0)); to.push_back({v.x, v.z}); } }
    };
    for (size_t a = 0; a < A; a++) {
        const u8 k = a < make.size() ? make[a] : (u8)MK_NONE; if (k == MK_NONE) continue; const Vec3 at = F.root[a].p, h = F.bone[(size_t)C.actors[a].bone].pt(C.actors[a].at); if (k == MK_HUMAN) { if (h.y < lo + 0.15 || at.y > foot.y + 1.5) continue; Block b; b.actor = (int)a; b.soft = true; b.w = ELBOW; b.pt = {{(at.x + h.x) * 0.5, (at.z + h.z) * 0.5}}; put(b); continue; }
        if (const f64 dx = at.x - foot.x, dz = at.z - foot.z; dx * dx + dz * dz > (far + 8) * (far + 8)) continue; f64 y0 = 1e9, y1 = -1e9, wide = 0, near = 1e9; for (size_t b = 0; b < L.size() && b < F.bone.size(); b++) if (L[b].actor == (int)a && L[b].has) { Vec3 u(1e9f, 1e9f, 1e9f), v = -u; for (int e = 0; e < 8; e++) { const Vec3 p = F.bone[b].pt(Vec3(e & 1 ? L[b].hi.x : L[b].lo.x, e & 2 ? L[b].hi.y : L[b].lo.y, e & 4 ? L[b].hi.z : L[b].lo.z)); u = vmin(u, p); v = vmax(v, p); } y0 = fmin(y0, u.y); y1 = fmax(y1, v.y); const f64 ox = fmax(0, fmax(u.x - foot.x, foot.x - v.x)), oz = fmax(0, fmax(u.z - foot.z, foot.z - v.z)); near = fmin(near, ox * ox + oz * oz); const Vec3 d = L[b].hi - L[b].lo; f32 s[3] = {d.x, d.y, d.z}; std::sort(s, s + 3); wide = fmax(wide, s[1]); }
        if (near > (far + 1) * (far + 1)) continue; if (k == MK_THING && (y0 > foot.y + 0.45 || y1 - y0 < 0.5 || wide < 0.4)) continue;      // 風車的葉片、傘在頭上；袋子、票拿在手上
        Block b; b.actor = (int)a; b.w = GIRTH; b.soft = k == MK_HORSE; for (size_t i = 0; i < L.size() && i < F.bone.size(); i++) if (L[i].actor == (int)a && L[i].has) { cells(L[i], F.bone[i], b.pt); if (!b.soft) { b.bone = (int)i; put(b); b.pt.clear(); } } if (b.soft) put(b);      // 門、車一塊一塊擋；馬整匹算一塊，腿中間不讓人卡進去
    }
}

size_t reachOf(const WalkMap& W, D3 foot, const std::vector<Block>& stop, size_t most) {
    if (W.empty()) return 0; const f32 UP = 0.34f, DOWN = 0.6f; auto pick = [&](int i, int k, f32 y) { if (i < 0 || k < 0 || i >= W.nx || k >= W.nz) return -1; const size_t c = (size_t)k * (size_t)W.nx + (size_t)i; int b = -1; for (u32 e = W.at[c]; e < W.at[c + 1]; e++) { const f32 d = W.h[e] - y; if (d <= UP && d >= -DOWN && (b < 0 || fabsf(d) < fabsf(W.h[(size_t)b] - y))) b = (int)e; } return b; };
    std::vector<u8> seen(W.h.size()); struct At { int i, k; u32 e; }; std::vector<At> todo; const int ci = (int)lround((foot.x - W.x) / W.step), ck = (int)lround((foot.z - W.z) / W.step); for (int r = 0; r < 4 && todo.empty(); r++) for (int k = -r; k <= r && todo.empty(); k++) for (int i = -r; i <= r && todo.empty(); i++) if (const int e = pick(ci + i, ck + k, (f32)foot.y); e >= 0) { todo.push_back({ci + i, ck + k, (u32)e}); seen[(size_t)e] = 1; }
    auto shut = [&](int i, int k) { const f64 x = W.x + i * W.step, z = W.z + k * W.step; for (auto& b : stop) { const f64 dx = x - b.mid.x, dz = z - b.mid.z, r = b.r + b.w; if (dx * dx + dz * dz < r * r && b.deep(x, z) > 0) return true; } return false; };
    size_t n = 0; while (!todo.empty() && n < most) { const At a = todo.back(); todo.pop_back(); n++; for (int d = 0; d < 4; d++) { const int i = a.i + (d == 0) - (d == 1), k = a.k + (d == 2) - (d == 3); const int e = pick(i, k, W.h[a.e]); if (e < 0 || seen[(size_t)e]) continue; seen[(size_t)e] = 1; if (!shut(i, k)) todo.push_back({i, k, (u32)e}); } } return n;
}

}  // namespace i2m
