#include "render.h"
#include "page.h"

namespace i2m {
namespace {
const f64 NEAR = 0.06, FAR = 1000, HOLD = 0.05, TURN = 0.015; const int PN = 9;      // HOLD、TURN：挑選的結果可以沿用到鏡頭挪了幾公尺、轉了幾弧度
const D3 TOP[3] = {D3(1, 0, 0), D3(0, 0, 1), D3(0, 1, 0)}, XYZ[3] = {D3(1, 0, 0), D3(0, 1, 0), D3(0, 0, 1)};
static M4 slide(D3 X, D3 Y, D3 Z, f64 w, f64 h, f64 u, f64 v, f64 z1, f64 zr) { return {{(f32)(X.x / w), (f32)(Y.x / h), (f32)(-Z.x / zr), 0, (f32)(X.y / w), (f32)(Y.y / h), (f32)(-Z.y / zr), 0, (f32)(X.z / w), (f32)(Y.z / h), (f32)(-Z.z / zr), 0, (f32)(0.5 - u / w), (f32)(0.5 - v / h), (f32)(z1 / zr), 1}}; }      // 從 Z 那邊平行看過來的一張圖，寬 w、高 h，中心在 u、v：世界座標 → 0..1
D3 sideOf(D3 F) { return norm(cross(F, fabs(F.y) < 0.99 ? D3(0, 1, 0) : D3(1, 0, 0))); }
void put(f32* o, D3 v, f64 w) { o[0] = (f32)v.x; o[1] = (f32)v.y; o[2] = (f32)v.z; o[3] = (f32)w; }
void put(f32* o, f64 x, f64 y, f64 z, f64 w) { o[0] = (f32)x; o[1] = (f32)y; o[2] = (f32)z; o[3] = (f32)w; }
void put(f32* o, const M4& m) { memcpy(o, m.m, 64); }
std::string one(f64 x) { const int n = (int)round0(x * 10); return std::to_string(n / 10) + "." + std::to_string(n % 10); }      // 一位小數
}  // namespace

const Quality& quality(bool low) {
    static const Quality Q[2] = {
        {{6, 16, 34, 9, 1.3f, 22, 60, 0.35f, 0.6f, 3, 0.01f, 0.55f, 3.5f, 2e6f}, 4096, 4, 16, 2048, 0.45, 6000, 40000, 8000, 48, 22, 256, 512, 44, 128},
        {{7.5f, 24, 44, 11, 1.7f, 30, 90, 0.5f, 0.8f, 4, 0.03f, 0.55f, 4.7f, 1.2e6f}, 2048, 4, 10, 1024, 1.1, 1500, 7000, 2000, 24, 10, 128, 256, 26, 64},
    };
    return Q[low ? 1 : 0];
}

static LiveQuality rougher(LiveQuality q, f64 k) {                            // 再粗幾級：照高和省的差別繼續往下
    const LiveQuality &a = quality(false).cull, &b = quality(true).cull; for (f32 LiveQuality::*m : {&LiveQuality::leafPx, &LiveQuality::leafNear, &LiveQuality::pinnaNear, &LiveQuality::leafTri, &LiveQuality::bladePx, &LiveQuality::blade2, &LiveQuality::blade4, &LiveQuality::stemPx, &LiveQuality::stemTol, &LiveQuality::minPx, &LiveQuality::leafLow, &LiveQuality::most}) q.*m += (f32)k * (b.*m - a.*m); return q;
}

// ── 程式：先編著色器（不必等場景），場景和人物到了再放進來 ──
Renderer::Renderer(bool low, int debug, const Uses& u) : Q(quality(low)), uses_(u) {
    noiseCode();
    Defs& N = defs_; if (debug) N.add("DBG", debug); if (u.gloss) N.add("GLOSS", 1).add("STEPS", Q.march).add("ENVN", Q.march > 12 ? 12 : 7).add("RAYS", Q.march > 12 ? 6 : 4); if (u.lamps) N.add("LAMPS", 1); gMatBlocks = matBlocks((size_t)u.mats); if (u.mats > 160) N.add("MATS", (int)(gMatBlocks * MATS_BLOCK));
    solidS_ = program("solid.vert.glsl", "none.frag.glsl", Defs().add("SHADOW", 1).s); for (Prog*& p : shadowKit_.solid) p = solidS_; shadowKit_.push = true; for (int x : u.solid) if (x < 18) gbuf_.solid[x] = program("solid.vert.glsl", "solid.frag.glsl", Defs().add("KIND", x).with(N).s);
    if (u.plant) { const struct { LiveShape a, b, c; const char* d; } P[] = {{LS_LEAF7, LS_LEAF7, LS_LEAF7, "LEAF7"}, {LS_LEAF13, LS_LEAF13, LS_LEAF13, "LEAF13"}, {LS_LEAF2, LS_LEAF2, LS_LEAF2, "LEAF2"}, {LS_LEAF1, LS_LEAF1, LS_LEAF1, "LEAF1"}, {LS_PINNA, LS_PINNA, LS_PINNA, "PINNA"}, {LS_STEM, LS_STEM, LS_STEM, "STEM"}, {LS_BLADE4, LS_BLADE2, LS_BLADE1, "BLADE"}, {LS_FUZZ, LS_FUZZ, LS_FUZZ, "FUZZ"}}; for (auto& p : P) { gbuf_.plant[p.a] = gbuf_.plant[p.b] = gbuf_.plant[p.c] = program("plant.vert.glsl", "plant.frag.glsl", Defs().add(p.d, 1).with(N).s); shadowKit_.plant[p.a] = shadowKit_.plant[p.b] = shadowKit_.plant[p.c] = program("plant.vert.glsl", "none.frag.glsl", Defs().add(p.d, 1).add("SHADOW", 1).s); } }
    auto F = [](const char* n, const Defs& d = Defs()) { return program("full.vert.glsl", n, d.s); }; Defs fg; fg.add("FOG_DIV", one(Q.fogDiv)); ao_ = F("ao.frag.glsl", u.fine ? Defs().add("FINE", 1) : Defs()); far_ = F("far.frag.glsl"); { Defs d = fg; d.add("FOG_N", Q.fogN).add("NV", "1.25"); if (u.lamps) d.add("LAMPS", 1); fog_ = F("fog.frag.glsl", d); }
    light_ = F("light.frag.glsl", N.with(fg)); taa_ = F("taa.frag.glsl"); acc_ = F("acc.frag.glsl"); dofa_ = F("dofa.frag.glsl"); doft_ = F("doft.frag.glsl"); dofg_ = F("dofg.frag.glsl"); dofu_ = F("dofu.frag.glsl"); down_ = F("down.frag.glsl"); up_ = F("up.frag.glsl"); post_ = F("post.frag.glsl", N); probe_ = F("probe.frag.glsl");
    still_ = glass("solid.vert.glsl", Defs().add("KIND", 18).with(N), u.solid); if (u.env) env_ = F("env.frag.glsl");
    U_.make(sizeof D_, 0); if (u.lamps) LU_.make(sizeof L_, 2); blankD_ = tex(1, 1, F_D24); blankR_ = tex(1, 1, F_RG16F); blankA_ = tex(1, 1, F_RGBA8, {.layers = 1});
    auto smp = [](std::initializer_list<u32> kv) { const u32 s = gl_createSampler(); for (const u32* p = kv.begin(); p < kv.end(); p += 2) gl_samplerParameteri(s, p[0], p[1]); return s; };      // 影子圖有兩種讀法：比深淺（四格內插）、讀原來的深度
    const u32 cmp = smp({GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL, GL_TEXTURE_MIN_FILTER, GL_LINEAR, GL_TEXTURE_MAG_FILTER, GL_LINEAR, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE}), near = smp({GL_TEXTURE_MIN_FILTER, GL_NEAREST, GL_TEXTURE_MAG_FILTER, GL_NEAREST, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE});
    for (Smp s : {tShadow, tCastS}) gl_bindSampler((unsigned)SMP[s].n, cmp); for (Smp s : {tShadowD, tCastD}) gl_bindSampler((unsigned)SMP[s].n, near);
    for (auto& q : ring_) q.b = gl_createBuffer(); pr_.x = tex(PN, PN, F_RGBA8); pr_.f = fbo({&pr_.x}); pr_.b = gl_createBuffer(); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, pr_.b); gl_bufferData(GL_PIXEL_PACK_BUFFER, nullptr, PN * PN * 4, GL_STREAM_READ); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, 0);
}
// 玻璃和水。tint、add 是薄玻璃的兩道，solid 是會折射的，back 先量背面在哪
Renderer::Glass Renderer::glass(const char* vs, const Defs& d, const std::vector<int>& g) const { Glass o; auto P = [&](const Defs& e) { return program(vs, "clear.frag.glsl", e.s); }; if (has(g, 18)) { o.tint = P(d.with(Defs().add("TINT", 1))); o.add = P(d); } if (has(g, 19)) { o.solid = P(d.with(Defs().add("SOLID", 1))); o.back = P(d.with(Defs().add("BACK", 1))); } return o; }
void Renderer::people() {
    if (castS_) return; const char* vs = "cast.vert.glsl"; const Defs& N = defs_; auto F = [](const char* n, const Defs& d = Defs()) { return program("full.vert.glsl", n, d.s); }; moving_ = glass(vs, Defs().add("MOVING", 1).with(N), uses_.cast); Prog* z = nullptr; for (int x : uses_.cast) if (x < 18) { castK_[x] = program(vs, "cast.frag.glsl", Defs().add("KIND", x).with(N).s); const bool own = x == 6 || x == 9; Prog*& q = own ? castZ_[x] : z; if (!q) q = program(vs, "castz.frag.glsl", Defs().add("KIND", own ? x : 0).with(N).s); castZ_[x] = q; } if (has(uses_.cast, 9)) lining_ = program(vs, "cast.frag.glsl", Defs().add("KIND", 9).add("LINING", 1).with(N).s);
    castS_ = program(vs, "none.frag.glsl", Defs().add("SHADOW", 1).s); slabP_ = program(vs, "slab.frag.glsl", Defs().add("SHADOW", 1).add("SLAB", 1).s); fillP_ = F("fill.frag.glsl"); const bool big = Q.under > 64; underP_ = F("under.frag.glsl", Defs().add("DIRS", big ? 32 : 20).add("STEPS", big ? 24 : 16)); glowP_ = F("glow.frag.glsl"); if (!uses_.hair) return;
    hairPt_ = F("hairpt.frag.glsl"); hair_ = program("hair.vert.glsl", "hair.frag.glsl", N.s); hairS_ = program("hair.vert.glsl", "none.frag.glsl", Defs().add("SHADOW", 1).s); veilP_ = program("hair.vert.glsl", "veil.frag.glsl", Defs().add("SHADOW", 1).add("VEIL", 1).s); who_ = program("hair.vert.glsl", "who.frag.glsl", Defs().add("SHADOW", 1).add("WHO", 1).s);
}
std::vector<Prog*> Renderer::programs(Want w, const Stage* s) const {
    std::vector<Prog*> v; auto add = [&](Prog* p) { if (p && std::find(v.begin(), v.end(), p) == v.end()) v.push_back(p); }; if (w == CAST) { for (Prog* p : castK_) add(p); for (Prog* p : castZ_) add(p); for (Prog* p : {lining_, moving_.tint, moving_.add, moving_.solid, moving_.back, castS_, slabP_, fillP_, underP_, glowP_, hairPt_, hair_, hairS_, veilP_, who_}) add(p); return v; }
    u32 has = s ? 0 : ~0u; if (s) for (auto& m : s->S.models) { const u8* c = m.classes; auto on = [&](LiveKind k, std::initializer_list<LiveShape> l) { if (c[k]) for (LiveShape x : l) has |= 1u << x; }; on(LK_LEAF, {LS_LEAF7, LS_LEAF2, LS_LEAF1}); on(LK_IVY, {LS_LEAF13, LS_LEAF7, LS_LEAF2, LS_LEAF1}); on(LK_PINNA, {LS_PINNA, LS_LEAF2, LS_LEAF1}); on(LK_STEM, {LS_STEM}); on(LK_BLADE, {LS_BLADE4}); on(LK_FUZZ, {LS_FUZZ}); }
    auto plants = [&](const Kit& k) { for (int i = 1; i < LS_COUNT; i++) if (has >> i & 1) add(k.plant[i]); }; if (w != FIRST) { add(solidS_); plants(shadowKit_); } if (w == DARK) return v;
    plants(gbuf_); if (w == REST) { add(acc_); add(probe_); return v; } for (Prog* p : gbuf_.solid) add(p); for (Prog* p : {still_.tint, still_.add, still_.solid, still_.back, env_, far_, ao_, fog_, light_, taa_, dofa_, doft_, dofg_, dofu_, down_, up_, post_}) add(p); return v;
}

