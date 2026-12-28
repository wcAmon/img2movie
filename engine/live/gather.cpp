#include "gather.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <unordered_map>
#include <unordered_set>

#include "../gfx/render.h"
#include "foliage.h"
#include "live.h"
#include "pack.h"
#include "reduce.h"
#include "sheet.h"

namespace i2m {

void LiveGrid::sample(Vec3 p, Vec3 o[4]) const {
    const f32 u = mclamp((p.x - x) / step, 0.0f, nx - 1.001f), v = mclamp((p.z - z) / step, 0.0f, nz - 1.001f); const int i = (int)u, k = (int)v; const f32 fu = u - (f32)i, fv = v - (f32)k;
    auto F = [&](int q, int r) { return floor[(size_t)r * nx + q]; }; const f32 h = p.y - mlerp(mlerp(F(i, k), F(i + 1, k), fu), mlerp(F(i, k + 1), F(i + 1, k + 1), fu), fv);
    const f32 w = mclamp(log2f(mmax((h - c) / a + 1, 1e-3f)) / log2f(b), 0.0f, ny - 1.001f); const int j = (int)w; const f32 fw = w - (f32)j;
    for (int q = 0; q < 4; q++) o[q] = Vec3();
    for (int d = 0; d < 8; d++) { const f32 e = (d & 1 ? fu : 1 - fu) * (d & 2 ? fw : 1 - fw) * (d & 4 ? fv : 1 - fv); const f32* s = &sh[id(i + (d & 1), j + (d >> 1 & 1), k + (d >> 2)) * 12]; for (int q = 0; q < 4; q++) o[q] += Vec3(s[q], s[4 + q], s[8 + q]) * e; }
}

void gatherLive(Film& F, LiveSrc& S, const LiveGather& o) {
    std::map<const Model*, u32> id; std::map<const Model*, std::pair<std::string, Model*>> nm; for (auto& q : F.models) nm[q.second.get()] = {q.first, q.second.get()}; std::vector<const Model*> L;
    for (auto& i : F.items) if (!id.count(i.model)) { id[i.model] = (u32)L.size(); L.push_back(i.model); }
    S.models.resize(L.size()); std::vector<u32> cnt(L.size(), 0); std::vector<f32> grow(L.size(), 0); for (auto& i : F.items) { const u32 n = id[i.model]; cnt[n]++; grow[n] = mmax(grow[n], len(i.xf.col(0))); }
    // 放超過八次的東西查空間裡的光點，資料只要一份。房子那種又大又少的例外，自己記光：光點半公尺、兩公尺一個，牆角、兩棟之間的窄縫分不出來，走到面前就看得出不對
    auto own = [&](size_t n, const Mesh& m) { if (cnt[n] <= 8) return true; Box3 b; for (auto& p : m.p) b.add(p); const Vec3 e = (b.hi - b.lo) * grow[n]; return cnt[n] <= 24 && mmax(e.x, mmax(e.y, e.z)) >= 3; };
    std::vector<Mesh> glass(L.size()), raw(L.size()), rawG(L.size()); std::vector<u8> cut(L.size(), 0);                                        // 玻璃、水、發光體：不擋光、不必烘光、最後才畫，所以從本體拆出來，另外放一份
    parallelFor(L.size(), [&](size_t n) {
        const Model& M = *L[n]; LiveSrcModel& m = S.models[n]; m.name = nm.count(L[n]) ? nm[L[n]].first : strf("#%zu", n); m.f = findFoliage(M); m.limbs.push_back(Vec4()); for (auto& p : M.parts) if (!p.clear) m.limbs.push_back(Vec4(p.pivot, p.wind)); for (auto& q : M.mats) m.kinds.push_back(q.kind);
        for (size_t k = 0; k < m.f.rest.size(); k++) if (!m.f.rest[k].idx.empty()) { Mesh r = std::move(m.f.rest[k]); if (r.uv.size() != r.p.size()) r.uv.resize(r.p.size()); for (size_t v = 0; v < r.p.size(); v++) if (m.kinds[r.aux[v] & 255] == K_EYE) { const Vec2 q = r.uv[v]; const f32 l = sinf(mclamp(q.x, 0.0f, PI / 2)); r.uv[v] = Vec2(cosf(q.y * TAU) * l, sinf(q.y * TAU) * l); }      // 眼睛：（離瞳孔幾度、繞一圈的哪裡）換成平面座標，繞回來的那條接縫才不會壞（和 castbake.cpp 一樣）
            if (k && M.parts[k - 1].clear) { if (glass[n].idx.empty()) glass[n] = std::move(r); else glass[n].append(r); continue; } if (k || !m.limb.empty()) { m.limb.resize(m.solid.p.size(), 0); m.limb.resize(m.solid.p.size() + r.p.size(), (u8)k); } if (m.solid.idx.empty()) m.solid = std::move(r); else m.solid.append(r); }
        m.f.rest.clear(); cut[n] = !m.solid.idx.empty() && m.f.count() == 0 && m.limbs.size() < 2; if (cut[n]) raw[n] = m.solid; rawG[n] = glass[n];
        m.clear = !m.solid.idx.empty(); for (u32 a : m.solid.aux) m.clear &= liveClear(m.kinds[a & 255]); m.lit = m.f.count() == 0 && !m.solid.idx.empty() && !m.clear && own(n, m.solid);
    });
    // 減面的交換率看場景多大：大場景（遺跡）照原本的；小場景不必省，球和輪子才會是圓的。擺了很多份的（鋪地的石板）資料只有一份，畫的時候每一份都要算：交換率乘上份數，最多到大場景的那一個
    { auto tris = [&](const Mesh& a, size_t n) { return (f64)a.tris() * (S.models[n].lit ? (1 + cnt[n]) * 0.5 : 1.0); }; auto many = [&](size_t n, f32 k) { return S.models[n].lit ? S.rate : mmin(o.rate, S.rate * (f32)mmax(1u, cnt[n]) * k); }; f64 n0 = 0; for (size_t n = 0; n < L.size(); n++) n0 += tris(raw[n], n) + (f64)rawG[n].tris();
      for (S.rate = o.rate;; S.rate *= 0.2f) { std::vector<f64> t(L.size(), 0); parallelFor(L.size(), [&](size_t n) { LiveSrcModel& m = S.models[n]; if (cut[n]) { m.solid = raw[n]; lookReduce(m.solid, many(n, 1), m.kinds); t[n] = tris(m.solid, n); } if (!rawG[n].idx.empty()) { glass[n] = rawG[n]; lookReduce(glass[n], S.rate, m.kinds); t[n] += (f64)glass[n].tris(); } }); f64 n1 = 0; for (f64 x : t) n1 += x; if (o.verbose) printf("減面：%.0f → %.0f 個三角形（交換率 %g）\n", n0, n1, S.rate); if (n1 > 140e3 || n1 > n0 * 0.9 || S.rate < o.rate * 3e-3f) break; }
      for (f32 k = 1.5f; k < 1e5f; k *= 1.5f) { f64 all = 0; bool more = false; for (size_t n = 0; n < L.size(); n++) if (cut[n] && !S.models[n].lit) { all += (f64)S.models[n].solid.tris() * cnt[n]; more |= many(n, k / 1.5f) < o.rate; } if (all < 420e3 || !more) break; parallelFor(L.size(), [&](size_t n) { if (cut[n] && !S.models[n].lit) { S.models[n].solid = raw[n]; lookReduce(S.models[n].solid, many(n, k), S.models[n].kinds); } }); if (o.verbose) printf("  重複擺的加起來 %.0f 個三角形，再省一點\n", all); }
      raw.clear(); rawG.clear(); S.fine = S.rate < o.rate * 0.9f; }
    std::map<std::string, u32> same; for (size_t n = 0; n < L.size(); n++) { LiveSrcModel& m = S.models[n]; std::string row; for (auto& q : L[n]->mats) { f32 b[24] = {}; memcpy(b, &q, 80); b[20] = (f32)q.kind; b[21] = (f32)q.flags; row.append((const char*)b, sizeof b); } const auto at = same.emplace(row, (u32)S.mats.size() / 24); m.mat = at.first->second; if (at.second) { const size_t k = S.mats.size(); S.mats.resize(k + row.size() / 4); if (!row.empty()) memcpy(&S.mats[k], row.data(), row.size()); }      // 整組材質一樣的模型共用一份
        if (m.f.count() == 0 && !m.solid.idx.empty() && m.limbs.size() < 2 && nm.count(L[n])) nm[L[n]].second->mesh = m.solid; }
    std::vector<u32> twin(L.size(), 0); for (size_t n = 0; n < L.size(); n++) if (!glass[n].idx.empty()) { LiveSrcModel g; const LiveSrcModel& m = S.models[n]; g.name = m.name + "（透明）"; g.kinds = m.kinds; g.mat = m.mat; g.limbs.push_back(Vec4()); g.solid = std::move(glass[n]); g.clear = true; twin[n] = (u32)S.models.size(); S.models.push_back(std::move(g)); }
    for (auto& i : F.items) { LiveSrcItem t; t.xf = i.xf; t.model = id[i.model]; t.seed = i.seed & 0xffff; t.tint = i.tint; t.wind = i.wind; t.mask = i.mask; S.items.push_back(t); if (const u32 g = twin[t.model]) { t.model = g; t.mask &= ~2u; S.items.push_back(t); } }
    // 大片的平面（地板、牆）只有角落有頂點：先切到一公尺以內，等一下才量得到哪裡離人近
    for (auto& m : S.models) if (m.lit && m.limbs.size() < 2) { f64 a = 0; for (size_t i = 0; i < m.solid.idx.size(); i += 3) { const Vec3 p = m.solid.p[m.solid.idx[i]]; a += 0.5 * len(cross(m.solid.p[m.solid.idx[i + 1]] - p, m.solid.p[m.solid.idx[i + 2]] - p)); } m.sparse = a / (f64)m.solid.tris() > 0.02 && m.solid.tris() < 4000; if (o.verbose) printf("  %s：%zu 個三角形、%.1f 平方公尺%s\n", m.name.c_str(), m.solid.tris(), a, m.sparse ? "，要切細再烘光" : ""); if (m.sparse) { std::vector<f32> lim(m.solid.verts(), 1.0f), none; std::vector<u8> no; splitLong(m.solid, lim, none, no); } }
}

// 影片的鏡頭和角色經過哪裡。要用連角色一起讀的影片：鏡頭常常跟著人走。離鏡頭三十公尺外的角色（還沒進場的車）不算
void viewLive(Film& F, LiveSrc& S) {
    S.eye.clear(); S.stand.clear(); for (f32 t = 0; t <= F.duration; t += 0.25f) { const Vec3 c = F.camera(t).pos; S.eye.push_back(c); for (auto& a : F.actors) { const Vec3 p = a->root(t).p; if (dist(p, c) < 30) S.stand.push_back(p); } }
}
// 走得到的範圍：影片檔有寫就照寫的；沒有就是鏡頭、角色和路線經過的地方，外加六公尺
Box3 areaOf(Film& F, const LiveSrc& S) {
    Box3 b; const Vec4 a = F.explore; if (a.z > a.x && a.w > a.y) { b.add(Vec3(a.x, 0, a.y)); b.add(Vec3(a.z, 0, a.w)); return b; }
    for (Vec3 q : S.eye) b.add(q); for (Vec3 q : S.stand) b.add(q); for (auto& p : F.world.paths) for (auto& q : p.second.p) b.add(q); b.lo -= Vec3(6, 0, 6); b.hi += Vec3(6, 0, 6); return b;
}
// 全部的石頭、地面、樹幹（世界座標）：走路會撞到的、會擋住視線的
static void worldTris(const LiveSrc& S, std::vector<Vec3>& p, std::vector<u32>& idx, const Box3* only, std::vector<u32>* from = nullptr, bool glow = false) {      // only：走路用的（玻璃會擋住人）；沒給：看得到多遠用的（玻璃不擋）。from：每一件從第幾個索引開始。glow：亮著的窗子、燈箱也擋（看不穿）
    for (auto& t : S.items) {
        if (from) from->push_back((u32)idx.size());
        const LiveSrcModel& M = S.models[t.model]; if (M.clear) { if (only || glow) { const u32 o = (u32)p.size(); for (auto& v : M.solid.p) p.push_back(t.xf.pt(v)); for (size_t i = 0; i < M.solid.idx.size(); i += 3) if (M.kinds[M.solid.aux[M.solid.idx[i]] & 255] == (glow ? K_LIGHT : K_GLASS)) for (size_t e = 0; e < 3; e++) idx.push_back(o + M.solid.idx[i + e]); } continue; } auto keep = [&](const Box3& b) { return !only || (b.hi.x > only->lo.x && b.lo.x < only->hi.x && b.hi.z > only->lo.z && b.lo.z < only->hi.z); };
        if (!M.solid.idx.empty() && (M.f.count() == 0 || M.solid.tris() > 60)) { Box3 b; for (auto& v : M.solid.p) b.add(t.xf.pt(v)); if (keep(b)) { const u32 o = (u32)p.size(); for (auto& v : M.solid.p) p.push_back(t.xf.pt(v)); for (u32 i : M.solid.idx) idx.push_back(o + i); } }
        const f32 k = len(t.xf.col(0)); for (auto& s : M.f.stem) for (size_t i = 0; i + 1 < s.p.size(); i++) { const f32 r = mmax(s.r[i], s.r[i + 1]) * k; if (r < 0.03f) continue; const Vec3 a = t.xf.pt(s.p[i]), c = t.xf.pt(s.p[i + 1]); Box3 b; b.add(a); b.add(c); if (!keep(b)) continue; const Vec3 d = norm(c - a), x = norm(cross(d, fabsf(d.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0))), y = cross(d, x); const u32 o = (u32)p.size(); for (int e = 0; e < 6; e++) { const Vec3 w = (x * cosf((f32)e * TAU / 6) + y * sinf((f32)e * TAU / 6)) * r; p.push_back(a + w); p.push_back(c + w); } for (u32 e = 0; e < 6; e++) { const u32 u = o + e * 2, v = o + (e + 1) % 6 * 2; for (u32 q : {u, v, v + 1, u, v + 1, u + 1}) idx.push_back(q); } }
    }
}
WalkMap walkLive(Film& F, const LiveSrc& S) {
    Box3 b = areaOf(F, S); std::vector<Vec3> p; std::vector<u32> idx; worldTris(S, p, idx, &b); if (idx.empty()) return WalkMap(); b.lo.y = 1e9f; b.hi.y = -1e9f; for (auto& q : p) { b.lo.y = mmin(b.lo.y, q.y); b.hi.y = mmax(b.hi.y, q.y); } b.lo.y -= 0.1f; b.hi.y += 0.1f; Bvh B; B.build(p, idx);
    std::vector<Vec3> from = S.eye; for (auto& q : F.world.paths) for (auto& v : q.second.p) from.push_back(Vec3(v.x, F.world.floor(v.x, v.z, 1.0f) + 0.2f, v.z)); for (Vec3 v : S.stand) from.push_back(Vec3(v.x, F.world.floor(v.x, v.z, 1.0f) + 0.2f, v.z)); return walkMap(B, b, from);
}
// 每個頂點從「眼睛可能在的地方」看得到嗎、最近多近：畫面上越大的越重要。看不到的（牆的背面、地底下）只留個大概——自由飛的時候還是看得到，不能沒有
void focusLive(Film& F, LiveSrc& S, const WalkMap& W, const LiveGather& o) {
    std::vector<Vec3> eye = S.eye; { const int q = mmax(1, (int)(0.9f / W.step)); u32 h = 0; for (int k = 0; k < W.nz; k += q) for (int i = 0; i < W.nx; i += q) { const size_t a = (size_t)k * (size_t)W.nx + (size_t)i; for (u32 e = W.at[a]; e < W.at[a + 1]; e++) eye.push_back(Vec3(W.x + (f32)i * W.step, W.h[e] + (h++ & 1 ? 1.65f : 1.0f), W.z + (f32)k * W.step)); } } S.look = eye;
    std::vector<Vec3> p; std::vector<u32> idx; worldTris(S, p, idx, nullptr); Bvh B; B.build(p, idx); std::vector<std::vector<const LiveSrcItem*>> of(S.models.size()); for (auto& t : S.items) of[t.model].push_back(&t); size_t t0 = 0, t1 = 0, t2 = 0, under = 0, holes = 0; const f64 c0 = nowSec();
    std::map<std::string, Model*> byName; for (auto& q : F.models) byName[q.first] = q.second.get();
    // 開口的薄殼（遮陽棚、管子、單片的牆）：挑幾十個點，從背面那一側看得到哪個眼睛的，做成裡外兩層，兩面才各有各的光。地面的背面沒有人看得到，不會動到
    { size_t two = 0; for (size_t m = 0; m < S.models.size(); m++) {
        LiveSrcModel& M = S.models[m]; if (M.clear || M.limbs.size() > 1 || M.f.count() || M.solid.idx.empty() || of[m].empty() || eye.empty()) continue; f32 big = 1e-6f; for (auto* t : of[m]) big = mmax(big, len(t->xf.col(0)));
        const size_t n = thicken(M.solid, 0.003f / big, [&](const std::vector<u32>& T) {
            const u32 k0 = M.solid.aux[M.solid.idx[T[0]]] & 255, k = k0 < M.kinds.size() ? M.kinds[k0] : 0u; if (liveClear(k) || k == K_HAIR || k == K_LEAF || k == K_GRASS || k == K_PETAL) return false;
            std::vector<f32> sum; f32 all = 0; for (u32 i : T) { const Vec3 a = M.solid.p[M.solid.idx[i]]; all += len(cross(M.solid.p[M.solid.idx[i + 1]] - a, M.solid.p[M.solid.idx[i + 2]] - a)); sum.push_back(all); } const size_t I = mmin<size_t>(of[m].size(), 4);
            auto spot = [&](u32 h, const Mat34& x, Vec3& p, Vec3& g) {        // 這一片上隨便一點，和它的正面朝哪
                const u32 i = T[mmin(T.size() - 1, (size_t)(std::lower_bound(sum.begin(), sum.end(), sum.back() * hashf(h)) - sum.begin()))], *t = &M.solid.idx[i]; f32 u = hashf(hash32(h + 1)), v = hashf(hash32(h + 2)); if (u + v > 1) u = 1 - u, v = 1 - v;
                const Vec3 a = M.solid.p[t[0]]; p = x.pt(a + (M.solid.p[t[1]] - a) * u + (M.solid.p[t[2]] - a) * v); g = norm(x.nrm(M.solid.n[t[0]] + M.solid.n[t[1]] + M.solid.n[t[2]])); };
            auto from = [&](Vec3 e, Vec3 p, Vec3 g) { const Vec3 d = e - p; const f32 l = len(d); return dot(d, g) > -0.12f * l ? -1 : B.ray(p - g * 0.0005f, d / mmax(l, 1e-4f), l - 0.05f).ok() ? 0 : 1; };      // 這隻眼睛從背面看不看得到這一點：-1 不在背面。只往後退半公釐：退多了，紙和薄字（一兩公釐厚）的背面會從正面穿出去，被當成單片的殼
            auto put = [&](size_t q) -> const Mat34& { return of[m][q % I * of[m].size() / I]->xf; }; std::vector<u32> who; auto ask = [&](size_t Q) { std::atomic<int> all{0}, see{0}; who.assign(Q * I, ~0u);      // who：每一點被哪隻眼睛看到
            parallelFor(Q * I, [&](size_t q) {
                const u32 h = hash3((u32)q, (u32)m, 21); Vec3 p, g; spot(h, put(q), p, g);
                for (u32 e = 0; e < 24; e++) { const u32 k = hash3(h, e, 5) % (u32)eye.size(); const int w = from(eye[k], p, g); if (w < 0) continue; all++; if (w) see++, who[q] = k; } }, 8); return all ? (f32)see / (f32)all : 0.0f; };
            // 走得進去的小屋，天花板是單片的：站在屋裡整片都看得到，可是外面的空地大，屋裡的眼睛佔不到 2%。所以再問看得到的那幾隻眼睛：有一隻從背面看得到這一片的三成，就要做成兩層。從石縫裡看，一次只看得到一小條
            auto wide = [&]() { std::vector<u32> L; for (u32 q = 0; q < (u32)who.size(); q++) if (who[q] != ~0u) L.push_back(q); for (size_t k = 0; k < mmin<size_t>(L.size(), 16); k++) { const u32 q = L[k * L.size() / mmin<size_t>(L.size(), 16)]; int n = 0; for (u32 i = 0; i < 64; i++) { Vec3 p, g; spot(hash3(i, q, 23), put(q), p, g); n += from(eye[who[q]], p, g) > 0; } if (n >= 20) return true; } return false; };
            // 站在背後的眼睛，有幾分之幾看得到。單片的布、燈罩、紙是 6% 以上；石牆、櫃子是實心的，只是有縫，1% 以下。不能數「有哪隻眼睛看得到的點」：一整面石牆有 5% 的點剛好從縫裡看得到，會整面做成兩層，黑的那層減面後戳到前面，像破了洞
            const f32 near = ask(48); return near > 0.1f || (near > 0 && (ask(480) > 0.02f || wide())); });
        two += n; if (!n) continue; if (byName.count(M.name)) byName[M.name]->mesh = M.solid; if (o.verbose) printf("  開口的薄殼做成兩層：%s，%zu 片\n", M.name.c_str(), n); }
      if (two) { p.clear(); idx.clear(); worldTris(S, p, idx, nullptr); B.build(p, idx); } }
    for (size_t m = 0; m < S.models.size(); m++) {
        LiveSrcModel& M = S.models[m]; if (!M.lit || M.limbs.size() > 1) continue; Mesh& A = M.solid; const size_t n = A.verts(); std::vector<f32> imp(n, 0); std::vector<u8> sunk(n, 1); t0 += A.tris();
        // 從這一點看得到哪個眼睛、最近的多近（best：已經有更好的就不必問）
        auto look = [&](Vec3 q, Vec3 g, u32 seed, f32 best, std::vector<std::pair<f32, u32>>& c) {
            c.clear(); for (u32 e = 0; e < (u32)eye.size(); e++) { const Vec3 d = eye[e] - q; const f32 l = len2(d), f = dot(d, g); if (f < -0.12f * sqrtf(l)) continue; c.push_back({l, e}); } const size_t K = mmin<size_t>(c.size(), 40); std::partial_sort(c.begin(), c.begin() + (std::ptrdiff_t)K, c.end());
            for (size_t i = 0; i < 28 && !c.empty(); i++) { const auto& s = i < 10 ? c[mmin(i * 4, c.size() - 1)] : c[hash3(seed, (u32)i, 3) % c.size()]; const f32 l = sqrtf(s.first), w = mclamp(sq(4 / mmax(l, 0.5f)), 0.012f, 1.0f); if (w <= best) continue; const Vec3 d = (eye[s.second] - q) / mmax(l, 1e-3f); if (!B.ray(q + g * 0.02f + d * 0.01f, d, l - 0.05f).ok()) best = w; } return best;
        };
        parallelFor((n + 255) / 256, [&](size_t bl) { std::vector<std::pair<f32, u32>> c; for (size_t v = bl * 256; v < mmin(n, bl * 256 + 256); v++) for (auto* t : of[m]) {
            const Vec3 q = t->xf.pt(A.p[v]), g = norm(t->xf.nrm(A.n[v])); { const Hit h = B.ray(q + g * 0.004f + Vec3(0, 0.004f, 0), Vec3(0, 1, 0), 3.0f); if (!h.ok() || B.triN(h.tri).y < 0.1f) sunk[v] = 0; } imp[v] = look(q, g, (u32)v, imp[v], c);
        } });
        std::vector<u8> low = sunk; for (size_t v = 0; v < n; v++) if (imp[v] > 0) sunk[v] = 0;      // low：看得到，可是朝下、上面就是自己的肚子或別的東西（石頭的下半截）：站著的人多半只斜斜看到一點
        // 三個角都看不到，不代表整片看不到：插在窗框裡的板子、上緣頂到橫樑的牆，角都埋著，中間露在外面。面上再抽幾點
        { std::vector<u32> ask; f32 sc = 1e-6f; for (auto* t : of[m]) sc = mmax(sc, len(t->xf.col(0))); for (u32 i = 0; i < (u32)A.idx.size(); i += 3) { const u32* t = &A.idx[i]; if (imp[t[0]] > 0 || imp[t[1]] > 0 || imp[t[2]] > 0) continue; const Vec3 a = A.p[t[0]], b = A.p[t[1]], d = A.p[t[2]]; if (mmax(len2(a - b), mmax(len2(b - d), len2(d - a))) * sc * sc > sq(0.01f)) ask.push_back(i); }
          std::vector<f32> seen(ask.size(), 0); std::vector<u8> out(ask.size(), 0); parallelFor((ask.size() + 63) / 64, [&](size_t bl) { std::vector<std::pair<f32, u32>> c; for (size_t j = bl * 64; j < mmin(ask.size(), bl * 64 + 64); j++) for (auto* x : of[m]) for (u32 e = 0; e < 6; e++) {
              const u32* t = &A.idx[ask[j]]; const u32 h = hash3(ask[j], e, 17); f32 u = hashf(hash32(h + 1)), v = hashf(hash32(h + 2)); if (u + v > 1) u = 1 - u, v = 1 - v; const Vec3 a = x->xf.pt(A.p[t[0]]), ab = x->xf.pt(A.p[t[1]]) - a, ac = x->xf.pt(A.p[t[2]]) - a, q = a + ab * u + ac * v; Vec3 g = norm(cross(ab, ac)); if (dot(g, x->xf.nrm(A.n[t[0]] + A.n[t[1]] + A.n[t[2]])) < 0) g = -g;
              const f32 w = look(q, g, h, seen[j], c); if (w > 0) { seen[j] = w; out[j] = 1; continue; } if (out[j]) continue;
              // 眼睛看不到的，是埋著，還是自由飛才看得到（桌子底下、櫃子頂）？前面十公分內就碰到東西、在別的東西肚子裡、底下什麼都沒有的，都算埋著；在土裡的往上看得到土的背面
              const Hit k = B.ray(q + g * 0.002f, g, 1e3f); if (k.ok() ? k.t < 0.1f || dot(B.triN(k.tri), g) > 0 : g.y < -0.5f) continue; if (g.y < -0.5f) { out[j] = 1; continue; } const Hit h2 = B.ray(q + g * 0.002f, Vec3(0, 1, 0), 3.0f); out[j] = !h2.ok() || B.triN(h2.tri).y < 0.1f; } });
          for (size_t j = 0; j < ask.size(); j++) for (u32 e = 0; e < 3; e++) { const u32 v = A.idx[ask[j] + e]; imp[v] = mmax(imp[v], seen[j]); if (out[j]) sunk[v] = 0; } }
        for (int it = 0; it < 2; it++) { std::vector<f32> x = imp; for (size_t i = 0; i < A.idx.size(); i += 3) { const f32 w = mmax(imp[A.idx[i]], mmax(imp[A.idx[i + 1]], imp[A.idx[i + 2]])); for (int e = 0; e < 3; e++) x[A.idx[i + (size_t)e]] = mmax(x[A.idx[i + (size_t)e]], w * 0.8f); } imp.swap(x); }      // 看得到的旁邊也要留好
        // 往上看到別的東西的背面＝埋在土裡、石頭底下：從哪裡都看不到。貼著露出來的那一圈還是要準（土和石頭的交界線由它決定）
        { std::vector<u8> by(n, 0); for (size_t i = 0; i < A.idx.size(); i += 3) { bool up = false; for (int e = 0; e < 3; e++) up |= !sunk[A.idx[i + (size_t)e]]; if (up) for (int e = 0; e < 3; e++) by[A.idx[i + (size_t)e]] = 1; } for (size_t v = 0; v < n; v++) { imp[v] = mmax(imp[v], 0.01f); if (sunk[v]) { under++; imp[v] = by[v] ? imp[v] * 0.5f : 0.005f; } else if (low[v]) imp[v] = mmax(0.01f, imp[v] * 0.1f); } }
        if (M.sparse) { M.imp = std::move(imp); M.hid = std::move(sunk); t1 += A.tris(); t2 += A.tris(); continue; }      // 平的東西已經沒有多的面可以減；粗的那份也不必另外做
        for (f32& x : imp) x *= 0.7f;      // 牆面、海報的頂點以前有一半碰巧被當成埋著，改對以後總數會多一成：從這裡收回來，速度才不變
        holes += closeHoles(A, sunk, imp); Mesh r = A; lookReduce(r, S.rate, M.kinds, imp, 1, sunk); M.rough = r; { std::vector<f32> i2(r.verts(), 1); std::vector<u8> h2(r.verts(), 0); Bvh Q; Q.build(A.p, A.idx); for (size_t v = 0; v < i2.size(); v++) { Vec3 a, b; u32 tri = 0; if (Q.closest(r.p[v], 1.0f, &a, &b, &tri) < 1.0f) { const u32* t = &A.idx[Q.order[tri] * 3]; i2[v] = mmax(imp[t[0]], mmax(imp[t[1]], imp[t[2]])); h2[v] = sunk[t[0]] && sunk[t[1]] && sunk[t[2]]; } } lookReduce(M.rough, o.rough, M.kinds, i2, o.paint, h2); } M.solid = std::move(r); t1 += M.solid.tris(); t2 += M.rough.tris(); if (byName.count(M.name)) byName[M.name]->mesh = M.solid;
    }
    if (o.verbose) printf("看得到多少：%zu 個眼睛的位置，%zu → %zu 個三角形，粗的 %zu 個；埋著的頂點 %zu、補了 %zu 個洞（%.1f 秒）\n", eye.size(), t0, t1, t2, under, holes, nowSec() - c0);
}

static void setGrids(Film& F, LiveSrc& S) {
    const Box3 b = areaOf(F, S);
    const Vec3 c = b.center(); Box3 w; for (auto& i : S.items) w.add(i.xf.col(3)); if (!w.valid()) w.add(c); w.lo = vmax(w.lo, c - Vec3(48)); w.hi = vmin(w.hi, c + Vec3(48));
    auto fit = [&](LiveGrid& g, const Box3& q, f32 least, int most) { const Vec3 e = q.hi - q.lo; g.step = mmax(least, mmax(e.x, e.z) / (f32)(most - 1)); g.nx = mmax(2, (int)ceilf(e.x / g.step) + 1); g.nz = mmax(2, (int)ceilf(e.z / g.step) + 1); const Vec3 m = q.center(); g.x = m.x - (f32)(g.nx - 1) * g.step / 2; g.z = m.z - (f32)(g.nz - 1) * g.step / 2; };
    LiveGrid &g = S.grid[0], &h = S.grid[1]; fit(g, b, 0.5f, 64); g.ny = 9; g.a = 0.16f; g.b = 1.62f; g.c = 0.06f; fit(h, w, 2.0f, 48); h.ny = 7; h.a = 1; h.b = 1.6f; h.c = 0.25f;
    for (LiveGrid* q : {&g, &h}) for (int k = 0; k < q->nz; k++) for (int i = 0; i < q->nx; i++) q->floor.push_back(F.world.floor(q->x + (f32)i * q->step, q->z + (f32)k * q->step, 1.0f));
}
// 埋在牆裡的光點沒有意義：拿旁邊好的補，內插時才不會把牆裡的黑帶出來
static void fillBuried(LiveGrid& g, std::vector<u8> ok) {
    for (int pass = 0; pass < 6; pass++) {
        std::vector<u8> n2 = ok; std::vector<f32> s2 = g.sh, y2 = g.sky; bool any = false;
        for (int k = 0; k < g.nz; k++) for (int j = 0; j < g.ny; j++) for (int i = 0; i < g.nx; i++) {
            const size_t a = g.id(i, j, k); if (ok[a]) continue; f32 s[12] = {}, y0 = 0, w = 0;
            for (int q = 0; q < 27; q++) { const int x = i + q % 3 - 1, y = j + (q / 3) % 3 - 1, z = k + q / 9 - 1; if (x < 0 || y < 0 || z < 0 || x >= g.nx || y >= g.ny || z >= g.nz) continue; const size_t e = g.id(x, y, z); if (!ok[e]) continue; w++; y0 += g.sky[e]; for (int c = 0; c < 12; c++) s[c] += g.sh[e * 12 + (size_t)c]; }
            if (w > 0) { n2[a] = 1; any = true; y2[a] = y0 / w; for (int c = 0; c < 12; c++) s2[a * 12 + (size_t)c] = s[c] / w; }
        }
        ok = std::move(n2); g.sh = std::move(s2); g.sky = std::move(y2); if (!any) break;
    }
}

// 只放一次的藤蔓：每片葉子有自己的亮度。一片量幾個地方（第一個朝背面，其餘朝正面）；看得到的多半是沒被蓋住的部分，所以越亮的點算得越重
static const int OWN = 5; static const f32 OWN_AT[OWN][2] = {{0, 0.45f}, {0, 0.25f}, {-0.25f, 0.5f}, {0.25f, 0.5f}, {0, 0.78f}};
static f32 lum(Vec3 c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }
static f32 leafLit(const BakeLight* b) { f32 s = 0, w = 1e-9f; for (int k = 1; k < OWN; k++) { const f32 e = lum(b[k].c[0]); s += e * e; w += e; } return s / w; }
// 固定網格的一個角也不只量一點：角的光會一路漸層到隔壁的角，所以量的是「這個角管的那一片」，越靠近算得越重；葉縫裡露出來的牆同樣是越亮的點越看得到
// 只有真的有葉子的地方才這樣算：光光的牆每一點都一樣看得到，照亮度加權只會偏亮，而且樣本差得越多（牆角、暗縫）、光線追得越少（雜訊），偏得越多——小屋和圍牆中間的縫因此亮了三成
struct LeafNear {
    static constexpr f32 C = 0.15f; std::unordered_set<u64> in; static u64 key(int x, int y, int z) { return (u64)(x & 0x1fffff) << 42 | (u64)(y & 0x1fffff) << 21 | (u64)(z & 0x1fffff); }
    explicit LeafNear(const LiveSrc& S) { for (auto& t : S.items) for (auto& l : S.models[t.model].f.leaf) { const Vec3 p = t.xf.pt(l.p) / C; in.insert(key((int)floorf(p.x), (int)floorf(p.y), (int)floorf(p.z))); } }
    bool at(Vec3 p) const { if (in.empty()) return false; const Vec3 q = p / C - Vec3(0.5f); const int x = (int)floorf(q.x), y = (int)floorf(q.y), z = (int)floorf(q.z); for (int k = 0; k < 8; k++) if (in.count(key(x + (k & 1), y + (k >> 1 & 1), z + (k >> 2)))) return true; return false; }      // 最近的八格：七公分半以內一定找得到
};
static const int VERT = 6;
// 有燈的場景：一條光線碰巧打中燈旁邊極亮的一小塊，那個點就會突然亮好幾倍，牆上變成一粒一粒的亮斑。這種平均值只靠一兩條光線撐起來，很不穩（shaky：標準誤差是平均的幾成）：不穩、又比同一組第二亮的還亮三倍以上，就壓下來
// c[1] 記的變化量只有三分之一，所以下面的 0.35 等於標準誤差是平均的六成；門檻是拿真的場景試出來的
// 穩的不動：旁邊幾個被窗板蓋住、量到一片黑的時候，唯一露在外面的那個本來就會亮很多。燈泡直接照到的另外算過了，不會有亮斑；反彈來的那份才會
static f32 bounced(const BakeLight& b) { return mmax(0.0f, lum(b.c[0] - b.glow)); }
static f32 shaky(const BakeLight& b, int rays) { const f32 m = bounced(b); return m > 0 ? sqrtf(mmax(0.0f, b.c[1].x - m * m) / mmax(1.0f, (f32)rays * (1 - b.inside))) / m : 0; }
static void calm(BakeLight* b, int n, int rays) { int m = 0; f32 a = -1, s = 0; for (int i = 0; i < n; i++) { const f32 e = b[i].inside < 0.5f ? bounced(b[i]) : 0; if (e > a) { s = mmax(s, a); a = e; m = i; } else s = mmax(s, e); } if (a > s * 3 && a > 0 && shaky(b[m], rays) > 0.35f) b[m].c[0] = b[m].glow + (b[m].c[0] - b[m].glow) * (s * 3 / a); }
// 每個樣本的位置，眼睛（影片的鏡頭、走得到的地方）看得到嗎。看不到的——窗板底下、屋簷伸進屋裡的那一截——量到的光和看得到的那一塊無關，不能算在同一個頂點：不然窗子旁邊一塊一塊的黑，屋裡的燈光也會沿著板子漏到外面。葉子不算擋住：縫裡還是看得到
static std::vector<u8> seenBy(const LiveSrc& S, const std::vector<BakePoint>& v) {
    std::vector<u8> out(v.size(), 1); std::vector<Vec3> p; std::vector<u32> idx; worldTris(S, p, idx, nullptr, nullptr, true); if (S.look.empty() || idx.empty()) return out; Bvh B; B.build(p, idx);
    parallelFor(v.size() / VERT, [&](size_t i) {
        thread_local std::vector<std::pair<f32, u32>> c; c.clear(); const BakePoint* b = &v[i * VERT]; for (u32 e = 0; e < (u32)S.look.size(); e++) { const Vec3 d = S.look[e] - b->p; const f32 l = len2(d); if (dot(d, b->n) > -0.3f * sqrtf(l)) c.push_back({l, e}); }
        const size_t K = mmin<size_t>(c.size(), 40); std::partial_sort(c.begin(), c.begin() + (std::ptrdiff_t)K, c.end());      // 近的、遠的都問：先問最近的十個方向，再隨便挑
        for (int q = 0; q < VERT; q++) { u8 ok = 0; const Vec3 a = b[q].p + b[q].n * 0.003f; for (u32 k = 0; k < 28 && !ok && !c.empty(); k++) { const Vec3 d = S.look[(k < 10 ? c[mmin<size_t>(k * 4, c.size() - 1)] : c[hash3((u32)i, k, 3) % c.size()]).second] - a; const f32 l = len(d); ok = dot(d, b[q].n) > 0.02f * l && !B.ray(a, d / mmax(l, 1e-3f), l - 0.05f).ok(); } out[i * VERT + (size_t)q] = ok; }
    }, 64);
    return out;
}
// 從一個點往外看一圈，別的東西圍得多近。solid：實心的（沒有葉子、草、玻璃）；clear：玻璃、水、發光的板子
struct Around {
    static constexpr int K = 32; static constexpr f32 FAR = 3, NEAR = 0.08f; Bvh solid, clear; std::vector<Vec3> dir;
    // in 幾條是從實心的東西裡面打到的、close 幾條跑不出八公分。離牆兩公分以內的板子後面，從哪裡都看不到
    struct Look { int in = 0, close = 0, n = 0; f32 inv = 0; bool shut() const { return in * 2 > n || close * 10 >= n * 9; } };
    void build(const LiveSrc& S) { std::vector<Vec3> p; std::vector<u32> i; worldTris(S, p, i, nullptr); solid.build(p, i); p.clear(); i.clear(); for (auto& t : S.items) if (const LiveSrcModel& M = S.models[t.model]; M.clear) { const u32 o = (u32)p.size(); for (auto& v : M.solid.p) p.push_back(t.xf.pt(v)); for (u32 v : M.solid.idx) i.push_back(o + v); } clear.build(p, i); for (int k = 0; k < K; k++) { const f32 u = ((f32)k + 0.5f) / K, a = (f32)k * 2.39996323f, r = sqrtf(u); dir.push_back(Vec3(r * cosf(a), r * sinf(a), sqrtf(mmax(0.02f, 1 - u)))); } }
    static void axes(Vec3 z, Vec3& x, Vec3& y) { x = norm(cross(z, fabsf(z.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0))); y = cross(z, x); }
    bool back(const Hit& h, Vec3 d) const { const Vec3* T = &solid.tv[h.tri * 3]; return dot(cross(T[1] - T[0], T[2] - T[0]), d) > 0; }
    Look at(Vec3 p, Vec3 z, int step) const { Look l; Vec3 x, y; axes(z, x, y); for (int i = step / 2; i < K; i += step) { const Vec3 &e = dir[(size_t)i], d = x * e.x + y * e.y + z * e.z; const Hit h = solid.ray(p + z * 0.003f, d, FAR); l.n++; if (!h.ok()) { l.inv += 1 / FAR; continue; } l.in += back(h, d); l.close += h.t < NEAR; l.inv += 1 / mmax(h.t, 0.02f); } return l; }
    // 這一點埋在實心的東西裡嗎：往七個方向一路數到底，穿出去的比穿進來的多就是在裡面。好幾個方塊疊成的樓也對（只看第一下打到什麼不行：裡面看得到地面和別的方塊的正面）；單片的布、地面只騙得了一兩個方向
    bool buried(Vec3 p) const { int in = 0; for (int k = 0; k < 7; k++) { const f32 y = 0.8f - 0.2f * (f32)k, a = (f32)k * 2.39996323f + 0.3f, r = sqrtf(1 - y * y); const Vec3 d(r * cosf(a), y, r * sinf(a)); f32 at = 0; int w = 0; for (int i = 0; i < 200; i++) { const Hit h = solid.ray(p + d * at, d, 1e3f); if (!h.ok()) break; w += back(h, d) ? 1 : -1; at += h.t + 1e-3f; } in += w > 0; } return in > 3; }
    // 夾在窄縫裡嗎（石板之間、兩個箱子之間）：隨便挑一條穿過這一點的直線，兩頭八公分內都碰到實心東西的超過一半。貼著牆、站在牆角的不算：只有一頭碰得到
    bool tight(Vec3 p) const { int n = 0; for (int k = 0; k < 32; k++) { const f32 y = ((f32)k + 0.5f) / 32, a = (f32)k * 2.39996323f, r = sqrtf(1 - y * y); const Vec3 d(r * cosf(a), y, r * sinf(a)); n += solid.ray(p, d, NEAR).ok() && solid.ray(p, -d, NEAR).ok(); } return n > 17; }
    // 幾成的光線八公分內沒碰到葉子、草以外的東西。起點淺淺埋在別的東西裡：從另一面出來再看（和 bake.comp 一樣）
    f32 open(Vec3 p, Vec3 z) const { Vec3 x, y; axes(z, x, y); int n = 0, far = 0; for (const Vec3& e : dir) { const Vec3 d = x * e.x + y * e.y + z * e.z, o = p + z * 0.0005f; Hit h = solid.ray(o, d, NEAR); if (h.ok() && back(h, d)) h = solid.ray(o + d * (h.t + 0.001f), d, NEAR); if (h.ok() && back(h, d)) continue; n++; far += !h.ok() && !clear.ray(o, d, NEAR).ok(); } return n ? (f32)far / (f32)n : 0; }
};
// 切細過的平面烘好光之後，照「光的變化」把面收回來：影子的邊緣、牆角留得密，均勻的地方只剩幾個頂點
// 大片的平面只有角落有頂點，存不下光的變化：切細。離別的東西越近光變得越快，所以看四周的東西平均多遠（和輻照度快取同一個道理），越近切得越細；小場景連桌子椅子的長邊也切
static void splitNear(LiveSrc& S, const LiveGather& o, Around& A) {
    const f64 t0 = nowSec(); std::vector<size_t> L; std::vector<u8> flat; for (size_t m = 0; m < S.models.size(); m++) { LiveSrcModel& M = S.models[m]; if (M.lit && M.limbs.size() < 2 && (M.sparse || S.fine)) { flat.push_back(M.sparse); M.sparse = true; L.push_back(m); } } if (L.empty()) return;
    A.build(S); std::vector<std::vector<const LiveSrcItem*>> of(S.models.size()); for (auto& t : S.items) of[t.model].push_back(&t);
    // k 要試好幾次，可是從同一個地方看出去的樣子和 k 無關：問過的記下來（每一次試，切出來的點也大半一樣）
    struct Spot { Vec3 p, n; bool operator==(const Spot& o) const { return !memcmp(this, &o, sizeof o); } }; struct SpotHash { size_t operator()(const Spot& s) const { u64 h = 7; for (int i = 0; i < 6; i++) { u32 v; memcpy(&v, (const char*)&s + i * 4, 4); h = (h ^ v) * 0x9E3779B97F4A7C15ULL; h ^= h >> 29; } return (size_t)h; } };
    struct Keep { Mesh m; std::vector<f32> imp; std::vector<u8> hid; std::unordered_map<Spot, u32, SpotHash> at; std::vector<Vec2> look;      // look：一列一個地方，一列裡一份（擺在哪裡）一筆：幾條光線（被蓋住的記 -1）、距離的倒數加起來
        std::vector<u32> ask(const Mesh& s, u32 from, const std::vector<const LiveSrcItem*>& I, const Around& A) {
            std::vector<u32> row(s.verts() - from), todo; const u32 had = (u32)at.size(); for (size_t i = 0; i < row.size(); i++) { const auto r = at.try_emplace({s.p[from + i], s.n[from + i]}, (u32)at.size()); row[i] = r.first->second; if (r.second) todo.push_back((u32)(from + i)); } look.resize(at.size() * I.size());
            parallelFor(todo.size(), [&](size_t j) { for (size_t e = 0; e < I.size(); e++) { const Around::Look l = A.at(I[e]->xf.pt(s.p[todo[j]]), norm(I[e]->xf.nrm(s.n[todo[j]])), 1); look[(had + j) * I.size() + e] = Vec2(l.shut() ? -1.0f : (f32)l.n, l.inv); } }, 64); return row; } };
    std::vector<Keep> was; for (size_t m : L) was.push_back({S.models[m].solid, S.models[m].imp, S.models[m].hid, {}, {}});
    for (f32 k = 0.3f, lo = 0.02f;; k *= 1.5f, lo *= 1.5f) {
        std::vector<std::vector<f32>> lims(L.size()); auto one = [&](size_t q, bool gaps) {
            LiveSrcModel& M = S.models[L[q]]; std::vector<f32>& lim = lims[q]; const auto& I = of[L[q]];
            auto ask = [&](u32 from) { lim.resize(M.solid.verts()); const std::vector<Vec2>& look = was[q].look; const std::vector<u32> row = was[q].ask(M.solid, from, I, A); parallelFor(lim.size() - from, [&](size_t i) { const size_t v = from + i; f32 best = 1e9f; const Vec2* w = &look[row[i] * I.size()]; for (auto* t : I) {
                const f32 sc = len(t->xf.col(0)); const Vec2 l = *w++; if (l.x > 0) best = mmin(best, mclamp(k * l.x / l.y, lo, 1.0f) / sc); }
                if (best > 1e8f) best = COVER; else if (!M.imp.empty()) best /= sqrtf(mclamp(M.imp[v], 0.05f, 1.0f));
                if (gaps && best < COVER) for (auto* t : I) {                  // 補切的點十公分內就有被蓋住的地方：這裡也切到十公分，露出來的那一條兩側比較暗，才存得下
                    const Vec3 p = t->xf.pt(M.solid.p[v]), z = norm(t->xf.nrm(M.solid.n[v])); Vec3 x, y; Around::axes(z, x, y); bool by = false; for (int a = 0; a < 8 && !by; a++) by = A.at(p + (x * cosf((f32)a * TAU / 8) + y * sinf((f32)a * TAU / 8)) * 0.1f, z, 4).shut(); if (by) best = mmin(best, 0.1f / len(t->xf.col(0))); }
                lim[v] = best; }, 256); };
            if (!gaps) { M.solid = was[q].m; M.imp = was[q].imp; M.hid = was[q].hid; ask(0); splitLong(M.solid, lim, M.imp, M.hid, 200000, ask); return M.solid.verts(); }
            // 大平面上兩端都被蓋住的邊：沿路（固定從編號小的那端走，左右兩個三角形才會得到同一個答案，不會裂開）每兩公分半看一次，中間有沒有窄窄的一條露在外面（七到四十公分；石板之間的細縫不算，寬的地方本來就切得到；離眼睛八公尺以上的看不出來，不補）
            // 每一趟切之前，要問的邊先平行問好
            if (!flat[q]) return M.solid.verts(); auto through = [&](u32 a, u32 b) {
                if (!M.imp.empty() && mmax(M.imp[a], M.imp[b]) < 0.25f) return false; const Vec3 g = M.solid.n[a] + M.solid.n[b];
                for (auto* t : I) { const Vec3 p = t->xf.pt(M.solid.p[a]), d = t->xf.pt(M.solid.p[b]) - p, z = norm(t->xf.nrm(g)); const f32 l = len(d); if (l < 0.1f) continue; const int N = mmin(64, (int)(l / 0.025f)); const f32 step = l / (f32)N; int r = 0; for (int i = 1; i <= N; i++) { if (i < N && !A.at(p + d * ((f32)i / (f32)N), z, 4).shut()) { r++; continue; } if ((f32)r * step > 0.07f && (f32)r * step < 0.4f) return true; r = 0; } }
                return false; };
            std::unordered_map<u64, u8> known; auto ahead = [&] {
                std::vector<u64> id; const auto& x = M.solid.idx; for (size_t t = 0; t < x.size(); t += 3) for (size_t e = 0; e < 3; e++) { const u32 a = x[t + e], b = x[t + (e + 1) % 3]; if (lim[a] >= COVER && lim[b] >= COVER && known.try_emplace((u64)mmin(a, b) << 32 | mmax(a, b), (u8)0).second) id.push_back((u64)mmin(a, b) << 32 | mmax(a, b)); }
                std::vector<u8> r(id.size(), 0); parallelFor(id.size(), [&](size_t e) { r[e] = through((u32)(id[e] >> 32), (u32)id[e]); }, 16); for (size_t e = 0; e < id.size(); e++) known[id[e]] = r[e]; };
            auto bare = [&](u32 a, u32 b) { const auto e = known.find((u64)mmin(a, b) << 32 | mmax(a, b)); return e != known.end() ? e->second != 0 : through(mmin(a, b), mmax(a, b)); }; ahead();
            splitLong(M.solid, lim, M.imp, M.hid, 200000, [&](u32 from) { ask(from); ahead(); }, bare); return M.solid.verts(); };
        size_t n = 0; for (size_t q = 0; q < L.size(); q++) n += one(q, false);
        if (n > o.split && k < 2) continue; size_t t = 0; for (size_t q = 0; q < L.size(); q++) one(q, true); for (size_t m : L) t += S.models[m].solid.tris(); if (o.verbose) printf("切細才存得下光：%zu 種東西，最細 %.0f 公分，一共 %zu 個三角形（%.1f 秒）\n", L.size(), lo * 100, t, nowSec() - t0); return;
    }
}
static void foldLight(LiveSrc& S, f32 expo, const LiveGather& o) {
    size_t before = 0, after = 0; std::vector<Vec3> out; std::vector<std::vector<LiveSrcItem*>> of(S.models.size()); for (auto& t : S.items) of[t.model].push_back(&t);
    for (size_t m = 0; m < S.models.size(); m++) {
        LiveSrcModel& M = S.models[m]; if (!M.lit) continue; auto& I = of[m]; const size_t n = M.solid.verts(); if (!M.sparse) { for (auto* t : I) { const u32 at = (u32)out.size(); out.insert(out.end(), S.vert.begin() + (std::ptrdiff_t)t->light, S.vert.begin() + (std::ptrdiff_t)(t->light + n)); t->light = at; } continue; }
        const bool rgb = I.size() <= 4; const size_t K = rgb ? I.size() * 3 : mmin<size_t>(13, I.size()); std::vector<f32> a(n * K); for (size_t v = 0; v < n; v++) {
            const u32 c = M.solid.c[v]; const f32* q = &S.mats[(M.mat + (M.solid.aux[v] & 255)) * 24]; const Vec3 vc(srgbToLin((f32)(c & 255) / 255), srgbToLin((f32)(c >> 8 & 255) / 255), srgbToLin((f32)(c >> 16 & 255) / 255)), al = Vec3(q[0], q[1], q[2]) * vc * expo;      // 畫面上看到的亮度大約是「光 × 顏色 × 曝光」開根號
            for (size_t k = 0; k < K; k++) { const Vec3 e = S.vert[(rgb ? I[k / 3] : I[k])->light + v] * al; a[v * K + k] = rgb ? sqrtf(mmax(0.0f, e[(int)(k % 3)])) * (k % 3 == 1 ? 1.0f : 0.5f) : sqrtf(mmax(0.0f, lum(e))); }
        }
        for (size_t v = 0; v < n; v++) if (const u32 x = M.solid.aux[v]; fineRate(x, M.kinds[x & 255]) > 0) for (size_t k = 0; k < K; k++) a[v * K + k] *= sqrtf(mmin(1.0f, fineRate(x, M.kinds[x & 255]) / S.rate));      // 印刷品、小字的顏色收得很細，光不必跟著那麼細
        const f32 many = M.copies > 8 ? (f32)M.copies : 1.0f, rate = mmin(o.rate, S.rate * many);      // 一整排的房子：多一個三角形，每一棟都要多存一份光、多畫一次
        const Mesh fine = M.solid; if (S.fine) { const f32 q = sqrtf(rate / mmax(rate, o.rate * 0.1f * many)); for (f32& x : a) x *= q; } lookReduce(M.solid, rate, M.kinds, M.imp, 1, M.hid, a);      /* 小場景：形狀照細的那個交換率，光照原本的 */ const MeshOnto on(fine, M.solid); before += fine.tris(); after += M.solid.tris(); for (auto* t : I) { const std::vector<Vec3> e = on.light(&S.vert[t->light]); t->light = (u32)out.size(); out.insert(out.end(), e.begin(), e.end()); }
    }
    S.vert = std::move(out); if (o.verbose && before) printf("照光的變化收回來：%zu → %zu 個三角形\n", before, after);
}
bool bakeLive(Film& F, LiveSrc& S, const LiveGather& o, std::string* err) {
    // 一份網格最多帶 8 份光（檔案裡每個頂點的通道數有上限）：放更多次的拆成幾份一樣的，各帶 8 份以內
    for (u32 m = 0, n = (u32)S.models.size(); m < n; m++) if (S.models[m].lit) { std::vector<LiveSrcItem*> I; for (auto& t : S.items) if (t.model == m) I.push_back(&t); S.models[m].copies = (u32)I.size(); for (size_t k = 8; k < I.size(); k++) { if (k % 8 == 0) { LiveSrcModel c = S.models[m]; S.models.push_back(std::move(c)); } I[k]->model = (u32)S.models.size() - 1; } }
    setGrids(F, S); std::vector<BakePoint> pts, vp; std::vector<f32> vw; Rng rng(7); const f64 t0 = nowSec();
    Around A; splitNear(S, o, A);
    // 一、固定網格的每個頂點
    size_t nv = 0; for (auto& t : S.items) { const LiveSrcModel& m = S.models[t.model]; if (!m.lit) continue; t.light = (u32)nv; const Mesh& M = m.solid; nv += M.verts();
        std::vector<u32> at(M.verts() + 1, 0), of(M.idx.size()); for (u32 i : M.idx) at[i + 1]++; for (size_t i = 0; i < M.verts(); i++) at[i + 1] += at[i]; { std::vector<u32> c(at.begin(), at.end() - 1); for (u32 i = 0; i < M.idx.size(); i++) of[c[M.idx[i]]++] = i; }
        for (size_t k = 0; k < M.verts(); k++) for (int q = 0; q < VERT; q++) {
            Vec3 p = M.p[k], n = M.n[k]; f32 w = 1; const u32 deg = at[k + 1] - at[k];
            if (q && deg) { const u32 e = of[at[k] + mmin(deg - 1, (u32)((f32)deg * ((f32)(q - 1) + rng.f()) / (f32)(VERT - 1)))], T = e / 3 * 3, j = e % 3, a = M.idx[T + (j + 1) % 3], c = M.idx[T + (j + 2) % 3]; const f32 r = sqrtf(rng.f()), s = rng.f(), l1 = r * (1 - s), l2 = r * s; w = 1 - r; p = p * w + M.p[a] * l1 + M.p[c] * l2; n = norm(n * w + M.n[a] * l1 + M.n[c] * l2); w = mmax(w, 0.02f); }
            BakePoint b; b.p = t.xf.pt(p); b.n = t.xf.nrm(n); b.r = (M.aux[k] & 255) < m.kinds.size() && !bakeRoams(m.kinds[M.aux[k] & 255]) ? 0 : 0.012f; vp.push_back(b); vw.push_back(w);
        } }
    // 二、空間裡的光點
    for (auto& g : S.grid) for (int k = 0; k < g.nz; k++) for (int j = 0; j < g.ny; j++) for (int i = 0; i < g.nx; i++) { const f32 h = g.up(j); BakePoint b; b.mode = 1; b.p = Vec3(g.x + (f32)i * g.step, g.floor[(size_t)k * g.nx + i] + h, g.z + (f32)k * g.step); b.r = mmin(g.step * 0.35f, h * 0.6f); pts.push_back(b); }
    // 三、只放一次的植物：每片葉子自己一個亮度（層層疊著的常春藤，相鄰兩片可以差好幾倍，光點抓不到）
    std::vector<u32> cnt(S.models.size(), 0); std::vector<const LiveSrcItem*> one(S.models.size()); for (auto& t : S.items) { cnt[t.model]++; one[t.model] = &t; } struct Own { u32 model; size_t at; }; std::vector<Own> own;
    auto two = [&](Vec3 p, Vec3 n, f32 r) { for (int s = 1; s >= -1; s -= 2) { BakePoint b; b.p = p; b.n = n * (f32)s; b.r = r; pts.push_back(b); } };
    for (u32 m = 0; m < S.models.size(); m++) if (cnt[m] == 1 && !S.models[m].f.leaf.empty()) { own.push_back({m, pts.size()}); const Mat34& x = one[m]->xf; for (auto& l : S.models[m].f.leaf) { const Vec3 n = norm(x.dir(rot(l.q, Vec3(0, 0, 1)))); const f32 r = l.L * 0.15f * len(x.col(0)); for (int k = 0; k < OWN; k++) { BakePoint b; b.p = x.pt(l.p + rot(l.q, Vec3(OWN_AT[k][0] * l.W, OWN_AT[k][1] * l.L, 0))); b.n = k ? n : -n; b.r = r; pts.push_back(b); } } }
    // 四、校正：放很多次的東西查光點，會有系統性的偏差（光點量的是空隙裡的亮度，葉子偏偏長在暗處）。每種隨機挑幾百個，看真正照到多少
    // 實心的東西只算看得到的面，正反兩側分開看：縫裡、貼著別的東西、埋在地下、在自己肚子裡的不算；其餘照「從眼睛可能在的地方看過去，在畫面上佔多大」加權（eyes）。兩棟房子之間窄縫裡的牆、石頭的側面又多又暗，跟著平均會把看得到的那一面一起拖暗（《晨跑的人》的房子，反射光只剩四成）
    struct Try { u32 model; int g; f32 ao; size_t at; Vec3 p, n; u32 ask; }; std::vector<Try> tr; if (A.dir.empty()) A.build(S);
    auto eyes = [&](Vec3 p, Vec3 n, u32 id) { f32 w = 0; for (u32 e = 0; e < 48; e++) { const Vec3 d = S.look[hash3(id, e, 5) % S.look.size()] - p; const f32 l = mmax(len(d), 1e-3f), c = dot(d, n) / l; if (c > 0 && !A.solid.ray(p + n * 0.004f, d / l, l - 0.05f).ok()) w += c * sq(4 / mmax(l, 4.0f)); } return w; };
    { std::vector<std::vector<u32>> at[2]; for (auto& a : at) a.resize(S.models.size()); for (u32 i = 0; i < S.items.size(); i++) at[S.grid[0].has(S.items[i].xf.col(3), 0.5f) ? 0 : 1][S.items[i].model].push_back(i);
      for (u32 m = 0; m < S.models.size(); m++) {
          const LiveSrcModel& M = S.models[m]; if (M.lit || M.clear || (at[0][m].empty() && at[1][m].empty())) continue; const Foliage& f = M.f; Box3 bb; for (auto& l : f.leaf) bb.add(l.p); const bool leaf = !f.leaf.empty() && cnt[m] > 1; const LeafShade sh(leaf ? f.leaf : std::vector<LeafRec>(), bb);
          std::vector<f32> area; Rng pick(m * 977 + 3); if (f.count() == 0) for (size_t i = 0; i < M.solid.idx.size(); i += 3) { const Vec3 a = M.solid.p[M.solid.idx[i]]; area.push_back((area.empty() ? 0.0f : area.back()) + len(cross(M.solid.p[M.solid.idx[i + 1]] - a, M.solid.p[M.solid.idx[i + 2]] - a))); }      // 實心的東西照面積挑點：頂點多半擠在圓角和側面，照頂點挑，一整片鋪石會被縫裡的暗處拖暗
          for (int g = 0; g < 2; g++) for (int q = 0; q < 360 && !at[g][m].empty(); q++) {
              const Mat34& x = S.items[at[g][m][rng.next() % at[g][m].size()]].xf; Vec3 p, n; f32 ao = 1, r = 0.004f;
              if (leaf) { const LeafRec& l = f.leaf[rng.next() % f.leaf.size()]; p = l.p + rot(l.q, Vec3(0, l.L * 0.45f, 0)); n = rot(l.q, Vec3(0, 0, 1)); ao = mclamp(floorf(sh.get(p) * 15.5f + 0.5f), 0.0f, 31.0f) / 15.5f; r = l.L * 0.25f; }
              else if (!f.blade.empty()) { const BladeRec& b = f.blade[rng.next() % f.blade.size()]; const f32 h = b.h * rng.range(0.2f, 0.85f), e = b.e0 + b.bend * 0.4f; const Vec3 d(cosf(b.yaw), 0, sinf(b.yaw)); p = b.p + (Vec3(0, cosf(e), 0) + d * sinf(e)) * h; n = d * cosf(e) - Vec3(0, sinf(e), 0); ao = liveGrassAO(x.pt(p).y - x.col(3).y); }
              else if (!f.fuzz.empty()) { const FuzzRec& z = f.fuzz[rng.next() % f.fuzz.size()]; p = z.p + z.d * 0.6f; n = z.n; }
              else if (!M.solid.idx.empty()) { size_t v = rng.next() % M.solid.verts(); p = M.solid.p[v]; n = M.solid.n[v]; if (!area.empty() && area.back() > 0) { const size_t T = (size_t)(std::lower_bound(area.begin(), area.end() - 1, pick.f() * area.back()) - area.begin()) * 3; const u32 *I = &M.solid.idx[T]; const f32 a = sqrtf(pick.f()), b = pick.f(), w[3] = {1 - a, a * (1 - b), a * b}; p = n = Vec3(); for (int e = 0; e < 3; e++) { p += M.solid.p[I[e]] * w[e]; n += M.solid.n[I[e]] * w[e]; } } }
              else break;
              p = x.pt(p); n = norm(x.dir(n)); tr.push_back({m, g, ao, pts.size(), p, n, (u32)tr.size()}); two(p, n, r);
          }
          // 看得到的只佔一點點（同一棟樓放幾十次，只看得到最前面那一排的正面）：先多挑一些，把看得到的找出來再量，不然平均起來都是背面和窄縫
          if (area.empty() || area.back() <= 0 || S.look.empty()) continue; for (int g = 0; g < 2; g++) if (!at[g][m].empty()) {
              std::vector<const Try*> mine; for (size_t i = tr.size(); i-- > 0 && tr[i].model == m;) if (tr[i].g == g) mine.push_back(&tr[i]); std::vector<u8> can(mine.size(), 0); parallelFor(mine.size(), [&](size_t i) { const Try& t = *mine[i]; can[i] = eyes(t.p, t.n, t.ask) > 0 || eyes(t.p, -t.n, t.ask) > 0; }, 32); int have = (int)std::count(can.begin(), can.end(), 1); if (have >= 96) continue;
              Rng far(m * 131 + (u32)g + 17); std::vector<Try> c(360 * 16); std::vector<u8> ok(c.size()); for (auto& t : c) { const Mat34& x = S.items[at[g][m][far.next() % at[g][m].size()]].xf; const u32* I = &M.solid.idx[(size_t)(std::lower_bound(area.begin(), area.end() - 1, far.f() * area.back()) - area.begin()) * 3]; const f32 a = sqrtf(far.f()), b = far.f(), w[3] = {1 - a, a * (1 - b), a * b}; Vec3 p, n; for (int e = 0; e < 3; e++) { p += M.solid.p[I[e]] * w[e]; n += M.solid.n[I[e]] * w[e]; } t = {m, g, 1, 0, x.pt(p), norm(x.dir(n)), (u32)(&t - c.data())}; }
              parallelFor(c.size(), [&](size_t i) { ok[i] = eyes(c[i].p, c[i].n, c[i].ask) > 0 || eyes(c[i].p, -c[i].n, c[i].ask) > 0; }, 32); for (size_t i = 0; i < c.size() && have < 96; i++) if (ok[i]) { c[i].at = pts.size(); tr.push_back(c[i]); two(c[i].p, c[i].n, 0.004f); have++; }
          }
      } }
    Renderer R; if (!R.init(err)) return false; R.thrift = true; R.resize(64, 64); Stage St; if (!St.attach(R, F, err)) return false; Camera cam; cam.exposure = 1; R.setCamera(cam); St.frame(0); RenderOpt ro; ro.bounces = mmax(1, F.bounces - 1); std::vector<BakeLight> B; const f64 t1 = nowSec(); std::vector<BakeLight> C; R.bake(vp, mmax(32, o.rays / 3), C, ro); R.bake(pts, o.rays, B, ro); const f64 t2 = nowSec();
    // 光點量光的時候，起點在一顆小球上隨機挪動。球有一半埋在牆裡，裡面那些是黑的，牆上就印出一塊一塊的污漬。碰到實心東西的光點：中心埋在裡面的照旁邊填（只有幾個起點從樓的側面探出去的，量到的是側面的光，不能拿來照正面）；中心在外面的，在球上固定挑十六個位置，埋在裡面的不要，其餘的重量一次。夾在窄縫裡的是真的暗，可是那麼暗的只有縫，內插時會把旁邊石頭朝上的那一面印出一塊黑：也照旁邊填
    { if (A.dir.empty()) A.build(S); size_t N = 0; for (auto& g : S.grid) N += (size_t)g.nx * g.ny * g.nz; constexpr u32 SUB = 16; std::vector<u32> who; std::vector<u8> deep(N, 0); parallelFor(N, [&](size_t i) { if (B[i].inside > 0.02f) deep[i] = A.buried(pts[i].p) ? 2 : 1; if (deep[i] != 2 && A.tight(pts[i].p)) deep[i] = 2; }, 64); for (u32 i = 0; i < (u32)N; i++) if (deep[i] == 2) B[i].inside = 1; else if (deep[i]) who.push_back(i);
      std::vector<BakePoint> all(who.size() * SUB), sub; std::vector<u8> in(all.size()); parallelFor(all.size(), [&](size_t i) { const u32 k = (u32)(i % SUB); const f32 y = 1 - ((f32)k + 0.5f) * 2 / SUB, a = (f32)k * 2.39996323f, r = sqrtf(1 - y * y); BakePoint& b = all[i]; b = pts[who[i / SUB]]; b.p += Vec3(r * cosf(a), y, r * sinf(a)) * b.r; b.r = 0; in[i] = A.buried(b.p); }, 64);
      for (size_t i = 0; i < all.size(); i++) if (!in[i]) sub.push_back(all[i]);
      std::vector<BakeLight> L; if (!sub.empty()) R.bake(sub, mmax(16, o.rays / 8), L, ro);
      size_t at = 0; for (size_t i = 0; i < who.size(); i++) { BakeLight s; for (Vec3& c : s.c) c = Vec3(); s.open = 0; f32 n = 0, w = 0; for (u32 k = 0; k < SUB; k++) if (!in[i * SUB + k]) { const BakeLight& l = L[at++]; const f32 q = 1 - l.inside; n++; w += q; s.inside += l.inside; for (int c = 0; c < 4; c++) s.c[c] += l.c[c] * q; s.glow += l.glow * q; s.sky += l.sky * q; s.near += l.near * q; s.open += l.open * q; }
          if (w <= 0) { B[who[i]].inside = 1; continue; } for (Vec3& c : s.c) c = c / w; s.glow = s.glow / w; s.sky /= w; s.near /= w; s.open /= w; s.inside /= n; B[who[i]] = s; }
      if (o.verbose) printf("碰到牆的光點重量一次：%zu 個，起點 %zu 個裡有 %zu 個埋著\n", who.size(), all.size(), all.size() - sub.size()); }
    const bool lamps = !F.lamps.empty() || St.glowing(); if (lamps) {
        parallelFor((nv + 255) / 256, [&](size_t bl) { for (size_t i = bl * 256; i < mmin(nv, bl * 256 + 256); i++) calm(&C[i * VERT], VERT, o.rays); }); for (auto& w : own) for (size_t i = 0; i < S.models[w.model].f.leaf.size(); i++) calm(&B[w.at + i * OWN + 1], OWN - 1, o.rays);
        size_t at = 0; for (auto& g : S.grid) {                               // 光點：和上下左右前後的比
            const size_t N = (size_t)g.nx * g.ny * g.nz; std::vector<f32> e(N); for (size_t i = 0; i < N; i++) e[i] = B[at + i].inside < 0.3f ? bounced(B[at + i]) : -1;
            for (int k = 0; k < g.nz; k++) for (int j = 0; j < g.ny; j++) for (int i = 0; i < g.nx; i++) { const size_t a = g.id(i, j, k); if (e[a] <= 0) continue; std::vector<f32> v; for (int q = 0; q < 6; q++) { const int s = q & 1 ? 1 : -1, x = i + (q / 2 == 0 ? s : 0), y = j + (q / 2 == 1 ? s : 0), z = k + (q / 2 == 2 ? s : 0); if (x < 0 || y < 0 || z < 0 || x >= g.nx || y >= g.ny || z >= g.nz) continue; const f32 f = e[g.id(x, y, z)]; if (f >= 0) v.push_back(f); } if (v.size() < 3) continue; std::nth_element(v.begin(), v.begin() + (std::ptrdiff_t)(v.size() / 2), v.end()); const f32 m = v[v.size() / 2] * 3; if (e[a] > m) { const f32 g = lum(B[at + a].glow), q = (g + m) / (g + e[a]); for (Vec3& c : B[at + a].c) c = c * q; } }
            at += N;
        }
    }
    // 葉子、草貼得再近也不算「被蓋住」：縫裡還是看得到後面的牆和地面，那裡暗是真的，不能拿旁邊的光去填
    if (!A.dir.empty()) for (auto& t : S.items) { const LiveSrcModel& M = S.models[t.model]; if (M.lit && M.sparse) parallelFor(M.solid.verts() * VERT, [&](size_t i) { i += (size_t)t.light * VERT; if (C[i].open < 0.2f) C[i].open = mmax(C[i].open, A.open(vp[i].p, vp[i].n)); }, 256); }
    std::vector<Vec3> glow(lamps ? nv : 0); const f64 ts = nowSec(); const std::vector<u8> plain = seenBy(S, vp); if (o.verbose) printf("樣本看得到的 %.0f%%（%.1f 秒）\n", (f64)std::count(plain.begin(), plain.end(), 1) * 100 / (f64)mmax<size_t>(1, plain.size()), nowSec() - ts);
    const LeafNear leaves(S);
    for (auto& t : S.items) { const LiveSrcModel& M = S.models[t.model]; if (!M.lit) continue; const Mesh& m = M.solid; const size_t n = m.verts(), at = t.light; S.vert.resize(at + n); std::vector<u8> dark(n, 0), blind(n, 0);      // blind：六個樣本沒有一個看得到
        for (size_t v = 0; v < n; v++) { Vec3 s, g; f32 w = 0, all = 0; const size_t a = (at + v) * VERT; bool leafy = false; for (size_t q = 0; q < (size_t)VERT && !leafy; q++) leafy = leaves.at(vp[a + q].p + vp[a + q].n * 0.05f);
          auto add = [&](bool any) { for (size_t q = 0; q < (size_t)VERT; q++) { const BakeLight& b = C[a + q]; const f32 e = leafy ? lum(b.c[0]) + 1e-4f : 1.0f, c = vw[a + q] * (any || plain[a + q] ? e : 0.0f), k = c * mmax(0.0f, 1 - b.inside * 2) * (M.sparse ? msmooth(0.07f, 0.2f, b.open) : 1.0f); s += b.c[0] * k; g += b.glow * k; w += k; all += c; } }; add(false); if (w <= 0) { blind[v] = 1; all = 0; add(true); } S.vert[at + v] = w > 0 ? s / w : C[a].c[0]; if (lamps) glow[at + v] = w > 0 ? g / w : Vec3(); dark[v] = M.sparse && w < all * 0.02f; }
        if (lamps) {                                                          // 反彈來的：和網格上的鄰居一起取中間的那個，亮斑就沒了，漸層還在
            std::vector<u32> of(n + 1, 0), nb(m.idx.size() * 2); for (u32 i : m.idx) of[i + 1] += 2; for (size_t v = 0; v < n; v++) of[v + 1] += of[v]; { std::vector<u32> c(of.begin(), of.end() - 1); for (size_t i = 0; i < m.idx.size(); i++) { const size_t T = i / 3 * 3; nb[c[m.idx[i]]++] = m.idx[T + (i + 1) % 3]; nb[c[m.idx[i]]++] = m.idx[T + (i + 2) % 3]; } }
            std::vector<Vec3> b(n); for (size_t v = 0; v < n; v++) b[v] = vmax(S.vert[at + v] - glow[at + v], Vec3(0)); parallelFor(n, [&](size_t v) { if (dark[v] || blind[v]) return; std::vector<std::pair<f32, u32>> L{{lum(b[v]), (u32)v}}; for (u32 i = of[v]; i < of[v + 1]; i++) if (!dark[nb[i]] && !blind[nb[i]]) L.push_back({lum(b[nb[i]]), nb[i]}); std::sort(L.begin(), L.end()); L.erase(std::unique(L.begin(), L.end()), L.end()); if (L.size() > 2) S.vert[at + v] = glow[at + v] + b[L[L.size() / 2].second]; }, 512);
        }
        for (int it = 0; it < 2; it++) {                                      // 看不到的頂點，旁邊有看得到的：照旁邊的填。三角形露出來的那一半才不會越來越黑（窗框後面）、越來越亮（屋裡）
            std::vector<Vec3> s(n); std::vector<f32> k(n, 0); for (size_t i = 0; i < m.idx.size(); i += 3) for (size_t e = 0; e < 3; e++) { const u32 a = m.idx[i + e]; if (blind[a]) for (size_t f = 1; f < 3; f++) { const u32 b = m.idx[i + (e + f) % 3]; if (!blind[b] && !dark[b]) { const f32 w = 1 / (len2(m.p[a] - m.p[b]) + 1e-6f); s[a] += S.vert[at + b] * w; k[a] += w; } } }
            for (size_t v = 0; v < n; v++) if (k[v] > 0) { S.vert[at + v] = s[v] / k[v]; blind[v] = dark[v] = 0; }
        }
        for (int it = 0; it < 12 && M.sparse; it++) {                         // 被別的東西蓋住的頂點（桌腳底下、花瓶底下）：照旁邊看得到的填，三角形露出來的那一半才不會越來越黑
            std::vector<Vec3> s(n); std::vector<f32> k(n, 0); for (size_t i = 0; i < m.idx.size(); i += 3) for (size_t e = 0; e < 3; e++) { const u32 a = m.idx[i + e]; if (dark[a]) for (size_t f = 1; f < 3; f++) { const u32 b = m.idx[i + (e + f) % 3]; if (!dark[b]) { const f32 w = 1 / (len2(m.p[a] - m.p[b]) + 1e-6f); s[a] += S.vert[at + b] * w; k[a] += w; } } }
            bool any = false; for (size_t v = 0; v < n; v++) if (dark[v] && k[v] > 0) { S.vert[at + v] = s[v] / k[v]; dark[v] = 0; any = true; } if (!any) break;
        } }
    foldLight(S, F.grade.exposure, o);
    { size_t at = 0; for (auto& g : S.grid) { const size_t N = (size_t)g.nx * g.ny * g.nz; g.sh.resize(N * 12); g.sky.resize(N); std::vector<u8> ok(N); for (size_t i = 0; i < N; i++) { const BakeLight& b = B[at + i]; ok[i] = b.inside < 0.3f; g.sky[i] = b.sky; for (int c = 0; c < 4; c++) { g.sh[i * 12 + (size_t)c] = b.c[c].x; g.sh[i * 12 + 4 + (size_t)c] = b.c[c].y; g.sh[i * 12 + 8 + (size_t)c] = b.c[c].z; } } fillBuried(g, ok); at += N; } }
    // 光點先壓再解開，後面用的就是瀏覽器看到的那一份：植物的校正、人物身上的光都是「量到的 ÷ 光點」，除的和播放時乘的要是同一組數字。
    // 光點存得很粗（一格亮度 15%、顏色 12%），光線均勻的場景裡每一點都捨入到同一邊，不這樣做整個場景的人會一起偏色
    for (auto& g : S.grid) { LiveGrid q; const std::string d = packGrid(g); if (unpackGrid(d.data(), d.size(), q)) g = std::move(q); }
    for (auto& w : own) for (size_t i = 0; i < S.models[w.model].f.leaf.size(); i++) { S.models[w.model].f.leaf[i].lit = litCode(leafLit(&B[w.at + i * OWN])); }      // 每片記正面；背面用整株的比例
    for (auto& w : own) { f64 a = 0, b = 0; for (size_t i = 0; i < S.models[w.model].f.leaf.size(); i++) { a += leafLit(&B[w.at + i * OWN]); b += lum(B[w.at + i * OWN].c[0]); } S.models[w.model].back = mclamp((f32)(b / mmax(1e-9, a)), 0.05f, 1.5f);
    }
    std::vector<f32> seen(tr.size() * 2, 1); parallelFor(tr.size(), [&](size_t i) { const Try& t = tr[i]; if (S.models[t.model].f.count() || S.look.empty()) return; for (int s = 0; s < 2; s++) seen[i * 2 + (size_t)s] = eyes(t.p, s ? -t.n : t.n, t.ask); }, 16);
    { std::vector<int> n(S.models.size() * 2, 0); for (size_t i = 0; i < seen.size(); i++) n[tr[i / 2].model * 2 + (u32)tr[i / 2].g] += seen[i] > 0; for (size_t i = 0; i < seen.size(); i++) if (n[tr[i / 2].model * 2 + (u32)tr[i / 2].g] < 24) seen[i] = 1; }      // 幾乎沒有一面看得到的：照舊全部算
    std::vector<f64> sum(S.models.size() * 2 * 3, 0); for (size_t i = 0; i < tr.size(); i++) { const Try& t = tr[i]; Vec3 l[4]; S.grid[t.g].sample(t.p, l); for (int s = 0; s < 2; s++) { const BakeLight& b = B[t.at + (size_t)s]; if (b.inside > 0.3f) continue; const f64 w = S.models[t.model].f.count() ? 1.0 : F.world.ground && t.p.y < F.world.ground->walk(t.p.x, t.p.z) - 0.002f ? 0.0 : sq((f64)b.open) * seen[i * 2 + (size_t)s]; f64* q = &sum[(t.model * 2 + (u32)t.g) * 3]; q[0] += w * sqrtf(lum(b.c[0])); q[1] += w * sqrtf(lum(liveIrr(l, s ? -t.n : t.n)) * t.ao); q[2] += w > 0; } }
    auto cal = [&](u32 m, int g) { const f64* q = &sum[(m * 2 + (u32)g) * 3]; if (q[2] < 24 || q[1] <= 0) q = &sum[(m * 2 + (u32)(1 - g)) * 3]; return q[2] < 24 || q[1] <= 0 ? 1.0f : mclamp((f32)sq(q[0] / q[1]), 0.2f, 2.5f); };
    for (auto& t : S.items) t.cal = cal(t.model, S.grid[0].has(t.xf.col(3), 0.5f) ? 0 : 1);
    if (o.verbose) { printf("烘光：%zu 個頂點、%zu 個光點、%zu 片葉子、%zu 次校正 × %d 條，準備 %.1f 秒、追光 %.1f 秒\n", nv, S.grid[0].sh.size() / 12 + S.grid[1].sh.size() / 12, own.empty() ? 0 : ((tr.empty() ? pts.size() : tr[0].at) - own[0].at) / OWN, tr.size(), o.rays, t1 - t0, t2 - t1); for (u32 m = 0; m < S.models.size(); m++) if (!S.models[m].lit) printf("  %s %.2f/%.2f", S.models[m].name.c_str(), cal(m, 0), cal(m, 1)); printf("\n"); }
    return true;
}

void sunLive(LiveSrc& S, Vec3 sun) {
    const LiveGrid& g = S.grid[0]; const f32 ex = (f32)(g.nx - 1) * g.step / 2, ez = (f32)(g.nz - 1) * g.step / 2; const Vec3 c(g.x + ex, 0, g.z + ez), sx = norm(cross(Vec3(0, 1, 0), norm(sun))), sy = cross(norm(sun), sx); f32 lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}, a = 0; auto put = [&](Vec3 p, f32 r) { const f32 q[2] = {dot(sx, p), dot(sy, p)}; for (int k = 0; k < 2; k++) lo[k] = mmin(lo[k], q[k] - r), hi[k] = mmax(hi[k], q[k] + r); };
    f32 y0 = 1e9f, y1 = -1e9f; for (f32 y : g.floor) { y0 = mmin(y0, y); y1 = mmax(y1, y); a += y / (f32)g.floor.size(); } for (int k = 0; k < 8; k++) put(Vec3(c.x + (k & 1 ? ex : -ex), k & 4 ? y1 : y0, c.z + (k & 2 ? ez : -ez)), 0);
    // 會投影的東西和它的影子，從太陽看過去在同一個位置，所以只要框住東西本身。貼在地上的（地板、路面）不算
    auto see = [&](Vec3 p, f32 r) { if (fabsf(p.x - c.x) - r > ex + 16 || fabsf(p.z - c.z) - r > ez + 16) return; const int i = mclamp((int)((p.x - g.x) / g.step + 0.5f), 0, g.nx - 1), k = mclamp((int)((p.z - g.z) / g.step + 0.5f), 0, g.nz - 1); if (p.y + r > g.floor[(size_t)k * (size_t)g.nx + (size_t)i] + 0.3f) put(p, r); };
    std::vector<Box3> bb(S.models.size()); for (size_t m = 0; m < bb.size(); m++) { const LiveSrcModel& M = S.models[m]; for (auto& p : M.solid.p) bb[m].add(p); for (auto& l : M.f.leaf) bb[m].add(l.p); for (auto& s : M.f.stem) for (auto& p : s.p) bb[m].add(p); for (auto& b : M.f.blade) bb[m].add(b.p + Vec3(0, b.h, 0)); }
    for (auto& t : S.items) { const LiveSrcModel& M = S.models[t.model]; if (M.clear || !(t.mask & 2) || bb[t.model].lo.x > bb[t.model].hi.x) continue; const f32 r = len(bb[t.model].hi - bb[t.model].lo) * 0.5f * len(t.xf.col(0)); if (r < 2.5f || M.solid.idx.empty()) see(t.xf.pt(bb[t.model].center()), r); else { for (auto& p : M.solid.p) see(t.xf.pt(p), 0); for (auto& l : M.f.leaf) see(t.xf.pt(l.p), 0.1f); } }
    const f32 h0 = mmax(ex, ez) + 16, h = mmax(hi[0] - lo[0], hi[1] - lo[1]) * 0.5f + 0.4f; if (h > h0 * 0.92f) { S.sun[0] = dot(sx, c + Vec3(0, a + 2, 0)); S.sun[1] = dot(sy, c + Vec3(0, a + 2, 0)); S.sun[2] = h0; } else { S.sun[0] = (lo[0] + hi[0]) / 2; S.sun[1] = (lo[1] + hi[1]) / 2; S.sun[2] = h; }
}

