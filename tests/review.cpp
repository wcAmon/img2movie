// 讀場景檔的程式（engine/live 的解碼、engine/web/crate.cpp）收到壞掉、或存心做壞的資料：
//   不能當掉、不能用幾十個位元組騙走好幾 GB 的記憶體、不能算個沒完。讀不懂就說讀不懂，網頁才能講清楚、回到大廳。
//   這裡的場景是手工做的小小一份，每一種包都有；平常的測試跑幾千次。tools/fuzz.sh 拿同一份程式加上 AddressSanitizer 和
//   UndefinedBehaviorSanitizer，用真的場景檔跑很多次，連 engine/web 的 people.cpp、stage.cpp 也一起（顯示卡的函式換成只檢查範圍的）
#include <math.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <map>

#include "../engine/live/comb.h"
#include "../engine/live/meshcodec.h"
#include "../engine/live/pack.h"
#include "../engine/live/plantcodec.h"
#include "../engine/web/crate.h"
#ifdef FUZZ_MAIN
#include <stdexcept>

#include "../engine/web/people.h"
#include "../engine/web/stage.h"
#endif
#ifndef FUZZ_MAIN
#include "../engine/gfx/render.h"
#include "../engine/live/format.h"
#include "../engine/live/parcel.h"
#endif
#include "test.h"