// ── 太陽的影子圖 ── 太陽不動，所以只畫一次；三角形很多，每一格畫一小份（一口氣送太多，手機會以為顯示卡當了）。框子蓋住走得到的範圍，再往外十六公尺
// 框子外面（遠處的房子）另外有一張粗的：範圍大四倍，只畫實心的東西，放在同一張貼圖上面多出來的那四分之一（shadow.glsl 的 sunFar）。沒有它，遠處的房子不會擋住自己的窗框，逆光時會有幾條很亮的直線
const f64 WIDE = 4;
void Renderer::constants(const Box& b) {
    put(D_.sun, W.sunDir, W.sunSize * RAD); put(D_.sunE, W.sunE, 0); put(D_.avg, W.skyAvg, 0); const f64* f = W.fog; put(D_.fogA, f[0], f[1], f[2], f[3]); put(D_.fogB, f[4], f[5], f[6], f[7]); const f64 h = b.h, z = b.z, u = b.uv[0], v = b.uv[1];
    const M4 M = {{(f32)(sx_.x / (2 * h)), (f32)(sy_.x / (2 * h)), (f32)(-sun_.x / (2 * z)), 0, (f32)(sx_.y / (2 * h)), (f32)(sy_.y / (2 * h)), (f32)(-sun_.y / (2 * z)), 0, (f32)(sx_.z / (2 * h)), (f32)(sy_.z / (2 * h)), (f32)(-sun_.z / (2 * z)), 0, (f32)(0.5 - u / (2 * h)), (f32)(0.5 - v / (2 * h)), (f32)(0.5 + dot(sun_, b.c) / (2 * z)), 1}}; put(D_.sunVP, M); put(D_.shadow, 2 * h / Q.shadow, Q.shadow, 2 * z, 1 / WIDE);
}
void Renderer::scene(Stage* s) {
    noise();                                                                  // 先畫好：畫到一半才第一次用，會把畫布換掉
    if (job_) { drop(job_->x); drop(job_->f); delete job_->view; if (job_->s != S_) job_->s->free(); delete job_; } sun_ = norm(W.sunDir); sx_ = norm(cross(D3(0, 1, 0), sun_)); sy_ = cross(sun_, sx_);
    const Land::Grid& g = W.land.grid[0]; const f64 ex = (g.n[0] - 1) * g.step / 2, ez = (g.n[2] - 1) * g.step / 2, h = fmax(ex, ez) + 16; Box b; b.c = D3(g.lo[0] + ex, W.land.mean + 2, g.lo[1] + ez); const bool own = W.sunBox[2] > 0; b.h = own ? W.sunBox[2] : h; b.z = h * 1.5; b.uv[0] = own ? W.sunBox[0] : dot(sx_, b.c); b.uv[1] = own ? W.sunBox[1] : dot(sy_, b.c);
    job_ = new Job{s, b, tex(Q.shadow, Q.shadow * 5 / 4, F_D24), Fbo(), new View(s, 1, &W)}; job_->f = fbo({}, &job_->x);
}
f64 Renderer::shadowStep(f64 most) {
    if (!job_) return 1; Job& J = *job_; const Frame keep = D_; Box box = J.box; if (J.far) box.h *= WIDE, box.z *= WIDE; constants(box); D_.cam[3] = 0; send();
    if (!J.cut) { const f64 h = box.h, u = J.box.uv[0], v = J.box.uv[1]; auto P = [](D3 n, f64 w) { return Plane{{n.x, n.y, n.z, w}}; }; const Plane pl[4] = {P(sx_, h - u), P(-sx_, h + u), P(sy_, h - v), P(-sy_, h + v)}; const LiveQuality q{3.5f, 1e9f, 1e9f, 1e9f, 0.9f, 12, 1e9f, 0.15f, 1, 1, 0}; J.view->cull(pl, 4, nullptr, Q.shadow / (2 * h) / (J.far ? 2 : 1), q, 2, Q.cull.soft); J.tri = J.view->split(most); J.cut = true; }
    Kit kit = shadowKit_; if (J.far) for (Prog*& p : kit.plant) p = nullptr;
    W.blow(0); to(J.f); state(ST_DEPTH | ST_WRITE | ST_OFFSET); if (!J.at && !J.far) gl_clear(GL_DEPTH_BUFFER_BIT); if (J.far) viewAt(0, Q.shadow, Q.shadow, Q.shadow / 4); else viewAt(0, 0, Q.shadow, Q.shadow); size_t e = J.at; f64 n = 0; while (e < J.tri.size() && (e == J.at || n + J.tri[e] <= most)) n += J.tri[e++]; J.view->draw(kit, J.at, e); J.at = e; if (J.at < J.tri.size()) { D_ = keep; return ((J.far ? 0.8 : 0) + (f64)J.at / (f64)J.tri.size() * (J.far ? 0.2 : 0.8)) * 0.999; } if (!J.far) { J.far = true; J.cut = false; J.at = 0; D_ = keep; return 0.8; } constants(J.box);
    Stage* old = S_; S_ = J.s; for (int i = 0; i < 36; i++) D_.vol[i] = (f32)W.volU[i]; delete view; view = new View(S_, 0, &W); held_.on = false; leaf_ = 0; occForget(); drop(shadow_); shadow_ = J.x; todo_.clear(); delete side_; side_ = J.view; lampsUp(side_); envUp(); drop(J.f); delete job_; job_ = nullptr; k.age = mmin(k.age, 3); if (old) old->free(); return 1;
}

