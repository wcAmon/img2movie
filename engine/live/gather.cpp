#include "gather.h"

#include "../gfx/render.h"
#include "foliage.h"
#include "live.h"
#include "reduce.h"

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
    S.models.resize(L.size()); std::vector<u32> cnt(L.size(), 0); for (auto& i : F.items) cnt[id[i.model]]++;
    parallelFor(L.size(), [&](size_t n) {
        const Model& M = *L[n]; LiveSrcModel& m = S.models[n]; m.name = nm.count(L[n]) ? nm[L[n]].first : strf("#%zu", n); m.f = findFoliage(M); m.limbs.push_back(Vec4()); for (auto& p : M.parts) m.limbs.push_back(Vec4(p.pivot, p.wind)); for (auto& q : M.mats) m.kinds.push_back(q.kind);
        for (size_t k = 0; k < m.f.rest.size(); k++) if (!m.f.rest[k].idx.empty()) { Mesh r = std::move(m.f.rest[k]); if (r.uv.size() != r.p.size()) r.uv.resize(r.p.size()); for (auto& u : r.uv) u.x = (f32)k; if (m.solid.idx.empty()) m.solid = std::move(r); else m.solid.append(r); }
        m.f.rest.clear(); if (!m.solid.idx.empty() && m.f.count() == 0 && M.parts.empty()) lookReduce(m.solid, o.rate); m.lit = m.f.count() == 0 && !m.solid.idx.empty() && cnt[n] <= 8;
    });
    for (size_t n = 0; n < L.size(); n++) { LiveSrcModel& m = S.models[n]; m.mat = (u32)S.mats.size() / 24; for (auto& q : L[n]->mats) { f32 b[24] = {}; memcpy(b, &q, 80); b[20] = (f32)q.kind; b[21] = (f32)q.flags; S.mats.insert(S.mats.end(), b, b + 24); } if (m.f.count() == 0 && !m.solid.idx.empty() && L[n]->parts.empty() && nm.count(L[n])) nm[L[n]].second->mesh = m.solid; }
    for (auto& i : F.items) { LiveSrcItem t; t.xf = i.xf; t.model = id[i.model]; t.seed = i.seed & 0xffff; t.tint = i.tint; t.wind = i.wind; t.mask = i.mask; S.items.push_back(t); }
}

