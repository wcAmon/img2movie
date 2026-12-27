#include "count.h"

#include <algorithm>
#include <map>
#include <unordered_map>

#include "dark.h"
#include "source.h"

namespace i2m {
namespace {

struct Soup { std::vector<Vec3> p; std::vector<u32> idx, kind; };              // 一堆三角形；kind 一個三角形一個
struct Lump { std::string who; std::vector<u32> t; };                         // 一個零件：哪幾個三角形（融合成一體的雕塑，一個零件會有好幾種材質）

const char* kindName(u32 k) {
    static const char* const N[] = {"一般", "石頭", "地面", "樹皮", "葉子", "草", "皮膚", "毛髮", "短毛", "布", "皮革", "金屬", "眼睛", "蹄", "苔", "花瓣", "木頭", "磚瓦", "玻璃", "水", "發光"};
    return k < sizeof N / sizeof *N ? N[k] : "其他";
}

// 放進一堆三角形裡；out 不是空的就順便分零件（位置差不到 0.05 公釐、材質槽一樣的頂點當成同一點）
void put(Soup& s, const std::string& who, const std::vector<Vec3>& P, const Mesh& M, const std::vector<u32>& kinds, std::vector<Lump>* out) {
    const u32 b = (u32)s.p.size(), t0 = (u32)s.kind.size(); s.p.insert(s.p.end(), P.begin(), P.end()); auto kind = [&](u32 v) { const u32 k = M.aux[v] & 255; return k < kinds.size() ? kinds[k] : 0u; };
    for (size_t i = 0; i < M.idx.size(); i += 3) { for (size_t e = 0; e < 3; e++) s.idx.push_back(b + M.idx[i + e]); s.kind.push_back(kind(M.idx[i])); } if (!out) return;
    std::vector<u32> up(P.size()); std::unordered_map<u64, u32> at; at.reserve(P.size()); for (u32 v = 0; v < (u32)P.size(); v++) { const Vec3 q = P[v] * 2e4f; const u64 h = (u64)hash3((u32)(i32)lrintf(q.x), (u32)(i32)lrintf(q.y), (u32)(i32)lrintf(q.z)) << 32 | hash3((u32)(i32)lrintf(q.z), (u32)(i32)lrintf(q.x) ^ 0x5bd1e995u, (u32)(i32)lrintf(q.y) * 31 + (M.aux[v] & 255)); up[v] = at.insert({h, v}).first->second; }
    auto top = [&](u32 v) { while (up[v] != v) v = up[v] = up[up[v]]; return v; }; for (size_t i = 0; i < M.idx.size(); i += 3) for (size_t e = 1; e < 3; e++) up[top(M.idx[i])] = top(M.idx[i + e]);
    std::unordered_map<u32, size_t> of; for (size_t i = 0; i < M.idx.size(); i += 3) { auto r = of.insert({top(M.idx[i]), out->size()}); if (r.second) out->push_back({who, {}}); (*out)[r.first->second].t.push_back(t0 + (u32)(i / 3)); }
}
std::vector<u32> kindsOf(const std::vector<Material>& m) { std::vector<u32> k; for (auto& q : m) k.push_back(q.kind); return k; }
Mesh whole(const Model& m) { Mesh q = m.mesh; for (auto& p : m.parts) q.append(p.mesh, mtrs(p.pivot)); return q; }

}  // namespace

std::vector<std::string> countLive(Film& F, LiveLoad& L, bool people, bool last) {
    const f32 t = F.duration * 0.31f; F.evalActors(t); Soup film, live; std::vector<Lump> S;
    // 影片
    if (people) for (auto& A : F.actors) {
        const auto k = kindsOf(A->mats); int i = -1; for (auto& P : A->parts()) { i++; if (!P.rest || P.rest->idx.empty()) continue; std::vector<Vec3> p(P.rest->p.size()); std::vector<Renderer::DynMap::A> a(p.size()); A->write(i, {p.data(), a.data()}); put(film, A->id, p, *P.rest, k, &S); }
        const auto R = A->rigids(); for (size_t j = 0; j < R.size(); j++) { if (!(R[j].mask & 1)) continue; Mesh m = whole(*R[j].model); if (m.idx.empty()) continue; const Mat34 x = A->rigid((int)j); for (Vec3& p : m.p) p = x.pt(p); put(film, A->id, m.p, m, kindsOf(R[j].model->mats), &S); }
        if (last) A.reset();
    }
    std::map<const Model*, std::string> name; for (auto& m : F.models) name[&*m.second] = m.first; std::map<const Model*, bool> did;
    if (F.items.size() <= 400) for (auto& it : F.items) { if (!(it.mask & 1)) continue; /* "camera": false：影片裡本來就看不到 */ const Model& M = *it.model; size_t n = M.mesh.tris(); for (auto& p : M.parts) n += p.mesh.tris(); if (!n || n > 400000) continue; Mesh m = whole(M); for (Vec3& p : m.p) p = it.xf.pt(p); const auto k = kindsOf(M.mats); bool plant = false; for (u32 a : m.aux) plant |= (a & 255) < k.size() && k[a & 255] >= K_BARK && k[a & 255] <= K_GRASS; put(film, name[&M], m.p, m, k, plant || did[&M] ? nullptr : &S); did[&M] = true; }
    // 包裡的
    if (LiveCast& C = L.cast; people && !C.parts.empty()) {
        C.solve(); CastFrame f; C.eval(t, f); size_t mv = 0;
        for (auto& P : C.parts) {
            std::vector<Vec3> p(P.mesh.p.size()); for (size_t v = 0; v < p.size(); v++) { const Vec3 q = v < P.moving ? f.p[mv + v] : P.mesh.p[v]; if (P.cloth && v < P.moving) { p[v] = q; continue; } for (int k = 0; k < 4; k++) if (P.mesh.skin[v].w[k] > 0) p[v] += f.bone[P.mesh.skin[v].j[k]].pt(q) * P.mesh.skin[v].w[k]; } mv += P.moving;
            std::vector<u32> k; for (size_t q = ((size_t)L.head.castMat + P.mat) * 24 + 20; q < L.head.mats.size() && k.size() < 256; q += 24) k.push_back((u32)(L.head.mats[q] + 0.5f)); put(live, "", p, P.mesh, k, nullptr);
        }
    }
    if (F.items.size() <= 400) for (auto& it : L.src.items) { const LiveSrcModel& M = L.src.models[it.model]; if (M.solid.idx.empty()) continue; std::vector<Vec3> p = M.solid.p; for (Vec3& x : p) x = it.xf.pt(x); put(live, "", p, M.solid, std::vector<u32>(M.kinds.begin(), M.kinds.end()), nullptr); }
    // 一個零件抽四十點：附近找不到同一種材質的表面，而且從那裡往外看得到遠處，就是少了
    std::map<u32, Bvh> by; { std::map<u32, std::vector<u32>> ix; for (size_t i = 0; i < live.idx.size(); i++) ix[live.kind[i / 3]].push_back(live.idx[i]); for (auto& q : ix) by[q.first].build(live.p, q.second); }
    Dark wall; { std::vector<u32> ix; for (size_t i = 0; i < film.idx.size(); i++) if (!liveClear(film.kind[i / 3])) ix.push_back(film.idx[i]); wall.build(film.p, std::move(ix)); }
    std::vector<f64> gone(S.size(), 0); std::vector<std::string> line(S.size()); parallelFor(S.size(), [&](size_t n) {
        const Lump& l = S[n]; auto corner = [&](u32 q, int e) { return film.p[film.idx[(size_t)q * 3 + (size_t)e]]; };
        std::vector<f64> sum; f64 s = 0; Box3 b; for (u32 q : l.t) { const Vec3 a = corner(q, 0), u = corner(q, 1), v = corner(q, 2); s += len(cross(u - a, v - a)) * 0.5; sum.push_back(s); b.add(a); b.add(u); b.add(v); } if (s < 2e-6) return;
        f32 d[3] = {b.hi.x - b.lo.x, b.hi.y - b.lo.y, b.hi.z - b.lo.z}; std::sort(d, d + 3); const f32 tol = mclamp(d[1] * 0.25f, 0.003f, 0.03f); const int N = 40; int lost = 0; u32 what = 0;
        for (int i = 0; i < N; i++) {
            const u32 h = hash3((u32)n, (u32)i, 3); const u32 q = l.t[mmin(l.t.size() - 1, (size_t)(std::lower_bound(sum.begin(), sum.end(), s * ((f32)i + hashf(h)) / N) - sum.begin()))]; f32 u = hashf(hash32(h + 1)), v = hashf(hash32(h + 2)); if (u + v > 1) u = 1 - u, v = 1 - v; const u32 k = film.kind[q]; if (k == K_HAIR) continue; const auto near = by.find(k);
            const Vec3 a = corner(q, 0), x = corner(q, 1) - a, y = corner(q, 2) - a, at = a + x * u + y * v, g = norm(cross(x, y)); Vec3 on, gn; if (F.world.ground && at.y < F.world.ground->walk(at.x, at.z) - 0.002f) continue; /* 埋在地面下：打包時本來就會切掉 */ if (near != by.end() && near->second.closest(at, tol, &on, &gn) < tol) continue;
            int open = 0; for (u32 r = 0; r < 64 && open < 2; r++) { const u32 w = hash3(h, r, 7); const f32 z = 1 - 2 * hashf(w), c = sqrtf(mmax(0.0f, 1 - z * z)), an = hashf(hash32(w + 9)) * TAU; const Vec3 dir(c * cosf(an), c * sinf(an), z); open += !wall.hit(at + g * (dot(dir, g) > 0 ? 0.0008f : -0.0008f), dir, 3.0f); } if (open > 1) lost++, what = k;
        }
        if (lost * 3 < N) return; gone[n] = s; const Vec3 c = b.center(); line[n] = strf("少了一個零件：「%s」的（%s，%.1f×%.1f×%.1f 公分，第 %.1f 秒在 %.2f %.2f %.2f）。影片裡看得到，打包後不在原來的地方", l.who.c_str(), kindName(what), d[0] * 100, d[1] * 100, d[2] * 100, t, c.x, c.y, c.z);
    });
    std::vector<size_t> o; for (size_t n = 0; n < S.size(); n++) if (!line[n].empty()) o.push_back(n); std::sort(o.begin(), o.end(), [&](size_t a, size_t b) { return gone[a] > gone[b]; });
    std::vector<std::string> out; for (size_t i = 0; i < o.size() && i < 6; i++) out.push_back(line[o[i]]); if (o.size() > 6) out.push_back(strf("還少了另外 %zu 個零件", o.size() - 6)); return out;
}

}  // namespace i2m