namespace {
typedef std::vector<LivePiece> Pieces;
void f32To(Enc& c, f32 v) { u32 b; memcpy(&b, &v, 4); raw32(c, b); }
const Vec3 ONE(1, 1, 1);

// ───────────────────────────── 手工做的小場景：每一種包都有 ─────────────────────────────
Foliage leafy(u32 seed, int stems) {
    Foliage f; Rng r(seed); StemRec t; t.p = {Vec3(0, 0, 0), Vec3(0.02f, 0.3f, 0), Vec3(0.05f, 0.6f, 0.02f), Vec3(0.02f, 0.9f, 0.05f)}; t.r = {0.02f, 0.015f, 0.01f, 0.006f}; t.col = 0x334455; t.aux = 1; f.stem.push_back(t);
    for (int k = 0; k < stems; k++) {
        const f32 a = (f32)k * 2.4f; const Vec3 b = lerp(Vec3(0.02f, 0.3f, 0), Vec3(0.02f, 0.9f, 0.05f), (f32)k / (f32)stems), d(cosf(a), 0.5f, sinf(a)); StemRec s; for (int i = 0; i < 5; i++) { s.p.push_back(b + d * (0.05f * (f32)i) + Vec3(0, 0.004f * (f32)(i * i), 0)); s.r.push_back(0.004f - 0.0006f * (f32)i); } s.col = 0x446633; s.aux = 1 | 0x20u << 24; f.stem.push_back(s);
        for (int i = 1; i < 10; i++) { LeafRec l; l.p = lerp(s.p[0], s.p[4], (f32)i / 10); l.q = qaxis(Vec3(0, 1, 0), a + (f32)i * 2.4f) * qx(0.8f + 0.1f * r.sgn()); l.L = 0.05f + 0.01f * r.sgn(); l.W = 0.03f; l.fold = 0.2f; l.curl = 0.1f * r.sgn(); l.shape = (u8)(k % 5); l.mat = 0; l.rnd = (u8)(r.next() & 255); l.stem = (u32)f.stem.size(); if (l.shape == 4) l.fold = 6; f.leaf.push_back(l); }
    }
    for (int k = 0; k < 30; k++) { LeafRec l; l.p = Vec3(r.sgn(), 0.01f, r.sgn()); l.L = 0.04f; l.W = 0.02f; l.shape = 3; f.leaf.push_back(l); }
    return f;
}
Foliage grass() {
    Foliage f; Rng r(9); for (int k = 0; k < 200; k++) { BladeRec b; b.p = Vec3(r.sgn() * 0.2f, 0, r.sgn() * 0.2f); b.h = 0.2f + 0.1f * r.f(); b.w = 0.003f; b.yaw = r.f() * TAU; b.bend = r.f(); b.rnd = (u8)(r.next() & 255); f.blade.push_back(b); }
    for (int k = 0; k < 300; k++) { FuzzRec z; z.p = Vec3(r.sgn() * 0.1f, 0, r.sgn() * 0.1f); z.n = Vec3(0, 1, 0); z.d = Vec3(0.002f * r.sgn(), 0.01f, 0); z.w = 0.0004f; z.mat = 1; z.c0 = 40; z.c1[0] = 90; z.c1[1] = 120; z.c1[2] = 231; f.fuzz.push_back(z); } return f;
}
Mesh slab(int n, u32 slots) { Mesh m = mkGrid(4, 3, n, n); m.append(mkBox(Vec3(0.5f, 1, 0.4f))); m.uv.resize(m.p.size()); m.c.assign(m.p.size(), 0x20406080); m.aux.resize(m.p.size()); for (size_t v = 0; v < m.p.size(); v++) { m.aux[v] = (u32)(v % 7 == 0 ? slots - 1 : 0) | 0x102000; m.uv[v] = Vec2(m.p[v].x, m.p[v].z); } return m; }
LiveCast people() {
    LiveCast C; C.fps = 24; C.frames = 40; const int F = C.frames; std::vector<f32> w((size_t)F * 8); for (int f = 0; f < F; f++) for (int k = 0; k < 8; k++) w[(size_t)(f * 8 + k)] = 0.3f * sinf((f32)f * 0.2f + (f32)k);
    for (int b = 0; b < 4; b++) { CastBone k; k.parent = b - 1; k.d = Vec3(0, 0.3f, 0); k.slide = b == 0; C.bones.push_back(k); BoneTrack t; t.way = (u32)b % 3; for (u32 e = 0; t.way && e < t.way + 2; e++) t.a[e] = trackOf(&w[e], F, 8, 0.002f); for (int e = 0; k.slide && e < 3; e++) t.e[e] = trackOf(&w[(size_t)e], F, 8, 0.004f); C.track.push_back(t); }
    for (int k = 0; k < 4; k++) C.curve.push_back(trackOf(&w[(size_t)k], F, 8, 0.01f)); CastActor a; a.id = "a"; a.bone = 2; a.at = Vec3(0, 0.1f, 0); C.actors.push_back(a); for (int f = 0; f < F; f++) C.path.push_back(Xf(Vec3((f32)f * 0.02f, 0, 0), Quat()));
    C.glows = 3; C.glowEvery = 3; for (u32 k = 0; k < C.glows * 3; k++) { std::vector<f32> g((size_t)C.glowCount(), 0.5f + 0.1f * (f32)k); C.glowCurve.push_back(trackOf(g.data(), C.glowCount(), 1, 0.01f)); }
    for (int s = 0; s < 2; s++) { CastShot q; q.name = s ? "二" : "一"; q.from = s ? 0.8f : 0; q.to = s ? 1.625f : 0.8f; q.first = (u32)C.cam.size(); q.n = 21; for (int f = 0; f < 21; f++) { CastCam c; c.p = Vec3((f32)f * 0.1f, 1.6f, 3); c.fov = 30; C.cam.push_back(c); } C.shots.push_back(q); } C.solve(); return C;
}
CastPart body(bool cloth) {
    CastPart P; P.mesh = mkTube({Vec3(0, 0, 0), Vec3(0, 0.3f, 0), Vec3(0, 0.7f, 0), Vec3(0, 1.2f, 0)}, {0.1f, 0.12f, 0.12f, 0.08f}, 12); Mesh& m = P.mesh; const size_t N = m.p.size(); m.skin.resize(N); m.c.assign(N, 0xff8090a0); m.aux.assign(N, 0); m.uv.resize(N); for (size_t v = 0; v < N; v++) { Skin4& s = m.skin[v]; s.j[0] = (u16)(v % 4); s.j[1] = (u16)((v + 1) % 4); s.w[0] = 0.75f; s.w[1] = 0.25f; if (v % 5 == 0) m.aux[v] = 1; m.uv[v] = Vec2(m.p[v].x, m.p[v].y); }
    P.moving = 20; P.band = {{0, 12, 0, 2}, {12, 8, 1, 3}}; P.basis.assign((12 * 2 + 8 * 3) * 3, 0.01f); for (size_t i = 0; i < P.basis.size(); i++) P.basis[i] *= sinf((f32)i); P.cloth = cloth ? 1 : 0; P.mat = 0; P.thin = 2; P.uvStep = {0, 0.001f}; const size_t G = 3, sides = cloth ? 2 : 1; P.glow.resize(N * G * sides); for (size_t i = 0; i < P.glow.size(); i++) P.glow[i] = (i16)(i * 7 % 160); return P;
}
CastHair hair(u32 pull) {
    CastHair h; h.pts = 8; h.segs = 7; h.comp = 1; h.comps = 2; h.bone = 3; h.mat = 1; h.mat2 = 1; h.clump = 1; h.width = 0.0001f; h.taper = 0.5f; h.spread = 0.004f; h.pull = pull; const u32 G = 14; Rng r(6);
    for (u32 g = 0; g < G; g++) { const Vec3 n = norm(Vec3(cosf((f32)g), 1, sinf((f32)g))); h.n.push_back(n); h.len.push_back(0.2f); for (u32 k = 0; k < h.pts; k++) h.rest.push_back(n * (0.1f + 0.02f * (f32)k) - Vec3(0, 0.002f * (f32)(k * k), 0)); } h.basis.assign((size_t)h.comps * h.rest.size() * 3, 0.003f);
    for (u32 k = 0; k < 9; k++) { CastHair::Tuft t{{k, k + 1, k + 3}, 20, k % 4 == 0}; h.tuft.push_back(t); for (u32 i = 0; pull && i < t.n; i++) h.seed.push_back(h.rest[(size_t)k * h.pts] + Vec3(r.sgn(), r.sgn() * 0.1f, r.sgn()) * 0.01f); }
    for (auto& a : h.q) for (int i = 0; i < 17; i++) a[i] = 0.05f * (f32)i; h.count = 900; h.glow.assign(h.rest.size() * 3, 40); return h;
}
WalkMap path() { WalkMap w; w.x = -3; w.z = -2; w.nx = 40; w.nz = 30; w.at.push_back(0); for (int i = 0; i < w.nx * w.nz; i++) { if (i % 11) w.h.push_back(0.1f * (f32)(i % 3)); if (i % 13 == 0) w.h.push_back(2.5f); w.at.push_back((u32)w.h.size()); } return w; }
LiveExtra extra() { LiveExtra e; e.env = {Vec3(0, 1, 0)}; LiveLamp a; a.at = Vec3(1, 2, 0); a.power = ONE; a.fps = 24; a.to = 1; for (int i = 0; i < 24; i++) { a.k.push_back(0.5f); for (int k = 0; k < 6; k++) a.move.push_back(k < 3 ? a.at[k] : k == 4 ? -1.0f : 0.0f); } a.open.assign(256, 200); e.lamps.push_back(a); return e; }
LiveHead front() {
    LiveHead H; const u32 kind[9] = {1, 9, 4, 3, 5, 14, 6, 7, 9}; H.mats.assign(9 * 24, 0.5f); for (int k = 0; k < 9; k++) { H.mats[(size_t)k * 24 + 20] = (f32)kind[k]; H.mats[(size_t)k * 24 + 21] = 0; } H.castMat = 6; for (int m = 0; m < 3; m++) { LiveHead::M q; q.kinds = {(u8)kind[m * 2], (u8)kind[m * 2 + 1]}; q.limbs = {Vec4()}; q.mat = (u32)m * 2; q.lit = m == 0; H.models.push_back(q); } return H;
}
const Pieces& small() {                                                       // 0 號：石板和布（自己有光）、1 號：有枝有葉的、2 號：草和苔，撒了四百叢
    static const Pieces P = [] {
        Pieces P; LiveSrc S; const LiveHead H = front(); for (auto& q : H.models) { LiveSrcModel m; m.kinds.assign(q.kinds.begin(), q.kinds.end()); m.limbs = q.limbs; m.mat = q.mat; m.lit = q.lit; S.models.push_back(m); } S.mats = H.mats; auto add = [&](u32 kind, u32 index, std::string d) { P.push_back({kind, index, 0, std::move(d)}); };
        for (int k = 0; k < 2; k++) { LiveGrid& g = S.grid[k]; g.nx = 6 + k; g.ny = 4; g.nz = 7; g.step = k ? 6.0f : 2.0f; g.x = -g.step * (f32)(g.nx - 1) / 2; g.z = -g.step * (f32)(g.nz - 1) / 2; g.a = 0.2f; g.b = 1.6f; g.c = 0.1f; const size_t N = (size_t)(g.nx * g.ny * g.nz); for (int i = 0; i < g.nx * g.nz; i++) g.floor.push_back(0.05f * (f32)(i % 5)); g.sh.resize(N * 12); for (size_t i = 0; i < N * 12; i++) g.sh[i] = i % 4 ? 0.05f : 0.6f + 0.1f * (f32)(i % 3); g.sky.assign(N, 0.5f); }
        S.models[0].solid = slab(10, 2); S.models[1].f = leafy(4, 12); S.models[2].f = grass(); Rng r(2); auto put = [&](u32 m, Vec3 at, f32 s) { LiveSrcItem t; t.model = m; t.xf = mtrs(at, qy(r.f() * TAU), Vec3(s)); S.items.push_back(t); }; put(0, Vec3(0, 0, 0), 1); put(0, Vec3(3, 0, 1), 0.7f); for (int k = 0; k < 8; k++) put(1, Vec3(r.sgn() * 4, 0, r.sgn() * 4), 1); for (int k = 0; k < 400; k++) put(2, Vec3(r.sgn() * 4, 0.1f, r.sgn() * 4), 0.8f + 0.4f * r.f());
        add(PK_HEAD, 0, packHead(H)); for (u32 k = 0; k < 2; k++) add(PK_GRID, k, packGrid(S.grid[k])); add(PK_ITEMS, 0, packItems(S)); add(PK_EXTRA, 0, packExtra(extra())); std::vector<Vec3> l0(S.models[0].solid.p.size(), Vec3(0.4f)), l1(l0.size(), Vec3(0.2f, 0.3f, 0.4f)); add(PK_SOLID, 0, packSolid(S.models[0].solid, {}, S.models[0].kinds, {l0.data(), l1.data()}, 0.002f));
        PlantOpt loose; loose.exact = 10; for (u32 m = 1; m < 3; m++) { add(PK_PLANT, m, encodePlant(S.models[m].f, S.models[m].limbs, m == 1 ? PlantOpt() : loose)); } add(PK_PLANT, 1, encodePlant(leafy(8, 60), S.models[1].limbs, loose)); { Foliage f; if (decodePlant(P.back().data.data(), P.back().data.size(), S.models[1].limbs, f)) { for (auto& l : f.leaf) l.lit = (u8)(8 + l.rnd % 9); add(PK_LEAFLIGHT, 1, packLit(f, 0.7f)); } }
        add(PK_WALK, 0, packWalk(path())); add(PK_TIME, 0, packCastTime(people())); add(PK_PART, 0, packCastPart(body(false), 0.0005f, 0.0002f)); add(PK_PART, 1, packCastPart(body(true), 0.0005f, 0.0002f)); add(PK_HAIR, 0, packCastHair(hair(1), 0.0002f)); add(PK_HAIR, 1, packCastHair(hair(0), 0.0002f)); return P;
    }(); return P;
}

// ───────────────────────────── 網頁收到一份場景會做的事（畫圖以外）─────────────────────────────
// 回傳空的：全部收下來了；不然就是講得出來的理由
std::string still(const Pieces& P) {                                          // 石頭、植物、光、擺放：背景執行緒那一邊，接著是畫面那一邊拿到的那一整塊
    Crater C; for (auto& q : P) if (q.kind < PK_TIME || q.kind == PK_EXTRA) if (!C.take(q.kind, q.index, q.data.data(), q.data.size())) return strf("第 %u-%u 包解不開", q.kind, q.index);
    C.build(); if (C.out.empty()) return "擺的東西太多"; const Crate& c = *(const Crate*)C.out.data(); Land l; if (c.has(CR_FLOOR)) { l.take(c); l.fence(c); (void)l.dim(D3(1, 1, 1)); (void)l.ground(2, -3); (void)l.clear(D3(0, 1, 0), D3(3, 1, 2)); }
    LiveView V; memset((void*)V.pl, 0, sizeof V.pl); for (auto& p : V.pl) p[3] = 1e9f; for (Vec3 e : {Vec3(0, 1.6f, 3), Vec3(40, 9, 1)}) { V.eye = e; LiveCull K; K.run(C.O, V); }      // 哪些小叢要畫
#ifdef FUZZ_MAIN
    static World W; static Stage Z; W.take(c); Z.free(); while (Z.step(c)) {}
#endif
    return "";
}
std::string moving(const Pieces& P) {                                        // 人物和走路
    WalkMap w; LiveCast C; bool some = false; std::vector<f32> mats; u32 castMat = 0; for (auto& q : P) if (q.kind == PK_HEAD) { LiveHead h; if (!unpackHead(q.data.data(), q.data.size(), h)) return "開頭解不開"; mats = h.mats; castMat = h.castMat; }
    for (auto& q : P) { const void* d = q.data.data(); const size_t n = q.data.size(); if (q.kind == PK_WALK) { if (!unpackWalk(d, n, w)) return "走路的地圖解不開"; Vec3 p = w.near(Vec3(0, 1, 0)); for (int i = 0; i < 12; i++) p = w.move(p, 0.3f * cosf((f32)i), 0.3f); f32 y; (void)w.floor(p, 0.4f, 0.4f, &y); }
        if (q.kind == PK_TIME) { LiveCast T; if (!unpackCastTime(d, n, T)) return "時間軸解不開"; T.parts = std::move(C.parts); T.hairs = std::move(C.hairs); C = std::move(T); some = true; } if (q.kind == PK_PART) { CastPart p; if (!unpackCastPart(d, n, p)) return strf("第 %u 塊表面解不開", q.index); C.parts.push_back(std::move(p)); } if (q.kind == PK_HAIR) { CastHair h; if (!unpackCastHair(d, n, h)) return strf("第 %u 叢頭髮解不開", q.index); C.hairs.push_back(std::move(h)); } }
    if (!some && C.parts.empty()) return ""; if (!C.linked(mats, castMat)) return "人物的編號對不上";
    CastFrame f; for (f32 t : {0.0f, C.seconds() * 0.37f, C.seconds(), 1e6f}) { C.eval(t, f); (void)C.camera(t); std::vector<f32> g(C.glows * 3 + 1); C.light(t, g.data()); } for (auto& h : C.hairs) { std::vector<CastStrand> v; h.roll(mmin(h.count, 1500u), v); if (!v.empty()) hairLocks(h, v); }
#ifdef FUZZ_MAIN
    if (C.parts.empty()) return ""; std::unique_ptr<People> K(new People); for (auto& q : P) if (q.kind >= PK_TIME && q.kind <= PK_HAIR && !K->take(q.kind - PK_TIME, q.data.data(), q.data.size())) return "人物解不開"; while (K->step(mats, castMat, 3000)) {} if (!K->hairs.empty()) K->keep(std::vector<u32>(6000, 1)); K->pose(0, true); K->pose(0.7, false); f64 o[6]; const D3 ax[3] = {D3(1, 0, 0), D3(0, 1, 0), D3(0, 0, 1)}; K->box(ax, o); for (size_t i = 0; i < K->hairs.size(); i++) K->span(i, ax[0], ax[1], o);
#endif
    return "";
}
std::string receive(const Pieces& P) {
#ifdef FUZZ_MAIN
    try { std::string s = still(P); return s.empty() ? moving(P) : s; } catch (const std::runtime_error& e) { return e.what(); }
#else
    std::string s = still(P); return s.empty() ? moving(P) : s;
#endif
}

// 另外開一個行程做，量它用了多少記憶體、多久；當掉或超過時間也只有它自己。時間都是處理器真的花在它身上的：機器很忙、排隊的時候也不會誤判
// 在平行迴圈裡面分出去：分出去的行程只剩這一條執行緒，裡面再開的平行迴圈會就地執行，不會等別的執行緒
struct Cost { bool ok = false; f64 mb = 0, sec = 0; std::string how; };
Cost over(pid_t p) {                                               // 等它做完
    int st = 0; struct rusage u; Cost c; wait4(p, &st, 0, &u); auto sec = [](const timeval& t) { return (f64)t.tv_sec + (f64)t.tv_usec * 1e-6; }; c.sec = sec(u.ru_utime) + sec(u.ru_stime); c.ok = WIFEXITED(st) && WEXITSTATUS(st) == 0; c.how = WIFSIGNALED(st) ? WTERMSIG(st) == SIGXCPU || WTERMSIG(st) == SIGKILL ? "跑太久" : strf("當掉（訊號 %d）", WTERMSIG(st)) : strf("結束代碼 %d", WEXITSTATUS(st));
#ifdef __APPLE__
    c.mb = (f64)u.ru_maxrss / 1e6;
#else
    c.mb = (f64)u.ru_maxrss / 1e3;
#endif
    return c;
}
std::vector<Cost> apart(int n, const std::function<void(int)>& f, unsigned most) {      // 同時分出去 n 個，各做 f(第幾個)
    fflush(stdout); fflush(stderr); std::vector<pid_t> p((size_t)n, -1); parallelFor(2, [&](size_t i) { if (i) return; for (int k = 0; k < n; k++) { p[(size_t)k] = fork(); if (!p[(size_t)k]) { const struct rlimit l = {most, most + 2}; setrlimit(RLIMIT_CPU, &l); f(k); _exit(0); } } });
    std::vector<Cost> c; for (pid_t q : p) c.push_back(over(q)); return c;
}
Cost apart(const std::function<void()>& f, unsigned most = 20) { return apart(1, [&](int) { f(); }, most)[0]; }
Pieces with(u32 kind, u32 index, std::string d) { Pieces P = small(); for (auto& q : P) if (q.kind == kind && q.index == index) { q.data = std::move(d); return P; } P.push_back({kind, index, 0, std::move(d)}); return P; }

// ───────────────────────────── 存心做的：一點點資料，說自己有很多 ─────────────────────────────
struct Bomb { const char* what; u32 kind, index; std::string d; };
std::string geoSays(u32 nv, u32 nt, u8 chans, const std::string& rest, f32 step = 0.002f) { struct { f32 org[3], step; u32 nv, nt; u8 nbits, chans, ver, pad; u32 check; } h{{0, 0, 0}, step, nv, nt, 7, chans, 1, 0, 0}; return std::string((const char*)&h, sizeof h) + rest; }
std::string solidSays(const std::string& geo, int varies = 0, u8 lights = 0) { std::string s(1, (char)lights); for (int k = 0; k < 9 + lights * 3; k++) { s += (char)(k < varies ? 0 : 1); s += (char)0; } const f32 flat = 0.001f; s.append((const char*)&flat, 4); return s + geo; }      // 0 號模型的第二個材質是布，所以多 4 個位元組
struct PlantPen {                                                             // 照 plantcodec.cpp 的 flow 寫：一種莖、一種葉子
    Enc c; Num gen[24], nseg[16], r0[16], tp[16], len[16], nch[16], limb, root[3], gn[32], ta[32], tb[32], tab[28][2]; Sym<4> sty[17]; Sym<5> th[17], gsty[17]; Sym<2> ng[16]; Bit reg[32];
    PlantPen(i32 ss, i32 ls, i32 roots, u32 shape = 0, u32 mat = 0, i32 unit = 0, i32 curve = 0) {
        gen[0].io(c, ss); gen[0].io(c, ls); if (ss > 16 || ls > 32) return; gen[1].io(c, roots); c.raw(0, 1); for (int k = 0; k < ss; k++) { raw32(c, 0x445566); raw32(c, 1); c.raw(3, 4); f32To(c, -1); c.raw(0, 1); }
        for (int k = 0; k < ls; k++) { c.raw(shape, 3); c.raw(0, 1); c.raw(mat, 8); c.raw(0, 2); c.raw(0, 1); c.raw(0, 1); c.raw(255, 8); gen[2].io(c, 0); gen[3].io(c, 0); gen[4].io(c, 0); if (shape == 4) gen[5].io(c, unit); for (int j = 0; j < 9; j++) gen[6].io(c, j ? 0 : curve); for (int j = 0; j < 9; j++) gen[7].io(c, 0); for (int q = 0; q < 12; q++) for (int j = 0; j < 17; j++) tab[q][j > 0].io(c, 0); }
    }
    void stems(i32 n) { gen[8].io(c, n); }
    void stem(bool first, i32 seg, i32 r, i32 l, u32 groups, i32 leaves) { sty[16].io(c, 0); limb.io(c, 0); for (auto& q : root) q.io(c, 0); c.raw(0, 6); th[16].io(c, 0); nseg[0].io(c, first ? seg - 5 : 0); r0[0].io(c, first ? r : 0); tp[0].io(c, 0); len[0].io(c, first ? l : 0); nch[0].io(c, 0); static Num dir[2]; if (first) for (int k = 0; k < (seg - 1) * 2; k++) dir[k & 1].io(c, 0); ng[0].io(c, groups); for (u32 g = 0; g < groups; g++) { gsty[0].io(c, 0); gn[0].io(c, first && !g ? leaves - 8 : 0); reg[0].learn(1); c.bit(reg[0], 1); ta[0].io(c, 0); tb[0].io(c, 0); c.raw(0, 5); } }
    void rest(i32 loose, i32 blade, i32 fuzz) { gen[9].io(c, loose); if (loose) return; gen[10].io(c, blade); if (blade) return; gen[11].io(c, fuzz); }
};
GeoQ fan() { GeoQ g; for (i32 v = 0; v < 2002; v++) { for (i32 x : {v % 40, v / 40, v % 7}) g.x.push_back(x); g.n.push_back(0); g.n.push_back(0); } for (u32 k = 1; k < 2001; k++) for (u32 e : {0u, k, k + 1}) g.idx.push_back(e); GeoQ f; for (u32 r = 0; r < 16; r++) { for (size_t i = 0; i < g.idx.size(); i += 3) if ((i / 3 + r) % 2) { f.idx.push_back(g.idx[i]); f.idx.push_back(g.idx[i + (r & 1 ? 1 : 2)]); f.idx.push_back(g.idx[i + (r & 1 ? 2 : 1)]); } } g.idx = f.idx; return g; }      // 每個三角形都碰到 0 號頂點：找缺口的步數是個數的平方
std::vector<Bomb> bombs() {
    std::vector<Bomb> B; auto add = [&](const char* what, u32 kind, u32 index, std::string d) { B.push_back({what, kind, index, std::move(d)}); };
    add("網格：說有一千六百萬個頂點", PK_SOLID, 0, solidSays(geoSays(1u << 24, 1u << 25, 32, "")));
    add("網格：三千萬個三角形擠在三個點上", PK_SOLID, 0, solidSays(geoSays(3, 1u << 25, 0, ""))); add("網格：兩百萬個三角形擠在三個點上", PK_SOLID, 0, solidSays(geoSays(3, (1u << 21) - 1, 0, "")));
    add("網格：一萬六千個三角形都碰到同一個頂點", PK_SOLID, 0, solidSays(encodeGeo(fan())));
    add("網格：一格一公里", PK_SOLID, 0, solidSays([] { GeoQ g; const Mesh m = slab(12, 1); for (Vec3 p : m.p) { for (int k = 0; k < 3; k++) g.x.push_back((i32)(p[k] * 2e4f)); g.n.push_back(0); g.n.push_back(0); } g.idx = m.idx; g.step = 1000; return encodeGeo(g); }()));
    { Enc c; for (f32 v : {-9.0f, -9.0f, 1.0f, 0.2f, 1.6f, 0.1f}) f32To(c, v); for (int k = 0; k < 3; k++) c.raw(255, 8); add("光點：一千六百萬個", PK_GRID, 0, c.done()); } { Enc c; for (f32 v : {-9.0f, -9.0f, 1.0f, 0.2f, 1.6f, 0.1f}) f32To(c, v); c.raw(2, 8); c.raw(255, 8); c.raw(255, 8); add("光點：又高又薄，兩層疊起來要三千萬格", PK_GRID, 1, c.done()); }
    { Enc c; Num hd, n, mask, wind, cal; hd.io(c, 1 << 16); for (int k = 0; k < 40; k++) { c.raw(0, 2); n.io(c, 1 << 20); mask.io(c, 0); wind.io(c, 0); cal.io(c, 0); cal.io(c, 0); } add("擺放：每一種東西放一百萬件", PK_ITEMS, 0, c.done()); }
    { Enc c; Num hd[4], n, mask, wind, cal; hd[0].io(c, 3); for (int k = 0; k < 3; k++) { c.raw(1, 2); n.io(c, 0); mask.io(c, 0); wind.io(c, 0); cal.io(c, 0); cal.io(c, 0); } hd[1].io(c, 0); hd[1].io(c, 0); hd[2].io(c, 4096); hd[2].io(c, 4096); add("擺放：一平方公里的空格子", PK_ITEMS, 0, c.done()); }
    { Enc c; Num hd[4], n, mask, wind, cal, tab[3][2], more[3]; Bit any[5]; hd[0].io(c, 3); for (int k = 0; k < 3; k++) { const u32 way = k == 2 ? 2 : 1; c.raw(way, 2); n.io(c, 0); mask.io(c, 0); wind.io(c, 0); cal.io(c, 0); cal.io(c, 0); if (way == 2) for (auto& t : tab) for (int i = 0; i < 17; i++) t[i > 0].io(c, i ? 0 : 128); } hd[1].io(c, 0); hd[1].io(c, 0); hd[2].io(c, 2048); hd[2].io(c, 2048); for (int k = 0; k < 60; k++) { c.bit(any[k ? 2 : 0], 1); more[k ? 2 : 0].io(c, 4095); Sym<4> kd[17]; Num y, t; for (int s = 0; s < 4096; s++) { kd[s ? 0 : 16].io(c, 0); c.raw(0, 6); y.io(c, 0); t.io(c, 0); t.io(c, 0); } } add("擺放：每一格四千件", PK_ITEMS, 0, c.done()); }
    { PlantPen p(1 << 22, 1, 0); add("植物：四百萬種莖", PK_PLANT, 1, p.c.done()); } { PlantPen p(1, 1, 1 << 22); p.stems(1 << 22); add("植物：四百萬根莖", PK_PLANT, 1, p.c.done()); }
    { PlantPen p(1, 1, 1 << 20); p.stems(130000); for (int k = 0; k < 3; k++) p.stem(!k, 4096, 0, 300, 0, 8); add("植物：十三萬根，每根四千節", PK_PLANT, 1, p.c.done()); } { PlantPen p(1, 1, 1 << 20); p.stems(100000); for (int k = 0; k < 200; k++) p.stem(!k, 5, 0, 300, 3, 1 << 20); add("植物：每根莖三百萬片葉子", PK_PLANT, 1, p.c.done()); }
    { PlantPen p(1, 1, 0); p.stems(0); p.rest(1 << 22, 0, 0); add("植物：四百萬片散落的葉子", PK_PLANT, 1, p.c.done()); } { PlantPen p(1, 1, 0); p.stems(0); p.rest(0, 1 << 22, 0); add("植物：四百萬根草", PK_PLANT, 1, p.c.done()); }
    { PlantPen p(1, 1, 0); p.stems(0); p.rest(0, 0, 1 << 22); Num t[7][2]; for (auto& q : t) for (int j = 0; j < 17; j++) q[j > 0].io(p.c, 0); p.gen[12].io(p.c, 0); Num fc, fn; for (int k = 0; k < 3; k++) fc.io(p.c, 0); fn.io(p.c, 65536); add("植物：四百萬格苔，每格六萬根絨", PK_PLANT, 1, p.c.done()); }
    { PlantPen p(1, 1, 1, 0, 200); p.stems(1); p.stem(true, 5, 0, 200, 1, 9); add("植物：葉子的材質是第 200 個", PK_PLANT, 1, p.c.done()); } { PlantPen p(1, 1, 1, 4, 0, 0); p.stems(1); p.stem(true, 5, 0, 200, 1, 9); add("植物：蕨的裂片一節 0 公尺", PK_PLANT, 1, p.c.done()); }
    { PlantPen p(1, 1, 1, 7); p.stems(1); p.stem(true, 5, 0, 200, 1, 9); add("植物：沒有的葉形", PK_PLANT, 1, p.c.done()); } { PlantPen p(1, 1, 1, 0, 0, 0, 1 << 22); p.stems(1); p.stem(true, 5, 0, 200, 1, 60); add("植物：葉子長到無限大", PK_PLANT, 1, p.c.done()); } { PlantPen p(1, 1, 1); p.stems(1); p.stem(true, 5, 3000, 8000, 1, 60); add("植物：莖長到無限大", PK_PLANT, 1, p.c.done()); }
    { Enc c; Num hd, n[4]; for (f32 v : {0.0f, 0.0f, 0.125f}) f32To(c, v); hd.io(c, 4096); hd.io(c, 4096); n[0].io(c, 64); add("走路：一千六百萬格，每格六十四層", PK_WALK, 0, c.done()); }
    { Enc c; c.raw(1, 8); f32To(c, 24); raw32(c, 1u << 20); for (u32 v : {0u, 0u, 1u, 65535u}) c.raw(v, 16); add("時間軸：一百萬格乘六萬個角色", PK_TIME, 0, c.done()); } { Enc c; c.raw(1, 8); f32To(c, 24); raw32(c, 1u << 20); for (u32 v : {0u, 0u, 1u, 1u}) c.raw(v, 16); c.raw(255, 8); c.raw(1, 8); for (int k = 0; k < 765; k++) f32To(c, 0); add("時間軸：兩百五十五條光的曲線", PK_TIME, 0, c.done()); }
    { Enc c; c.raw(1, 8); f32To(c, 24); raw32(c, 40000); for (u32 v : {900u, 100u, 1u, 1u}) c.raw(v, 16); add("時間軸：兩億五千萬個數", PK_TIME, 0, c.done()); }
    { Enc c; for (u32 v : {0u, 0u, 0u, 512u, 64u, 7u, 1u, 20000u, 0u}) c.raw(v, 16); for (int k = 0; k < 8; k++) f32To(c, 0.01f); c.raw(0, 2); raw32(c, 1); raw32(c, 9); add("頭髮：六億個變形", PK_HAIR, 0, c.done()); } { Enc c; for (u32 v : {0u, 0u, 0u, 0u, 64u, 7u, 1u, 20000u, 0u}) c.raw(v, 16); for (int k = 0; k < 8; k++) f32To(c, 0.01f); c.raw(0, 2); raw32(c, 1u << 20); raw32(c, 9); add("頭髮：兩萬根引導髮、一百萬撮", PK_HAIR, 0, c.done()); }
    { CastHair h = hair(1); h.seed.clear(); for (auto& t : h.tuft) t.n = 7000; h.tuft.resize(4, h.tuft[0]); size_t n = 0; for (auto& t : h.tuft) n += t.n; for (size_t i = 0; i < n; i++) h.seed.push_back(h.rest[0]); h.count = 60000; h.spread = 0.5f; add("頭髮：髮根全部擠在一個點", PK_HAIR, 0, packCastHair(h, 0.0002f)); }
    { CastPart P = body(false); P.mesh = Mesh(); P.mesh = mkGrid(1, 1, 330, 330); Mesh& m = P.mesh; const size_t N = m.p.size(); m.skin.assign(N, Skin4()); m.aux.assign(N, 0); m.uv.assign(N, Vec2()); m.c.assign(N, 0); P.moving = (u32)N; P.band = {{0, (u32)N, 0, 0}}; P.basis.clear(); P.glow.clear(); const std::string s = packCastPart(P, 0.001f, 0.001f); u32 gl; memcpy(&gl, &s[s.size() - 4], 4); Enc c; raw32(c, gl); for (u32 v : {0u, 4u, 0u, 0u, 1u, 0u}) c.raw(v, 16); for (int b = 0; b < 4; b++) { c.raw(0, 16); c.raw(153, 16); } f32To(c, 0.001f); raw32(c, 0); add("表面：十萬個頂點乘一百五十條曲線", PK_PART, 0, s.substr(0, gl) + c.done() + s.substr(s.size() - 4)); }
    { CastPart P = body(false); for (size_t v = 0; v < P.mesh.p.size(); v++) { Vec3& p = P.mesh.p[v]; const bool end = p.y < 0.01f || p.y > 1.19f; P.mesh.aux[v] = end; p.y *= 80000; if (!end) p.x *= 0.5f, p.z *= 0.5f; } add("表面：眉毛離最近的皮膚四十公里", PK_PART, 0, packCastPart(P, 1, 0.0002f)); }
    return B;
}
// ───────────────────────────── 存心做的：每一包都解得開，編號或大小是假的 ─────────────────────────────
// 收下就會去讀不存在的骨頭、曲線、材質、格子（網頁裡是整個引擎停掉），所以一定要拒收
std::vector<Bomb> lies() {
    std::vector<Bomb> B; auto add = [&](const char* what, u32 kind, std::string d) { B.push_back({what, kind, 0, std::move(d)}); };
    auto head = [&](const char* what, auto f) { LiveHead H = front(); f(H); add(what, PK_HEAD, packHead(H)); }; auto part = [&](const char* what, auto f) { CastPart P = body(false); f(P); add(what, PK_PART, packCastPart(P, 0.0005f, 0.0002f)); }; auto tress = [&](const char* what, auto f) { CastHair h = hair(1); f(h); add(what, PK_HAIR, packCastHair(h, 0.0002f)); };
    auto light = [&](const char* what, auto f) { LiveGrid g; g.nx = g.ny = g.nz = 2; g.step = 2; g.a = 0.2f; g.b = 1.6f; g.floor.assign(4, 0.5f); g.sh.assign(8 * 12, 0.1f); g.sky.assign(8, 0.5f); f(g); add(what, PK_GRID, packGrid(g)); }; auto time = [&](const char* what, auto f) { LiveCast C = people(); f(C); add(what, PK_TIME, packCastTime(C)); };
    head("開頭：材質的編號是四十億", [](LiveHead& H) { H.models[0].mat = 0xfffffff0u; }); head("開頭：第 200 種材質", [](LiveHead& H) { H.models[1].kinds = {200, 255}; }); head("開頭：材質表裡寫第 200 種", [](LiveHead& H) { H.mats[20] = 200; }); head("開頭：模型比擺放用到的少", [](LiveHead& H) { H.models.resize(1); }); head("開頭：人物的材質從第十億個開始", [](LiveHead& H) { H.castMat = 1u << 30; });
    light("光點：一格十的二十九次方公尺", [](LiveGrid& g) { g.step = 1e29f; }); light("光點：一格 0 公尺", [](LiveGrid& g) { g.step = 0; }); light("光點：從無限遠的地方開始", [](LiveGrid& g) { g.x = INFINITY; }); light("光點：最下面那一層無限厚", [](LiveGrid& g) { g.a = INFINITY; });
    time("時間軸：有一個鏡頭是 0 格", [](LiveCast& C) { C.shots[1].n = 0; }); time("時間軸：跟拍的骨頭是第 900 根", [](LiveCast& C) { C.actors[0].bone = 900; }); time("時間軸：一秒 0 格", [](LiveCast& C) { C.fps = 0; }); time("時間軸：骨頭不轉，方向又全是 0", [](LiveCast& C) { C.track[0].way = 0; C.track[0].mean = Quat(0, 0, 0, 0); });
    part("表面：第 900 根骨頭", [](CastPart& P) { for (auto& k : P.mesh.skin) k.j[0] = 900; }); part("表面：第 40 個角色", [](CastPart& P) { P.actor = 40; }); part("表面：從第 500 條曲線開始", [](CastPart& P) { P.band[1].comp = 500; }); part("表面：材質從第 3000 個開始", [](CastPart& P) { P.mat = 3000; }); part("表面：第 200 個材質槽", [](CastPart& P) { P.mesh.aux[7] = 200; });
    tress("頭髮：一根分成六萬段", [](CastHair& h) { h.segs = 65535; }); tress("頭髮：一根分成 0 段", [](CastHair& h) { h.segs = 0; }); tress("頭髮：第 900 根骨頭", [](CastHair& h) { h.bone = 900; }); tress("頭髮：第 40 個角色", [](CastHair& h) { h.actor = 40; }); tress("頭髮：第 3000 個材質", [](CastHair& h) { h.mat2 = 3000; }); tress("頭髮：從第 500 條曲線開始", [](CastHair& h) { h.comp = 500; });
    return B;
}
// ───────────────────────────── 隨便改 ─────────────────────────────
u32 odd(Rng& r) { static const u32 K[] = {0, 1, 2, 0x7f, 0xff, 0x100, 0x7fff, 0x8000, 0xffff, 0x10000, 0xfffff, 0x100000, 0xffffff, 0x1000000, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff, 0x7fc00000, 0x7f800000, 0xff800000, 0x7149f2ca, 0xf149f2ca, 0x0da24260, 0x3f800000, 0xbf800000, 0x00000001}; return r.next() % 5 ? K[r.next() % (sizeof K / 4)] : r.next(); }      // 後面幾個是不是數字的數、無限大、正負一乘十的三十次方、很小的數
std::string twist(const std::string& s, const std::string& other, Rng& r) {
    std::string q = s; for (u32 n = 1 + r.next() % 3; n--;) { const size_t N = q.size(); if (!N) { q = other; continue; } const size_t a = r.next() % 3 ? r.next() % mmin(N, (size_t)80) : r.next() % N, len = 1 + r.next() % (r.next() % 2 ? 8 : 200); switch (r.next() % 9) {      // 三次有兩次改前面八十個位元組：個數都在那裡
        case 0: q[a] ^= (char)(1 << r.next() % 8); break; case 1: q[a] = (char)r.next(); break; case 2: q.resize(r.next() % 4 ? r.next() % N : mmin(N, a)); break; case 3: for (size_t i = 0; i < len; i++) q += (char)r.next(); break;
        case 4: case 5: { const u32 v = odd(r); const size_t w = r.next() % 2 ? 4 : 2; if (a + w <= N) memcpy(&q[a], &v, w); break; } case 6: { const size_t b = r.next() % N, m = mmin(len, mmin(N - a, N - b)); memmove(&q[a], &q[b], m); break; }
        case 7: { const char v = r.next() % 2 ? (char)0xff : 0; for (size_t i = a; i < mmin(N, a + len); i++) q[i] = v; break; } default: if (!other.empty()) { const size_t b = mmin(a, other.size()); q = q.substr(0, a) + other.substr(b); } } } return q;
}
// 挑一包改壞（或換個編號、換個種類），放回去。real：真的場景只帶著看得懂這一包需要的，才跑得快
Pieces spoil(const Pieces& F, bool real, Rng& r, char* what, size_t room, const char* name) {
    Pieces P; const LivePiece& q = F[r.next() % F.size()]; const LivePiece& other = F[r.next() % F.size()]; snprintf(what, room, "%s 的第 %u-%u 包", name, q.kind, q.index);
    if (real) { for (auto& p : F) if (&p != &q && (p.kind == PK_HEAD || p.kind == PK_ITEMS || (p.kind == PK_GRID && q.kind == PK_GRID) || (p.kind == PK_TIME && q.kind > PK_TIME && q.kind <= PK_HAIR) || (p.kind == PK_PLANT && p.index == q.index && q.kind == PK_LEAFLIGHT))) P.push_back(p); } else for (auto& p : F) if (&p != &q) P.push_back(p);
    LivePiece b = q; if (r.next() % 12) b.data = twist(q.data, other.kind == q.kind || r.next() % 4 == 0 ? other.data : q.data, r); else if (r.next() % 2) b.index = odd(r); else b.kind = r.next() % 16; P.insert(P.begin() + (long)(r.next() % 3 ? P.size() : r.next() % (P.size() + 1)), b); if (r.next() % 20 == 0) P.push_back(q); if (r.next() % 20 == 0) P.erase(P.begin() + (long)(r.next() % P.size())); return P;
}
#ifndef FUZZ_MAIN
}  // namespace
TEST(r_small, "壞掉的包 好的那一份全部收得下來") { const std::string s = receive(small()); CHECK(s.empty(), "%s", s.c_str()); size_t kinds = 0; for (u32 k = 0; k < PK_COUNT; k++) for (auto& q : small()) if (q.kind == k) { kinds++; break; } CHECK(kinds == PK_COUNT, "只有 %zu 種", kinds); }