// 走得到的範圍：影片檔有寫就照寫的；沒有就是鏡頭和路線經過的地方，外加六公尺
static Box3 areaOf(Film& F) {
    Box3 b; const Vec4 a = F.explore; if (a.z > a.x && a.w > a.y) { b.add(Vec3(a.x, 0, a.y)); b.add(Vec3(a.z, 0, a.w)); return b; }
    for (f32 t = 0; t <= F.duration; t += 0.5f) b.add(F.camera(t).pos); for (auto& p : F.world.paths) for (auto& q : p.second.p) b.add(q); b.lo -= Vec3(6, 0, 6); b.hi += Vec3(6, 0, 6); return b;
}
// 全部的石頭、地面、樹幹（世界座標）：走路會撞到的、會擋住視線的
static void worldTris(const LiveSrc& S, std::vector<Vec3>& p, std::vector<u32>& idx, const Box3* only) {
    for (auto& t : S.items) {
        const LiveSrcModel& M = S.models[t.model]; auto keep = [&](const Box3& b) { return !only || (b.hi.x > only->lo.x && b.lo.x < only->hi.x && b.hi.z > only->lo.z && b.lo.z < only->hi.z); };
        if (!M.solid.idx.empty() && (M.f.count() == 0 || M.solid.tris() > 60)) { Box3 b; for (auto& v : M.solid.p) b.add(t.xf.pt(v)); if (keep(b)) { const u32 o = (u32)p.size(); for (auto& v : M.solid.p) p.push_back(t.xf.pt(v)); for (u32 i : M.solid.idx) idx.push_back(o + i); } }
        const f32 k = len(t.xf.col(0)); for (auto& s : M.f.stem) for (size_t i = 0; i + 1 < s.p.size(); i++) { const f32 r = mmax(s.r[i], s.r[i + 1]) * k; if (r < 0.03f) continue; const Vec3 a = t.xf.pt(s.p[i]), c = t.xf.pt(s.p[i + 1]); Box3 b; b.add(a); b.add(c); if (!keep(b)) continue; const Vec3 d = norm(c - a), x = norm(cross(d, fabsf(d.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0))), y = cross(d, x); const u32 o = (u32)p.size(); for (int e = 0; e < 6; e++) { const Vec3 w = (x * cosf((f32)e * TAU / 6) + y * sinf((f32)e * TAU / 6)) * r; p.push_back(a + w); p.push_back(c + w); } for (u32 e = 0; e < 6; e++) { const u32 u = o + e * 2, v = o + (e + 1) % 6 * 2; for (u32 q : {u, v, v + 1, u, v + 1, u + 1}) idx.push_back(q); } }
    }
}
WalkMap walkLive(Film& F, const LiveSrc& S) {
    Box3 b = areaOf(F); std::vector<Vec3> p; std::vector<u32> idx; worldTris(S, p, idx, &b); if (idx.empty()) return WalkMap(); b.lo.y = 1e9f; b.hi.y = -1e9f; for (auto& q : p) { b.lo.y = mmin(b.lo.y, q.y); b.hi.y = mmax(b.hi.y, q.y); } b.lo.y -= 0.1f; b.hi.y += 0.1f; Bvh B; B.build(p, idx);
    std::vector<Vec3> from; for (f32 t = 0; t <= F.duration; t += 0.5f) from.push_back(F.camera(t).pos); for (auto& q : F.world.paths) for (auto& v : q.second.p) from.push_back(Vec3(v.x, F.world.floor(v.x, v.z, 1.0f) + 0.2f, v.z)); return walkMap(B, b, from);
}
// 每個頂點從「眼睛可能在的地方」看得到嗎、最近多近：畫面上越大的越重要。看不到的（牆的背面、地底下）只留個大概——自由飛的時候還是看得到，不能沒有
void focusLive(Film& F, LiveSrc& S, const WalkMap& W, const LiveGather& o) {
    std::vector<Vec3> eye; for (f32 t = 0; t <= F.duration; t += 0.25f) eye.push_back(F.camera(t).pos); { const int q = mmax(1, (int)(0.9f / W.step)); u32 h = 0; for (int k = 0; k < W.nz; k += q) for (int i = 0; i < W.nx; i += q) { const size_t a = (size_t)k * (size_t)W.nx + (size_t)i; for (u32 e = W.at[a]; e < W.at[a + 1]; e++) eye.push_back(Vec3(W.x + (f32)i * W.step, W.h[e] + (h++ & 1 ? 1.65f : 1.0f), W.z + (f32)k * W.step)); } }
    std::vector<Vec3> p; std::vector<u32> idx; worldTris(S, p, idx, nullptr); Bvh B; B.build(p, idx); std::vector<std::vector<const LiveSrcItem*>> of(S.models.size()); for (auto& t : S.items) of[t.model].push_back(&t); size_t t0 = 0, t1 = 0, t2 = 0, under = 0, holes = 0; const f64 c0 = nowSec();
    std::map<std::string, Model*> byName; for (auto& q : F.models) byName[q.first] = q.second.get();
    for (size_t m = 0; m < S.models.size(); m++) {
        LiveSrcModel& M = S.models[m]; if (!M.lit || M.limbs.size() > 1) continue; Mesh& A = M.solid; const size_t n = A.verts(); std::vector<f32> imp(n, 0); std::vector<u8> sunk(n, 1); t0 += A.tris();
        parallelFor((n + 255) / 256, [&](size_t bl) { std::vector<std::pair<f32, u32>> c; for (size_t v = bl * 256; v < mmin(n, bl * 256 + 256); v++) for (auto* t : of[m]) {
            const Vec3 q = t->xf.pt(A.p[v]), g = norm(t->xf.nrm(A.n[v])); { const Hit h = B.ray(q + Vec3(0, 0.004f, 0), Vec3(0, 1, 0), 3.0f); if (!h.ok() || B.triN(h.tri).y < 0.1f) sunk[v] = 0; } c.clear(); for (u32 e = 0; e < (u32)eye.size(); e++) { const Vec3 d = eye[e] - q; const f32 l = len2(d), f = dot(d, g); if (f < -0.12f * sqrtf(l)) continue; c.push_back({l, e}); } const size_t K = mmin<size_t>(c.size(), 40); std::partial_sort(c.begin(), c.begin() + (std::ptrdiff_t)K, c.end());
            f32 best = 0; for (size_t i = 0; i < 28 && !c.empty(); i++) { const auto& s = i < 10 ? c[mmin(i * 4, c.size() - 1)] : c[hash3((u32)v, (u32)i, 3) % c.size()]; const f32 l = sqrtf(s.first), w = mclamp(sq(4 / mmax(l, 0.5f)), 0.012f, 1.0f); if (w <= best) continue; const Vec3 d = (eye[s.second] - q) / mmax(l, 1e-3f); if (!B.ray(q + g * 0.02f + d * 0.01f, d, l - 0.05f).ok()) best = w; } imp[v] = mmax(imp[v], best);
        } });
        for (int it = 0; it < 2; it++) { std::vector<f32> x = imp; for (size_t i = 0; i < A.idx.size(); i += 3) { const f32 w = mmax(imp[A.idx[i]], mmax(imp[A.idx[i + 1]], imp[A.idx[i + 2]])); for (int e = 0; e < 3; e++) x[A.idx[i + (size_t)e]] = mmax(x[A.idx[i + (size_t)e]], w * 0.8f); } imp.swap(x); }      // 看得到的旁邊也要留好
        // 往上看到別的東西的背面＝埋在土裡、石頭底下：從哪裡都看不到。貼著露出來的那一圈還是要準（土和石頭的交界線由它決定）
        { std::vector<u8> by(n, 0); for (size_t i = 0; i < A.idx.size(); i += 3) { bool up = false; for (int e = 0; e < 3; e++) up |= !sunk[A.idx[i + (size_t)e]]; if (up) for (int e = 0; e < 3; e++) by[A.idx[i + (size_t)e]] = 1; } for (size_t v = 0; v < n; v++) { imp[v] = mmax(imp[v], 0.01f); if (sunk[v]) { under++; imp[v] = by[v] ? imp[v] * 0.5f : 0.005f; } } }
        holes += closeHoles(A, sunk, imp); Mesh r = A; lookReduce(r, o.rate, imp, 1, sunk); M.rough = r; { std::vector<f32> i2(r.verts(), 1); std::vector<u8> h2(r.verts(), 0); Bvh Q; Q.build(A.p, A.idx); for (size_t v = 0; v < i2.size(); v++) { Vec3 a, b; u32 tri = 0; if (Q.closest(r.p[v], 1.0f, &a, &b, &tri) < 1.0f) { const u32* t = &A.idx[Q.order[tri] * 3]; i2[v] = mmax(imp[t[0]], mmax(imp[t[1]], imp[t[2]])); h2[v] = sunk[t[0]] && sunk[t[1]] && sunk[t[2]]; } } lookReduce(M.rough, o.rough, i2, o.paint, h2); } M.solid = std::move(r); t1 += M.solid.tris(); t2 += M.rough.tris(); if (byName.count(M.name)) byName[M.name]->mesh = M.solid;
    }
    if (o.verbose) printf("看得到多少：%zu 個眼睛的位置，%zu → %zu 個三角形，粗的 %zu 個；埋著的頂點 %zu、補了 %zu 個洞（%.1f 秒）\n", eye.size(), t0, t1, t2, under, holes, nowSec() - c0);
}

