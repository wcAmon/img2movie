#include "sheet.h"

#include <algorithm>
#include <array>
#include <map>

namespace i2m {

std::vector<u32> weldIds(const std::vector<Vec3>& P) {
    const size_t n = P.size(); std::vector<std::pair<std::array<i32, 3>, u32>> g(n); for (u32 v = 0; v < (u32)n; v++) { const Vec3 p = P[v] * 1e5f; g[v] = {{(i32)lrintf(p.x), (i32)lrintf(p.y), (i32)lrintf(p.z)}, v}; } std::sort(g.begin(), g.end());
    std::vector<u32> rep(n); for (size_t i = 0; i < n; i++) rep[g[i].second] = i && g[i].first == g[i - 1].first ? rep[g[i - 1].second] : g[i].second; return rep;
}
std::vector<u64> rimEdges(const std::vector<u32>& I, const std::vector<u32>& rep) {
    std::vector<u64> E, o; E.reserve(I.size()); for (size_t i = 0; i < I.size(); i++) { const u32 a = rep[I[i]], b = rep[I[i % 3 == 2 ? i - 2 : i + 1]]; if (a != b) E.push_back((u64)mmin(a, b) << 32 | mmax(a, b)); } std::sort(E.begin(), E.end());
    for (size_t i = 0; i < E.size();) { size_t j = i; while (j < E.size() && E[j] == E[i]) j++; if (j == i + 1) o.push_back(E[i]); i = j; } return o;
}

size_t thicken(Mesh& m, f32 gap, const std::function<bool(const std::vector<u32>&)>& back, std::vector<u32>* from) {
    const u32 n = (u32)m.p.size(), ni = (u32)m.idx.size(); if (!ni) return 0; const std::vector<u32> rep = weldIds(m.p); const std::vector<u64> E = rimEdges(m.idx, rep); if (E.empty()) return 0;
    std::vector<u32> up(n); for (u32 v = 0; v < n; v++) up[v] = v; auto top = [&](u32 v) { while (up[v] != v) v = up[v] = up[up[v]]; return v; }; for (u32 i = 0; i < ni; i += 3) for (u32 e = 1; e < 3; e++) up[top(rep[m.idx[i + e]])] = top(rep[m.idx[i]]);
    std::map<u32, std::vector<u32>> C; { std::vector<u8> rim(n, 0); for (u64 e : E) rim[top((u32)e)] = 1; for (u32 i = 0; i < ni; i += 3) if (const u32 r = top(rep[m.idx[i]]); rim[r]) C[r].push_back(i); }
    auto add = [&](u32 v, Vec3 p, Vec3 q) { const Vec2 uv = m.uv.empty() ? Vec2() : m.uv[v]; const u32 c = m.c.empty() ? 0 : m.c[v], a = m.aux.empty() ? 0 : m.aux[v]; m.p.push_back(p); m.n.push_back(q); if (!m.uv.empty()) m.uv.push_back(uv); if (!m.c.empty()) m.c.push_back(c); if (!m.aux.empty()) m.aux.push_back(a); if (!m.skin.empty()) { const Skin4 s = m.skin[v]; m.skin.push_back(s); } if (from) from->push_back(v); return (u32)m.p.size() - 1; };
    size_t done = 0; for (auto& c : C) {
        const std::vector<u32>& T = c.second; if (!back(T)) continue; done++;
        // 後面用三角形繞的方向分正反：先和存的法線對齊
        f64 same = 0; for (u32 i : T) { const u32* t = &m.idx[i]; same += dot(cross(m.p[t[1]] - m.p[t[0]], m.p[t[2]] - m.p[t[0]]), m.n[t[0]] + m.n[t[1]] + m.n[t[2]]); } if (same < 0) for (u32 i : T) std::swap(m.idx[i + 1], m.idx[i + 2]);
        // 往裡挪多少：折角的地方有兩個方向的法線，要離兩面都剛好 gap
        std::map<u32, std::vector<Vec3>> N; for (u32 i : T) for (u32 e = 0; e < 3; e++) { const u32 v = m.idx[i + e]; auto& l = N[rep[v]]; bool had = false; for (auto& x : l) had |= dot(x, m.n[v]) > 0.99f; if (!had) l.push_back(m.n[v]); }
        std::map<u32, Vec3> off; for (auto& q : N) { Vec3 s; for (auto& x : q.second) s += x; const f32 k = len2(s); Vec3 d = k > 0.05f ? s * ((f32)q.second.size() / k) : q.second[0]; if (len(d) > 3) d = norm(d) * 3; off[q.first] = d * gap; }
        std::map<u32, u32> in; auto inner = [&](u32 v) { const auto it = in.find(v); if (it != in.end()) return it->second; const u32 w = add(v, m.p[v] - off[rep[v]], -m.n[v]); in[v] = w; return w; };
        for (u32 i : T) { const u32 a = inner(m.idx[i]), b = inner(m.idx[i + 1]), d = inner(m.idx[i + 2]); m.tri(a, d, b); }
        // 邊緣封起來：法線朝外
        std::vector<std::pair<u32, u32>> R; std::map<u32, Vec3> out; for (u32 i : T) for (u32 e = 0; e < 3; e++) { const u32 a = m.idx[i + e], b = m.idx[i + (e + 1) % 3], x = rep[a], y = rep[b]; if (x == y || !std::binary_search(E.begin(), E.end(), (u64)mmin(x, y) << 32 | mmax(x, y))) continue; const u32* t = &m.idx[i]; const Vec3 o = norm(cross(m.p[b] - m.p[a], cross(m.p[t[1]] - m.p[t[0]], m.p[t[2]] - m.p[t[0]]))); out[x] += o; out[y] += o; R.push_back({a, b}); }
        std::map<u32, std::pair<u32, u32>> lip; auto edge = [&](u32 v) { const u32 r = rep[v]; const auto it = lip.find(r); if (it != lip.end()) return it->second; const Vec3 o = len2(out[r]) > 1e-8f ? norm(out[r]) : m.n[v], p = m.p[v]; const u32 a = add(v, p, o), b = add(v, p - off[r], o); return lip[r] = {a, b}; };
        for (auto& r : R) { const auto a = edge(r.first), b = edge(r.second); m.tri(b.first, a.first, a.second); m.tri(b.first, a.second, b.second); }
    }
    return done;
}

}  // namespace i2m
