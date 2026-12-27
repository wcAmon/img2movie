#include "soft.h"

namespace i2m {

// 把二元樹（SAH）壓成四寬：每個節點一直打開面積最大的孩子，直到湊滿四個。one：每片葉子只裝一個
static void widen(const Bvh& b, SoftTree& t, bool one) {
    t.node.clear(); t.level.assign(1, 0); t.order = b.order; t.stack = 0; t.box = Box3();
    if (b.empty()) { SoftNode o; for (int i = 0; i < 4; i++) { o.lx[i] = o.ly[i] = o.lz[i] = 1e30f; o.hx[i] = o.hy[i] = o.hz[i] = -1e30f; o.c[i] = SOFT_NONE; } t.node.push_back(o); t.level.push_back(1); return; }      // 什麼都沒有：一個沒有孩子的根，著色器才不必另外判斷
    struct Ref { u32 first, count; Box3 box; };             // count 0：二元樹的節點，first 是它的左孩子；不然是從 first 起的 count 個
    auto ref = [&](u32 n) { const Bvh::Node& q = b.nodes[n]; Ref r{q.left, q.count, {}}; r.box.lo = q.lo; r.box.hi = q.hi; return r; };
    auto items = [&](u32 a, u32 n) { Ref r{a, n, {}}; for (u32 i = a * 3; i < (a + n) * 3; i++) r.box.add(b.tv[i]); return r; };
    auto area = [](const Box3& q) { const Vec3 s = q.size(); return s.x * s.y + s.y * s.z + s.z * s.x; };
    std::vector<Ref> now{ref(0)}, next; t.box = now[0].box;
    while (!now.empty()) {
        const u32 base = (u32)(t.node.size() + now.size()); next.clear();
        for (const Ref& r : now) {
            Ref k[4]; int n = 0; if (r.count) k[n++] = r; else { k[n++] = ref(r.first); k[n++] = ref(r.first + 1); }
            while (n < 4) {
                int m = -1; f32 most = -1; for (int i = 0; i < n; i++) if (!k[i].count || (one && k[i].count > 1)) if (const f32 a = area(k[i].box); a > most) { most = a; m = i; }
                if (m < 0) break;
                const Ref q = k[m]; if (q.count) { k[m] = items(q.first, 1); k[n++] = items(q.first + 1, q.count - 1); } else { k[m] = ref(q.first); k[n++] = ref(q.first + 1); }
            }
            SoftNode o; for (int i = 0; i < 4; i++) {
                o.lx[i] = o.ly[i] = o.lz[i] = 1e30f; o.hx[i] = o.hy[i] = o.hz[i] = -1e30f; o.c[i] = SOFT_NONE; if (i >= n) continue;
                o.lx[i] = k[i].box.lo.x; o.ly[i] = k[i].box.lo.y; o.lz[i] = k[i].box.lo.z; o.hx[i] = k[i].box.hi.x; o.hy[i] = k[i].box.hi.y; o.hz[i] = k[i].box.hi.z;
                if (k[i].count && !(one && k[i].count > 1)) o.c[i] = SOFT_LEAF | (k[i].count - 1) << 27 | k[i].first; else { o.c[i] = base + (u32)next.size(); next.push_back(k[i]); }
            }
            t.node.push_back(o);
        }
        t.level.push_back((u32)t.node.size()); std::swap(now, next);
    }
    std::vector<int> need(t.node.size()); for (size_t i = t.node.size(); i--;) { int kids = 0, deep = 0; for (u32 c : t.node[i].c) if (c != SOFT_NONE) { kids++; if (!(c & SOFT_LEAF)) deep = mmax(deep, need[c]); } need[i] = mmax(0, kids - 1) + deep; }
    t.stack = need[0];
}
void softTree(const std::vector<Vec3>& p, const std::vector<u32>& idx, SoftTree& out) { Bvh b; b.build(p, idx); widen(b, out, false); }
void softTree(const std::vector<Box3>& boxes, SoftTree& out) {
    std::vector<Vec3> p; std::vector<u32> ix; p.reserve(boxes.size() * 2); ix.reserve(boxes.size() * 3);      // Bvh 只收三角形：給它一個剛好撐滿盒子的
    for (auto& b : boxes) { const u32 k = (u32)p.size(); p.push_back(b.lo); p.push_back(b.hi); ix.insert(ix.end(), {k, k + 1, k}); }
    Bvh b; b.build(p, ix); widen(b, out, true);
}

}  // namespace i2m
