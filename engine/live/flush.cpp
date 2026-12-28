#include "flush.h"

#include <algorithm>
#include <array>
#include <unordered_map>

#include "../core/os.h"

namespace i2m {
namespace {
const f32 NEAR = 0.001f, SMALL = 4e-4f, LEAST = 0.004f, THIN = 0.008f;        // 差一公釐以內算同一個平面；小於 4 平方公分的三角形不看；疊著的加起來不到 40 平方公分、窄到不滿 8 公釐的不說
struct Tri { Vec3 p[3], n; f32 d; u32 item, look; };
typedef std::vector<Vec2> Poly;
f32 areaOf(const Poly& q) { f32 a = 0; for (size_t i = 0; i < q.size(); i++) { const Vec2 u = q[i], v = q[(i + 1) % q.size()]; a += u.x * v.y - u.y * v.x; } return a * 0.5f; }
// 凸多邊形 q 留下在三角形 t（逆時針）裡面的部分
void cut(Poly& q, const Vec2* t) {
    for (int e = 0; e < 3 && !q.empty(); e++) { const Vec2 a = t[e], b = t[(e + 1) % 3]; auto side = [&](Vec2 p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x); }; Poly o; for (size_t i = 0; i < q.size(); i++) { const Vec2 u = q[i], v = q[(i + 1) % q.size()]; const f32 s = side(u), w = side(v); if (s >= 0) o.push_back(u); if ((s >= 0) != (w >= 0)) o.push_back(u + (v - u) * (s / (s - w))); } q.swap(o); }
}
}  // namespace