static void setGrids(Film& F, LiveSrc& S) {
    const Box3 b = areaOf(F);
    Box3 w; for (auto& i : S.items) w.add(i.xf.col(3)); const Vec3 c = b.center(); w.lo = vmax(w.lo, c - Vec3(48)); w.hi = vmin(w.hi, c + Vec3(48));
    auto fit = [&](LiveGrid& g, const Box3& q, f32 least, int most) { const Vec3 e = q.hi - q.lo; g.step = mmax(least, mmax(e.x, e.z) / (f32)(most - 1)); g.nx = mmax(2, (int)ceilf(e.x / g.step) + 1); g.nz = mmax(2, (int)ceilf(e.z / g.step) + 1); const Vec3 m = q.center(); g.x = m.x - (f32)(g.nx - 1) * g.step / 2; g.z = m.z - (f32)(g.nz - 1) * g.step / 2; };
    LiveGrid &g = S.grid[0], &h = S.grid[1]; fit(g, b, 0.5f, 64); g.ny = 9; g.a = 0.16f; g.b = 1.62f; g.c = 0.06f; fit(h, w, 2.0f, 48); h.ny = 7; h.a = 1; h.b = 1.6f; h.c = 0.25f;
    for (LiveGrid* q : {&g, &h}) for (int k = 0; k < q->nz; k++) for (int i = 0; i < q->nx; i++) q->floor.push_back(F.world.floor(q->x + (f32)i * q->step, q->z + (f32)k * q->step, 1.0f));
}
// 埋在牆裡的光點沒有意義：拿旁邊好的補，內插時才不會把牆裡的黑帶出來
static void fillBuried(LiveGrid& g, std::vector<u8> ok) {
    for (int pass = 0; pass < 6; pass++) {
        std::vector<u8> n2 = ok; std::vector<f32> s2 = g.sh; bool any = false;
        for (int k = 0; k < g.nz; k++) for (int j = 0; j < g.ny; j++) for (int i = 0; i < g.nx; i++) {
            const size_t a = g.id(i, j, k); if (ok[a]) continue; f32 s[12] = {}, w = 0;
            for (int q = 0; q < 27; q++) { const int x = i + q % 3 - 1, y = j + (q / 3) % 3 - 1, z = k + q / 9 - 1; if (x < 0 || y < 0 || z < 0 || x >= g.nx || y >= g.ny || z >= g.nz) continue; const size_t e = g.id(x, y, z); if (!ok[e]) continue; w++; for (int c = 0; c < 12; c++) s[c] += g.sh[e * 12 + (size_t)c]; }
            if (w > 0) { n2[a] = 1; any = true; for (int c = 0; c < 12; c++) s2[a * 12 + (size_t)c] = s[c] / w; }
        }
        ok = std::move(n2); g.sh = std::move(s2); if (!any) break;
    }
}

