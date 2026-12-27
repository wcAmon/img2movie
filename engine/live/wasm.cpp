// 瀏覽器（WASM）的入口。記憶體由這裡配，網頁把資料寫進來、把指標讀出去
#ifdef __wasm__
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include "bundle.h"
#define EX(n) extern "C" __attribute__((export_name(#n), used))
using namespace i2m;

namespace i2m { void parallelFor(size_t n, const std::function<void(size_t)>& f, size_t) { for (size_t i = 0; i < n; i++) f(i); } }      // 瀏覽器版只有一條執行緒
namespace i2m { std::string strf(const char* f, ...) { va_list a, b; va_start(a, f); va_copy(b, a); const int n = vsnprintf(nullptr, 0, f, a); va_end(a); std::string s((size_t)(n < 0 ? 0 : n), 0); vsnprintf(&s[0], s.size() + 1, f, b); va_end(b); return s; } }

// 兩份場景輪流放：畫面上用著一份的時候，另一份（比較細的）可以先準備好，再一次換過去
static struct Slot { LiveScene S; LiveCull K[2]; } Z[2]; static LiveView V; static f32 W[LIVE_WIND * LIVE_WIND * 2];
template <class T> static void take(std::vector<T>& v, const void* p, u32 n) { v.assign((const T*)p, (const T*)p + n / sizeof(T)); }
EX(alloc) void* a_(u32 n) { return malloc(n); }
EX(release) void r_(void* p) { free(p); }
EX(load) void l_(u32 s, u32 what, const void* p, u32 n) { LiveScene& S = Z[s & 1].S; if (what == 0) take(S.cl, p, n); else if (what == 1) take(S.models, p, n); else if (what == 2) take(S.items, p, n); else if (what == 3) take(S.groups, p, n); }
EX(unload) void ul_(u32 s) { Z[s & 1] = Slot(); }
EX(view) void* v_() { return &V; }
EX(depth) void z_(u32 s, u32 k, const u8* p, u32 w, u32 h, f32 zn, f32 zf) { Z[s & 1].K[k & 1].depth(p, w, h, zn, zf); }
EX(cull) u32 c_(u32 s, u32 k) { LiveCull& K = Z[s & 1].K[k & 1]; K.run(Z[s & 1].S, V); return (u32)K.draws.size(); }
EX(draws) const void* d_(u32 s, u32 k) { return Z[s & 1].K[k & 1].draws.data(); }
EX(insts) const void* i_(u32 s, u32 k) { return Z[s & 1].K[k & 1].inst.data(); }
EX(ninst) u32 n_(u32 s, u32 k) { return (u32)Z[s & 1].K[k & 1].inst.size(); }
EX(tris) f64 t_(u32 s, u32 k) { return Z[s & 1].K[k & 1].tris; }
EX(seen) u32 s_(u32 s, u32 k) { return Z[s & 1].K[k & 1].seen; }
EX(wind) const f32* w_(f32 dx, f32 dz, f32 st, f32 gu, f32 sp, f32 lx, f32 lz, f32 step, f32 t) { liveWind(Vec3(dx, 0, dz), st, gu, sp, Vec2(lx, lz), step, t, W); return W; }