void lampsLive(Film& F, LiveSrc& S) {
    std::vector<Vec3> P; std::vector<u32> I, from; worldTris(S, P, I, nullptr, &from); Bvh B; if (!I.empty()) B.build(P, I); from.push_back((u32)I.size());
    auto wideOf = [](const LiveLamp& l) { return l.cosOut <= cosf(80 * DEG); }; auto deep = [&](const LiveLamp& l, Vec3 q) { return wideOf(l) ? mmax(fabsf(q.x), mmax(fabsf(q.y), fabsf(q.z))) : dot(q, l.dir); };      // 照影子圖的算法，離燈多深
    auto part = [&](const std::vector<u32>& k) { std::vector<u32> i; for (u32 a : k) i.insert(i.end(), I.begin() + from[a], I.begin() + from[a + 1]); Bvh b; if (!i.empty()) b.build(P, i); return b; };      // 只有這幾件
    auto ballOf = [&](u32 k) { Box3 b; for (u32 i = from[k]; i < from[k + 1]; i++) b.add(P[I[i]]); return Vec4(b.center(), len(b.hi - b.lo) / 2); };
    // 三公尺外往燈看（d：從燈看出去的方向；open 記第 k 個，一共 16×16 個），燈球露出幾成。free：從球面上這一點往那邊走這麼遠，沒有東西擋住
    auto wayOf = [](int k) { return octDec(Vec2(((f32)(k & 15) + 0.5f) / 8 - 1, ((f32)(k >> 4) + 0.5f) / 8 - 1)); };
    auto shows = [&](const LiveLamp& l, Vec3 d, auto free) {
        const Vec3 to = l.at + d * 3; int n = 0; for (int i = 0; i < 96; i++) {
            const f32 y = 1 - ((f32)i + 0.5f) / 48, r = sqrtf(mmax(0.0f, 1 - y * y)), a = (f32)i * 2.39996323f; Vec3 u(r * cosf(a), y, r * sinf(a)); if (dot(u, d) < 0) u = u * -1.0f; const Vec3 s = l.at + u * (l.radius + 0.002f); n += free(s, norm(to - s), dist(to, s)); }
        return (f32)n / 96; };
    // 哪些東西是燈桿（source.h 的 LIVE_POST）：貼著燈、可是影子圖畫得到的那一段，只擋住不到 4% 的方向，而且自己照得到的那一面至少還剩一半的光。帶著好幾盞的，每一盞都要這樣才算。
    // 後面那一條是給壁燈旁邊的海報：斜斜看過去也不到 4%，可是整張蓋住燈球。擋掉的光不分遠近都算進 open，當成燈桿的話，照到海報的光就被它自己扣光了。真的桿子比燈球細，正下方還有大半的光
    // 桿子不在燈底下，是伸出一支手臂把燈掛在旁邊（《招牌》的電線桿，離燈一公尺多、比燈球粗）：它在牆上有一條清楚的影子，16×16 個方向記不下這麼細的。半公尺外有一片把燈球整個擋住的，就照常畫進影子圖
    // 旁邊還有別的燈、近到 postOf 分不出是誰帶的，從那一盞看過去也要這麼細：招牌上緣夾一盞燈，從那盞看是一條線，從前面那盞看是一整面，當成燈桿的話前面那盞就照不到招牌
    auto posts = [&]() {
        std::vector<Vec3> D(4096); for (int i = 0; i < 4096; i++) { const f32 y = 1 - ((f32)i + 0.5f) / 2048, r = sqrtf(mmax(0.0f, 1 - y * y)), a = (f32)i * 2.39996323f; D[(size_t)i] = Vec3(r * cosf(a), y, r * sinf(a)); }
        auto thin = [&](const LiveLamp& l, const Bvh& one) {
            const f32 near = lampNear(l.radius); int in = 0, hit = 0, dark = 0, at[256] = {}; auto free = [&](Vec3 s, Vec3 w, f32 far) { const Hit h = one.ray(s, w, far); return !h.ok() || deep(l, s + w * h.t - l.at) <= near; }; for (auto& d : D) { const f32 z = deep(l, d); if (z <= 0 || (!wideOf(l) && z < l.cosOut)) continue; in++; const Hit h = one.ray(l.at + d * (near / z), d, 60); if (!h.ok()) continue; dark += h.t > 0.5f && shows(l, d, free) < 0.2f; const Vec2 e = octEnc(d); hit++; at[mclamp((int)(e.y * 8 + 8), 0, 15) * 16 + mclamp((int)(e.x * 8 + 8), 0, 15)]++; }
            if (hit * 25 >= in || dark > 11) return false; f32 left = 0; for (int k = 0; k < 256; k++) if (at[k]) left += (f32)at[k] * shows(l, wayOf(k), free); return left >= (f32)hit * 0.5f; };
        std::vector<int> way(S.models.size(), 0); for (auto& l : S.more.lamps) if (l.move.empty()) {
            const f32 near = lampNear(l.radius); std::vector<u8> by(S.items.size(), 0);
            for (auto& d : D) if (const Hit h = B.ray(l.at + d * (l.radius + 0.002f), d, near * 1.8f); h.ok()) by[(size_t)(std::upper_bound(from.begin(), from.end(), B.order[h.tri] * 3) - from.begin()) - 1] = 1;
            for (u32 k = 0; k < by.size(); k++) if (by[k]) {
                const LiveSrcItem& t = S.items[k]; if (!(t.mask & 2) || S.models[t.model].f.count()) continue; int& w = way[t.model]; w = thin(l, part({k})) && w >= 0 ? 1 : -1; }
        }
        for (u32 k = 0; k < S.items.size(); k++) if (way[S.items[k].model] > 0 && from[k + 1] > from[k]) { const Vec4 b = ballOf(k); const Bvh one = part({k}); bool ok = true; for (auto& l : S.more.lamps) ok = ok && (!l.move.empty() || !postOf(b.xyz(), b.w, l.at) || thin(l, one)); if (ok) S.items[k].mask |= LIVE_POST; }
    };
    // 影子圖從燈球外一點才開始畫。更近的東西（燈罩的鐵圈、燈桿頭）和整支燈桿先在這裡算：三公尺外看過來，燈球露出幾成
    auto openOf = [&](LiveLamp& l) {
        std::vector<u32> k; for (u32 i = 0; i < S.items.size(); i++) if ((S.items[i].mask & LIVE_POST) && from[i + 1] > from[i]) { const Vec4 b = ballOf(i); if (postOf(b.xyz(), b.w, l.at)) k.push_back(i); } const Bvh own = part(k);
        const f32 near = lampNear(l.radius); std::vector<u8> o(256); f32 least = 1; for (int k = 0; k < 256; k++) {
            const f32 q = shows(l, wayOf(k), [&](Vec3 s, Vec3 w, f32 far) { const Hit h = B.ray(s, w, near * 1.8f + l.radius); return (!h.ok() || deep(l, s + w * h.t - l.at) > near) && !own.ray(s, w, far).ok(); });
            o[(size_t)k] = (u8)(q * 255 + 0.5f); least = mmin(least, q); }
        if (least < 0.97f) l.open = std::move(o);
    };
    const std::vector<LampDef> all = F.lamps; const f32 T = mmax(0.1f, F.duration);
    for (size_t i = 0; i < all.size(); i++) {                                 // 一次只留一盞：閃爍的亂數跟著原本的編號走
        for (size_t k = 0; k < F.lamps.size(); k++) { F.lamps[k] = all[k]; if (k != i) F.lamps[k].from = 1e9f, F.lamps[k].to = 1e9f; else F.lamps[k].from = -1e9f, F.lamps[k].to = 1e9f; }
        LiveLamp l; l.from = all[i].from; l.to = all[i].to; l.fps = all[i].flicker > 0 ? 30.0f : 12.0f; const int n = (int)ceilf(T * l.fps) + 1; std::vector<Lamp> q; std::vector<Lamp> v; bool ok = true; for (int k = 0; k < n && ok; k++) { const f32 t = mmin(T, (f32)k / l.fps); F.evalActors(t); F.evalLamps(t, q); ok = q.size() == 1; if (ok) v.push_back(q[0]); } if (!ok || v.empty()) continue;
        l.at = v[0].at; l.dir = norm(v[0].dir); if (!(len2(v[0].dir) > 1e-8f)) l.dir = Vec3(0, -1, 0); l.radius = v[0].radius; l.cosIn = v[0].cosIn; l.cosOut = v[0].cosOut; l.power = all[i].power; bool move = false; for (auto& a : v) move |= dist(a.at, l.at) > 0.002f || (l.cosOut > -1 && dot(norm(a.dir), l.dir) < 0.99999f);
        const f32 p0 = mmax(1e-9f, lum(l.power)); if (all[i].flicker > 0) for (auto& a : v) l.k.push_back(lum(a.power) / p0); if (move) for (auto& a : v) { const Vec3 d = len2(a.dir) > 1e-8f ? norm(a.dir) : l.dir; for (f32 x : {a.at.x, a.at.y, a.at.z, d.x, d.y, d.z}) l.move.push_back(x); } S.more.lamps.push_back(std::move(l));
    }
    F.lamps = all; F.evalActors(0); if (I.empty()) return; posts(); for (auto& l : S.more.lamps) if (l.move.empty()) openOf(l);
}
// 環境圖站在哪裡畫：站到「看得到最多亮面」的地方，一次挑一個，最多四個。不能站在牆裡、屋子裡（除非亮面就在屋子裡）
void envLive(LiveSrc& S, const std::vector<Vec3>& moving) {
    struct Pt { Vec3 p, n; f32 w; }; std::vector<Pt> v; std::vector<Vec3> P; std::vector<u32> I; worldTris(S, P, I, nullptr); Bvh B; if (!I.empty()) B.build(P, I); Rng rng(11);
    for (auto& t : S.items) {                                                 // 每樣東西挑幾十個點；大片的屋頂不能壓過桌上的玻璃球，所以面積差很多也只算差一點；粗糙的東西照出來本來就是糊的，圖站得遠一點看不出來，讓給亮滑的
        const LiveSrcModel& M = S.models[t.model]; std::vector<Pt> q; std::vector<f32> sum; f32 all = 0, area = 0; for (size_t i = 0; i < M.solid.idx.size(); i += 3) { const u32 *e = &M.solid.idx[i], s = M.solid.aux[e[0]] & 255; const f32* m = &S.mats[(M.mat + s) * 24]; if (!liveGloss(M.kinds[s], m)) continue; const Vec3 a = t.xf.pt(M.solid.p[e[0]]), b = t.xf.pt(M.solid.p[e[1]]), c = t.xf.pt(M.solid.p[e[2]]), n = cross(b - a, c - a); const f32 k = sq(mclamp(1.1f - m[3] * 2, 0.15f, 1.0f)), w = len(n) * 0.5f * k * (M.imp.empty() ? 1.0f : mmax(0.02f, M.imp[e[0]])); if (w < 1e-10f) continue; area += w / k; q.push_back({(a + b + c) / 3, norm(n) * (dot(n, t.xf.nrm(M.solid.n[e[0]])) < 0 ? -1.0f : 1.0f), w}); all += w; sum.push_back(all); }
        for (int k = 0; k < 40 && !q.empty(); k++) { Pt x = q[(size_t)(std::lower_bound(sum.begin(), sum.end(), all * rng.f() * 0.99999f) - sum.begin())]; x.w = powf(area, 0.25f) * all / area / 40; v.push_back(x); }
    }
    for (auto& m : moving) for (int k = 0; k < 6; k++) v.push_back({m, k % 2 ? Vec3(k == 1, k == 3, k == 5) : Vec3(-(f32)(k == 0), -(f32)(k == 2), -(f32)(k == 4)), 0.08f}); if (v.empty()) return; std::vector<Vec3> c; const size_t step = mmax<size_t>(1, v.size() / 160); for (size_t i = 0; i < v.size(); i += step) for (f32 r : {0.3f, 0.7f, 1.5f}) { c.push_back(v[i].p + v[i].n * r); c.push_back(v[i].p + norm(v[i].n + Vec3(0, 0.8f, 0)) * r); }
    std::vector<std::vector<f32>> gain(c.size()); parallelFor(c.size(), [&](size_t i) {
        int in = 0, hit = 0; f32 near = 9; for (int k = 0; k < 40; k++) { const f32 y = 1 - ((f32)k + 0.5f) / 20, r = sqrtf(mmax(0.0f, 1 - y * y)), a = (f32)k * 2.39996323f; const Vec3 d(r * cosf(a), y, r * sinf(a)); const Hit h = I.empty() ? Hit() : B.ray(c[i], d, 60); if (!h.ok()) continue; hit++; const Vec3* T = &B.tv[h.tri * 3]; in += dot(cross(T[1] - T[0], T[2] - T[0]), d) > 0; near = mmin(near, h.t); } if (in * 3 > hit || near < 0.12f) return;
        const f32 room = mmin(1.0f, near / 0.6f);      // 貼著牆或柱子站的圖，牆在圖上是斜斜的一片，差一格深度就差很多：從牆角旁邊擦過去的光會當成撞到牆角。離開六十公分就不會
        gain[i].assign(v.size(), 0); for (size_t q = 0; q < v.size(); q++) { const Vec3 e = c[i] - v[q].p; const f32 d = len(e), k = dot(e, v[q].n) / mmax(d, 1e-4f); if (k < 0.05f || (!I.empty() && B.ray(v[q].p + v[q].n * 0.01f, e / d, d).ok())) continue; gain[i][q] = v[q].w / (1 + sq(d / 1.5f)) * mmin(1.0f, k * 3) * room; }
    }, 4);
    std::vector<f32> have(v.size(), 0); f32 first = 0; while (S.more.env.size() < 4) { f32 best = 0; size_t at = 0; for (size_t i = 0; i < c.size(); i++) { if (gain[i].empty()) continue; f32 g = 0; for (size_t q = 0; q < v.size(); q++) g += mmax(0.0f, gain[i][q] - have[q]); if (g > best) { best = g; at = i; } } if (best <= 0 || best < first * 0.02f) break; if (first == 0) first = best; S.more.env.push_back(c[at]); for (size_t q = 0; q < v.size(); q++) have[q] = mmax(have[q], gain[at][q]); }
}

}  // namespace i2m