// ── 哪些髮絲從外面看得到 ── 影片裡挑幾個時刻，從四面八方對著每一叢頭髮各照一張，每一點記下「這是第幾根」。身體照樣擋住，衣服不算（會飄開）。做一點、還有就回 true
bool Renderer::comb(People& H) {
    const int N = 512, WHEN = 3, SIDE = 5, nh = (int)H.hairs.size(), all = nh * WHEN * SIDE; if (!nh) return false; Comb& B = comb_; if (!B.f.id) { B.x = tex(N, N, F_RGBA8); B.z = tex(N, N, F_D24); B.f = fbo({&B.x}, &B.z); B.px.resize(N * N * 4); B.hit.assign((size_t)(H.hairs.back().at + H.hairs.back().max), 0); for (auto& s : B.ring) { s.b = gl_createBuffer(); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, s.b); gl_bufferData(GL_PIXEL_PACK_BUFFER, nullptr, N * N * 4, GL_STREAM_READ); } gl_bindBuffer(GL_PIXEL_PACK_BUFFER, 0); }
    if (B.got < B.at && gl_syncDone(B.ring[B.got % 8].sync)) { auto& s = B.ring[B.got++ % 8]; gl_deleteSync(s.sync); s.sync = 0; gl_bindBuffer(GL_PIXEL_PACK_BUFFER, s.b); gl_getBufferSubData(GL_PIXEL_PACK_BUFFER, 0, B.px.data(), N * N * 4); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, 0); for (size_t i = 0; i < B.px.size(); i += 4) { const u32 w = B.px[i] | (u32)B.px[i + 1] << 8 | (u32)B.px[i + 2] << 16; if (w && w <= B.hit.size()) B.hit[w - 1]++; } }
    if (B.got == all) { H.keep(B.hit); drop(B.f); drop(B.x); drop(B.z); for (auto& s : B.ring) dropBuffer(s.b); B = Comb(); return false; } if (B.at == all || B.at - B.got == 8) return true;
    const int w = B.at / (nh * SIDE), h = B.at / SIDE % nh, i = B.at % SIDE * WHEN + w; if (B.at % (nh * SIDE) == 0) { H.pose(H.seconds() * (w + 0.5) / WHEN, true); H.turn(1); H.points(hairPt_, 0); H.turn(0); }
    const f64 y = 1 - (2 * i + 1.0) / (WHEN * SIDE), a = i * 2.399963229728653, r = sqrt(1 - y * y); const D3 F(r * cos(a), y, r * sin(a)), X = sideOf(F), Y = cross(X, F), ax[3] = {X, Y, F}; f64 o[6], g[4]; H.box(ax, o); H.span((size_t)h, X, Y, g);
    const Frame keep = D_; put(D_.castVP, slide(X, Y, F, g[1] - g[0] + 0.04, g[3] - g[2] + 0.04, (g[0] + g[1]) / 2, (g[2] + g[3]) / 2, o[5] + 0.3, o[5] - o[4] + 0.6)); put(D_.sun, F, 0.01); send(); to(B.f); state(ST_DEPTH | ST_WRITE | ST_COLOR); gl_clearColor(0, 0, 0, 0); gl_clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); state(ST_DEPTH | ST_WRITE); H.body(castS_, H.hairs[(size_t)h].actor); state(ST_DEPTH | ST_WRITE | ST_COLOR); H.every(who_, H.hairs[(size_t)h]); D_ = keep; send();
    auto& s = B.ring[B.at++ % 8]; gl_bindBuffer(GL_PIXEL_PACK_BUFFER, s.b); gl_readPixels(0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, 0); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, 0); s.sync = gl_fenceSync(); gl_flush(); return true;
}

// ── 會動的東西自己的影子圖：框子跟著他們走，大小固定、位置對齊格子（影子邊緣才不會抖）──
void Renderer::cast(People* p) {
    K = p; if (!K) return; if (!castD_.id) { castD_ = tex(Q.cast, Q.cast, F_D24); castF_ = fbo({}, &castD_); slab_ = tex(Q.under * 2, Q.under * 2, F_RGBA16F); slabF_ = fbo({&slab_}); body_ = tex(Q.under, Q.under, F_RGBA16F); bodyF_ = fbo({&body_}); under_ = tex(Q.under, Q.under, F_RG16F, {.linear = true}); underF_ = fbo({&under_}); }
    if (!K->hairs.empty() && !castH_.id) { castH_ = tex(Q.cast, Q.cast, F_D24); castHF_ = fbo({}, &castH_); veil_ = tex(Q.cast / 2, Q.cast / 2, F_R16F, {.linear = true}); veilF_ = fbo({&veil_}); }
    half_ = zr_ = wide_ = 0; const D3 ax[3] = {sx_, sy_, sun_}; for (int i = 0; i < 24; i++) { K->pose(K->seconds() * (i + 0.5) / 24, true); f64 b[6]; K->box(ax, b); half_ = fmax(half_, fmax((b[1] - b[0]) / 2, (b[3] - b[2]) / 2)); zr_ = fmax(zr_, b[5] - b[4]); K->box(TOP, b); wide_ = fmax(wide_, fmax((b[1] - b[0]) / 2, (b[3] - b[2]) / 2)); } wide_ = wide_ * 1.04 + 3; half_ = half_ * 1.04 + 0.05; zr_ += 9; k.age = 0;
}
void Renderer::castShadow() {
    f64 b[6]; const D3 ax[3] = {sx_, sy_, sun_}; K->box(ax, b); const f64 px = 2 * half_ / Q.cast, u = round0((b[0] + b[1]) / 2 / px) * px, v = round0((b[2] + b[3]) / 2 / px) * px, z1 = b[5] + 0.3;
    put(D_.castVP, slide(sx_, sy_, sun_, 2 * half_, 2 * half_, u, v, z1, zr_)); put(D_.cast, px, Q.cast, zr_, 0);
}
// 身體在第二張裡再畫一次，不抄第一張：抄要等第一張整張畫完，後面所有的頂點都跟著排隊（《遺跡》每一格多 0.5 毫秒）
// 頭髮畫兩次：一次和身體疊在同一張深度裡（地上的影子、頭髮自己擋自己），一次疊成「擋掉多少」（臉和衣服；本來就是柔的，一半大小、一半的根數就夠）
struct Whole { People* K; u64 was; explicit Whole(People* k) : K(k), was(k->gone) { K->gone = 0; } ~Whole() { K->gone = was; } };      // 鏡頭在誰身體裡、傘擋住頭，那一格不畫他；影子照舊，不然地上、別人身上的影子會一閃一閃，停著的時候還會整個不見
void Renderer::castMap() {
    const Whole all(K);     to(castF_); state(ST_DEPTH | ST_WRITE | ST_COLOR); gl_clear(GL_DEPTH_BUFFER_BIT); K->mesh([&](const People::Run&) { return castS_; }); if (K->hairs.empty()) return; const f64 px = 2 * half_ / Q.cast;
    to(castHF_); gl_clear(GL_DEPTH_BUFFER_BIT); K->mesh([&](const People::Run&) { return castS_; }); K->shade(hairS_, Q.hairS, 1.5 * px); to(veilF_); state(ST_COLOR | ST_BLEND); blend(GL_ONE, GL_ONE); gl_clearColor(0, 0, 0, 0); gl_clear(GL_COLOR_BUFFER_BIT); bind(tCastD, castD_); K->shade(veilP_, Q.hairS / 2, 0, 5 * px); state(ST_COLOR);
}
// 會動的東西擋住腳下多少天空光：從正上方畫一張小圖，記最低和最高到哪裡，再從每一格的地面往上看
void Renderer::groundMap() {
    const Whole all(K); f64 b[6]; K->box(TOP, b); const f64 px = 2 * wide_ / Q.under; low_[0] = round0((b[0] + b[1]) / 2 / px) * px; low_[1] = round0((b[2] + b[3]) / 2 / px) * px; low_[2] = 1 / wide_; low_[3] = wide_; const f64* l = low_;
    to(slabF_); state(ST_COLOR | ST_BLEND); gl_clearColor(1e4f, 0, 0, -1e4f); gl_clear(GL_COLOR_BUFFER_BIT); gl_blendEquationSeparate(GL_MIN, GL_MAX); K->mesh([&](const People::Run& r) { return r.kind < 18 ? &slabP_->use().set(uSlab, l[0], l[1], l[2], l[3]) : nullptr; }); gl_blendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); state(ST_COLOR);
    over(bodyF_); bind(tSlab, slab_); fillP_->use(); full(); over(underF_); bind(tSlab, body_); bind(tFloor, W.floorT); const f64 e = 0.1 + 2 * px; underP_->use().set(uSlab, l[0], l[1], l[2], l[3]).set(uSpan, b[0] - e, b[2] - e, b[1] + e, b[3] + e); full();
}

