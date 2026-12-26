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

// 走得到的範圍：鏡頭和路線經過的地方，外加八公尺
static void setGrids(Film& F, LiveSrc& S, const LiveGather& o) {
    Box3 b; if (o.area.z > o.area.x) { b.add(Vec3(o.area.x, 0, o.area.y)); b.add(Vec3(o.area.z, 0, o.area.w)); } else { for (f32 t = 0; t <= F.duration; t += 0.5f) b.add(F.camera(t).pos); for (auto& p : F.world.paths) for (auto& q : p.second.p) b.add(q); b.lo -= Vec3(8, 0, 8); b.hi += Vec3(8, 0, 8); }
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

bool bakeLive(Film& F, LiveSrc& S, const LiveGather& o, std::string* err) {
    setGrids(F, S, o); std::vector<BakePoint> pts; const f64 t0 = nowSec();
    // 一、固定網格的每個頂點
    for (auto& t : S.items) { const LiveSrcModel& m = S.models[t.model]; if (!m.lit) continue; t.light = (u32)pts.size(); for (size_t k = 0; k < m.solid.verts(); k++) { BakePoint b; b.p = t.xf.pt(m.solid.p[k]); b.n = t.xf.nrm(m.solid.n[k]); b.r = 0.012f; pts.push_back(b); } }
    const size_t nv = pts.size();
    // 二、空間裡的光點
    for (auto& g : S.grid) for (int k = 0; k < g.nz; k++) for (int j = 0; j < g.ny; j++) for (int i = 0; i < g.nx; i++) { const f32 h = g.up(j); BakePoint b; b.mode = 1; b.p = Vec3(g.x + (f32)i * g.step, g.floor[(size_t)k * g.nx + i] + h, g.z + (f32)k * g.step); b.r = mmin(g.step * 0.35f, h * 0.6f); pts.push_back(b); }
    // 三、只放一次的植物：每片葉子自己一個亮度（層層疊著的常春藤，相鄰兩片可以差好幾倍，光點抓不到）
    std::vector<u32> cnt(S.models.size(), 0); std::vector<const LiveSrcItem*> one(S.models.size()); for (auto& t : S.items) { cnt[t.model]++; one[t.model] = &t; } struct Own { u32 model; size_t at; }; std::vector<Own> own;
    auto two = [&](Vec3 p, Vec3 n, f32 r) { for (int s = 1; s >= -1; s -= 2) { BakePoint b; b.p = p; b.n = n * (f32)s; b.r = r; pts.push_back(b); } };
    for (u32 m = 0; m < S.models.size(); m++) if (cnt[m] == 1 && !S.models[m].f.leaf.empty()) { own.push_back({m, pts.size()}); const Mat34& x = one[m]->xf; for (auto& l : S.models[m].f.leaf) two(x.pt(l.p + rot(l.q, Vec3(0, l.L * 0.45f, 0))), norm(x.dir(rot(l.q, Vec3(0, 0, 1)))), l.L * 0.25f * len(x.col(0))); }
    // 四、校正：放很多次的東西查光點，會有系統性的偏差（光點量的是空隙裡的亮度，葉子偏偏長在暗處）。每種隨機挑幾百個，看真正照到多少
    struct Try { u32 model; int g; f32 ao; size_t at; Vec3 p, n; }; std::vector<Try> tr; Rng rng(7);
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
    Renderer R; if (!R.init(err)) return false; Stage St; if (!St.attach(R, F, err)) return false; R.resize(64, 64); Camera cam; cam.exposure = 1; R.setCamera(cam); St.frame(0); RenderOpt ro; ro.bounces = mmax(1, F.bounces - 1); std::vector<BakeLight> B; const f64 t1 = nowSec(); R.bake(pts, o.rays, B, ro); const f64 t2 = nowSec();
    for (size_t i = 0; i < nv; i++) S.vert.push_back(B[i].c[0]);
    { size_t at = nv; for (auto& g : S.grid) { const size_t N = (size_t)g.nx * g.ny * g.nz; g.sh.resize(N * 12); std::vector<u8> ok(N); for (size_t i = 0; i < N; i++) { const BakeLight& b = B[at + i]; ok[i] = b.inside < 0.3f; for (int c = 0; c < 4; c++) { g.sh[i * 12 + (size_t)c] = b.c[c].x; g.sh[i * 12 + 4 + (size_t)c] = b.c[c].y; g.sh[i * 12 + 8 + (size_t)c] = b.c[c].z; } } fillBuried(g, ok); at += N; } }
    auto lum = [](Vec3 c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; };
    for (auto& w : own) for (size_t i = 0; i < S.models[w.model].f.leaf.size(); i++) { const f32 a = lum(B[w.at + i * 2].c[0]), b = lum(B[w.at + i * 2 + 1].c[0]); S.models[w.model].f.leaf[i].lit = litCode(a > 3 * b ? a : (a + b) / 2); }      // 貼著牆的只看正面
    std::vector<f64> sum(S.models.size() * 2 * 3, 0); for (auto& t : tr) { Vec3 l[4]; S.grid[t.g].sample(t.p, l); for (int s = 0; s < 2; s++) { const BakeLight& b = B[t.at + (size_t)s]; if (b.inside > 0.3f) continue; f64* q = &sum[(t.model * 2 + (u32)t.g) * 3]; q[0] += sqrtf(lum(b.c[0])); q[1] += sqrtf(lum(liveIrr(l, s ? -t.n : t.n)) * t.ao); q[2]++; } }
    auto cal = [&](u32 m, int g) { const f64* q = &sum[(m * 2 + (u32)g) * 3]; if (q[2] < 60 || q[1] <= 0) q = &sum[(m * 2 + (u32)(1 - g)) * 3]; return q[2] < 60 || q[1] <= 0 ? 1.0f : mclamp((f32)sq(q[0] / q[1]), 0.2f, 2.5f); };
    for (auto& t : S.items) t.cal = cal(t.model, S.grid[0].has(t.xf.col(3), 0.5f) ? 0 : 1);
    if (o.verbose) { printf("烘光：%zu 個頂點、%zu 個光點、%zu 片葉子、%zu 次校正 × %d 條，準備 %.1f 秒、追光 %.1f 秒\n", nv, S.grid[0].sh.size() / 12 + S.grid[1].sh.size() / 12, own.empty() ? 0 : (tr.empty() ? pts.size() : tr[0].at) / 2 - own[0].at / 2, tr.size(), o.rays, t1 - t0, t2 - t1); for (u32 m = 0; m < S.models.size(); m++) if (!S.models[m].lit) printf("  %s %.2f/%.2f", S.models[m].name.c_str(), cal(m, 0), cal(m, 1)); printf("\n"); }
    return true;
}

}  // namespace i2m