TEST(r_fan, "壞掉的包 三角形全部擠在一個頂點的網格：不陪它找缺口") { const std::string d = encodeGeo(fan()); GeoQ g; CHECK(!decodeGeo(d.data(), d.size(), g), "收下了 %zu 個三角形", g.tris()); }
TEST(r_bomb, "壞掉的包 一點點資料說自己有很多：不多要記憶體，馬上說讀不懂") {
    const Cost base = apart([] { receive(small()); }); f64 mb = 0, sec = 0;
    for (auto& b : bombs()) { const Pieces P = with(b.kind, b.index, b.d); const Cost c = apart([&] { receive(P); }); mb = mmax(mb, c.mb - base.mb); sec = mmax(sec, c.sec); CHECK(c.ok, "%s（%zu 個位元組）：%s", b.what, b.d.size(), c.how.c_str()); CHECK(c.mb - base.mb < 400, "%s（%zu 個位元組）：多要了 %.0f MB", b.what, b.d.size(), c.mb - base.mb); CHECK(c.sec < 8, "%s（%zu 個位元組）：%.1f 秒", b.what, b.d.size(), c.sec); }
    LOG("    最多多要 %.0f MB、最久 %.2f 秒", mb, sec);
}
TEST(r_lies, "壞掉的包 編號指到沒有的東西、大小不是數字：一定拒收") {
    const std::vector<Bomb> B = lies(); const std::vector<Cost> c = apart((int)B.size(), [&](int i) { const Bomb& b = B[(size_t)i]; _exit(receive(with(b.kind, b.index, b.d)).empty() ? 3 : 0); }, 20);
    for (size_t i = 0; i < B.size(); i++) CHECK(c[i].ok, "%s：%s", B[i].what, c[i].how == "結束代碼 3" ? "收下了" : c[i].how.c_str());
}
TEST(r_order, "壞掉的包 時間軸比表面和頭髮晚到，先到的還在") {
    LiveLoad W; for (u32 kind : {PK_HEAD, PK_PART, PK_HAIR, PK_TIME}) for (auto& q : small()) if (q.kind == kind) CHECK(W.take(q.kind, q.index, q.data.data(), q.data.size()), "第 %u-%u 包解不開", q.kind, q.index);
    CHECK(W.cast.parts.size() == 2 && W.cast.hairs.size() == 2 && W.cast.bones.size() == 4, "表面 %zu 塊、頭髮 %zu 叢、骨頭 %zu 根", W.cast.parts.size(), W.cast.hairs.size(), W.cast.bones.size());
}
TEST(r_layer, "壞掉的包 光點少了一層：問地面多高、附近多亮，不會讀到別的地方") {
    Land a; a.grid[1] = {{-3, -3}, 3, {0.2, 1.6, 0.1}, {3, 2, 3}}; a.floor.assign(9, 5); a.avg.assign(54, 0.5f); CHECK(a.ground(1, 1) == 0, "只有外面那一層：地面 %g", a.ground(1, 1));
    Land b; b.grid[0] = a.grid[1]; b.floor = a.floor; b.avg = a.avg; CHECK(b.ground(1, 1) == 5 && fabs(b.dim(D3(0, 5, 0)) - 0.5) < 1e-6, "%g、%g", b.ground(1, 1), b.dim(D3(0, 5, 0))); CHECK(b.dim(D3(90, 5, 90)) == 1, "只有裡面那一層，站在外面：%g", b.dim(D3(90, 5, 90)));
}
// tools/fuzz.sh 的短版：沒有 AddressSanitizer 看著，只看會不會當掉、停不下來、吃掉記憶體
TEST(r_fuzz, "壞掉的包 隨便改壞兩千份：不當掉、不卡住、不吃光記憶體") {
    const int J = 4, N = 500; u32* at = (u32*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0); small(); u32* yes = at + J;
    const f64 base = apart([] {}).mb;      // Linux 把分出去之前就有的也算在它頭上：前面的測試用過兩 GB，它一開始就是兩 GB
    const std::vector<Cost> c = apart(J, [&](int j) { char what[200]; for (int k = 0; k < N; k++) { at[j] = (u32)k; Rng r((u64)(j + 1) * 1000003 + (u64)k); yes[j] += receive(spoil(small(), false, r, what, sizeof what, "小場景")).empty(); } }, 120);
    for (int j = 0; j < J; j++) { CHECK(c[(size_t)j].ok, "種子 %d 的第 %u 份：%s（tools/fuzz.sh -s %d -o %u 看得到在哪一行）", j + 1, at[j], c[(size_t)j].how.c_str(), j + 1, at[j]); CHECK(c[(size_t)j].mb - base < 900, "種子 %d 用了 %.0f MB", j + 1, c[(size_t)j].mb - base); } LOG("    %d 份裡有 %u 份還是讀得懂，最久的一組 %.1f 秒、%.0f MB", J * N, yes[0] + yes[1] + yes[2] + yes[3], c[0].sec, c[0].mb - base);
}
TEST(r_kinds, "壞掉的包 材質種類的個數和畫圖的程式一樣") { CHECK(LIVE_KINDS == K_COUNT, "%u、%u", LIVE_KINDS, (u32)K_COUNT); }