// ── 燈 ── 不動的燈，影子圖畫一次就好；每一格只填「現在多亮、在哪裡」。最照得到人物的三盞另外畫人物的影子（餐廳門口：兩盞在牆後面，第三盞才是從門裡照出來的）
void Renderer::lampsUp(View* v) {
    if (!LU_.b) return; if (!lampT_.id) {
        int n = 3; for (auto& l : W.lamps) { const bool wide = l.co <= cos(80 * RAD); const f64 e = 0.2126 * l.p.x + 0.7152 * l.p.y + 0.0722 * l.p.z; LP_.push_back({&l, e, wide ? 47 * RAD : fmax(8 * RAD, acos(l.co) + 1.5 * RAD), fmax(0.03, l.r * 2.2), fmin(120, fmax(6, sqrt(e / 2e-4))), wide, wide ? 6 : 1, -1}); }      // near 同 source.h 的 lampNear：更近的東西算在 open 裡
        std::vector<Light*> o; for (auto& l : LP_) if (l.l->move.empty()) o.push_back(&l); std::stable_sort(o.begin(), o.end(), [](const Light* a, const Light* b) { return a->e > b->e; }); for (Light* l : o) if (n + l->n <= Q.lamps + 1) { l->layer = n; n += l->n; }      // 會動的燈沒有影子圖；太多盞時，最亮的先拿
        lampT_ = tex(Q.lamp, Q.lamp, F_D24, {.layers = n}); for (int i = 0; i < n; i++) { lampZ_.push_back(layerOf(lampT_, i, true)); to(lampZ_.back()); state(ST_WRITE | ST_COLOR); gl_clear(GL_DEPTH_BUFFER_BIT); }
    }
    for (size_t i = 0; i < LP_.size(); i++) if (LP_[i].layer >= 0) for (int f = 0; f < LP_[i].n; f++) todo_.push_back({false, (int)i, f, v});
}
void Renderer::lampDraw(const Light& l, int f, View* v) {
    static const D3 AX[3][3] = {{D3(0, 1, 0), D3(0, 0, 1), D3(1, 0, 0)}, {D3(0, 0, 1), D3(1, 0, 0), D3(0, 1, 0)}, {D3(1, 0, 0), D3(0, 1, 0), D3(0, 0, 1)}}; const D3* a = AX[l.wide ? f >> 1 : 0]; const D3 w = l.wide ? a[2] : l.l->dir, F = l.wide && f & 1 ? -w : w, R = l.wide ? a[0] : sideOf(F), Up = l.wide ? a[1] : cross(R, F); const M4 VP = mul(persp(2 * l.half, 1, l.near, l.far), viewOf(l.l->at, R, Up, F));
    const Frame keep = D_; Plane pl[6]; planes(VP, pl); LiveQuality q = Q.cull; q.leafPx = 4; q.minPx = 1.5f; v->cull(pl, 6, &l.l->at, Q.lamp / (2 * tan(l.half)), q, 2); put(D_.sunVP, to01(VP)); put(D_.sun, -F, 0.01); D_.shadow[0] = 0.006f; send(); to(lampZ_[(size_t)(l.layer + f)]); state(ST_DEPTH | ST_WRITE | ST_OFFSET); gl_clear(GL_DEPTH_BUFFER_BIT); v->draw(shadowKit_); D_ = keep;
}
void Renderer::lampsAt(f64 t) {                                              // 第 t 秒：哪幾盞亮著、多亮、在哪裡
    if (!LU_.b) return; on_.clear(); for (auto& q : LP_) {
        const Lamp& l = *q.l; if (on_.size() > 15 || t < l.from || t > l.to) continue; const std::vector<f64>& A = l.k.empty() ? l.move : l.k; const f64 n = A.empty() ? 1.0 / 6 : l.k.empty() ? (f64)A.size() / 6 : (f64)A.size(), x = clamp(t * l.fps / fmax(1, n - 1), 0, 1) * (n - 1), i = floor(x), a = x - i;
        auto at = [&](const std::vector<f64>& v, int w, int o) { const f64 p = i * w + o, r = fmin((f64)v.size() - w + o, p + w); return v[(size_t)p] + (v[(size_t)r] - v[(size_t)p]) * a; }; const f64 b = l.k.empty() ? 1 : at(l.k, 1, 0); const bool m = !l.move.empty(); const D3 pos = m ? D3(at(l.move, 6, 0), at(l.move, 6, 1), at(l.move, 6, 2)) : l.at, dir = m ? norm(D3(at(l.move, 6, 3), at(l.move, 6, 4), at(l.move, 6, 5))) : l.dir;
        const size_t o = on_.size(); on_.push_back({&q, pos, q.e * b}); LampRow& r = L_.lamp[o]; put(r.at, pos, l.r); put(r.power, l.p * b, l.ci); put(r.dir, dir, l.co <= -1 ? -1 : l.co); put(r.map, q.layer, l.open.empty() ? q.near : -q.near, q.far, (q.wide ? -1 : 1) / tan(q.half)); if (l.open.size() == 256) memcpy(L_.open[o], l.open.data(), 256);
    }
    put(L_.n, (f64)on_.size(), Q.lamp, 0, 0); for (auto& r : L_.range) r[0] = -1;
}
void Renderer::lampCast() {                                                  // 人物擋住燈光：從燈往人物看，框子剛好包住他們
    const Whole all(K); if (!LU_.b || !K) return; f64 b[6]; K->box(XYZ, b); const D3 c((b[0] + b[1]) / 2, (b[2] + b[3]) / 2, (b[4] + b[5]) / 2); const f64 rad = 0.5 * len(D3(b[1] - b[0], b[3] - b[2], b[5] - b[4])) + 0.05; const Frame keep = D_;
    struct Top { int i; f64 d, s; }; std::vector<Top> top; for (size_t i = 0; i < on_.size(); i++) { const f64 d = len(c - on_[i].pos), s = on_[i].e / (d * d); if (d > rad * 1.06 && s > 2e-3) top.push_back({(int)i, d, s}); } std::stable_sort(top.begin(), top.end(), [](const Top& x, const Top& y) { return x.s > y.s; }); if (top.size() > 3) top.resize(3);      // 燈在人群中間的那種，框不起來：沒有人影
    for (size_t j = 0; j < top.size(); j++) {
        const Top& x = top[j]; const D3 at = on_[(size_t)x.i].pos, F = norm(c - at), R = sideOf(F), Up = cross(R, F); const f64 half = asin(rad / x.d), near = fmax(0.05, x.d - rad * 1.1), far = x.d + rad * 1.2 + 1; const M4 M = to01(mul(persp(2 * half, 1, near, far), viewOf(at, R, Up, F))); put(L_.cast[j], M); put(L_.range[j], x.i, near, far, 1 / tan(half));
        put(D_.castVP, M); put(D_.sun, -F, 0.01); send(); to(lampZ_[j]); state(ST_DEPTH | ST_WRITE | ST_OFFSET); gl_clear(GL_DEPTH_BUFFER_BIT); K->mesh([&](const People::Run& r) { return r.kind < 18 ? castS_ : nullptr; }); if (!K->hairs.empty()) { state(ST_DEPTH | ST_WRITE); K->shade(hairS_, Q.hairS >> (top.size() > 2 ? 3 : 1), 3 * rad / Q.lamp); }      // 三盞都要的時候，頭髮只畫四分之一、每根畫粗四倍：影子一樣密，省下來的剛好夠第三盞用
    }
    if (!top.empty()) { D_ = keep; send(); }
}