// ── 收一包一包的資料 → 排好的清單（背景執行緒裡的那一份 WASM 跑這一段）──
static LiveLoad L; static LiveScene O; static SkyMap Sky; static std::vector<LiveItemRec> Rec; static std::vector<u32> Px, Lt; static std::vector<u8> Pa; static std::vector<f32> Vol, Flo, Haz; static std::string Js; struct Span { const void* p; u32 n; };
EX(pk_take) u32 pt_(u32 kind, u32 index, const void* p, u32 n) { return L.take(kind, index, p, n); }
EX(pk_build) void pb_() {
    L.build(O); Rec = O.itemRecs(); Lt.clear(); for (auto& q : L.src.vert) Lt.push_back(rgb9e5(q)); Vol.clear(); Flo.clear(); Haz.clear(); for (auto& g : L.src.grid) { Vol.insert(Vol.end(), g.sh.begin(), g.sh.end()); Flo.insert(Flo.end(), g.floor.begin(), g.floor.end()); Haz.insert(Haz.end(), g.sky.begin(), g.sky.end()); }
    if (Px.empty()) { bakeSky(L.head.sky, Sky); for (auto& p : Sky.px) { Px.push_back(rgb9e5(p.xyz())); Pa.push_back((u8)(msat(p.w) * 255 + 0.5f)); } } Js = L.json(Sky);
}
static Span span(u32 k) {                                                     // 次序和 web/live/load.mjs 的 KEYS 一樣
    auto of = [](const auto& v) { return Span{v.data(), (u32)(v.size() * sizeof(v[0]))}; };
    switch (k) { case 0: return of(O.leaf); case 1: return of(O.stem); case 2: return of(O.blade); case 3: return of(O.fuzz); case 4: return of(O.vtx); case 5: return of(O.idx); case 6: return of(O.cl); case 7: return of(O.models); case 8: return of(O.items); case 9: return of(O.groups); case 10: return of(O.limb); case 11: return of(O.style); case 12: return of(Rec); case 13: return of(Lt); case 14: return of(Vol); case 15: return of(Flo); case 16: return of(L.head.mats); case 17: return of(Px); case 18: return of(Js); case 19: return of(Pa); case 20: return of(Haz); }
    return {nullptr, 0};
}
EX(pk_array) const void* pa_(u32 k) { return span(k).p; }
EX(pk_size) u32 ps_(u32 k) { return span(k).n; }

// ── 走路 ──
static WalkMap Wk; static Vec3 Wp;
EX(walk_load) u32 wl_(const void* p, u32 n) { return unpackWalk(p, n, Wk); }
EX(walk_move) const f32* wm_(f32 x, f32 y, f32 z, f32 dx, f32 dz) { Wp = Wk.move(Vec3(x, y, z), dx, dz); return &Wp.x; }
EX(walk_free) f32 wf_(f32 x0, f32 y0, f32 z0, f32 x1, f32 z1) { f32 y = y0; if (Wk.empty() || !Wk.floor(Vec3(x0, y0, z0), 0.6f, 0.9f, &y)) return 1; const f32 dx = x1 - x0, dz = z1 - z0; const int n = mclamp((int)ceilf(sqrtf(dx * dx + dz * dz) / 0.1f), 1, 400); for (int i = 1; i <= n; i++) { const f32 t = (f32)i / (f32)n; if (!Wk.floor(Vec3(x0 + dx * t, y, z0 + dz * t), 0.6f, 0.9f, &y)) return (f32)(i - 1) / (f32)n; } return 1; }      // 從這裡直直往那裡，走到幾成會被擋住（繞著人看的鏡頭不穿牆）
EX(walk_near) const f32* wn_(f32 x, f32 y, f32 z) { Wp = Wk.near(Vec3(x, y, z)); return &Wp.x; }