// ───────────────────────────── 上傳的檔（.i2m）：目錄和整個檔 ─────────────────────────────
// 網站收上傳、房間的上傳頁、指令列都先過 parseParcel／readParcel。收下的一定要合規矩：後面的程式（和瀏覽器）就照它說的做
std::string wrong(const Parcel& p) {
    if (!goodId(p.id) || p.title.empty() || !goodText(p.title, 240) || !goodText(p.about, 2000) || !(p.seconds >= 0 && p.seconds <= PARCEL_SECONDS) || p.pieces.empty() || p.pieces.size() > PARCEL_COUNT) return "代號、名稱、長度或包數";
    std::map<std::string, u32> by; for (auto& q : p.pieces) { if (!goodPiece(q.first) || q.second < 1 || q.second > PARCEL_PIECE) return "有一包的名字或大小"; by[q.first] = q.second; } if (by.size() != p.pieces.size() || (!p.cover.empty() && !by.count(p.cover))) return "同一包列兩次，或沒有封面那一包";
    std::string e; const Json L = Json::parse(p.list, &e); if (!e.empty() || !L.isObj() || L["format"].num() != LIVE_FORMAT || !L["pieces"].isArr() || !(L["first"].num(0) >= 0 && L["first"].num(0) <= (f64)L["pieces"].size())) return "清單"; for (auto& q : L["pieces"].a) if (!by.count(q[3].str()) || by[q[3].str()] != q[4].num()) return "清單裡的包"; return "";
}
Parcel parcelOf(const Pieces& P, std::map<std::string, std::string>& by) {
    Parcel p; p.id = "small-one"; p.title = "小小的場景"; p.about = "第一行\n第二行"; p.seconds = 1.6; std::string L; for (auto& q : P) { const std::string h = pieceName(q.data); if (by.emplace(h, q.data).second) p.pieces.push_back({h, (u32)q.data.size()}); L += strf("%s[%u,%u,0,\"%s\",%zu]", L.empty() ? "" : ",", q.kind, q.index, h.c_str(), q.data.size()); }
    p.cover = p.pieces[0].first; p.list = strf("{\"format\":%d,\"seconds\":1.6,\"fps\":24,\"size\":[1280,720],\"first\":6,\"uses\":{\"solid\":[1,9],\"cast\":[6,7,9],\"plant\":1,\"hair\":1,\"gloss\":0,\"env\":1,\"lamps\":1,\"stars\":0,\"fine\":1,\"mats\":9},\"shots\":[{\"from\":0,\"to\":1.6}],\"pieces\":[", LIVE_FORMAT) + L + "]}"; return p;
}
std::string smudge(std::string s, Rng& r) {                                   // 改壞目錄：除了改位元組，也換成寫法對、意思怪的
    static const std::string W[] = {"null", "true", "-1", "0", "1.5", "1e308", "-1e-320", "4294967296", "99999999999999999999", "[]", "{}", "\"\"", "\"\\u0000\"", "\"\\ud800\"", "\"../../x\"", "\"<b>\"", "[[[[", "]]", ",", ":", "\"format\":2,", "/*x*/", "\xff", "\xe2\x80\xae", std::string(1, 0), std::string(300, '['), std::string(5000, '9')};
    for (u32 n = 1 + r.next() % 3; n-- && !s.empty();) { const size_t N = s.size(), a = r.next() % N, len = mmin(N - a, (size_t)(1 + r.next() % 30)); switch (r.next() % 7) {
        case 0: s[a] = (char)r.next(); break; case 1: s.erase(a, len); break; case 2: s.insert(a, s.substr(r.next() % N, len)); break; case 3: s.insert(a, W[r.next() % (sizeof W / sizeof W[0])]); break; case 4: s.resize(a); break;
        default: { size_t i = s.find_first_of(":,[", a), e; if (i == std::string::npos) break; e = s.find_first_of(",]}", ++i); if (e == std::string::npos) break; s.replace(i, e - i, W[r.next() % (sizeof W / sizeof W[0])]); break; } } } return s;      // 最後一種：把一個值整個換掉
}
TEST(r_dir, "壞掉的檔 目錄隨便改兩萬份：收下的都合規矩，其他的講得出理由") {
    std::map<std::string, std::string> by; const std::string head = parcelHead(parcelOf(small(), by)).substr(8); { Parcel p; std::string e; CHECK(parseParcel(head, p, &e), "好的也不收：%s", e.c_str()); CHECK(wrong(p).empty(), "%s", wrong(p).c_str()); }
    u32 yes = 0; for (u32 k = 0; k < 20000; k++) { Rng r(k * 7919ull + 1); const std::string d = smudge(head, r); Parcel p; std::string e; const bool ok = parseParcel(d, p, &e); CHECK(ok || !e.empty(), "第 %u 份：不收，但沒有說為什麼", k); if (!ok) continue; yes++; const std::string w = wrong(p); CHECK(w.empty(), "第 %u 份：收下了，但%s不對", k, w.c_str()); Parcel q; CHECK(parseParcel(parcelHead(p).substr(8), q, &e), "第 %u 份：收下了，再寫出來就讀不懂（%s）", k, e.c_str()); } LOG("    收下 %u 份", yes);
}
TEST(r_file, "壞掉的檔 整個檔隨便改六百份：內容和名字對不上的不收") {
    std::map<std::string, std::string> by; const Parcel P = parcelOf(small(), by); const std::string path = joinPath(tmpDir(), "a.i2m"); std::string e; CHECK(writeParcel(path, P, [&](const std::string& h, std::string& d) { d = by[h]; return true; }, &e), "%s", e.c_str()); std::string all; readFile(path, all); u32 yes = 0; if (const char* to = getenv("SMALL_I2M")) writeFile(to, all);      // 小場景存一份出來：web/live/test/bad.mjs 拿它試瀏覽器那一邊
    for (u32 k = 0; k < 600; k++) { Rng r(k * 104729ull + 5); std::string d = k ? twist(all, all, r) : all; writeFile(path, d); Parcel p; e.clear(); bool same = true; const bool ok = readParcel(path, p, [&](const std::string& h, const std::string& x) { same &= pieceName(x) == h; return true; }, &e); CHECK(same, "第 %u 份：內容和名字對不上也收了", k); CHECK(ok || !e.empty(), "第 %u 份：沒有說為什麼", k); if (ok) { yes++; const std::string w = wrong(p); CHECK(w.empty(), "第 %u 份：%s不對", k, w.c_str()); } if (!k) CHECK(ok, "好的也不收：%s", e.c_str()); } LOG("    收下 %u 份", yes);
}
#else
// ───────────────────────────── 假的顯示卡：不畫，只把要搬過去的資料從頭到尾碰一遍 ─────────────────────────────
// 其餘的函式由 tools/fuzz.sh 從 gl.h 產生（什麼都不做）
[[noreturn]] void stopHere(const char* s) { fprintf(stderr, "ERROR: %s\n", s); __builtin_trap(); }
volatile u32 gSeen; u32 gId = 0;
void touch(const void* p, u64 n) { if (n > 1u << 30) stopHere("一次搬超過 1 GB"); u32 h = 0; for (u64 i = 0; i < n; i += 64) h += ((const u8*)p)[i]; if (n) h += ((const u8*)p)[n - 1]; gSeen = h; }
u32 texel(u32 f, u32 type) { const u32 n = f == GL_RGBA || f == GL_RGBA_INTEGER ? 4 : f == GL_RGB ? 3 : f == GL_RG ? 2 : 1; return type == GL_UNSIGNED_INT_2_10_10_10_REV || type == GL_UNSIGNED_INT_5_9_9_9_REV ? 4 : n * (type == GL_FLOAT || type == GL_UNSIGNED_INT ? 4 : type == GL_HALF_FLOAT || type == GL_SHORT ? 2 : 1); }
extern "C" {
unsigned gl_createTexture() { return ++gId; } unsigned gl_createBuffer() { return ++gId; } unsigned gl_createFramebuffer() { return ++gId; } unsigned gl_createVertexArray() { return ++gId; } unsigned gl_checkFramebufferStatus(unsigned) { return GL_FRAMEBUFFER_COMPLETE; } int gl_activeUniform(unsigned, int, char*, int) { return -1; }
void gl_bufferData(unsigned, const void* p, unsigned n, unsigned) { if (p) touch(p, n); } void gl_bufferSubData(unsigned, unsigned, const void* p, unsigned n) { touch(p, n); }
void gl_texStorage2D(unsigned, int, unsigned, int w, int h) { if (w < 1 || h < 1 || w > 8192 || h > 8192) stopHere("貼圖太大"); } void gl_texStorage3D(unsigned, int, unsigned, int w, int h, int d) { if (w < 1 || h < 1 || d < 1 || w > 2048 || h > 2048 || d > 2048) stopHere("立體的貼圖太大"); }
void gl_texSubImage2D(unsigned, int, int, int, int w, int h, unsigned f, unsigned type, const void* p) { if (w < 0 || h < 0) stopHere("貼圖的大小是負的"); touch(p, (u64)w * (u64)h * texel(f, type)); } void gl_texSubImage3D(unsigned, int, int, int, int, int w, int h, int d, unsigned f, unsigned type, const void* p) { touch(p, (u64)w * (u64)h * (u64)d * texel(f, type)); }
void page_fail(const char* s, int n) { throw std::runtime_error(std::string(s, (size_t)n)); } double page_now() { return nowSec() * 1000; }
int __sanitizer_install_malloc_and_free_hooks(void (*)(const volatile void*, size_t), void (*)(const volatile void*)); size_t __sanitizer_get_allocated_size(const volatile void*); void __sanitizer_set_death_callback(void (*)(void));
}
u64 gLive = 0, gTop = 0; u64 gSeedNow = 0, gTurn = 0; char gWhat[200] = "";
void got(const volatile void*, size_t n) { gLive += n; if (gLive > gTop) { gTop = gLive; if (gTop > 1400ull << 20) { gLive = 0; stopHere("用了超過 1.4 GB 的記憶體"); } } }
void gone(const volatile void* p) { if (p) gLive -= mmin((u64)__sanitizer_get_allocated_size(p), gLive); }
void lastWords();
f64 cpu() { return (f64)clock() / CLOCKS_PER_SEC; }                          // 處理器花了幾秒：機器忙的時候不會誤判
void tooLong(int) { static const char s[] = "ERROR: 一份跑了超過 40 秒，或是停住了\n"; if (write(2, s, sizeof s - 1) < 0) {} lastWords(); _exit(3); }
void lastWords() { fprintf(stderr, "重現：-s %llu -o %llu（%s）\n", (unsigned long long)gSeedNow, (unsigned long long)gTurn, gWhat); }
}  // namespace
int main(int argc, char** argv) {
    u64 seed = 1, from = 0, times = 1000, only = ~0ull; f64 slow = 6; std::vector<std::pair<std::string, Pieces>> files; for (int i = 1; i < argc; i++) { const std::string a = argv[i]; auto num = [&] { return strtoull(argv[++i], nullptr, 10); }; if (a == "-s") seed = num(); else if (a == "-n") times = num(); else if (a == "-o") only = num(); else if (a == "-t") slow = (f64)num(); else if (a == "-f") from = num(); else {
        std::string d; if (!readFile(a, d) || d.size() < 8 || memcmp(d.data(), "I2M1", 4)) { fprintf(stderr, "讀不到 %s\n", a.c_str()); return 1; } u32 n; memcpy(&n, &d[4], 4); const Json D = Json::parse(d.substr(8, n)), &L = D["list"]; std::map<std::string, std::string> by; size_t at = 8 + (size_t)n; for (auto& p : D["pieces"].a) { const size_t w = (size_t)p[1].num(); by[p[0].str()] = d.substr(at, w); at += w; }
        Pieces P; const Json in = L.isStr() ? Json::parse(L.str()) : L; for (auto& p : in["pieces"].a) P.push_back({(u32)p[0].i(), (u32)p[1].i(), 0, by[p[3].str()]}); files.push_back({a.substr(a.rfind('/') + 1), std::move(P)}); } }
    gSeedNow = seed; __sanitizer_set_death_callback(lastWords); signal(SIGPROF, tooLong); signal(SIGALRM, tooLong); { const std::string s = receive(small()); if (!s.empty()) { fprintf(stderr, "好的那一份就讀不懂：%s\n", s.c_str()); return 1; } }
    std::map<std::string, u32> why; f64 worst = 0; char what[200] = ""; u64 top = 0; __sanitizer_install_malloc_and_free_hooks(got, gone);
    if (only != ~0ull) { from = only; times = only + 1; } for (u64 k = from; k < times; k++) {
        gTurn = k; Rng r(seed * 1000003 + k); const bool real = !files.empty() && r.next() % 2; const size_t f = real ? r.next() % files.size() : 0; const Pieces P = spoil(real ? files[f].second : small(), real, r, gWhat, sizeof gWhat, real ? files[f].first.c_str() : "小場景");
        const struct itimerval most = {{0, 0}, {40, 0}}; setitimer(ITIMER_PROF, &most, nullptr); alarm(900); gTop = gLive; const u64 was = gLive; const f64 t = cpu(); const std::string s = receive(P); const f64 d = cpu() - t; std::string w; for (char c : s) if (!(c >= '0' && c <= '9')) w += c; why[s.empty() ? "收下了" : w]++; if (d > worst) { worst = d; memcpy(what, gWhat, sizeof what); } top = mmax(top, gTop - was); if (d > slow) { fprintf(stderr, "ERROR: 跑了 %.1f 秒\n", d); lastWords(); return 1; }
        if (only != ~0ull) printf("%s：%s，%.2f 秒，%.0f MB\n", gWhat, s.empty() ? "收下了" : s.c_str(), d, (f64)(gTop - was) / 1e6);
    }
    printf("種子 %llu：%llu 次，最久 %.2f 秒（%s），最多 %.0f MB；", (unsigned long long)seed, (unsigned long long)(times - from), worst, what, (f64)top / 1e6); for (auto& w : why) printf("%s %u  ", w.first.c_str(), w.second); printf("\n"); return 0;
}
#endif