// ── 環境圖 ── 金屬、玻璃、水照得到、但畫面上看不到的那些：站在亮面附近把六面都畫一遍，攤成一張圖（第一次就好，細的那份來了不必重畫）
void Renderer::envUp() {
    const int n = (int)mmin(W.env.size(), (size_t)4); if (!env_ || envN_ >= n) return; if (!envX_.id) { envX_ = tex(Q.env, Q.env, F_RGBA16F, {.linear = true, .mips = 6, .layers = n}); auto far = [&](D3 p) { return len(p - W.first.pos); }; for (int i = 1; i < n; i++) if (far(W.env[(size_t)i]) < far(W.env[0])) std::swap(W.env[(size_t)i], W.env[0]); }
    for (int k = envN_; k < n; k++) for (int i = 0; i < 6; i++) todo_.push_back({true, k, i, nullptr});
}
void Renderer::envDraw(int e, int i) {                                        // 用自己的一套小畫布：畫面已經在播的時候也能在背後做，不弄髒它的上一格
    static const D3 F6[6][3] = {{D3(0, 0, 1), D3(0, 1, 0), D3(-1, 0, 0)}, {D3(0, 0, -1), D3(0, 1, 0), D3(1, 0, 0)}, {D3(1, 0, 0), D3(0, 0, 1), D3(0, -1, 0)}, {D3(1, 0, 0), D3(0, 0, -1), D3(0, 1, 0)}, {D3(1, 0, 0), D3(0, 1, 0), D3(0, 0, -1)}, {D3(-1, 0, 0), D3(0, 1, 0), D3(0, 0, 1)}};
    const int N = Q.env, n = envX_.d, w = W_, h = H_, age = k.age; const bool had = hasPrev_; std::swap(T_, envB_); if (T_.on) W_ = H_ = N; else { k.age = 0; resize(N, N); } Cam c; c.pos = W.env[(size_t)e]; c.R = F6[i][0]; c.U = F6[i][1]; c.F = F6[i][2]; c.fov = 90; render(c, 0, N, N, false, true);
    Fbo L = layerOf(envX_, e, false); to(L); state(ST_COLOR); auto v = [&](Uni u, D3 a) { env_->set(u, a.x, a.y, a.z, 0); }; env_->use(); v(uR, c.R); v(uUp, c.U); v(uF, c.F); env_->set(uSize, N); bind(tHdr, T_.hdr); bind(tDepth, T_.Z); bind(tNr, T_.N); full(); drop(L);
    if (e == n - 1 && i == 5) wipe(T_); std::swap(T_, envB_); W_ = w; H_ = h; k.age = age; hasPrev_ = had; if (i == 5) { mips(envX_); envT_ = envX_; envN_ = e + 1; put(&D_.env[e * 4], W.env[(size_t)e], 0); }
}
f64 Renderer::prepStep(int envs) { all_ = mmax(all_, todo_.size()); if (todo_.empty()) { all_ = 0; return 1; } if (todo_.front().env && todo_.front().a >= envs) return 1; const Todo q = todo_.front(); todo_.erase(todo_.begin()); if (q.env) envDraw(q.a, q.b); else lampDraw(LP_[(size_t)q.a], q.b, q.v); return todo_.empty() ? 1 : 1 - (f64)todo_.size() / (f64)all_; }

// ── 跟著解析度的畫布 ──
void Renderer::wipe(Bufs& T) {
    for (Fbo* f : {&T.gF, &T.farF, &T.aoF, &T.fogF, &T.hdrF, &T.hF[0], &T.hF[1], &T.accF[0], &T.accF[1], &T.dcF, &T.dtF[0], &T.dtF[1], &T.dgF, &T.doF, &T.seenF, &T.gF2, &T.gbackF}) drop(*f); for (Fbo& f : T.blF) drop(f); for (Tex& t : T.bl) drop(t);
    for (Tex* t : {&T.A, &T.N, &T.E, &T.V, &T.Z, &T.ao, &T.fog, &T.hdr, &T.h[0], &T.h[1], &T.far, &T.acc[0], &T.acc[1], &T.dc, &T.dt[0], &T.dt[1], &T.df, &T.dn, &T.dout, &T.seen, &T.gz, &T.gback}) drop(*t); T = Bufs();
}
void Renderer::resize(int w, int h) {                                          // 上一格的畫面縮放過去接著用：換大小的那一刻不會忽然變糊、出現鋸齒，再慢慢修好
    Bufs& T = T_; const int o = 1 - (k.frame & 1); Tex last; Fbo lastF; if (T.on && k.age > 0 && fabs((f64)w * H_ / ((f64)h * W_) - 1) < 0.02) { std::swap(last, T.h[o]); std::swap(lastF, T.hF[o]); } wipe(T); look_ = nullptr; W_ = w; H_ = h; const TexOpt L{.linear = true}; auto up = [](int a, int b) { return (a + b - 1) / b; };
    T.A = tex(w, h, F_RGBA8); T.N = tex(w, h, F_RGB10A2); T.E = tex(w, h, F_R11F); T.V = tex(w, h, F_RG16F); T.Z = tex(w, h, F_D24); T.ao = tex(w >> 1, h >> 1, F_R8, L); T.fog = tex(up(w, Q.fogDiv), up(h, Q.fogDiv), F_RGBA16F, L); T.hdr = tex(w, h, F_RGBA16F, L); for (Tex& t : T.h) t = tex(w, h, F_RGBA16F, L); T.far = tex(up(w, 8), up(h, 8), F_RGBA8);
    T.gF = fbo({&T.A, &T.N, &T.E, &T.V}, &T.Z); T.farF = fbo({&T.far}); T.aoF = fbo({&T.ao}); T.fogF = fbo({&T.fog}); T.hdrF = fbo({&T.hdr}); for (int i = 0; i < 2; i++) T.hF[i] = fbo({&T.h[i]}); for (int a = w >> 1, b = h >> 1; T.nb < 6 && a > 4 && b > 4; T.nb++, a >>= 1, b >>= 1) { T.bl[T.nb] = tex(a, b, F_R11F, L); T.blF[T.nb] = fbo({&T.bl[T.nb]}); } T.on = true; if (last.id) { stretch(lastF, T.hF[o]); drop(lastF); drop(last); } else { occForget(); k.age = 0; }
}