// 只放一次的藤蔓：每片葉子有自己的亮度。一片量幾個地方（第一個朝背面，其餘朝正面）；看得到的多半是沒被蓋住的部分，所以越亮的點算得越重
static const int OWN = 5; static const f32 OWN_AT[OWN][2] = {{0, 0.45f}, {0, 0.25f}, {-0.25f, 0.5f}, {0.25f, 0.5f}, {0, 0.78f}};
static f32 lum(Vec3 c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }
static f32 leafLit(const BakeLight* b) { f32 s = 0, w = 1e-9f; for (int k = 1; k < OWN; k++) { const f32 e = lum(b[k].c[0]); s += e * e; w += e; } return s / w; }
// 固定網格的一個角也不只量一點：角的光會一路漸層到隔壁的角，所以量的是「這個角管的那一片」，越靠近算得越重；葉縫裡露出來的牆同樣是越亮的點越看得到
static const int VERT = 6;
bool bakeLive(Film& F, LiveSrc& S, const LiveGather& o, std::string* err) {
    setGrids(F, S); std::vector<BakePoint> pts, vp; std::vector<f32> vw; Rng rng(7); const f64 t0 = nowSec();
    // 一、固定網格的每個頂點
    size_t nv = 0; for (auto& t : S.items) { const LiveSrcModel& m = S.models[t.model]; if (!m.lit) continue; t.light = (u32)nv; const Mesh& M = m.solid; nv += M.verts();
        std::vector<u32> at(M.verts() + 1, 0), of(M.idx.size()); for (u32 i : M.idx) at[i + 1]++; for (size_t i = 0; i < M.verts(); i++) at[i + 1] += at[i]; { std::vector<u32> c(at.begin(), at.end() - 1); for (u32 i = 0; i < M.idx.size(); i++) of[c[M.idx[i]]++] = i; }
        for (size_t k = 0; k < M.verts(); k++) for (int q = 0; q < VERT; q++) {
            Vec3 p = M.p[k], n = M.n[k]; f32 w = 1; const u32 deg = at[k + 1] - at[k];
            if (q && deg) { const u32 e = of[at[k] + mmin(deg - 1, (u32)((f32)deg * ((f32)(q - 1) + rng.f()) / (f32)(VERT - 1)))], T = e / 3 * 3, j = e % 3, a = M.idx[T + (j + 1) % 3], c = M.idx[T + (j + 2) % 3]; const f32 r = sqrtf(rng.f()), s = rng.f(), l1 = r * (1 - s), l2 = r * s; w = 1 - r; p = p * w + M.p[a] * l1 + M.p[c] * l2; n = norm(n * w + M.n[a] * l1 + M.n[c] * l2); w = mmax(w, 0.02f); }
            BakePoint b; b.p = t.xf.pt(p); b.n = t.xf.nrm(n); b.r = 0.012f; vp.push_back(b); vw.push_back(w);
        } }
    // 二、空間裡的光點
    for (auto& g : S.grid) for (int k = 0; k < g.nz; k++) for (int j = 0; j < g.ny; j++) for (int i = 0; i < g.nx; i++) { const f32 h = g.up(j); BakePoint b; b.mode = 1; b.p = Vec3(g.x + (f32)i * g.step, g.floor[(size_t)k * g.nx + i] + h, g.z + (f32)k * g.step); b.r = mmin(g.step * 0.35f, h * 0.6f); pts.push_back(b); }
    // 三、只放一次的植物：每片葉子自己一個亮度（層層疊著的常春藤，相鄰兩片可以差好幾倍，光點抓不到）
    std::vector<u32> cnt(S.models.size(), 0); std::vector<const LiveSrcItem*> one(S.models.size()); for (auto& t : S.items) { cnt[t.model]++; one[t.model] = &t; } struct Own { u32 model; size_t at; }; std::vector<Own> own;
    auto two = [&](Vec3 p, Vec3 n, f32 r) { for (int s = 1; s >= -1; s -= 2) { BakePoint b; b.p = p; b.n = n * (f32)s; b.r = r; pts.push_back(b); } };
    for (u32 m = 0; m < S.models.size(); m++) if (cnt[m] == 1 && !S.models[m].f.leaf.empty()) { own.push_back({m, pts.size()}); const Mat34& x = one[m]->xf; for (auto& l : S.models[m].f.leaf) { const Vec3 n = norm(x.dir(rot(l.q, Vec3(0, 0, 1)))); const f32 r = l.L * 0.15f * len(x.col(0)); for (int k = 0; k < OWN; k++) { BakePoint b; b.p = x.pt(l.p + rot(l.q, Vec3(OWN_AT[k][0] * l.W, OWN_AT[k][1] * l.L, 0))); b.n = k ? n : -n; b.r = r; pts.push_back(b); } } }
    // 四、校正：放很多次的東西查光點，會有系統性的偏差（光點量的是空隙裡的亮度，葉子偏偏長在暗處）。每種隨機挑幾百個，看真正照到多少
    struct Try { u32 model; int g; f32 ao; size_t at; Vec3 p, n; }; std::vector<Try> tr;
    { std::vector<std::vector<u32>> at[2]; for (auto& a : at) a.resize(S.models.size()); for (u32 i = 0; i < S.items.size(); i++) at[S.grid[0].has(S.items[i].xf.col(3), 0.5f) ? 0 : 1][S.items[i].model].push_back(i);
      for (u32 m = 0; m < S.models.size(); m++) {
          const LiveSrcModel& M = S.models[m]; if (M.lit || (at[0][m].empty() && at[1][m].empty())) continue; const Foliage& f = M.f; Box3 bb; for (auto& l : f.leaf) bb.add(l.p); const bool leaf = !f.leaf.empty() && cnt[m] > 1; const LeafShade sh(leaf ? f.leaf : std::vector<LeafRec>(), bb);
          for (int g = 0; g < 2; g++) for (int q = 0; q < 360 && !at[g][m].empty(); q++) {
              const Mat34& x = S.items[at[g][m][rng.next() % at[g][m].size()]].xf; Vec3 p, n; f32 ao = 1, r = 0.004f;
              if (leaf) { const LeafRec& l = f.leaf[rng.next() % f.leaf.size()]; p = l.p + rot(l.q, Vec3(0, l.L * 0.45f, 0)); n = rot(l.q, Vec3(0, 0, 1)); ao = mclamp(floorf(sh.get(p) * 15.5f + 0.5f), 0.0f, 31.0f) / 15.5f; r = l.L * 0.25f; }
              else if (!f.blade.empty()) { const BladeRec& b = f.blade[rng.next() % f.blade.size()]; const f32 h = b.h * rng.range(0.2f, 0.85f), e = b.e0 + b.bend * 0.4f; const Vec3 d(cosf(b.yaw), 0, sinf(b.yaw)); p = b.p + (Vec3(0, cosf(e), 0) + d * sinf(e)) * h; n = d * cosf(e) - Vec3(0, sinf(e), 0); ao = liveGrassAO(x.pt(p).y - x.col(3).y); }
              else if (!f.fuzz.empty()) { const FuzzRec& z = f.fuzz[rng.next() % f.fuzz.size()]; p = z.p + z.d * 0.6f; n = z.n; }
              else if (!M.solid.idx.empty()) { const size_t v = rng.next() % M.solid.verts(); p = M.solid.p[v]; n = M.solid.n[v]; }
              else break;
              p = x.pt(p); n = norm(x.dir(n)); tr.push_back({m, g, ao, pts.size(), p, n}); two(p, n, r);
          }
      } }
    Renderer R; if (!R.init(err)) return false; Stage St; if (!St.attach(R, F, err)) return false; R.resize(64, 64); Camera cam; cam.exposure = 1; R.setCamera(cam); St.frame(0); RenderOpt ro; ro.bounces = mmax(1, F.bounces - 1); std::vector<BakeLight> B; const f64 t1 = nowSec(); std::vector<BakeLight> C; R.bake(vp, mmax(32, o.rays / 3), C, ro); R.bake(pts, o.rays, B, ro); const f64 t2 = nowSec();
    for (size_t i = 0; i < nv; i++) { Vec3 s; f32 w = 0; for (size_t q = 0; q < (size_t)VERT; q++) { const BakeLight& b = C[i * VERT + q]; const f32 k = vw[i * VERT + q] * mmax(0.0f, 1 - b.inside * 2) * (lum(b.c[0]) + 1e-4f); s += b.c[0] * k; w += k; } S.vert.push_back(w > 0 ? s / w : C[i * VERT].c[0]); }
    { size_t at = 0; for (auto& g : S.grid) { const size_t N = (size_t)g.nx * g.ny * g.nz; g.sh.resize(N * 12); std::vector<u8> ok(N); for (size_t i = 0; i < N; i++) { const BakeLight& b = B[at + i]; ok[i] = b.inside < 0.3f; for (int c = 0; c < 4; c++) { g.sh[i * 12 + (size_t)c] = b.c[c].x; g.sh[i * 12 + 4 + (size_t)c] = b.c[c].y; g.sh[i * 12 + 8 + (size_t)c] = b.c[c].z; } } fillBuried(g, ok); at += N; } }
    for (auto& w : own) for (size_t i = 0; i < S.models[w.model].f.leaf.size(); i++) { S.models[w.model].f.leaf[i].lit = litCode(leafLit(&B[w.at + i * OWN])); }      // 每片記正面；背面用整株的比例
    for (auto& w : own) { f64 a = 0, b = 0; for (size_t i = 0; i < S.models[w.model].f.leaf.size(); i++) { a += leafLit(&B[w.at + i * OWN]); b += lum(B[w.at + i * OWN].c[0]); } S.models[w.model].back = mclamp((f32)(b / mmax(1e-9, a)), 0.05f, 1.5f);
    }
    std::vector<f64> sum(S.models.size() * 2 * 3, 0); for (auto& t : tr) { Vec3 l[4]; S.grid[t.g].sample(t.p, l); for (int s = 0; s < 2; s++) { const BakeLight& b = B[t.at + (size_t)s]; if (b.inside > 0.3f) continue; f64* q = &sum[(t.model * 2 + (u32)t.g) * 3]; q[0] += sqrtf(lum(b.c[0])); q[1] += sqrtf(lum(liveIrr(l, s ? -t.n : t.n)) * t.ao); q[2]++; } }
    auto cal = [&](u32 m, int g) { const f64* q = &sum[(m * 2 + (u32)g) * 3]; if (q[2] < 60 || q[1] <= 0) q = &sum[(m * 2 + (u32)(1 - g)) * 3]; return q[2] < 60 || q[1] <= 0 ? 1.0f : mclamp((f32)sq(q[0] / q[1]), 0.2f, 2.5f); };
    for (auto& t : S.items) t.cal = cal(t.model, S.grid[0].has(t.xf.col(3), 0.5f) ? 0 : 1);
    if (o.verbose) { printf("烘光：%zu 個頂點、%zu 個光點、%zu 片葉子、%zu 次校正 × %d 條，準備 %.1f 秒、追光 %.1f 秒\n", nv, S.grid[0].sh.size() / 12 + S.grid[1].sh.size() / 12, own.empty() ? 0 : ((tr.empty() ? pts.size() : tr[0].at) - own[0].at) / OWN, tr.size(), o.rays, t1 - t0, t2 - t1); for (u32 m = 0; m < S.models.size(); m++) if (!S.models[m].lit) printf("  %s %.2f/%.2f", S.models[m].name.c_str(), cal(m, 0), cal(m, 1)); printf("\n"); }
    return true;
}

}  // namespace i2m
