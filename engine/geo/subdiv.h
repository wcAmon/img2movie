// 細分一層（Catmull–Clark）：新的點都是舊的點的加權平均，權重只跟四邊形的接法有關。
// 所以位置、顏色、表情的位移都用同一張表；表情的位移先細分好，算影格時只要加起來。
#pragma once
#include <map>

#include "../core/math.h"

namespace i2m {

struct Subdiv {
    std::vector<u32> off, id;                               // 第 i 個新點＝舊點 id[off[i] … off[i+1]) 乘上 w 加起來
    std::vector<f32> w;
    std::vector<u32> quads;                                 // 細分後的四邊形（四個一組）
    std::vector<u32> old;                                   // 前 old.size() 個新點對應哪個舊點（其餘是邊的中點、面的中心）
    size_t size() const { return off.empty() ? 0 : off.size() - 1; }
    void build(const std::vector<u32>& q);                  // q：舊的四邊形，四個一組；可以只給一部分（開口的邊照開口的規則）
    template <class T> void apply(const T* a, T* b) const { parallelFor(size(), [&](size_t i) { T s = a[id[off[i]]] * w[off[i]]; for (u32 k = off[i] + 1; k < off[i + 1]; k++) s = s + a[id[k]] * w[k]; b[i] = s; }, 2048); }
};

inline void Subdiv::build(const std::vector<u32>& q) {
    const size_t nf = q.size() / 4; u32 mx = 0; for (u32 v : q) mx = mmax(mx, v); std::vector<int> nid(mx + 1, -1); old.clear(); for (u32 v : q) if (nid[v] < 0) { nid[v] = (int)old.size(); old.push_back(v); }
    struct Edge { u32 a, b; int f[2] = {-1, -1}; int n = 0; }; std::vector<Edge> E; std::vector<u32> fe(q.size()); std::vector<std::vector<std::pair<u32, u32>>> at(old.size());      // at：每個點接出去的邊（另一端, 邊的編號）
    for (size_t i = 0; i < q.size(); i++) {
        u32 a = q[i], b = q[(i & 3u) == 3 ? i - 3 : i + 1], lo = mmin(a, b), hi = mmax(a, b); auto& L = at[(size_t)nid[lo]]; u32 e = ~0u; for (auto& x : L) if (x.first == hi) e = x.second;
        if (e == ~0u) { e = (u32)E.size(); Edge n; n.a = lo; n.b = hi; E.push_back(n); L.push_back({hi, e}); at[(size_t)nid[hi]].push_back({lo, e}); } if (E[e].n < 2) E[e].f[E[e].n] = (int)(i / 4); E[e].n++; fe[i] = e;
    }
    std::vector<std::vector<u32>> vf(old.size()); for (size_t i = 0; i < q.size(); i++) vf[(size_t)nid[q[i]]].push_back((u32)(i / 4));
    off.assign(1, 0); id.clear(); w.clear(); std::map<u32, f32> acc; auto face = [&](u32 f, f32 k) { for (int c = 0; c < 4; c++) acc[q[f * 4 + (u32)c]] += k * 0.25f; }; auto done = [&]() { for (auto& x : acc) { id.push_back(x.first); w.push_back(x.second); } off.push_back((u32)id.size()); acc.clear(); };
    for (size_t i = 0; i < old.size(); i++) {
        u32 v = old[i]; int open = 0; for (auto& x : at[i]) open += E[x.second].n != 2; const f32 n = (f32)at[i].size();
        if (!open) { for (u32 f : vf[i]) face(f, 1 / (n * n)); for (auto& x : at[i]) { acc[v] += 1 / (n * n); acc[x.first] += 1 / (n * n); } acc[v] += (n - 3) / n; }
        else if (open == 2) { acc[v] += 0.75f; for (auto& x : at[i]) if (E[x.second].n != 2) acc[x.first] += 0.125f; } else acc[v] = 1;
        done();
    }
    for (auto& e : E) { if (e.n == 2) { acc[e.a] += 0.25f; acc[e.b] += 0.25f; face((u32)e.f[0], 0.25f); face((u32)e.f[1], 0.25f); } else { acc[e.a] += 0.5f; acc[e.b] += 0.5f; } done(); }
    for (size_t f = 0; f < nf; f++) { face((u32)f, 1); done(); }
    const u32 e0 = (u32)old.size(), f0 = e0 + (u32)E.size(); quads.clear(); quads.reserve(q.size() * 4);
    for (size_t i = 0; i < q.size(); i++) { size_t f = i / 4, p = (i & 3u) == 0 ? i + 3 : i - 1; u32 r[4] = {(u32)nid[q[i]], e0 + fe[i], f0 + (u32)f, e0 + fe[p]}; quads.insert(quads.end(), r, r + 4); }
}

}  // namespace i2m