// ── 上一兩格的深度讀回來（不等顯示卡：好了才拿）──
// 沒有讀就丟掉的那一份，n 歸零：下次用之前重新配置。直接再寫進去的話，瀏覽器每次都會警告「還沒讀就又寫了」，滿 256 次以後，真正的錯也不再回報
void Renderer::occForget() { hasOcc_ = false; for (auto& q : ring_) if (q.sync) { gl_deleteSync(q.sync); q.sync = 0; q.n = 0; } }
void Renderer::occPoll() {
    Seen* best = nullptr; for (auto& q : ring_) if (q.sync && gl_syncDone(q.sync)) { gl_deleteSync(q.sync); q.sync = 0; Seen* old = &q; if (!best || q.frame > best->frame) std::swap(old, best); if (old) old->n = 0; } if (!best) return; if (hasOcc_ && best->frame <= occ_.frame) { best->n = 0; return; }
    if (read_.size() < best->n) read_.resize(best->n); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, best->b); gl_getBufferSubData(GL_PIXEL_PACK_BUFFER, 0, read_.data(), best->n); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, 0); S_->K[0].depth(read_.data(), (u32)best->w, (u32)best->h, hasOcc_ && best->stay && best->stay == occ_.stay); occ_ = *best; hasOcc_ = true;
}
void Renderer::occSend(const M4& vp, const Cam& c, f64 px, f64 py) {
    Seen* q = nullptr; for (auto& r : ring_) if (!r.sync) { q = &r; break; } if (!q) return; const int w = T_.far.w, h = T_.far.h; const u32 n = (u32)(w * h * 4); over(T_.farF); bind(tDepth, T_.Z); bind(tNr, T_.N); bind(tVel, T_.V); far_->use(); full();
    gl_bindBuffer(GL_PIXEL_PACK_BUFFER, q->b); if (q->n != n) { gl_bufferData(GL_PIXEL_PACK_BUFFER, nullptr, n, GL_STREAM_READ); q->n = n; } gl_readPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, 0); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, 0); q->sync = gl_fenceSync(); gl_flush(); q->vp = vp; q->pos = c.pos; q->R = c.R; q->U = c.U; q->F = c.F; q->locks.clear(); if (K) for (auto& h : K->hairs) for (auto& l : h.locks) q->locks.push_back(Vec4(l.c.v3(), (f32)l.r)); q->px = px; q->py = py; q->w = w; q->h = h; q->frame = k.frame; q->stay = stay_;
}
bool Renderer::occNow(const Cam& c, const M4& P, Occ& o) const {
    const Seen& s = occ_; if (!k.occ || !hasOcc_) return false; const f64 mv = len(c.pos - s.pos); if (mv > 0.6 || dot(c.F, s.F) < 0.8) return false; o = {s.vp, s.px, s.py, mv, HOLD * (1 + 2 * lean_) + 0.02, {0, 0, 0, 0}};
    for (int i = 0; i < 4; i++) {                                              // 現在的四個角落在那一格的哪裡：超出去多少，那一邊就有多寬是不知道的
        const D3 d = c.F + c.R * ((i & 1 ? 1 : -1) / P[0]) + c.U * ((i & 2 ? 1 : -1) / P[5]); const f64 z = dot(d, s.F); if (z < 0.1) return false; const f64 x = dot(d, s.R) / z * s.px, y = dot(d, s.U) / z * s.py;
        o.side[0] = fmax(o.side[0], -1 - x); o.side[1] = fmax(o.side[1], x - 1); o.side[2] = fmax(o.side[2], -1 - y); o.side[3] = fmax(o.side[3], y - 1);
    }
    return true;
}

// ── 某一點有多遠 ── 讀回一小塊深度，取中間偏近的值（葉縫裡的背景才不會搶走焦點）
bool Renderer::ask(f64 u, f64 v, int who) { if (pr_.ask || pr_.sync || !T_.on) return false; pr_.ask = true; pr_.u = u; pr_.v = v; pr_.who = who; return true; }
bool Renderer::answer(int* who, f64* z) {
    bool got = false; if (pr_.sync) {
        if (!gl_syncDone(pr_.sync)) return false; gl_deleteSync(pr_.sync); pr_.sync = 0; u8 d[PN * PN * 4]; f64 s[PN * PN]; gl_bindBuffer(GL_PIXEL_PACK_BUFFER, pr_.b); gl_getBufferSubData(GL_PIXEL_PACK_BUFFER, 0, d, sizeof d); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, 0); for (int i = 0; i < PN * PN; i++) s[i] = (d[i * 4] * 65536 + d[i * 4 + 1] * 256 + d[i * 4 + 2]) / 16777215.0; std::sort(s, s + PN * PN);
        const f64 m = s[(int)(PN * PN * 0.35)]; *who = pr_.who; *z = m >= 0.99999 ? -1 : 2 * NEAR * FAR / (FAR + NEAR - (2 * m - 1) * (FAR - NEAR)); got = true;
    }
    if (pr_.ask && T_.on && hasPrev_) { pr_.ask = false; to(pr_.f); state(ST_COLOR); bind(tDepth, T_.Z); probe_->use().set(uAt, floor(pr_.u * W_), floor(pr_.v * H_), PN >> 1, 0); full(); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, pr_.b); gl_readPixels(0, 0, PN, PN, GL_RGBA, GL_UNSIGNED_BYTE, 0); gl_bindBuffer(GL_PIXEL_PACK_BUFFER, 0); pr_.sync = gl_fenceSync(); gl_flush(); } return got;
}

// ── 景深、細修、玻璃的畫布：第一次用到才開 ──
const Tex& Renderer::lensDof(const Tex& src, const Cam& c, f64 ppm) {
    Bufs& T = T_; if (!T.dc.id) { const int w = W_ >> 1, h = H_ >> 1, a = (w + 7) / 8, b = (h + 7) / 8; const TexOpt L{.linear = true}; T.dc = tex(w, h, F_RGBA16F, {.linear = true, .mips = 3}); for (Tex& t : T.dt) t = tex(a, b, F_RG16F); T.df = tex(w, h, F_RGBA16F, L); T.dn = tex(w, h, F_RGBA16F, L); T.dout = tex(W_, H_, F_RGBA16F, L); T.dcF = fbo({&T.dc}); for (int i = 0; i < 2; i++) T.dtF[i] = fbo({&T.dt[i]}); T.dgF = fbo({&T.df, &T.dn}); T.doF = fbo({&T.dout}); }
    const f64 m = c.lens * ppm / c.focus * 0.5, most = fmin(28, H_ * 0.028); auto L = [&](Prog* p) { p->use().set(uLens, m, c.focus, most, Q.dof); }; over(T.dcF); bind(tSrc, src); bind(tDepth, T.Z); L(dofa_); full(); mips(T.dc); over(T.dtF[0]); bind(tC, T.dc); doft_->use().set(uGrow, 0); full(); over(T.dtF[1]); bind(tC, T.dt[0]); doft_->use().set(uGrow, ceil(most / 8)); full();
    over(T.dgF); bind(tC, T.dc); bind(tTile, T.dt[1]); L(dofg_); full(); over(T.doF); bind(tSrc, src); bind(tDepth, T.Z); bind(tF, T.df); bind(tNr, T.dn); bind(tC, T.dc); bind(tTile, T.dt[1]); L(dofu_); full(); return T.dout;
}
// 玻璃和水：先把不透明的畫面抄一份給它們看，再由會折射的畫到薄玻璃
void Renderer::glassPass() {
    Bufs& T = T_; if (!T.seen.id) { T.seen = tex(W_, H_, F_RGBA16F, {.linear = true}); T.gz = tex(W_, H_, F_D24); T.gback = tex(W_, H_, F_RGBA16F); T.seenF = fbo({&T.seen}); T.gF2 = fbo({&T.hdr}, &T.gz); T.gbackF = fbo({&T.gback}, &T.gz); }
    copy(T.hdrF, T.seenF); lit(); bind(tDepth, T.Z); bind(tNr, T.N); bind(tSeen, T.seen); bind(tFog, T.fog); const size_t N = view->draws.size(); auto draw = [&](u32 g, Prog* p, Prog* q, size_t from = 0, size_t end = ~(size_t)0) { if (p && from < N) { Kit kit; kit.solid[g] = p; view->draw(kit, from, end); } if (q && K && !k.nobody && end > N) K->mesh([&](const People::Run& r) { return r.kind == g ? q : nullptr; }, from < N ? ~(size_t)0 : from - N); };
    if (still_.solid || moving_.solid) { to(T.gbackF); state(ST_DEPTH | ST_WRITE | ST_COLOR); gl_clearColor(0, 0, 0, 0); gl_clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); draw(19, still_.back, moving_.back); } bind(tBack, T.gback); to(T.gF2); state(ST_DEPTH | ST_WRITE | ST_COLOR); gl_clear(GL_DEPTH_BUFFER_BIT); draw(19, still_.solid, moving_.solid);
    // 薄玻璃由遠到近，一塊一塊來：先把後面的畫面乘上它的顏色，再加上它自己的反光。全部乘完才一起加的話，門裡面那一塊的反光沒有穿過門，隔著深色的門看就是一個發亮的盒子
    const Vec3 eye(D_.cam[0], D_.cam[1], D_.cam[2]); std::vector<std::pair<f32, size_t>> v; for (size_t i = 0; still_.add && i < N; i++) if (const LiveDraw& d = view->draws[i]; d.shape == LS_SOLID && (d.matKind & 31) == 18) v.push_back({-d.d, i}); if (moving_.add && K && !k.nobody) for (size_t i = 0; i < K->parts.size(); i++) for (auto& r : K->parts[i].runs) if (r.kind == 18) { v.push_back({-len(K->now.root[(size_t)K->parts[i].actor].p - eye), N + i}); break; }
    std::sort(v.begin(), v.end()); state(ST_DEPTH | ST_COLOR | ST_BLEND); for (auto& [d, i] : v) { blend(GL_ZERO, GL_SRC_COLOR); draw(18, still_.tint, moving_.tint, i, i + 1); blend(GL_ONE, GL_ONE); draw(18, still_.add, moving_.add, i, i + 1); } state(ST_COLOR);
}

