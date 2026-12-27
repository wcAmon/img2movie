#ifdef __clang__
#pragma STDC FP_CONTRACT ON      // engine/live 平常關掉乘加合併；這裡要和 geo/mesh.cpp 的算法一個位元都不差，所以打開（要寫在最前面，math.h 才會一起）
#endif
#include "dark.h"

#include <algorithm>

namespace i2m {
namespace {
struct T3 { u32 v[3]; };
struct Job { u32 node, a, n; };
const int B = 12;                                                             // 以下和 Bvh::build 同一套：十二格的 SAH、四個以下就是樹葉
inline Box3 boxOf(const Vec3* p, const T3& t) { Box3 b; for (u32 v : t.v) b.add(p[v]); return b; }
inline f32 area(const Box3& q) { if (!q.valid()) return 0.0f; Vec3 s = q.size(); return s.x * s.y + s.y * s.z + s.z * s.x; }
// 十二格怎麼分成兩邊最省。回傳分在第幾格後面
int cutAt(const Box3* bx, const u32* bn, u32 n) {
    f32 best = 1e30f; int bs = -1; f32 rc[B]; Box3 r; u32 rn = 0;
    for (int i = B - 1; i > 0; i--) { r.add(bx[i]); rn += bn[i]; rc[i] = area(r) * (f32)rn; }
    Box3 l; u32 ln = 0; for (int i = 0; i < B - 1; i++) { l.add(bx[i]); ln += bn[i]; f32 c = area(l) * (f32)ln + rc[i + 1]; if (ln && ln < n && c < best) { best = c; bs = i; } }
    return bs;
}
inline int widest(Vec3 e) { return e.x > e.y && e.x > e.z ? 0 : e.y > e.z ? 1 : 2; }
// 一小堆：盒子先算好放著，切完才搬三角形
void small(const Vec3* p, T3* T, u32 nt, std::vector<Bvh::Node>& nodes) {
    std::vector<Vec3> cen(nt); std::vector<Box3> bb(nt); std::vector<u32> order(nt); for (u32 i = 0; i < nt; i++) { bb[i] = boxOf(p, T[i]); cen[i] = bb[i].center(); order[i] = i; }
    std::vector<Bvh::Node> z; z.reserve(nt); z.push_back({}); std::vector<Job> st{{0, 0, nt}};
    while (!st.empty()) {
        const Job j = st.back(); st.pop_back(); Box3 b, cb; for (u32 i = j.a; i < j.a + j.n; i++) { b.add(bb[order[i]]); cb.add(cen[order[i]]); } z[j.node].lo = b.lo; z[j.node].hi = b.hi; const Vec3 e = cb.size(); const int ax = widest(e);
        if (j.n <= 4 || e[ax] <= 0) { z[j.node].left = j.a; z[j.node].count = j.n; continue; }
        Box3 bx[B]; u32 bn[B] = {}; const f32 k = B * 0.9999f / e[ax]; for (u32 i = j.a; i < j.a + j.n; i++) { const int s = (int)((cen[order[i]][ax] - cb.lo[ax]) * k); bn[s]++; bx[s].add(bb[order[i]]); } const int bs = cutAt(bx, bn, j.n); u32 mid;
        if (bs < 0) { mid = j.a + j.n / 2; std::nth_element(order.begin() + j.a, order.begin() + mid, order.begin() + j.a + j.n, [&](u32 a, u32 c) { return cen[a][ax] < cen[c][ax]; }); }
        else mid = (u32)(std::partition(order.begin() + j.a, order.begin() + j.a + j.n, [&](u32 a) { return (int)((cen[a][ax] - cb.lo[ax]) * k) <= bs; }) - order.begin());
        const u32 L = (u32)z.size(); z[j.node].left = L; z[j.node].count = 0; z.push_back({}); z.push_back({}); st.push_back({L, j.a, mid - j.a}); st.push_back({L + 1, mid, j.a + j.n - mid});
    }
    nodes.assign(z.begin(), z.end()); std::vector<T3> t(nt); for (u32 i = 0; i < nt; i++) t[i] = T[order[i]]; std::copy(t.begin(), t.end(), T);
}
}  // namespace

void Dark::build(const std::vector<Vec3>& P, std::vector<u32> tri) {
    p_ = P.data(); idx = std::move(tri); top_.clear(); sub_.clear(); const u32 nt = (u32)(idx.size() / 3); if (!nt) return;
    const Vec3* p = p_; T3* T = (T3*)idx.data(); const u32 FEW = 1u << 17, BL = 1u << 15; std::vector<Job> big{{0, 0, nt}}, few; top_.push_back({});
    while (!big.empty()) {                                                    // 上面幾層：盒子現算，三角形就地搬到兩邊。只有一堆的時候，那一堆自己分給好幾個核心
        std::vector<u32> mid(big.size()); parallelFor(big.size(), [&](size_t q) {
            const Job j = big[q]; mid[q] = 0; if (j.n <= FEW) return; const size_t nb = (j.n + BL - 1) / BL; struct Sum { Box3 b, cb, bx[B]; u32 bn[B] = {}; }; std::vector<Sum> s(nb); auto each = [&](size_t k, auto fn) { for (u32 i = j.a + (u32)k * BL, e = mmin(j.a + j.n, i + BL); i < e; i++) fn(T[i]); };
            parallelFor(nb, [&](size_t k) { each(k, [&](const T3& t) { const Box3 x = boxOf(p, t); s[k].b.add(x); s[k].cb.add(x.center()); }); }); Box3 b, cb; for (auto& x : s) b.add(x.b), cb.add(x.cb); top_[j.node].lo = b.lo; top_[j.node].hi = b.hi; const Vec3 e = cb.size(); const int ax = widest(e); if (e[ax] <= 0) return;
            const f32 k0 = B * 0.9999f / e[ax]; auto in = [&](Vec3 c) { return (int)((c[ax] - cb.lo[ax]) * k0); }; parallelFor(nb, [&](size_t k) { each(k, [&](const T3& t) { const Box3 x = boxOf(p, t); const int i = in(x.center()); s[k].bn[i]++; s[k].bx[i].add(x); }); });
            for (size_t k = 1; k < nb; k++) for (int i = 0; i < B; i++) s[0].bn[i] += s[k].bn[i], s[0].bx[i].add(s[k].bx[i]); const int bs = cutAt(s[0].bx, s[0].bn, j.n); if (bs < 0) return; mid[q] = (u32)(std::partition(T + j.a, T + j.a + j.n, [&](const T3& t) { return in(boxOf(p, t).center()) <= bs; }) - T); });
        std::vector<Job> next; for (size_t q = 0; q < big.size(); q++) { const Job j = big[q]; if (!mid[q]) { few.push_back(j); continue; } const u32 L = (u32)top_.size(); top_[j.node].left = L; top_[j.node].count = 0; top_.push_back({}); top_.push_back({}); next.push_back({L, j.a, mid[q] - j.a}); next.push_back({L + 1, mid[q], j.a + j.n - mid[q]}); } big.swap(next);
    }
    sub_.resize(few.size()); parallelFor(few.size(), [&](size_t k) { const Job& j = few[k]; sub_[k].a = j.a; small(p, T + j.a, j.n, sub_[k].n); Bvh::Node& n = top_[j.node]; n.lo = sub_[k].n[0].lo; n.hi = sub_[k].n[0].hi; n.left = (u32)k; n.count = 1; });
}

bool Dark::hit(Vec3 o, Vec3 d, f32 most) const {
    if (top_.empty()) return false;
    Vec3 id(1 / (fabsf(d.x) > 1e-12f ? d.x : 1e-12f), 1 / (fabsf(d.y) > 1e-12f ? d.y : 1e-12f), 1 / (fabsf(d.z) > 1e-12f ? d.z : 1e-12f));
    auto box = [&](const Bvh::Node& n) { Vec3 a = (n.lo - o) * id, b = (n.hi - o) * id, lo = vmin(a, b), hi = vmax(a, b); f32 t0 = mmax(mmax(lo.x, lo.y), mmax(lo.z, 0.0f)), t1 = mmin(mmin(hi.x, hi.y), mmin(hi.z, most)); return t0 <= t1 ? t0 : 1e30f; };
    auto walk = [&](const std::vector<Bvh::Node>& N, auto leaf) {             // 近的先走
        u32 st[64]; int sp = 0; if (box(N[0]) >= 1e30f) return false; st[sp++] = 0;
        while (sp) { const Bvh::Node& n = N[st[--sp]]; if (n.count) { if (leaf(n)) return true; continue; } const f32 a = box(N[n.left]), b = box(N[n.left + 1]); if (a <= b) { if (b < 1e30f) st[sp++] = n.left + 1; if (a < 1e30f) st[sp++] = n.left; } else { if (a < 1e30f) st[sp++] = n.left; st[sp++] = n.left + 1; } }
        return false; };
    const T3* T = (const T3*)idx.data();
    return walk(top_, [&](const Bvh::Node& q) {
        const Sub& s = sub_[q.left]; return walk(s.n, [&](const Bvh::Node& n) {
            for (u32 i = s.a + n.left, e = i + n.count; i < e; i++) {
                Vec3 a = p_[T[i].v[0]], e1 = p_[T[i].v[1]] - a, e2 = p_[T[i].v[2]] - a, P = cross(d, e2);
                f32 det = dot(e1, P);
                if (fabsf(det) < 1e-14f) continue;
                f32 iv = 1 / det; Vec3 K = o - a; f32 u = dot(K, P) * iv;
                if (u < 0 || u > 1) continue;
                Vec3 Q = cross(K, e1); f32 v = dot(d, Q) * iv;
                if (v < 0 || u + v > 1) continue;
                f32 t = dot(e2, Q) * iv;
                if (t > 1e-6f && t < most) return true;
            }
            return false; }); });
}

}  // namespace i2m
