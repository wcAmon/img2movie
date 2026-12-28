#include "stage.h"
#include "page.h"

namespace i2m {

// ── 共用的 ──
void World::take(const Crate& c) {
    land.fence(c); if (c.has(CR_LEAFY)) { drop(leafy); fill(leafy = tex(c.leafN[0], c.leafN[1], F_R8, {.linear = true, .d = c.leafN[2]}), c.get<u8>(CR_LEAFY)); for (int i = 0; i < 3; i++) { volU[28 + i] = c.leafLo[i] - 0.5 * c.leafCell; volU[32 + i] = 1 / ((f64)c.leafCell * c.leafN[i]); } }
    if (!c.has(CR_HEAD)) return; LiveHead h; LiveExtra e; if (!unpackHead(c.get<u8>(CR_HEAD), c.count<u8>(CR_HEAD), h)) fail("場景的開頭解不開"); if (c.has(CR_EXTRA)) unpackExtra(c.get<u8>(CR_EXTRA), c.count<u8>(CR_EXTRA), e);
    auto d3 = [](Vec3 v) { return D3(six(v.x), six(v.y), six(v.z)); }; auto a3 = [](const f32* v) { return D3(six(v[0]), six(v[1]), six(v[2])); };
    land.take(c); const Land::Grid* grid = land.grid;
    sunDir = a3(c.sunDir); sunE = a3(c.sunE); skyAvg = a3(c.skyAvg); sunSize = six(h.sky.sunSize); for (int i = 0; i < 11; i++) fog[i] = six(h.fog[i]); for (int i = 0; i < 8; i++) grade[i] = six(h.grade[i]); for (int i = 0; i < 6; i++) wind[i] = six(h.wind[i]); for (int i = 0; i < 3; i++) sunBox[i] = six(h.sun[i]);
    stars = six(c.stars); disc = c.disc; castMat = h.castMat; start = d3(h.start); yaw = six(h.yaw); mats = h.mats; env.clear(); for (Vec3 p : e.env) env.push_back(d3(p)); const CastCam& f = h.first; const f64 q[4] = {six(f.q.x), six(f.q.y), six(f.q.z), six(f.q.w)}; first = turned(d3(f.p), q); first.fov = first.fov0 = six(f.fov); first.lens = six(f.lens); first.focus = six(f.focus); first.exposure = six(f.exposure);
    lamps.clear(); for (auto& l : e.lamps) { Lamp o; o.at = d3(l.at); o.dir = d3(l.dir); o.p = d3(l.power); o.r = six(l.radius); o.ci = six(l.cosIn); o.co = six(l.cosOut); o.from = six(l.from); o.to = six(l.to); o.fps = six(l.fps); for (f32 x : l.k) o.k.push_back(six(x)); for (f32 x : l.move) o.move.push_back(six(x)); o.open = l.open; lamps.push_back(std::move(o)); }
    matUp();
    for (Tex* t : {&vol[0], &vol[1], &vol[2], &volS, &floorT, &sky, &skyA}) drop(*t); for (int k = 0; k < 3; k++) fill(vol[k] = tex(c.vw, c.vh, F_RGBA16F, {.linear = true, .d = c.vz}), c.get<u8>((CrateSpan)(CR_VOL_R + k))); fill(volS = tex(c.vw, c.vh, F_RG16F, {.linear = true, .d = c.vz}), c.get<u8>(CR_VOL_S)); fill(floorT = tex(c.vw, c.vz, F_RG16F, {.linear = true}), c.get<u8>(CR_VOL_F));
    fill(sky = tex(c.skyW, c.skyH, F_RGB9E5, {.linear = true}), c.get<u8>(CR_SKY)); fill(skyA = tex(c.skyW, c.skyH, F_R8, {.linear = true}), c.get<u8>(CR_SKYA));
    { f64* v = volU; int z0 = 0; for (int k = 0; k < 2; k++) { const Land::Grid& g = grid[k]; const f64 r[12] = {g.lo[0], g.lo[1], 1 / g.step, (f64)z0, (f64)g.n[0], (f64)g.n[1], (f64)g.n[2], 0, 1 / g.up[0], 1 / log2(g.up[1]), g.up[2], 0}; for (f64 x : r) *v++ = x; z0 += g.n[2]; } const f64 r[4] = {1.0 / c.vw, 1.0 / c.vh, 1.0 / c.vz, 0}; for (f64 x : r) *v++ = x; }
    const f64 ws = 2.8; for (int i = 0; i < 2; i++) windU[i] = round0((grid[0].lo[i] + (grid[0].n[i * 2] - 1) * grid[0].step / 2) / ws) * ws - ws * LIVE_WIND / 2; windU[2] = 1 / (ws * LIVE_WIND); windU[3] = 1.0 / LIVE_WIND; for (Tex& q : windT) if (!q.id) q = tex(LIVE_WIND, LIVE_WIND, F_RG16F, {.linear = true}); blown_ = -1e30;      // 風的小貼圖：以走得到的範圍為中心
}
void World::matUp() {                                                         // 材質表：170 種一塊。著色器宣告了幾塊就要有幾塊，少一塊顯示卡就整個不畫
    const size_t per = MATS_BLOCK * 24; const u32 most = mmax(gMatBlocks, matBlocks(mats.size() / 24)); for (u32 i = 0; i < most; i++) { if (matU.size() <= i) { matU.push_back({}); matU[i].make(per * 4, matSlot(i)); } const size_t at = mmin(i * per, mats.size()), n = mmin(per, mats.size() - at); if (n) matU[i].up(&mats[at], n * 4); }
}
void World::blow(f64 t) {
    if (t == blown_) return; blown_ = t; static f32 W[LIVE_WIND * LIVE_WIND * 2]; liveWind(Vec3((f32)wind[0], 0, (f32)wind[2]), (f32)wind[3], (f32)wind[4], (f32)wind[5], Vec2((f32)windU[0], (f32)windU[1]), 2.8f, (f32)t, W); fill(windT[gust = (gust + 1) % 3], W, GL_FLOAT);
}

// ── 每一種小形狀一份索引（所有場景共用）：編號＝叢裡第幾筆 × 間隔 + 第幾個角 ──
namespace {
Shape SH[LS_COUNT]; const int TRIS[LS_COUNT] = {0, 6, 12, 32, 2, 1, 2, 7, 3, 1, 1};
void instanced() { for (int k : {8, 9}) { gl_enableVertexAttribArray(k); gl_vertexAttribDivisor(k, 1); } }
void shapes() {
    if (SH[LS_LEAF7].va) return; std::vector<u8> pin; for (u8 k = 0; k < 8; k++) for (int e : {0, 9, 10, 0, 10, 1}) pin.push_back((u8)(k + e)); for (u8 k = 0; k < 8; k++) for (int e : {0, 1, 18, 9, 26, 10}) pin.push_back((u8)(k + e));
    const std::vector<u8> quad{0, 1, 2, 0, 2, 3}, tri{0, 1, 2}; std::vector<u8> fan; for (u8 k = 1; k < 13; k++) { fan.push_back(0); fan.push_back(k); fan.push_back(k == 12 ? 1 : (u8)(k + 1)); }
    const struct { LiveShape s; int step; std::vector<u8> pat; } P[] = {{LS_LEAF7, 8, {0, 5, 1, 0, 2, 5, 1, 5, 3, 5, 2, 4, 3, 5, 6, 5, 4, 6}}, {LS_LEAF13, 16, fan}, {LS_PINNA, 64, pin}, {LS_LEAF2, 4, quad}, {LS_LEAF1, 4, tri}, {LS_STEM, 4, quad}, {LS_BLADE4, 16, {0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4, 4, 5, 7, 4, 7, 6, 6, 7, 8}}, {LS_BLADE2, 16, {0, 1, 5, 0, 5, 4, 4, 5, 8}}, {LS_BLADE1, 16, {0, 1, 8}}, {LS_FUZZ, 4, tri}};
    for (auto& p : P) { std::vector<u16> a; for (u32 i = 0; i < LIVE_PACK; i++) for (u8 c : p.pat) a.push_back((u16)(i * (u32)p.step + c)); Shape& q = SH[p.s]; q.per = (int)p.pat.size(); q.va = gl_createVertexArray(); bindArray(q.va); gl_bindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl_createBuffer()); gl_bufferData(GL_ELEMENT_ARRAY_BUFFER, a.data(), (unsigned)(a.size() * 2), GL_STATIC_DRAW); instanced(); }
    bindArray(0);
}
}  // namespace
f64 drawTris(const LiveDraw& d) { return d.shape == LS_SOLID ? (f64)d.cnt / 3 * d.count : (f64)d.per * d.count * TRIS[d.shape]; }