// ── 會動的東西 ──
static LiveCast C; static CastFrame Fr; struct CastVtx { Vec3 p; i16 n[2]; u32 c, aux; Vec2 uv; u16 j[4]; u8 w[4]; u8 pad[4]; }; static_assert(sizeof(CastVtx) == 48);
static std::vector<CastVtx> Vb; static std::vector<u32> Ib, Mv; static std::vector<Vec4> Bn, Gd, Rt; static std::vector<f32> Meta; static std::vector<CastStrand> Sr; static std::vector<i16> Gw; static std::vector<Vec4> Gl; struct BoneBox { Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; }; static std::vector<BoneBox> Bx; static f32 Box[6]; static_assert(sizeof(CastStrand) == 64);
static u32 oct16(Vec3 n) { const Vec2 e = octEnc(n); auto q = [](f32 x) { return (u32)(u16)(i16)(mclamp(x, -1.0f, 1.0f) * 32767 + (x < 0 ? -0.5f : 0.5f)); }; return q(e.x) | q(e.y) << 16; }
EX(cast_load) u32 cl_(u32 what, const void* p, u32 n) { if (what == 0) { C = LiveCast(); return unpackCastTime(p, n, C); } if (what == 1) { CastPart q; if (!unpackCastPart(p, n, q)) return 0; C.parts.push_back(std::move(q)); return 1; } CastHair h; if (!unpackCastHair(p, n, h)) return 0; C.hairs.push_back(std::move(h)); return 1; }
EX(cast_build) const f32* cb_(u32 matBase) {                                  // 全部收齊（或又多收到一塊）：排成顯示卡要的樣子。回傳一張表，網頁照著讀
    Vb.clear(); Ib.clear(); Rt.clear(); Meta.clear(); Gw.clear(); std::vector<f32> gb, gh; const u32 G = C.glows, G4 = (G + 3) / 4 * 4; u32 gr = 0;      // 身上的光：一列一個點，先是全部頂點的正面，再來布的背面、引導髮
    auto glow = [&](const std::vector<i16>& k, size_t from, size_t n) { for (size_t v = 0; v < n; v++) for (u32 e = 0; e < G4; e++) Gw.push_back(e < G && (from + v + 1) * G <= k.size() ? k[(from + v) * G + e] : 0); gr += (u32)n; }; if (G) { for (auto& p : C.parts) glow(p.glow, 0, p.mesh.p.size()); for (auto& p : C.parts) { gb.push_back((f32)gr); if (p.cloth) glow(p.glow, p.mesh.p.size(), p.mesh.p.size()); } for (auto& h : C.hairs) { gh.push_back((f32)gr); glow(h.glow, 0, h.rest.size()); } } else { gb.assign(C.parts.size(), 0); gh.assign(C.hairs.size(), 0); }
    Bx.assign(C.bones.size(), BoneBox()); u32 mv = 0, gd = 0; std::vector<f32> m;
    for (auto& p : C.parts) {
        const Mesh& M = p.mesh; const u32 v0 = (u32)Vb.size(), i0 = (u32)Ib.size(); for (size_t v = 0; v < M.p.size(); v++) { CastVtx q{}; q.p = M.p[v]; const u32 o = oct16(M.n[v]); memcpy(q.n, &o, 4); q.c = M.c[v]; q.aux = M.aux[v]; q.uv = M.uv.empty() ? Vec2() : M.uv[v]; const Skin4& k = M.skin[v]; for (int e = 0; e < 4; e++) { q.j[e] = k.j[e]; q.w[e] = (u8)(k.w[e] * (f32)CAST_WEIGHTS + 0.5f); if (!p.cloth && k.w[e] > 0.2f) { BoneBox& b = Bx[k.j[e]]; b.lo = vmin(b.lo, q.p); b.hi = vmax(b.hi, q.p); } } Vb.push_back(q); } for (u32 i : M.idx) Ib.push_back(v0 + i);
        const f32 r[10] = {(f32)v0, (f32)M.p.size(), (f32)i0, (f32)M.idx.size(), (f32)p.moving, (f32)mv, (f32)(p.mat + matBase), (f32)p.cloth, (f32)p.actor, gb[(size_t)(&p - C.parts.data())]}; m.insert(m.end(), r, r + 10); mv += p.moving;
    }
    for (auto& h : C.hairs) if (!h.seed.empty()) {                             // 每個頂點離髮根多近（pad[0]：1.5 公分內是滿的，4 公分外是 0）：先在一公分的格子上算好距離
        Box3 b; for (auto& s : h.seed) b.add(s); const f32 g = 0.01f; const Vec3 o = b.lo - Vec3(0.05f); i32 n[3]; for (int e = 0; e < 3; e++) n[e] = mmin(64, (i32)((b.hi[e] + 0.05f - o[e]) / g) + 2); auto at = [&](i32 x, i32 y, i32 z) { return ((size_t)z * (size_t)n[1] + (size_t)y) * (size_t)n[0] + (size_t)x; }; auto put = [&](Vec3 p, i32* c) { for (int e = 0; e < 3; e++) c[e] = mclamp((i32)((p[e] - o[e]) / g + 0.5f), 0, n[e] - 1); };
        std::vector<u8> has((size_t)n[0] * (size_t)n[1] * (size_t)n[2], 0); std::vector<f32> D(has.size(), 0.05f); for (auto& s : h.seed) { i32 c[3]; put(s, c); has[at(c[0], c[1], c[2])] = 1; }
        for (i32 z = 0; z < n[2]; z++) for (i32 y = 0; y < n[1]; y++) for (i32 x = 0; x < n[0]; x++) if (has[at(x, y, z)]) for (i32 k = mmax(0, z - 4); k <= mmin(n[2] - 1, z + 4); k++) for (i32 j = mmax(0, y - 4); j <= mmin(n[1] - 1, y + 4); j++) for (i32 i = mmax(0, x - 4); i <= mmin(n[0] - 1, x + 4); i++) { f32& d = D[at(i, j, k)]; d = mmin(d, sqrtf((f32)((i - x) * (i - x) + (j - y) * (j - y) + (k - z) * (k - z))) * g); }
        for (auto& p : C.parts) if (p.actor == h.actor && !p.cloth) { CastVtx* q = &Vb[(size_t)m[(size_t)(&p - C.parts.data()) * 10]]; for (size_t v = 0; v < p.mesh.p.size(); v++) { const Vec3 u = (q[v].p - o) / g; if (u.x < 0 || u.y < 0 || u.z < 0 || u.x >= (f32)(n[0] - 1) || u.y >= (f32)(n[1] - 1) || u.z >= (f32)(n[2] - 1)) continue; const i32 x = (i32)u.x, y = (i32)u.y, z = (i32)u.z; f32 d = 0; for (int e = 0; e < 8; e++) d += D[at(x + (e & 1), y + (e >> 1 & 1), z + (e >> 2))] * (e & 1 ? u.x - (f32)x : 1 - u.x + (f32)x) * (e & 2 ? u.y - (f32)y : 1 - u.y + (f32)y) * (e & 4 ? u.z - (f32)z : 1 - u.z + (f32)z); q[v].pad[0] = (u8)mmax((f32)q[v].pad[0], 255 * (1 - msmooth(0.015f, 0.04f, d)) + 0.5f); } }
    }
    for (auto& h : C.hairs) { const f32 r[15] = {(f32)(h.mat + matBase), (f32)(h.mat2 + matBase), (f32)h.pts, (f32)h.segs, (f32)h.bone, h.clump, h.waveLen, h.width, h.taper, (f32)gd, (f32)Rt.size(), (f32)h.n.size(), (f32)h.count, (f32)h.actor, gh[(size_t)(&h - C.hairs.data())]}; m.insert(m.end(), r, r + 15); for (size_t k = 0; k < h.n.size(); k++) Rt.push_back(Vec4(h.n[k], h.len[k])); gd += (u32)h.rest.size(); }
    for (auto& s : C.shots) { m.push_back(s.from); m.push_back(s.to); }
    const f32 a[16] = {C.fps, (f32)C.frames, (f32)C.bones.size(), (f32)C.parts.size(), (f32)C.hairs.size(), (f32)C.actors.size(), (f32)C.shots.size(), (f32)Vb.size(), (f32)Ib.size(), (f32)mv, (f32)gd, (f32)Rt.size(), (f32)G4, (f32)gr, CAST_GLOW, 0}; Meta.assign(a, a + 16); Meta.insert(Meta.end(), m.begin(), m.end()); return Meta.data();
}
EX(cast_vtx) const void* cv_() { return Vb.data(); }
EX(cast_idx) const void* ci_() { return Ib.data(); }
EX(cast_root) const void* cr_() { return Rt.data(); }
EX(cast_name) const char* cn_(u32 what, u32 k) { return what ? C.actors[k].id.c_str() : C.shots[k].name.c_str(); }
EX(cast_roll) const void* co_(u32 h, u32 n) { C.hairs[h].roll(n, Sr); return Sr.data(); }
EX(cast_pose) void cp_(f32 t) {
    C.eval(t, Fr); const size_t B = Fr.bone.size(), R = (B + 255) / 256 * 256; Bn.resize(R * 3); memcpy((void*)Bn.data(), Fr.bone.data(), B * sizeof(Mat34)); Mv.resize(Fr.p.size() * 4); for (size_t v = 0; v < Fr.p.size(); v++) { memcpy(&Mv[v * 4], &Fr.p[v], 12); Mv[v * 4 + 3] = oct16(Fr.n[v]); } Gd.resize(Fr.guide.size()); for (size_t v = 0; v < Gd.size(); v++) Gd[v] = Vec4(Fr.guide[v], 0);
}
EX(cast_bones) const void* cx_() { return Bn.data(); }
EX(cast_glow) const void* cgw_() { return Gw.data(); }
EX(cast_light) const f32* cgl_(f32 t) { std::vector<f32> v(C.glows * 3 + 1); C.light(t, v.data()); Gl.assign((C.glows + 3) / 4 * 4 + 1, Vec4()); for (u32 k = 0; k < C.glows; k++) Gl[k] = Vec4(v[k * 3], v[k * 3 + 1], v[k * 3 + 2], 0); return &Gl[0].x; }
EX(cast_moved) const void* cm_() { return Mv.data(); }
EX(cast_guides) const void* cg_() { return Gd.data(); }
EX(cast_roots) const void* cq_() { return Fr.root.data(); }
EX(cast_head) const f32* ch_(u32 a) { static Vec3 p; const CastActor& k = C.actors[a]; p = Fr.bone[k.bone].pt(k.at); return &p.x; }
EX(cast_box) const f32* cy_(f32 ax, f32 ay, f32 az, f32 bx, f32 by, f32 bz, f32 cx, f32 cy, f32 cz) {      // 這一格的人物在三個方向上各佔多寬（影子圖要框住）
    const Vec3 A[3] = {Vec3(ax, ay, az), Vec3(bx, by, bz), Vec3(cx, cy, cz)}; for (int k = 0; k < 3; k++) Box[k * 2] = 1e9f, Box[k * 2 + 1] = -1e9f; auto put = [&](Vec3 p, const f32* r) { for (int k = 0; k < 3; k++) { const f32 d = dot(A[k], p); Box[k * 2] = mmin(Box[k * 2], d - r[k]); Box[k * 2 + 1] = mmax(Box[k * 2 + 1], d + r[k]); } };
    for (size_t b = 0; b < Bx.size(); b++) { if (Bx[b].lo.x > Bx[b].hi.x) continue; const Mat34& M = Fr.bone[b]; const Vec3 c = (Bx[b].lo + Bx[b].hi) * 0.5f, h = (Bx[b].hi - Bx[b].lo) * 0.5f; f32 r[3]; for (int k = 0; k < 3; k++) r[k] = fabsf(dot(A[k], M.col(0))) * h.x + fabsf(dot(A[k], M.col(1))) * h.y + fabsf(dot(A[k], M.col(2))) * h.z; put(M.pt(c), r); }
    const f32 z[3] = {0.02f, 0.02f, 0.02f}; size_t at = 0; for (auto& p : C.parts) { if (p.cloth) for (u32 v = 0; v < p.moving; v++) put(Fr.p[at + v], z); at += p.moving; } for (auto& g : Fr.guide) put(g, z); return Box;
}
EX(cast_camera) const f32* cc_(f32 t) { static f32 o[13]; int s = -1; const CastCam c = C.camera(t, &s); const f32 v[13] = {c.p.x, c.p.y, c.p.z, c.q.x, c.q.y, c.q.z, c.q.w, c.fov, c.lens, c.focus, c.exposure, (f32)s, 0}; memcpy(o, v, sizeof o); return o; }
#endif