// 光照要的貼圖：每一種固定插在一格，所以整格畫面接一次就好
void Renderer::lit() {
    const Noise& Z = noise(); bind(tN, Z.n); bind(tW, Z.w); bind(tVR, W.vol[0]); bind(tVG, W.vol[1]); bind(tVB, W.vol[2]); bind(tVS, W.volS); bind(tFloor, W.floorT); bind(tShadow, shadow_); bind(tShadowD, shadow_); const Tex& c = castH_.id ? castH_ : castD_.id ? castD_ : blankD_; bind(tCastS, c); bind(tCastD, c); bind(tSky, W.sky); bind(tLampD, lampT_.id ? lampT_ : blankA_); bind(tEnv, envT_.id ? envT_ : blankA_);
}
// 挑出看得到的東西要好幾毫秒：先把範圍放寬一點點，鏡頭只動了這麼一點點之前都不必重挑（站著看的時候只有風在動，一次也不必）
// 第 i 束頭髮在那一格是不是整束躲在後面。用它那時候的位置去查那時候的深度；從那時到現在它自己走了多遠，也算進去
bool Renderer::unseen(size_t i, D3 c, const Occ& o) const { if (i >= occ_.locks.size()) return false; const Vec4 q = occ_.locks[i]; static LiveView V; o.put(V); V.slack = (f32)(0.02 + 0.5 * len(c - D3(q.xyz()))); return S_->K[0].hidden(V, q.xyz(), q.w); }
// 盆栽擋在鏡頭和他的頭、肩膀中間（或鏡頭鑽進去了）：整盆不畫。擋到了才拿掉，讓開一掌寬才放回來，不會一格有一格沒有
__attribute__((noinline, minsize)) std::vector<u32> Renderer::pots(const Cam& c) const {
    std::vector<u32> off, cups; if (c.room[3] > 0) { const LiveScene& S = view->S->S; for (auto& [i, pot] : view->S->pots) { const LiveItem& I = S.items[i]; if (len(D3(I.c) - c.pos) > len(c.face - c.pos) + I.r + 0.5) continue; const LiveModel& M = S.models[I.model]; const f64 pad = std::find(off_.begin(), off_.end(), i) != off_.end() ? 0.1 : 0; const f32* m = I.m;
        auto local = [&](D3 p) { const D3 d = p - D3(m[3], m[7], m[11]); const f64 s = I.s * I.s; return D3((d.x * m[0] + d.y * m[4] + d.z * m[8]) / s - M.c.x, (d.x * m[1] + d.y * m[5] + d.z * m[9]) / s - M.c.y, (d.x * m[2] + d.y * m[6] + d.z * m[10]) / s - M.c.z); }; const D3 a = local(c.pos), H = D3(M.h) * 0.9 + D3(pad, pad, pad) * (1 / I.s);
        auto hits = [&](D3 q) { const D3 b = local(q); f64 lo = 0, hi = 1; for (int k = 0; k < 3; k++) { const f64 d = b[k] - a[k]; if (fabs(d) < 1e-9) { if (fabs(a[k]) > H[k]) return false; continue; } const f64 u = (-H[k] - a[k]) / d, v = (H[k] - a[k]) / d; lo = fmax(lo, fmin(u, v)); hi = fmin(hi, fmax(u, v)); } return lo < hi; };
        bool in = true; for (int k = 0; k < 3; k++) in &= fabs(a[k]) < H[k] + 0.25 / I.s; if (in || hits(c.face) || hits(c.face - D3(0, 0.2, 0) + c.R * 0.22) || hits(c.face - D3(0, 0.2, 0) - c.R * 0.22)) cups.push_back(pot); }
    for (auto& [i, pot] : view->S->pots) if (std::find(cups.begin(), cups.end(), pot) != cups.end()) off.push_back(i); }
    return off;
}
void Renderer::cull(const Cam& c, const M4& V, const M4& P, f64 ppm, bool fine, bool moved, const Occ* o) {
    const f64 more = 1 + 2 * lean_, hold = HOLD * more, turn = TURN * more; M4 wide = P; for (int i : {0, 5}) wide[i] = (f32)(1 / tan(atan(1 / (f64)P[i]) + turn)); const bool has = o; const Held& h = held_;      // 跑不動的時候範圍放得更寬，隔更久才重挑
    // 葉子畫多細：看上一次挑到多少葉子，少就畫細、多就畫粗。畫面小的時候可以再細一點：要算的像素少，而且一片葉子佔的那幾個像素在小畫面上看起來更大片。差一成半以內不動，要動也一格最多 1.5%，看不出在變；剛換鏡頭的那幾格直接換過去。停下來慢慢算的時候：洞裡的也照常畫，每一片葉子、每一根莖都照真的大小
    // 還沒有「上一次」的那一格（剛開場、剛換上細的石頭和樹）：先挑一次來數，再照數到的挑一次，不然這一格的葉子會是最粗的
    LiveQuality q = rougher(Q.cull, lean_); const f64 big = sqrt((f64)W_ * H_ / 921600); const f32 rough = q.leafPx; auto fit = [&](f32 room) { return view->leafFit((f32)(q.leafLow * fmin(1, sqrt(big))), rough, (f32)(q.most * big), room); }; const bool first = !fine && !leaf_; if (fine) { q.veil = 1; q.leafPx = 1; q.leafTri = 4; q.bladePx = 0.4f; q.stemPx = 0.1f; q.stemTol = 0.35f; q.line = 0; } else if (!first) { if (!h.fine) leaf_ = h.on && k.age > 4 ? mclamp(mclamp(leaf_, fit(1.15f), fit(0.87f)), leaf_ * 0.985f, leaf_ * 1.015f) : fit(1); q.leafPx = leaf_; }
    std::vector<u32> off = pots(c); const bool same = off == off_; off_ = off;
    k.held = same && h.on && k.hold && len(c.pos - h.pos) < hold && dot(c.F, h.F) > h.cos && dot(c.U, h.U) > h.cos && h.ppm == ppm && h.W == W_ && h.fine == fine && (h.occ || !has) && !(moved && has && k.frame - h.frame > 5 * more) && !(fine && has && occ_.frame > h.seen && k.fine <= 40) && fabsf(q.leafPx / h.leaf - 1) < 0.01f; if (k.held) return;      // 人在動：他原本擋著的地方會露出來，隔幾格重挑一次
    Plane pl[6]; planes(mul(wide, V), pl); for (int i = 0; i < 5; i++) pl[i].p[3] += hold; auto pick = [&] { view->cull(pl, 5, &c.pos, ppm, q, 1, 0, o, &off_); }; pick(); if (first) { q.leafPx = leaf_ = fit(1); pick(); } held_ = {true, c.pos, c.F, c.U, cos(turn), ppm, W_, has, fine, k.frame, has ? occ_.frame : -1, q.leafPx};
}