// ── 一份場景 ──
bool Stage::step(const Crate& c) {
    auto take = [&](auto& v, CrateSpan k) { typedef typename std::decay_t<decltype(v)>::value_type T; v.assign(c.get<T>(k), c.get<T>(k) + c.count<T>(k)); }; auto recs = [&](CrateSpan k) { return list(c.get<u8>(k), c.count<LiveRec>(k), F_RGBA32UI); };
    switch (at_++) {
        case 0: take(S.cl, CR_CL); take(S.models, CR_MODELS); take(S.items, CR_ITEMS); take(S.groups, CR_GROUPS); pots.clear(); { const std::vector<u32> of = S.potOf(); for (u32 i = 0; i < (u32)of.size(); i++) if (of[i] != ~0u) pots.push_back({i, of[i]}); } return true;
        case 1: leaf = recs(CR_LEAF); return true; case 2: stem = recs(CR_STEM); return true; case 3: blade = recs(CR_BLADE); return true; case 4: fuzz = recs(CR_FUZZ); return true;
        case 5: item = list(c.get<u8>(CR_RECS), c.count<LiveItemRec>(CR_RECS) * 4, F_RGBA32F); return true;
        case 6: { const int n = (int)c.count<Vec4>(CR_LIMB); limb = tex(n, 1, F_RGBA32F); if (n) fill(limb, c.get<u8>(CR_LIMB)); style = tex(1024, c.styleH, F_RGBA32F); if (c.styleH) fill(style, c.get<u8>(CR_STYLE)); light = list(c.get<u8>(CR_LIGHT), c.count<u32>(CR_LIGHT), F_RGB9E5); return true; }
        case 7: vb = gl_createBuffer(); bindBuffer(GL_ARRAY_BUFFER, vb); gl_bufferData(GL_ARRAY_BUFFER, c.get<u8>(CR_VTX), c.bytes[CR_VTX], GL_STATIC_DRAW); return true;
        case 8: {
            shapes(); solid.va = gl_createVertexArray(); bindArray(solid.va); bindBuffer(GL_ARRAY_BUFFER, vb); struct A { int l, n; u32 t; int norm, at, whole; }; for (const A& a : {A{0, 3, GL_UNSIGNED_SHORT, 1, 0, 0}, A{1, 1, GL_UNSIGNED_SHORT, 0, 6, 1}, A{2, 2, GL_SHORT, 1, 8, 0}, A{3, 4, GL_UNSIGNED_BYTE, 1, 12, 0}, A{4, 4, GL_UNSIGNED_BYTE, 0, 16, 1}}) { gl_enableVertexAttribArray(a.l); if (a.whole) gl_vertexAttribIPointer(a.l, a.n, a.t, 20, (unsigned)a.at); else gl_vertexAttribPointer(a.l, a.n, a.t, a.norm, 20, (unsigned)a.at); }
            lead(const_cast<u32*>(c.get<u32>(CR_IDX)), c.count<u32>(CR_IDX)); ib = gl_createBuffer(); gl_bindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib); gl_bufferData(GL_ELEMENT_ARRAY_BUFFER, c.get<u8>(CR_IDX), c.bytes[CR_IDX], GL_STATIC_DRAW); instanced(); bindArray(0); return false;
        }
    }
    return false;
}
void Stage::free() { for (Tex* t : {&leaf, &stem, &blade, &fuzz, &item, &limb, &style, &light}) drop(*t); dropBuffer(vb); dropBuffer(ib); if (solid.va) { bindArray(0); gl_deleteVertexArray(solid.va); } solid = Shape(); S = LiveScene(); for (auto& k : K) k = LiveCull(); at_ = 0; }