std::vector<Flush> flushFaces(Film& F) {
    // 站得到、看得到的眼睛：影片的鏡頭，加上走得到的範圍裡兩公尺一格、站著的高度
    std::vector<Vec3> eye; Box3 bb; for (f32 t = 0; t <= F.duration; t += 0.5f) { const Vec3 c = F.camera(t).pos; eye.push_back(c); bb.add(c); } const Vec4 x = F.explore; if (x.z > x.x && x.w > x.y) { bb = Box3(); bb.add(Vec3(x.x, 0, x.y)); bb.add(Vec3(x.z, 0, x.w)); } else { bb.lo -= Vec3(6, 0, 6); bb.hi += Vec3(6, 0, 6); }
    { const Vec3 e = bb.hi - bb.lo; const f32 step = mmax(2.0f, mmax(e.x, e.z) / 14); const f32 low = eye[0].y; for (f32 a = bb.lo.x + step / 2; a < bb.hi.x; a += step) for (f32 b = bb.lo.z + step / 2; b < bb.hi.z; b += step) eye.push_back(Vec3(a, F.world.floor(a, b, low) + 1.6f, b)); }
    // 不會動的東西的大三角形。玻璃、水、發光的不算，植物會動也不算。look：樣子（材質＋這一份的顏色）一樣的疊在一起也看不出來
    std::vector<Tri> T; std::vector<Vec3> wall; std::map<std::string, u32> looks; std::map<const Model*, std::string> nm; for (auto& q : F.models) nm[q.second.get()] = q.first;
    for (size_t i = 0; i < F.items.size(); i++) {
        const Film::Item& it = F.items[i]; const Model& M = *it.model; if (it.wind > 0 || M.wind > 0 || !(it.mask & 1)) continue; std::vector<u32> look(M.mats.size(), ~0u);
        for (size_t k = 0; k < M.mats.size(); k++) { const Material& m = M.mats[k]; if (m.kind >= 18 && m.kind <= 20) continue; std::string s((const char*)&m, 80); s.append((const char*)&m.kind, 4); s.append((const char*)&it.tint, 12); look[k] = looks.emplace(s, (u32)looks.size()).first->second; }
        auto take = [&](const Mesh& m, Vec3 off) { for (size_t t = 0; t < m.idx.size(); t += 3) { const u32 k = m.aux.empty() ? 0 : m.aux[m.idx[t]] & 255; if (k >= look.size() || look[k] == ~0u) continue; Tri q; for (int e = 0; e < 3; e++) q.p[e] = it.xf.pt(m.p[m.idx[t + (size_t)e]] + off); const Vec3 c = cross(q.p[1] - q.p[0], q.p[2] - q.p[0]); const f32 a = len(c); if (!(a * 0.5f > SMALL)) continue; q.n = c / a; if (dot(q.n, it.xf.dir(m.n[m.idx[t]])) < 0) { q.n = -q.n; std::swap(q.p[1], q.p[2]); } q.d = dot(q.n, q.p[0]); q.item = (u32)i; q.look = look[k] ^ (m.c.empty() ? 0 : (m.c[m.idx[t]] & 0xf0f0f0) << 8); T.push_back(q); wall.insert(wall.end(), q.p, q.p + 3); } };
        take(M.mesh, Vec3()); for (auto& p : M.parts) if (!(p.wind > 0)) take(p.mesh, p.pivot);
    }
    if (T.empty()) return {}; std::vector<u32> ix(wall.size()); for (u32 i = 0; i < (u32)ix.size(); i++) ix[i] = i; Bvh V; V.build(wall, ix);
    // 站在牆壁、地底裡面的眼睛不算：往四面八方看，有一半看到的是背面
    { std::vector<u8> in(eye.size(), 0); parallelFor(eye.size(), [&](size_t i) { int back = 0; for (int k = 0; k < 24; k++) { const f32 z = 1 - 2 * ((f32)k + 0.5f) / 24, r = sqrtf(1 - z * z), a = (f32)k * 2.39996f; const Vec3 d(r * cosf(a), z, r * sinf(a)); const Hit h = V.ray(eye[i], d); back += h.ok() && dot(V.triN(h.tri), d) > 0; } in[i] = back >= 12; }); size_t n = 0; for (size_t i = 0; i < eye.size(); i++) if (!in[i]) eye[n++] = eye[i]; eye.resize(n); }
    // 同一個方向、差不多一樣遠的放一堆；每一堆裡再兩兩比
    std::unordered_map<u64, std::vector<u32>> cell; auto key = [](Vec3 n, i64 d) { auto q = [](f32 v) { return (u64)(i64)(floorf(v * 256 + 0.5f) + 512); }; return (q(n.x) << 50 ^ q(n.y) << 40 ^ q(n.z) << 30) ^ (u64)(d + (1 << 27)); };
    for (u32 i = 0; i < (u32)T.size(); i++) cell[key(T[i].n, (i64)floorf(T[i].d / NEAR))].push_back(i); std::vector<std::pair<u64, const std::vector<u32>*>> C; for (auto& c : cell) C.push_back({c.first, &c.second}); std::sort(C.begin(), C.end(), [](auto& a, auto& b) { return a.first < b.first; });
    struct Hold { f32 area = 0, best = 0; Vec3 mid, at; Vec2 lo{1e9f, 1e9f}, hi{-1e9f, -1e9f}; std::vector<std::pair<Vec3, Vec3>> see; }; std::vector<std::map<std::array<u32, 2>, Hold>> got(C.size());
    parallelFor(C.size(), [&](size_t c) {
        const std::vector<u32>& A = *C[c].second; std::vector<u32> B = A; const Tri& f = T[A[0]]; const i64 d0 = (i64)floorf(f.d / NEAR); if (auto it = cell.find(key(f.n, d0 + 1)); it != cell.end()) B.insert(B.end(), it->second.begin(), it->second.end()); if (B.size() < 2) return;
        const Vec3 u = norm(cross(fabsf(f.n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), f.n)), v = cross(f.n, u); struct Flat { Vec2 p[3], lo, hi; u32 id; }; std::vector<Flat> P(B.size()); for (size_t i = 0; i < B.size(); i++) { Flat& q = P[i]; q.id = B[i]; q.lo = Vec2(1e9f, 1e9f); q.hi = Vec2(-1e9f, -1e9f); for (int e = 0; e < 3; e++) { const Vec3 w = T[B[i]].p[e]; q.p[e] = Vec2(dot(w, u), dot(w, v)); q.lo = Vec2(mmin(q.lo.x, q.p[e].x), mmin(q.lo.y, q.p[e].y)); q.hi = Vec2(mmax(q.hi.x, q.p[e].x), mmax(q.hi.y, q.p[e].y)); } if (areaOf({q.p[0], q.p[1], q.p[2]}) < 0) std::swap(q.p[1], q.p[2]); }
        const size_t na = A.size(); std::vector<u32> by(P.size()); for (u32 i = 0; i < (u32)by.size(); i++) by[i] = i; std::sort(by.begin(), by.end(), [&](u32 a, u32 b) { return P[a].lo.x < P[b].lo.x || (P[a].lo.x == P[b].lo.x && P[a].id < P[b].id); }); u64 work = 0;
        for (size_t i = 0; i < by.size(); i++) for (size_t j = i + 1; j < by.size() && P[by[j]].lo.x < P[by[i]].hi.x; j++) {
            if (++work > 4000000) return; const Flat &a = P[by[i]], &b = P[by[j]]; if (by[i] >= na && by[j] >= na) continue; const Tri &s = T[a.id], &t = T[b.id]; if (s.look == t.look || a.lo.y >= b.hi.y || b.lo.y >= a.hi.y || dot(s.n, t.n) < 0.99999f || fabsf(dot(s.n, t.p[0] - s.p[0])) > NEAR) continue;
            Poly q(a.p, a.p + 3); cut(q, b.p); if (q.size() < 3) continue; const f32 k = areaOf(q); if (k < 1e-6f) continue; std::array<u32, 2> id{mmin(s.item, t.item), mmax(s.item, t.item)}; Hold& h = got[c][id]; Vec2 m; for (Vec2 z : q) m = m + z, h.lo = Vec2(mmin(h.lo.x, z.x), mmin(h.lo.y, z.y)), h.hi = Vec2(mmax(h.hi.x, z.x), mmax(h.hi.y, z.y)); m = m * (1.0f / (f32)q.size()); const Vec3 at = s.p[0] + u * (m.x - dot(s.p[0], u)) + v * (m.y - dot(s.p[0], v));
            h.area += k; h.mid += at * k; if (h.see.size() < 24) for (size_t z = 0; z <= q.size(); z++) { const Vec2 g = z < q.size() ? q[z] * 0.8f + m * 0.2f : m; h.see.push_back({s.p[0] + u * (g.x - dot(s.p[0], u)) + v * (g.y - dot(s.p[0], v)), s.n}); }
        }
    }, 1);
    // 看得到才算：從任何一個眼睛的位置，看得到疊著的地方任何一點
    std::map<std::pair<std::string, std::string>, Flush> O; auto name = [&](u32 i) { const Film::Item& q = F.items[i]; const auto n = nm.find(q.model); return !q.id.empty() ? q.id : n != nm.end() ? n->second : std::string("沒有名字的東西"); };
    for (auto& g : got) for (auto& h : g) {
        const Hold& w = h.second; const Vec2 e = w.hi - w.lo; const f32 wide = mmin(mmin(e.x, e.y), w.area / mmax(1e-4f, mmax(e.x, e.y))); if (w.area < LEAST || wide < THIN) continue; std::vector<u8> ok(w.see.size(), 0); parallelFor(w.see.size(), [&](size_t i) { const Vec3 n = w.see[i].second, p = w.see[i].first + n * 0.002f; for (auto& o : eye) { const Vec3 d = o - p; const f32 l = len(d); if (l < 0.05f || l > 60 || dot(d, n) < l * 0.03f) continue; if (!V.ray(p, d / l, l).ok()) { ok[i] = 1; break; } } }, 1); if (std::find(ok.begin(), ok.end(), 1) == ok.end()) continue;
        std::string a = name(h.first[0]), b = name(h.first[1]); if (b < a) std::swap(a, b); Flush& f = O[{a, b}]; if (w.area > f.area) { f.a = a; f.b = b; f.at = w.mid / w.area; f.area = w.area; f.wide = wide; }
    }
    std::vector<Flush> out; for (auto& q : O) out.push_back(q.second); std::sort(out.begin(), out.end(), [](const Flush& a, const Flush& b) { return a.area > b.area; }); return out;
}
std::vector<std::string> flushSay(const std::vector<Flush>& v) {
    std::vector<std::string> o; for (auto& f : v) { const std::string who = f.a == f.b ? "「" + f.a + "」自己的兩個零件" : "「" + f.a + "」和「" + f.b + "」"; o.push_back(strf("%s有兩片面疊在同一個平面，在 [%.2f, %.2f, %.2f] 附近（%.2f 平方公尺，寬 %.0f 公分）：畫面上會是一條一條的、會閃。把其中一片往外挪 5 公釐以上", who.c_str(), f.at.x, f.at.y, f.at.z, f.area, f.wide * 100)); } return o;
}
}  // namespace i2m