bool Renderer::idle() { if (road_ && !gl_syncDone(road_)) return false; if (road_) gl_deleteSync(road_); road_ = 0; return true; }
void Renderer::render(const Cam& cam0, f64 t, int outW, int outH, bool fine, bool env) {
    View* mine = env ? side_ : view;                                            // 倒影和影子用同一份挑選：主畫面的那一份，這一格挑好的、上一格挑到多少（葉子畫多細看它）都要留著
    if (!look_) fine = false;                                                  // 停下來的同時換了大小：先照播放時畫一張，當淡入的底
    if (!fine) k.fine = 0; stay_ = !fine ? 0 : k.fine ? stay_ : ++stays_; Cam cam = cam0; Bufs& T = T_; const f64 asp = (f64)outW / outH; const M4 Pm = persp(cam.fov * RAD, asp, NEAR, FAR); const int q = fine ? k.fine + 1 : k.frame % 16 + 1; f64 j[2] = {0, 0}; if (k.jitter && !env) { j[0] = (halton(q, 2) - 0.5) * 2 / W_; j[1] = (halton(q, 3) - 0.5) * 2 / H_; } M4 PJ = Pm; const bool lens = Q.dof && k.lens && cam.lens > 0; PJ[8] = (f32)(PJ[8] - j[0]); PJ[9] = (f32)(PJ[9] - j[1]);
    if (fine && lens) { const LensPt o = lensPt(k.fine); const f64 u = cam.lens * o.x, v = cam.lens * o.y; for (int i = 0; i < 3; i++) cam.pos[i] = cam0.pos[i] + cam0.R[i] * u + cam0.U[i] * v; PJ[8] = (f32)(PJ[8] - Pm[0] * u / cam.focus); PJ[9] = (f32)(PJ[9] - Pm[5] * v / cam.focus); }      // 換個位置看，對焦的那個距離不動
    const M4 V = viewOf(cam.pos, cam.R, cam.U, cam.F), VP0 = mul(Pm, V), VP = mul(PJ, V); if (!hasPrev_) { hasPrev_ = true; prevVP_ = VP0; prevPos_ = cam.pos; prevT_ = t; } const f64 ppm = H_ / (2 * tan(cam.fov * RAD / 2)); const f64 *f = W.fog, *g = W.grade;
    put(D_.VP, VP); put(D_.prev, env ? VP0 : prevVP_); put(D_.inv, inv(VP)); put(D_.cam, cam.pos, t); put(D_.room, cam.room[0], cam.room[1], cam.room[2], cam.room[3]); put(D_.eye, prevPos_, fine ? 0 : Q.cull.line); put(D_.fogC, f[8], f[9], f[10], t); put(D_.res, W_, H_, 1.0 / W_, 1.0 / H_); put(D_.misc, 1 / ppm, k.frame, g[0] * cam.exposure, ppm); put(D_.jit, j[0], j[1], prevJ_[0], prevJ_[1]);
    const bool cut = cam.cut || fabs(t - prevT_) > 0.25; if (cut) k.age = 0; if (env) put(D_.skyX, 0, 0, 0, 0); else put(D_.skyX, W.stars, W.disc ? 1 : 0, envN_, k.age > 0 ? 1 : 0); lampsAt(t); bool moved = false, other = false, has = false; Occ past; if (!env) { if (cut) { occForget(); held_.on = false; } occPoll(); has = occNow(cam, Pm, past); } if (env) D_.cast[1] = 0; else if (K) { moved = K->pose(t, cut); Plane pl[6]; planes(VP0, pl); if (K->lod(cam.pos, ppm, Q.hairPx * (1 + 0.5 * lean_), (int)(Q.hairMin / (1 + lean_)), [&](size_t i, D3 c, f64 r) { for (auto& p : pl) if (p.p[0] * c.x + p.p[1] * c.y + p.p[2] * c.z + p.p[3] < -r) return false; return !has || fine || !unseen(i, c, past); })) moved = true; other = K->turn(fine ? k.fine : 0); castShadow(); } send(); if (LU_.b) { if (!env && K) lampCast(); LU_.up(&L_, sizeof L_); }
    const f64 c0 = page_now(); W.blow(t); if (env) { Plane pl[6]; planes(VP0, pl); LiveQuality lq = Q.cull; lq.leafPx = (f32)(lq.leafPx * 1.5); side_->cull(pl, 6, &cam.pos, ppm, lq, 1); } else { cull(cam, V, Pm, ppm, fine, moved, has ? &past : nullptr); } k.cullMs = (f32)(page_now() - c0);
    auto mark = [&](int i) { if (k.probeAt) gl_mark(i); }; if (K && !env) K->light(glowP_); if (K && (moved || other)) { mark(0); if (!K->hairs.empty()) K->points(hairPt_, Q.hairS); castMap(); if (moved && k.under) { mark(1); groundMap(); } }
    mark(2); to(T.gF); state(ST_DEPTH | ST_WRITE | ST_COLOR); gl_clearColor(0, 0, 0, 0); gl_clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); lit(); if (K && !k.nobody && !env) { bind(tCastD, castD_); bind(tVeil, veil_.id ? veil_ : blankR_); state(ST_DEPTH | ST_WRITE); K->mesh([&](const People::Run& r) { return castZ_[r.kind]; }); state(ST_DEPTH | ST_COLOR | ST_SAME); K->mesh([&](const People::Run& r) { return castK_[r.kind]; }); state(ST_DEPTH | ST_WRITE | ST_COLOR); if (lining_) K->mesh([&](const People::Run& r) { return r.kind == 9 && r.shut ? lining_ : nullptr; }); if (!K->hairs.empty()) { bind(tCastD, castH_); bind(tBody, castD_); K->strands(hair_); }
        split();                                                              // 人物自己一道：和植物放在同一道的話，要等兩百萬個葉子的頂點都算完，人物才開始上色
    }
    mark(3); if (k.skip) { Kit some = gbuf_; if (k.skip & 1) for (Prog*& p : some.solid) p = nullptr; for (int i = 1; i < LS_COUNT; i++) if (k.skip >> i & 1) some.plant[i] = nullptr; mine->draw(some); } else mine->draw(gbuf_); if (k.occ && !env) occSend(VP, cam, Pm[0], Pm[5]);
    mark(4); over(T.aoF); bind(tDepth, T.Z); bind(tNr, T.N); ao_->use(); full(); mark(5); over(T.fogF); fog_->use(); full();
    const int o = k.frame & 1; mark(6); over(T.hdrF); bind(tA, T.A); bind(tE, T.E); bind(tAO, T.ao); bind(tFog, T.fog); bind(tSkyA, W.skyA); bind(tSeen, T.h[1 - o]); bind(tUnder, under_.id ? under_ : blankR_); light_->use(); if (K && !env && !k.nobody && k.under) light_->set(uUnder, low_[0], low_[1], low_[2], low_[3]); else light_->set(uUnder, 0); full(); if (env) return;
    if (still_.tint || still_.solid || moving_.tint || moving_.solid) { mark(7); glassPass(); }
    // 停下來的時候，每一格換一個角度、全部平均。前幾張還太粗（髮絲、葉子會毛一下），所以播放時的最後一張留著不動當底，疊好的慢慢淡入，看不出是哪一刻換的
    mark(8); const Tex* see = &T.h[o]; f64 in = 0; if (fine) {
        if (!T.acc[0].id) for (int i = 0; i < 2; i++) { T.acc[i] = tex(W_, H_, F_RGBA16F, {.linear = true}); T.accF[i] = fbo({&T.acc[i]}); } const int n = k.fine, w = n & 1; over(T.accF[w]); bind(tCur, T.hdr); bind(tDepth, T.Z); bind(tHist, T.acc[1 - w]);
        acc_->use().set(uKeep, n / (n + 1.0)).set(uLens, lens ? cam.lens * lensPt(n).r * ppm / cam.focus * 0.5 : 0, cam.focus, H_ * 0.028, 0); full(); k.fine++; see = &T.acc[w]; const f64 u = clamp((k.fine - 8) / 16.0, 0, 1); in = u * u * (3 - 2 * u);
    } else { over(T.hF[o]); bind(tCur, T.hdr); bind(tHist, T.h[1 - o]); bind(tVel, T.V); taa_->use().set(uKeep, k.age ? fmin(0.92, k.age / (k.age + 1.0)) : 0); full(); if (lens) { mark(9); see = &lensDof(T.h[o], cam, ppm); } look_ = see; }
    mark(10); const Tex* src = in > 0 ? see : look_; for (int i = 0; i < T.nb; i++) { over(T.blF[i]); bind(tSrc, *src); down_->use().set(uFirst, i ? 0 : 1).set(uTexel, 0.5 / T.bl[i].w, 0.5 / T.bl[i].h); full(); src = &T.bl[i]; } state(ST_COLOR | ST_BLEND); blend(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); for (int i = T.nb - 2; i >= 0; i--) { to(T.blF[i]); bind(tSrc, T.bl[i + 1]); up_->use().set(uTexel, 1.0 / T.bl[i + 1].w, 1.0 / T.bl[i + 1].h); full(); } state(ST_COLOR);
    mark(11); toScreen(scr[0], scr[1]); bind(tBloom, T.bl[0]); auto film = [&](const Tex& t, f64 sharp, f64 a) { bind(tHdr, t); post_->use().set(uP0, g[0] * cam.exposure * cam.fade, g[1], g[2], g[3]).set(uP1, g[4], g[5], g[6], g[7]).set(uLift, 0, 0, 0, 1 - a).set(uGain, 1, 1, 1, sharp).set(uOut, outW, outH); full(); };
    if (in < 1) film(*look_, k.sharp, 1); if (in > 0) { if (in < 1) state(ST_COLOR | ST_BLEND); film(*see, 0, in); state(ST_COLOR); } mark(-1);
    prevVP_ = VP0; prevPos_ = cam.pos; prevT_ = t; prevJ_[0] = j[0]; prevJ_[1] = j[1]; k.frame++; k.age++;
}

}  // namespace i2m