// ── 一個視角 ──
View::~View() { for (u32& b : buf_) dropBuffer(b); for (auto& s : SH) s.buf = ~0u; S->solid.buf = ~0u; }      // 編號會重複使用，記得的位置要忘掉
void View::cull(const Plane* pl, int np, const D3* eye, f64 ppm, const LiveQuality& q, u32 bit, f64 soft, const Occ* o, const std::vector<u32>* off) {
    static LiveView V; for (int i = 0; i < np; i++) for (int k = 0; k < 4; k++) V.pl[i][k] = (f32)pl[i].p[k]; if (eye) V.eye = eye->v3(); V.ppm = (f32)ppm; V.ortho = eye ? 0 : 1; V.bit = bit; V.np = (u32)np; V.q = q; V.q.soft = (f32)soft; if (o) o->put(V); else V.occ = 0; V.off = off ? off->data() : nullptr; V.offN = off ? (u32)off->size() : 0;
    LiveCull& C = S->K[k_]; C.run(S->S, V); draws = C.draws; n = (u32)C.inst.size(); tris = C.tris; seen = C.seen;
    cur_ = (cur_ + 1) % 3; if (!buf_[cur_]) buf_[cur_] = gl_createBuffer(); bindBuffer(GL_ARRAY_BUFFER, buf_[cur_]); const u32 bytes = n * (u32)sizeof(LiveInst); if (bytes > cap_[cur_]) { cap_[cur_] = (u32)ceil(bytes * 1.3); gl_bufferData(GL_ARRAY_BUFFER, nullptr, cap_[cur_], GL_DYNAMIC_DRAW); } if (bytes) gl_bufferSubData(GL_ARRAY_BUFFER, 0, C.inst.data(), bytes);
}
std::vector<f64> View::split(f64 most) {
    std::vector<LiveDraw> o; std::vector<f64> t; for (const LiveDraw& d : draws) { const f64 one = d.shape == LS_SOLID ? (f64)d.cnt / 3 : (f64)d.per * TRIS[d.shape]; const u32 m = (u32)mmax(1.0, floor(most / one)); for (u32 a = 0; a < d.count; a += m) { LiveDraw e = d; e.first += a; e.count = mmin(m, d.count - a); o.push_back(e); t.push_back(one * e.count); } } draws = std::move(o); return t;
}
void View::draw(const Kit& kit, size_t from, size_t end) {
    Prog* last = nullptr; const f64* w = W->windU; bind(tItem, S->item); bind(tLimb, S->limb); bind(tWind, W->windT[W->gust]); bind(tStyle, S->style); bind(tLeafy, W->leafy); const u32 buf = buf_[cur_];
    static const u8 REC[LS_COUNT] = {4, 0, 0, 0, 0, 0, 1, 2, 2, 2, 3}; const Tex* rec[5] = {&S->leaf, &S->stem, &S->blade, &S->fuzz, &S->light};      // tRec 和 tLight 同一格
    for (size_t i = from; i < mmin(draws.size(), end); i++) {
        const LiveDraw& d = draws[i]; Prog* p = d.shape == LS_SOLID ? kit.solid[d.matKind & 31] : kit.plant[d.shape]; if (!p) continue; Shape& q = d.shape == LS_SOLID ? S->solid : SH[d.shape]; if (kit.push) state(ST_DEPTH | ST_WRITE | (d.shape == LS_SOLID ? ST_OFFSET : 0)); if (p != last) { p->use().set(uWind, w[0], w[1], w[2], w[3]); last = p; } bind(tRec, *rec[REC[d.shape]]);
        bindArray(q.va); const u32 at = d.first * (u32)sizeof(LiveInst); if (q.buf != buf || q.at != at) { q.buf = buf; q.at = at; bindBuffer(GL_ARRAY_BUFFER, buf); gl_vertexAttribIPointer(8, 4, GL_UNSIGNED_INT, 32, at); gl_vertexAttribPointer(9, 4, GL_FLOAT, 0, 32, at + 16); }
        if (d.shape == LS_SOLID) gl_drawElementsInstanced(GL_TRIANGLES, (int)d.cnt, GL_UNSIGNED_INT, d.idx * 4, (int)d.count); else gl_drawElementsInstanced(GL_TRIANGLES, (int)d.per * q.per, GL_UNSIGNED_SHORT, 0, (int)d.count); gCalls++;
    }
}

}  // namespace i2m
