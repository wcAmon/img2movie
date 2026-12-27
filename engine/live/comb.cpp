#include "comb.h"

#include <algorithm>
#include <functional>

namespace i2m {

std::vector<HairLock> hairLocks(const CastHair& h, std::vector<CastStrand>& v) {
    const size_t ng = h.rest.size() / h.pts, K = mclamp<size_t>(v.size() / 2500, 1, 12); std::vector<Vec3> p(ng), c; std::vector<f32> far(ng, 1e9f); std::vector<u32> of(ng, 0); for (size_t i = 0; i < ng; i++) p[i] = h.rest[i * h.pts + h.pts / 3];
    for (size_t k = 0, at = 0; k < K && k < ng; k++) { c.push_back(p[at]); f32 m = -1; for (size_t i = 0; i < ng; i++) { const f32 d = len2(p[i] - c[k]); if (d < far[i]) { far[i] = d; of[i] = (u32)k; } if (far[i] > m) { m = far[i]; at = i; } } }      // 每次挑離大家最遠的當下一束的中心
    for (int it = 0; it < 4; it++) { std::vector<Vec3> s(c.size()); std::vector<f32> n(c.size(), 0); for (size_t i = 0; i < ng; i++) { s[of[i]] += p[i]; n[of[i]]++; } for (size_t k = 0; k < c.size(); k++) if (n[k] > 0) c[k] = s[k] / n[k]; for (size_t i = 0; i < ng; i++) { f32 m = 1e9f; for (size_t k = 0; k < c.size(); k++) { const f32 d = len2(p[i] - c[k]); if (d < m) { m = d; of[i] = (u32)k; } } } }
    std::vector<std::vector<CastStrand>> by(c.size()); std::vector<std::vector<u8>> use(c.size(), std::vector<u8>(ng, 0)); std::vector<f32> more(c.size(), 0); for (auto& s : v) { const u32 k = of[s.g[0]]; by[k].push_back(s); for (int e = 0; e < 3; e++) if (s.w[e] > 0) use[k][s.g[e]] = 1; more[k] = mmax(more[k], 1.8f * len(s.off) + 1.2f * (s.wave + 1.6f * s.fz)); }
    std::vector<HairLock> out; v.clear(); for (size_t k = 0; k < c.size(); k++) if (!by[k].empty()) { HairLock l; l.at = (u32)v.size(); l.n = (u32)by[k].size(); l.more = mmin(more[k], 0.08f) + 0.01f; for (size_t i = 0; i < ng; i++) if (use[k][i]) l.g.push_back((u32)i); v.insert(v.end(), by[k].begin(), by[k].end()); out.push_back(std::move(l)); } return out;
}
size_t hairKeep(const u32* hit, f32 share, std::vector<HairLock>& K, std::vector<CastStrand>& v) {
    std::vector<u32> s(hit, hit + v.size()); u64 all = 0, sum = 0; for (u32 x : s) all += x; if (!all) return v.size(); std::sort(s.begin(), s.end(), std::greater<u32>()); size_t n = 0; while (n < s.size() && (f64)sum < (f64)all * share) sum += s[n++]; const f32 least = (f32)mmax(1u, s[n - 1]);      // 露出這麼多的一定留；更少的抽籤，抽中的畫寬一點，一帶頭髮蓋住的面積才不變
    std::vector<CastStrand> o; for (HairLock& l : K) { const u32 at = (u32)o.size(); for (u32 i = l.at; i < l.at + l.n; i++) { const f32 p = (f32)hit[i] / least; if (p < 1 && hashf(hash32(i)) >= p) continue; o.push_back(v[i]); o.back().rnd |= (u32)lrintf(mmin(1 / mmin(p, 1.0f) - 1, WIDER) * 64) << 16; } l.at = at; l.n = (u32)o.size() - at; } K.erase(std::remove_if(K.begin(), K.end(), [](const HairLock& l) { return !l.n; }), K.end()); v.swap(o); return v.size();
}

}  // namespace i2m
