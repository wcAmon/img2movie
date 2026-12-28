#include "player.h"

namespace i2m {
// 引擎檔的大小有上限。這個檔的東西一格只做一次，照小的編就好；只有挑站法時一格要叫幾十次的那幾個照快的編
#define ONCE __attribute__((noinline))
#ifdef __wasm__
#define SMALL _Pragma("clang attribute push(__attribute__((minsize)), apply_to = function)")
#define FAST_ _Pragma("clang attribute pop")
#else
#define SMALL
#define FAST_
#endif
SMALL
namespace {
const f64 PI2 = 6.283185307179586, SPEEDS[4] = {1, 0.5, 0.25, 0.1};
f64 soft(f64 dt, f64 per) { return 1 - exp(-dt * per); }                       // 每秒追上幾成（和每秒幾格無關）
f64 turnTo(f64 a, f64 b) { const f64 d = fmod(b - a, PI2); return d > PI2 / 2 ? d - PI2 : d < -PI2 / 2 ? d + PI2 : d; }
f64 spline(f64 a, f64 b, f64 c, f64 d, f64 u) { return 0.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - d) * u * u + (3 * b - a - 3 * c + d) * u * u * u); }
struct Log { f64 a, b; f64 to(f64 v) const { return log(v / a) / log(b / a) * 100; } f64 of(f64 x) const { return a * pow(b / a, x / 100); } }; const Log MM{14, 200}, STOP{22, 1.2}, FOCUS{0.3, 60};      // 拉桿是對數的：每拉一段放大同樣的倍數
}  // namespace

f64 mmOf(f64 fov) { return 12 / tan(fov * RAD / 2); }
f64 fovOf(f64 mm) { return 2 * atan(12 / mm) / RAD; }
f64 lensOf(f64 mm, f64 stop) { return stop ? mm / 2000 / stop : 0; }
f64 stopOf(const Cam& c) { return c.lens > 1e-6 ? mmOf(c.fov) / 2000 / c.lens : 0; }
Cam filmCamera(const LiveCast& C, f64 t) { int s = -1; const CastCam c = C.camera((f32)t, &s); const f64 q[4] = {c.q.x, c.q.y, c.q.z, c.q.w}; Cam o = turned(D3(c.p), q); o.fov = o.fov0 = c.fov; o.lens = c.lens; o.focus = c.focus; o.exposure = c.exposure; o.shot = s; return o; }
Cam along(const std::vector<Key>& K, f64 t) {
    const size_t n = K.size(); size_t i = 0; f64 u = 0; if (n > 1) { while (i + 2 < n && t > K[i + 1].t) i++; u = clamp((t - K[i].t) / fmax(1e-4, K[i + 1].t - K[i].t), 0, 1); }
    const Key &a = K[i ? i - 1 : 0], &b = K[i], &c = K[mmin(i + 1, n - 1)], &d = K[mmin(i + 2, n - 1)]; D3 at, to; for (int k = 0; k < 3; k++) { at[k] = spline(a.at[k], b.at[k], c.at[k], d.at[k], u); to[k] = spline(a.look[k], b.look[k], c.look[k], d.look[k], u); }
    Cam o = lookAt(at, to, mix(b.fov, c.fov, u), mix(b.exposure, c.exposure, u)); o.lens = mix(b.lens, c.lens, u); o.focus = mix(b.focus, c.focus, u); o.shot = 0; return o;
}

// ── 鏡頭 ──
D3 Player::aimed(f64 yaw, f64 pitch) const { const f64 c = cos(pitch); return {-sin(yaw) * c, sin(pitch), -cos(yaw) * c}; }
f64 Player::fit(f64 fov, f64 want) const { const f64 a = (f64)cw / ch; return a >= want ? fov : fmin(fmax(78, fov), 2 * atan(tan(fov * RAD / 2) * want / a) / RAD); }      // 螢幕比較窄：左右盡量留住，但上下最多張到 78 度
Player::Target Player::where(int i, D3* head) const { Target o; const Xf& w = now->root[(size_t)i]; const CastActor& a = cast->actors[(size_t)i]; const f64 q[4] = {w.q.x, w.q.y, w.q.z, w.q.w}; const D3 f = qrot(q, D3(0, 0, -1)); o.foot = D3(w.p); o.yaw = atan2(-f.x, -f.z); o.on = true; *head = D3(now->bone[(size_t)a.bone].pt(a.at)); return o; }
Player::Target Player::target() const {
    Target o; if (!cast || people.empty()) { o.at = o.foot = o.head = first.pos + first.F * 4; return o; } const Body& b = people[(size_t)who]; D3 h; o = where(b.i, &h); o.head = h; o.at = D3(o.foot.x, mix(o.foot.y, h.y, 0.62), o.foot.z);
    if (b.horse || kind(b.i) == MK_THING) { const f64 r = (size_t)b.i < bulk_.size() ? bulk_[(size_t)b.i] : 0; o.face = b.horse ? 0.5 : 0; o.snug = fmax(1.35, r + 0.8); o.least = fmax(0.6, r + 0.35); }      // 馬和車很長：靠近的時候以整個身體算，不要鑽進去
    return o;
}
f64 Player::eyes(const Cam& c) const { return litOn_ ? clamp((me.lit - lit(c)) * 0.7, -0.7, 1.7) : 0; }      // 在這裡，眼睛要把曝光調亮多少（e 的幾次方）
f64 Player::lit(const Cam& c) const {                                       // 這附近有多亮：走到暗處曝光慢慢跟上，像眼睛一樣
    // 看前面四個地方，算兩次，取亮的。一次只看到牆為止：牆後面是暗的，算進去的話，貼近曬到太陽的牆會整片發白。光點隔一段才有一個，離牆面最近的那個常常在牆後面，所以停在牆前面四分之三格（很靠近牆的時候會退到鏡頭後面一點）。一次照樣穿過去：站在小屋子裡，外面的亮也算一點，屋裡才不會調得和外面一樣亮
    const f64 far = land->clear(c.pos, c.pos + c.F * 7), stop = far < 6.9 ? far - land->step(c.pos) * 0.75 : 7; f64 a = 0, b = 0; for (f64 d : {0.4, 1.5, 3.5, 7.0}) { const f64 q = log(land->dim(c.pos + c.F * d)); b += q; a += d > stop ? log(land->dim(c.pos + c.F * stop)) : q; } return fmax(a, b) / 4;
}
// ── 繞著人看、跟著人走 ──
// 角度永遠聽手的，拖到哪裡都不會停。鏡頭被擋住的時候改站的地方，用兩個數說：x 靠近幾成（0 是他要的距離，1 是看頭和肩膀的一公尺多，2 是最近），y 抬高幾成（0 是他要的高度，1 是幾乎正上方，−1 是放低十六度，從傘底下看進去）。
// 每隔五度、每一種站法打一個分數（score：看不看得到頭和肩膀、是不是塞在牆裡、離別人多近、傘和門有沒有擋住），越靠近、抬得越高也扣一點；再找一條左右接得起來、加起來最好的路（plan）。
// 不是由近往外找、碰到第一個不行的就停：中間站著別人，後面空著的地方一樣選得到。真的移動有速度上限（camera 最後那一段），換站法是滑過去，不會跳
const f64 TOP = 1.4, STEP = 5 * RAD, FAST = 27, LEAP = 0.45, BLINK = 0.2;                    // 最高抬到幾度（弧度）；隔多少量一次；鏡頭一秒最多移動幾公尺、一格最多幾公尺；暗下去要幾秒
const f64 BLIND = 4; const int NX = 9, NY = 6, NS = NX * NY, WING = 12;                             // 靠近分幾級、抬高分幾級；左右各先看幾個五度
const f64 XS[NX] = {0, 0.06, 0.18, 0.35, 0.55, 0.78, 1, 1.5, 2}, YS[NY] = {-1, 0, 0.25, 0.5, 0.75, 1};
static f64 smooth(f64 x) { x = clamp(x, 0, 1); return x * x * (3 - 2 * x); }
static u64 bit(int actor) { return (u64)1 << (actor & 63); }
void Player::fresh() { if (cast && now == &pose && (t != poseT_ || cast != posed_)) { cast->stand((f32)t, pose); poseT_ = t; posed_ = cast; } }
void Player::lumps() { if (cast && lumped_ != cast) know(cast, lumpsOf(*cast)); }
void Player::know(const LiveCast* c, std::vector<Lump> v) {                   // bulk_：每個角色從中間往旁邊最長多長
    lumped_ = c; lump_ = std::move(v); bulk_.assign(c->actors.size(), 0); for (size_t a = 0; a < bulk_.size(); a++) { Box3 b; for (auto& q : lump_) if (q.actor == (int)a) { b.add(q.lo); b.add(q.hi); } if (b.valid()) bulk_[a] = 0.5 * sqrt((f64)sq(b.hi.x - b.lo.x) + (f64)sq(b.hi.z - b.lo.z)); }
    fine_.clear(); fines_.assign(lump_.size(), -1); for (auto& p : c->parts) if (kind(p.actor) == MK_THING && !p.cloth) for (size_t t = 0; t + 2 < p.mesh.idx.size(); t += 3) {
        const Mesh& M = p.mesh; const u32* e = &M.idx[t]; const Skin4& k = M.skin[e[0]]; int m = 0; for (int q = 1; q < 4; q++) if (k.w[q] > k.w[m]) m = q; const size_t n = k.j[m]; if (n >= lump_.size()) continue; if (fines_[n] < 0) { fines_[n] = (int)fine_.size(); fine_.push_back({}); } const Lump& u = lump_[n]; Vec3 g[3]; f32 far = 0;
        for (int q = 0; q < 3; q++) for (int a = 0; a < 3; a++) { const f32 w = u.hi[a] - u.lo[a]; g[q][a] = w > 1e-6f ? (M.p[e[q]][a] - u.lo[a]) / w * 16 : 0; } for (int q = 0; q < 3; q++) for (int a = 0; a < 3; a++) far = mmax(far, fabsf(g[q][a] - g[(q + 1) % 3][a]));
        const int N = mclamp((int)ceilf(far * 1.5f), 1, 32); for (int x = 0; x <= N; x++) for (int y = 0; x + y <= N; y++) { const Vec3 h = g[0] + (g[1] - g[0]) * ((f32)x / (f32)N) + (g[2] - g[0]) * ((f32)y / (f32)N); const int o = mclamp((int)h.x, 0, 15) + mclamp((int)h.y, 0, 15) * 16 + mclamp((int)h.z, 0, 15) * 256; fine_[(size_t)fines_[n]][(size_t)(o >> 6)] |= (u64)1 << (o & 63); }
    }
}
Player::Near Player::block(const Lump& q, const Mat34& M) { Near n; n.mid = D3(M.pt((q.lo + q.hi) * 0.5f)); n.at = D3(M.col(3)); n.lo = D3(q.lo); n.has = q.has; n.r = 0; n.actor = q.actor; for (int k = 0; k < 3; k++) { const D3 a(M.col(k)); const f64 s = fmax(dot(a, a), 1e-12); n.ax[k] = a * (1 / s); n.w[k] = fmax(q.hi[k] - q.lo[k], 1e-4); n.r += s * n.w[k] * n.w[k] / 4; } n.r = sqrt(n.r); return n; }
void Player::crowd(const Target& g) {
    near_.clear(); own_.clear(); folk_.clear(); gear_.clear(); if (!cast || !g.on) return; const int own = people[(size_t)who].i; const f64 far = fmax(me.dist, g.snug) + 1; for (size_t a = 0; a < cast->actors.size() && a < now->root.size(); a++) if ((int)a != own && kind((int)a) == MK_HUMAN && !(away_ & bit((int)a))) { Pole q; q.foot = where((int)a, &q.head).foot; if (len(q.head - g.at) < far) folk_.push_back(q); }
    for (size_t b = 0; b < lump_.size() && b < now->bone.size(); b++) { const Lump& q = lump_[b]; if (q.actor < 0) continue; const Mat34& M = now->bone[b]; Near n = block(q, M); if (b < fines_.size() && fines_[b] >= 0) n.fine = &fine_[(size_t)fines_[b]]; if (q.actor == own) own_.push_back(n); else if (len(n.mid - g.at) < fmax(me.dist, g.snug) + n.r + 0.6) { near_.push_back(n); if (near_.back().still = !(away_ & bit(q.actor)); near_.back().still && kind(q.actor) != MK_HUMAN) gear_.push_back(near_.back()); } }
}
void Player::drift() {
    if (cut || !play || !cast || trail_.size() != now->root.size()) { away_ = 0; trail_.clear(); if (play && cast) for (auto& r : now->root) trail_.push_back(D3(r.p)); trailT_ = t; return; }
    const f64 d = t - trailT_; if (fabs(d) < 0.15) return; const size_t own = (size_t)people[(size_t)who].i; const D3 o = D3(now->root[own].p) - trail_[own]; away_ = 0; for (size_t a = 0; a < trail_.size(); a++) { const D3 r(now->root[a].p); if (fabs(d) < 0.5 && len(r - trail_[a] - o) > 0.35 * fabs(d)) away_ |= bit((int)a); } for (size_t a = 0; a < trail_.size(); a++) trail_[a] = D3(now->root[a].p); trailT_ = t;
}
static D3 inside_(const D3& at, const D3* ax, const D3& lo, const f64* w, D3 q) { const D3 x = q - at; D3 o; for (int k = 0; k < 3; k++) o[k] = (dot(x, ax[k]) - lo[k]) / w[k] * 4; return o; }      // 世界 → 這一塊的第幾小格
bool Player::by(const Near& n, D3 p, f64 r) {                                 // 這一點離這一塊的表面不到 r 公尺
    if (len(p - n.mid) > n.r + r) return false; const D3 e = inside_(n.at, n.ax, n.lo, n.w, p); f64 s = 0; D3 far; for (int k = 0; k < 3; k++) { const f64 l = n.w[k] / 4 / sqrt(fmax(dot(n.ax[k], n.ax[k]), 1e-12)); far[k] = l; const f64 o = fmax(0, fmax(-e[k], e[k] - 4)) * l; s += o * o; } if (s < r * r) for (int c = 0; c < 64; c++) if (n.has >> c & 1) { const f64 g[3] = {(f64)(c & 3), (f64)(c >> 2 & 3), (f64)(c >> 4)}; f64 t = 0; for (int k = 0; k < 3; k++) { const f64 o = fmax(0, fmax(g[k] - e[k], e[k] - g[k] - 1)) * far[k]; t += o * o; } if (t < r * r) return true; } return false;
}
// 旁邊的人、馬、車也會擋住他：剛開始看的那一眼要避開（all）；之後擋住超過一秒，角度又不是自己拖的，就慢慢轉到看得到的地方
bool Player::masked(const Target& g, D3 p, bool all) const {                  // 看得到他的頭（挑角度的時候左右各二十公分也要），身體三個點裡也有兩個以上看得到，就不算擋住；離鏡頭半公尺內也不能有東西。貼在他身上的（手裡的東西、背包）不算
    const D3 d = p - g.at; const f64 m = fmax(sqrt(d.x * d.x + d.z * d.z), 1e-3); const D3 side(d.z / m * 0.2, 0, -d.x / m * 0.2), mid = (g.head + g.at) * 0.5; const D3 to[6] = {g.head, mid + side, mid - side, g.at, g.head + side - D3(0, 0.12, 0), g.head - side - D3(0, 0.12, 0)}; const int n6 = all ? 6 : 4; bool shut[6] = {}; if (touches(near_, p, 0.5)) return true;
    for (const Near& n : near_) {
        for (int i = 0; i < n6; i++) if (!shut[i]) { const D3 v = p - to[i]; const f64 l = len(v); shut[i] = l >= 0.5 && pierces(n, to[i] + v * (0.45 / l), p); }
        if (shut[0] || shut[4] || shut[5] || shut[1] + shut[2] + shut[3] > 1) return true;
    } return false;
}
FAST_
ONCE D3 Player::perch(const Target& g, const Perch& s, D3* aim) const {            // 這樣站的話鏡頭在哪裡、看著哪裡。遠的時候看全身，近了就看頭和肩膀
    const f64 far = fmax(s.far, g.least), near = fmin(far, g.snug), most = fmin(near, fmax(0.75, g.least)), f = s.y < 0 ? s.tilt + s.y * clamp(s.tilt - 0.02, 0, 0.28) : mix(s.tilt, fmax(s.tilt, TOP), s.y), r = s.x < 1 ? far * pow(near / far, s.x) : near * pow(most / near, s.x - 1), k = g.face * (1 - smooth((r / g.snug * 1.35 - 1) / 1.6));
    const D3 o(mix(g.at.x, g.head.x, k), mix(g.at.y, g.head.y - 0.1, k), mix(g.at.z, g.head.z, k)); D3 p = o + D3(sin(s.a) * cos(f), sin(f), cos(s.a) * cos(f)) * r; p.y = fmax(p.y, land->ground(p.x, p.z) + 0.25); if (aim) *aim = o; return p;
}
ONCE bool Player::pierces(const Near& n, D3 a, D3 b) {                             // 從 a 到 b 有沒有穿過這一塊的表面
    const D3 u = inside_(n.at, n.ax, n.lo, n.w, a), v = inside_(n.at, n.ax, n.lo, n.w, b) - u; f64 t0 = 0, t1 = 1; for (int k = 0; k < 3; k++) { if (fabs(v[k]) < 1e-9) { if (u[k] < 0 || u[k] > 4) return false; continue; } const f64 x = -u[k] / v[k], y = (4 - u[k]) / v[k]; t0 = fmax(t0, fmin(x, y)); t1 = fmin(t1, fmax(x, y)); } if (t0 > t1) return false;
    if (n.fine) { for (int s = 0; s <= 48; s++) { const D3 q = (u + v * (t0 + (t1 - t0) * s / 48)) * 4; const int o = (int)clamp(q.x, 0, 15) + (int)clamp(q.y, 0, 15) * 16 + (int)clamp(q.z, 0, 15) * 256; if ((*n.fine)[(size_t)(o >> 6)] >> (o & 63) & 1) return true; } return false; }
    for (int s = 0; s <= 16; s++) { const D3 q = u + v * (t0 + (t1 - t0) * s / 16); if (n.has >> ((int)clamp(q.x, 0, 3) + (int)clamp(q.y, 0, 3) * 4 + (int)clamp(q.z, 0, 3) * 16) & 1) return true; } return false;
}
ONCE bool Player::hides(const Near& n, D3 head, D3 p) {                             // 這一塊有沒有把頭擋住：中間、左右各十二公分，三條線擋掉兩條才算（傘柄、門框的邊不算）
    const D3 d = p - head; const f64 l = fmax(len(d), 1e-3), m = fmax(sqrt(d.x * d.x + d.z * d.z), 1e-3); const D3 s(d.z / m * 0.12, 0, -d.x / m * 0.12), from = head + d * fmin(1, 0.15 / l); return pierces(n, from, p) + pierces(n, from + s, p) + pierces(n, from - s, p) > 1;
}
ONCE f64 Player::score(const Target& g, D3 p, D3 o, bool all) const {              // 鏡頭站在這裡有多不好。0：頭和肩膀都看得清楚；BLIND 以上：頭被牆擋住，或鏡頭塞在牆裡。all：別人和會動的東西也算（再過一下子的地方只看牆）
    if (!land->room(p)) return 2 * BLIND; const D3 d = p - g.head; const f64 m = sqrt(d.x * d.x + d.z * d.z), l = len(d); const D3 s = m > 1e-3 ? D3(d.z / m, 0, -d.x / m) : D3(1, 0, 0); auto open = [&](D3 q) { return land->clear(q, p) >= len(p - q) - 1e-9; }; f64 c = 0;
    if (!open(g.head)) { if (m < 0.1) return BLIND; for (f64 w : {0.35, -0.35}) { const D3 e = s * w; if (land->clear(g.head, g.head + e) < 0.349 || land->clear(p, p + e) < 0.349 || land->clear(g.head + e, p + e) < l * 0.999) return BLIND; } c = 0.6; }      // 正中間被擋住、左右各讓三十五公分都通的也算看得到：細柱子、欄杆從前面掠過是自然的；牆角只通一邊，不算
    else if (g.face == 1 && !open(g.head + s * 0.17 - D3(0, 0.2, 0)) && !open(g.head - s * 0.17 - D3(0, 0.2, 0))) c = 1.5; if (!all) return c; if (touches(own_, p, 0.15)) return 2 * BLIND; if (const D3 q(p.x, g.head.y, p.z); d.y > 1 && (!land->room(q) || land->clear(g.head, q) < len(q - g.head) - 1e-9)) c += 2.4;      // 抬高看下去，人已經在牆的另一邊上空：寧可留在這一邊、靠近一點
   
    const Cam v = lookAt(p, o, 0, 0); const f64 h = tan(fit(fovOf(free.mm), 1) * RAD / 2), w = h * cw / ch, r = fmin(1.2, len(o - p) * 0.7); const f64 at[6][2] = {{-0.6, 0}, {0.6, 0}, {-0.6, -0.5}, {0.6, -0.5}, {0, 0.6}, {0, -0.6}}; for (auto& k : at) { const D3 e = p + norm(v.F + v.R * (w * k[0]) + v.U * (h * k[1])) * r; if (e.y > land->ground(e.x, e.z) + 0.3 && land->clear(p, e) < r - 1e-6) c += 0.3; }      // 近處的牆佔掉多少畫面
    u64 hit = 0; for (auto& n : gear_) if (const u8 k = kind(n.actor); !(hit & bit(n.actor))) { const bool on = by(n, p, k == MK_HORSE ? 0.4 : 0.2); if (!on && !hides(n, g.head, p)) continue; hit |= bit(n.actor); c += k == MK_THING ? 2 : on ? 3 : len(n.mid - p) < 1.6 ? 1.6 : 0.7; }      // 傘、門、車；馬
    for (auto& q : folk_) {                                                   // 別人：站在他身上最不好；很近又在畫面裡，整片都是他的背；擋在中間，遠一點的還好
        auto at = [&](f64 y) { const f64 k = clamp((y - q.foot.y) / fmax(0.1, q.head.y - q.foot.y), 0, 1); return D3(mix(q.foot.x, q.head.x, k), y, mix(q.foot.z, q.head.z, k)); }; const D3 e = at(clamp(p.y, q.foot.y, q.head.y + 0.1)) - p; const f64 near = len(e); if (near < ELBOW) { c += 3; continue; } if (near < 1.5 && dot(e, v.F) > 0.5 * near) c += 2.2 * (1.5 - near);
        f64 k = 0; D3 b; for (int i = 0; i < 2; i++) { b = at(mix(g.head.y, p.y, k)); k = clamp(((b.x - g.head.x) * d.x + (b.z - g.head.z) * d.z) / fmax(m * m, 1e-6), 0, 1); } const D3 x = g.head + d * k; if (k * l > 0.2 && x.y < q.head.y + 0.12 && x.y > q.foot.y && sq(x.x - b.x) + sq(x.z - b.z) < sq(0.22)) c += near < 1.6 ? 1.6 : 0.7;
    } return c;
}
ONCE f64 Player::rate(const Target& g, int n, int s, int old) const {              // 第 n 個五度、第 s 種站法。量過的記著，不超過 old 格以前量的就不重量
    n = (n % 72 + 72) % 72; f32& c = cost_[n][s]; if (c >= 0 && age_ - born_[n][s] <= old) return c; born_[n][s] = age_; blind_[n] &= ~((u64)1 << s); Perch q{n * STEP, me.tilt, me.dist, XS[s % NX], YS[s / NX]}; D3 o; const D3 p = perch(g, q, &o); f64 v = score(g, p, o, true); if (v >= BLIND) blind_[n] |= (u64)1 << s;
    for (int i = 0; i < 3 && soon_[i] != D3(); i++) { Target h = g; h.at = g.at + soon_[i]; h.head = g.head + soon_[i]; h.foot = g.foot + soon_[i]; const D3 e = perch(h, q, &o); v += (0.6 - 0.18 * i) * score(h, e, o, false); } return c = (f32)v;      // 他正在走：再過五分之一、五分之二、五分之三秒的地方也看，提早慢慢讓
}
SMALL
void Player::plan(const Target& g, f64 a, int wing, f64 stay) {              // 從角度 a 往兩邊各看 wing 個五度，每個角度挑一種站法，左右接得起來、總分最低。stay：現在這樣站的優先幾成，差不多好就不換
    const int n = 2 * wing + 1, mid = (int)lround(a / STEP); way_.assign((size_t)n, 0); mid_ = mid - wing; std::vector<f32> V((size_t)n * NS), A(V.size()), B(V.size()); std::vector<u8> from(V.size()), to(V.size()); f32 lean[NS]; auto col = [&](int i) { return ((mid_ + i) % 72 + 72) % 72; };
    for (int s = 0; s < NS; s++) lean[s] = (f32)(stay * fmin(0.6, 0.3 * fabs(XS[s % NX] - stood_.x) + 0.35 * fabs(YS[s / NX] - stood_.y))); f32 guess = 0; int left = cut || wing > WING ? 640 : 200; const int most = calmed_ ? mmax(0, 40 - calmed_) : 40; auto fresh = [&](int i, int s, int old) { return cost_[col(i)][s] >= 0 && age_ - born_[col(i)][s] <= old; }; auto far = [&](int i) { const f64 d = fabs(mid_ + i - a / STEP); return wing > WING ? 1.f : (f32)(1 - sq(d / (wing + 1.5)) + (gap_ || cut ? 3 * fmax(0, 1 - d) : 0)); }; auto fill = [&]() { for (int i = 0; i < n; i++) for (int s = 0; s < NS; s++) { V[(size_t)(i * NS + s)] = far(i) * (base_[s] + (fresh(i, s, most) ? cost_[col(i)][s] : guess)); } }; fill();      // 越遠的角度越不重要：轉過去的時候才不會因為多看到一格就整個改主意。停在門框邊上等、剛換鏡頭的時候，現在這個角度最要緊
    auto step = [&](const f32* p, const f32* v, f32* o, u8* arg) { f32 a[NS]; u8 b[NS]; for (int y = 0; y < NY; y++) for (int x = 0; x < NX; x++) { const int s = y * NX + x; a[s] = p[s]; b[s] = (u8)s; for (int k : {s - 1, s + 1}) if (k >= y * NX && k < (y + 1) * NX && p[k] + 0.08f < a[s]) { a[s] = p[k] + 0.08f; b[s] = (u8)k; } }
        for (int s = 0; s < NS; s++) { f32 m = a[s]; int e = s; for (int k : {s - NX, s + NX}) if (k >= 0 && k < NS && a[k] + 0.1f < m) { m = a[k] + 0.1f; e = k; } o[s] = m + v[s]; arg[s] = b[e]; } };      // 相鄰的五度，靠近和抬高各最多差一級
    for (int round = 0; round < 24; round++) {                                // 還沒量的先當成滿分，前幾格量的先當估計；走一次，只重量路上的（眼前的每格量，遠的隔幾格），直到整條路都對。一格最多量 left / 4 個（被牆擋住的很快就量完，四個算一個），到了就在量過的裡面挑。四十格以前的不算數，讓開的東西才找得到；都不動以後慢慢全部重量，停下來的地方才不看是怎麼來的
        std::copy_n(&V[0], NS, &A[0]); std::copy_n(&V[(size_t)(n - 1) * NS], NS, &B[(size_t)(n - 1) * NS]); for (int i = 1; i <= wing; i++) step(&A[(size_t)(i - 1) * NS], &V[(size_t)i * NS], &A[(size_t)i * NS], &from[(size_t)i * NS]); for (int i = n - 2; i >= wing; i--) step(&B[(size_t)(i + 1) * NS], &V[(size_t)i * NS], &B[(size_t)i * NS], &to[(size_t)i * NS]);
        int b = 0; f32 least = 1e9f; for (int s = 0; s < NS; s++) { const size_t k = (size_t)(wing * NS + s); if (const f32 c = A[k] + B[k] - V[k] + lean[s]; c < least) { least = c; b = s; } } way_[(size_t)wing] = (u8)b; for (int i = wing; i > 0; i--) way_[(size_t)i - 1] = from[(size_t)(i * NS + way_[(size_t)i])]; for (int i = wing; i + 1 < n; i++) way_[(size_t)i + 1] = to[(size_t)(i * NS + way_[(size_t)i])];
        bool done = true; for (int i = 0; i < n; i++) { const int s = way_[(size_t)i], old = calmed_ ? 0 : mmin(8, abs(i - wing) / 2); if (fresh(i, s, old)) continue; if (left <= 0 && fresh(i, s, most)) continue; f32& v = V[(size_t)(i * NS + s)]; const f32 was = v; const f32 r = (f32)rate(g, col(i), s, old); v = far(i) * (base_[s] + r); left -= r >= BLIND ? 1 : 4; if (fabsf(v - was) > 0.02f) done = false; } if (done) return; if (left <= 0 && guess == 0) { guess = 3; fill(); }
    }
}
void Player::on(f64 a, f64* x, f64* y) const {                                // 照這條路，角度 a 要怎麼站
    const f64 f = a / STEP - mid_; const int i = (int)clamp(floor(f), 0, (f64)way_.size() - 2); const f64 u = clamp(f - i, 0, 1); const int s = way_[(size_t)i], e = way_[(size_t)i + 1]; *x = mix(XS[s % NX], XS[e % NX], u); *y = mix(YS[s / NX], YS[e / NX], u);
}
f64 Player::hole(const Target& g, f64 a, f64 way) const {                              // 這個方向怎麼站都看不到（他正好在門框、拱門裡）：往旁邊轉多少才看得到（way：只往這一邊找）。到處都不行就算了
    const int n = (int)floor(a / STEP); auto seen = [&](int i) { i = (i % 72 + 72) % 72; const int old = calmed_ ? 0 : 5 + i * 5 % 8; for (int x : {6, 8, 3, 0}) for (int y : {1, 3, 5, 0, 4, 2}) if (rate(g, i, y * NX + x, old) >= 0 && !(blind_[i] >> (y * NX + x) & 1)) return true; return false; };
    if (seen(n) && seen(n + 1)) return 0; for (int i = 0; i <= 36; i++) { const bool l = way <= 0 && seen(n - i), r = way >= 0 && seen(n + 1 + i); const f64 x = (n - i) * STEP - a, y = (n + 1 + i) * STEP - a; if (l || r) return l && (!r || -x < y) ? x : y; } return 0;
}
f64 Player::jammed(D3 p, D3 aim) const {                                      // 畫面有幾成被近處的牆、門框、柱子佔掉
    const Cam c = lookAt(p, aim, 0, 0); const f64 h = tan(fit(fovOf(free.mm), 1) * RAD / 2), w = h * cw / ch, l = len(aim - p) * 0.75; int n = 0, hit = 0; for (int y = -1; y <= 1; y++) for (int x = -4; x <= 4; x++) { const D3 d = norm(c.F + c.R * (w * x * 0.23) + c.U * (h * y * 0.65)), e = p + d * l; if (e.y < land->ground(e.x, e.z) + 0.3) continue; n++; hit += land->clear(p, e) < l - 1e-6; } return n ? (f64)hit / n : 0;
}
f64 Player::choose(const Target& g) {                                         // 剛開始看的那一眼：從現在這個方向轉開多少最好。要看得到他、不必讓太多、近處沒有東西佔住畫面，又不要轉太遠。再挑一次會挑到同一個角度
    plan(g, me.turn + way(), 36, 0); f64 best = 1e9, to = 0; for (int i = 0; i <= 48; i++) {
        const f64 d = (i + 1) / 2 * (i & 1 ? 7.5 : -7.5) * RAD, a = me.turn + way() + d, round = fabs(d) * 0.5, front = mode == GO_FOLLOW ? fmax(0, fabs(turnTo(0, me.turn + d)) - 1.3) : 0, far = round + (front > 0 ? 0.4 + front * 0.3 : 0); if (round >= best) break;      // 跟著走：盡量留在他背後這一邊；背後靠著牆的（坐在長椅上）才繞到旁邊
        f64 x, y; on(a, &x, &y); D3 o; const D3 p = perch(g, {a, me.tilt, me.dist, x, y}, &o); const f64 cost = far + (x + fabs(y)) * 1.2 + fmin(3, score(g, p, o, true)) * 0.7; if (cost >= best) continue; if (const f64 c = cost + (masked(g, p, true) ? 1.6 : 0) + jammed(p, o) * 2.5; c < best - 1e-9) { best = c; to = d; }
    } return to;
}
void Player::sight(const Target& g) {                                         // 看的東西有沒有變：變了，量過的分數就老一格
    const bool same = seenAway_ == away_ && seenAt_ == g.at && seenHead_ == g.head && seenSoon_ == soon_[0] && seenDist_ == me.dist && seenTilt_ == me.tilt && seenT_ == t && seenWho_ == who && seenWide_ == wide() && seenLand_ == land->walls.bit.size(); if (same) { calmed_++; return; } calmed_ = 0; age_ += cut || seenWho_ != who || seenLand_ != land->walls.bit.size() ? 100 : 1; seenAway_ = away_; seenAt_ = g.at; seenHead_ = g.head; seenSoon_ = soon_[0]; seenDist_ = me.dist; seenTilt_ = me.tilt; seenT_ = t; seenWho_ = who; seenWide_ = wide(); seenLand_ = land->walls.bit.size();
    const f64 far = fmax(me.dist, g.least), near = fmin(far, g.snug); for (int s = 0; s < NS; s++) { const f64 x = XS[s % NX], y = YS[s / NX], up = y < 0 ? -y * clamp(me.tilt - 0.02, 0, 0.28) : (fmax(me.tilt, TOP) - me.tilt) * y; base_[s] = (f32)(0.3 * log(far / near) * fmin(1, x) + 0.02 * x + 0.5 * fmax(0, x - 1) + 0.35 * up + 0.3 * up * up + 0.02 * (y < 0)); }
}
D3 Player::ahead(f64 dt) const {                                              // 再過 dt 秒他會往哪裡走了多遠（影片裡早就排好了，不必猜）；影片到頭了就是還沒走
    f64 a, b; span(&a, &b); const f64 u = t + dt * SPEEDS[speed] * (back ? -1 : 1); if (!play || !cast || cast->path.empty() || u >= b || u <= a) return D3(); const size_t n = cast->actors.size(), i = (size_t)people[(size_t)who].i; auto at = [&](f64 q) { const f64 x = clamp(q * cast->fps, 0, fmax(0, cast->frames - 1.0)); const size_t k = (size_t)clamp(floor(x), 0, fmax(0, cast->frames - 2.0)), e = mmin(k + 1, (size_t)mmax(0, cast->frames - 1)); const D3 v(cast->path[k * n + i].p); return v + (D3(cast->path[e * n + i].p) - v) * (x - (f64)k); };
    const D3 d = at(u) - at(t); return len(d) < 0.02 ? D3() : d;
}
void Player::settle() { me.lean = -1; fresh(); lumps(); const Target g = target(); if (!g.on) return; drift(); crowd(g); for (int i = 0; i < 3; i++) soon_[i] = ahead(0.2 * (i + 1)); sight(g); me.turn += choose(g); }      // 換了看法、換了人：挑好第一眼。誰正走過去、他接下來往哪裡走都要重算，留著的是上一個人的
Cam Player::camera(f64 dt) {
    Cam c; const bool f = mode == GO_FILM; if (f) {
        c = !track.empty() ? along(track, t) : film ? filmCamera(*film, t) : first; const f64 st = own.stop >= 0 ? own.stop : stopOf(c); if (own.mm) c.fov = fovOf(own.mm); if (own.mm || own.stop >= 0) c.lens = lensOf(mmOf(c.fov), st); if (own.focus) c.focus = own.focus; if (own.ev) c.exposure *= pow(2, own.ev); c.room[3] = track.empty() ? -fmin(0.3, fmax(0.05, c.focus * 0.08)) : 0;      // 影片的鏡頭：影片裡本來就有的枝葉不讓開，只有貼到鏡頭前的不畫，多近和影片同一個算法（path.glsl 的 nr：拍很近的東西時按比例縮短）。自己存的鏡頭照存的時候那樣
    } else {
        if (mode == GO_WALK || mode == GO_FLY) { const D3 p = mode == GO_WALK ? D3(me.foot.x, me.p.y, me.foot.z) : me.p; c = lookAt(p, p + aimed(me.yaw, me.pitch), 0, 0); c.focus = free.focus ? free.focus : me.af; } else {
            fresh(); lumps(); Target g = target(); const bool kept = cut && me.lean >= 0; if (mode == GO_FOLLOW && !kept) me.head += turnTo(me.head, g.yaw) * (cut || (!play && t != seenT_) ? 1 : play ? soft(dt, 2.5) : 0);      // 影片停著，鏡頭也停著；停著時拖時間軸才馬上站到他背後
            D3 o, p = perch(g, {me.turn + way(), me.tilt, me.dist, 0, 0}, &o); bare_ = 0; if (cut) { mine_ = false; hid_ = aside_ = gap_ = 0; } if (g.on) {
                // 按下暫停：鏡頭停在那一刻，一公分都不動，直到有人拖、滾、換人、拉時間軸（不然「正走過去的人不必躲」「他接下來往哪裡走」都沒了，鏡頭會自己滑到別的地方去）。重新整理回來：照存的那樣站。牆比較晚到，擋住了才重新挑
                still_ = play || (still_ && t == seenT_ && fabs(me.turn + aside_ + way() - from_) < 1e-9 && me.dist == seenDist_ && me.tilt == seenTilt_ && who == seenWho_ && wide() == seenWide_);
                if (kept) { stood_ = {me.at + way(), me.tilt, me.dist, me.lean, me.rise}; from_ = edge_ = me.turn + way(); sight(g); still_ = true; }
                bool stop = kept || (still_ && !play && !cut && !hop_ && !jam_); if (stop) { p = perch(g, stood_, &o); if (!kept && seenLand_ != land->walls.bit.size() && score(g, p, o, false) >= BLIND) stop = still_ = false; } if (!stop) {      // 正暗下去、要換到牆另一邊的時候，先換完再停
                drift(); crowd(g); for (int i = 0; i < 3; i++) soon_[i] = ahead(0.2 * (i + 1)); sight(g); if (!cut && !mine_ && hid_ > 1.2) { if (const f64 d = choose(g); fabs(d) > 0.05) { me.turn += d; aside_ -= d; } hid_ = -3; }      // 有人、馬停在中間：換一個看得到他的角度；到處都擋住就算了
                aside_ = fabs(aside_) < 1e-3 ? 0 : aside_ * (1 - soft(dt, 2.5)); f64 a0 = me.turn + aside_ + way(); const f64 go = a0 - from_, hand = fabs(go); f64 w = hole(g, a0); from_ = a0; wait_ = !w ? 0 : wait_ + (go * w < 0 && hand > 1e-5 ? dt : 0);
                hop_ = !cut && (jam_ > 0.04 || wait_ > 0.2 || fabs(a0 + w - edge_) > (hop_ ? 0 : hand) + 0.25); if (hop_ && dusk_ <= 0) { cut = true; hop_ = false; if (w && !jam_) { const f64 d = hole(g, a0, turnTo(edge_, a0)); me.turn += d; from_ = a0 += d; w = wait_ = 0; } } if (cut) slack_ = 0; else if (hop_ && !jam_) w = edge_ - a0; else { if (const f64 leap = a0 + w - edge_; fabs(leap) > hand + 0.01) slack_ -= leap; slack_ = fabs(slack_) < 1e-3 ? 0 : slack_ * (1 - soft(dt, 16)); } edge_ = a0 + w; gap_ = w + slack_;      // 他站在門框、拱門裡，這個方向怎麼站都看不到：停在看得到的那一邊等。手還在往裡面轉，等五分之一秒就暗下去、換到另一邊、再亮起來（算換鏡頭），手也算轉到那裡了；不穿過牆滑過去，只差幾度的才滑
                const Perch was = stood_; f64 a = a0 + gap_; if (const f64 late = a - was.a; !cut && fabs(late) > 1e-4) a = was.a + clamp(late * soft(dt, 30), -5 * dt, 5 * dt); plan(g, a, WING, !cut); f64 x, y, x0, y0; on(a, &x, &y); on(was.a, &x0, &y0); auto dark = [&](const Perch& s) { D3 e; const D3 q = perch(g, s, &e); return score(g, q, e, false) >= BLIND; }; auto here = [&](f64 u, f64 v) { return Perch{a, me.tilt, me.dist, u, v}; }; if (dark(here(x, y))) for (int i : {0, 1}) { const int s = way_[(size_t)clamp(floor(a / STEP) - mid_ + i, 0, 2 * WING)]; if (!dark(here(XS[s % NX], YS[s / NX]))) { x = XS[s % NX]; y = YS[s / NX]; break; } }      // 兩個五度中間正好是門框：照看得到的那一邊站
                auto lag = [&](f64 m, f64& v) { if (cut || (fabs(m) < 2e-3 && fabs(v) < 0.02)) return v = 0; const f64 w = m < 0 ? 18 : 2.5; v = (v - w * w * m * dt) / sq(1 + w * dt); return m + v * dt; }; auto off = [](f64 u, f64 v) { return u * v <= 0 ? 0 : fabs(u) < fabs(v) ? u : v; }; Perch to{a, me.tilt, me.dist, clamp(x + lag(off(was.x - x0, was.x - x), rush_[0]), 0, 2), clamp(y + lag(off(was.y - y0, was.y - y), rush_[1]), -1, 1)};      // 角度轉了，站法馬上跟；人或東西動了，差的這一截慢慢補（起步、停下都是慢的）：要讓開比較快，回去比較慢。這條路自己往鏡頭靠過來的時候就等它，不跟著退開
                // 速度上限：鏡頭一格最多移動 LEAP 公尺，人的大小一格最多變一成多。手甩得很快、牆忽然擋住的時候，就在路上滑幾格過去
                // 滑過去的路上不能穿過牆和玻璃：角度和站法分開試（先轉過去、先換站法、走一半），再試靠近一點（一級七公分），但是要看得到他；換鏡頭時哪裡都可以站；都不行就停在這一邊，暗下去換過去（jam_：卡住多久了）
                const D3 b = seen.pos; const f64 most = fmin(FAST * dt, LEAP), l = len(b - g.head); Perch end = to; auto part = [&](f64 k, f64 h, f64 more) { return Perch{mix(was.a, end.a, k), mix(was.tilt, end.tilt, h), was.far * pow(end.far / was.far, h), fmin(2, mix(was.x, end.x, h) + more), mix(was.y, end.y, h)}; }; auto fits = [&](const Perch& q, bool wall) { const D3 e = perch(g, q, nullptr); return (cut || (len(e - b) <= most && fabs(log(len(e - g.head) / l)) <= 8 * dt)) && !(wall && land->crosses(cut ? e : b, e)); };
                if (!fits(to, false)) { f64 lo = 0, hi = 1; for (int i = 0; i < 10; i++) { const f64 k = (lo + hi) / 2; (fits(part(k, k, 0), false) ? lo : hi) = k; } to = end = part(lo, lo, 0); }
                const f64 far = fmax(end.far, g.least), near = 0.07 / fmax(0.07, (end.x < 1 ? l * log(fmax(far, 1.01 * g.snug) / g.snug) : l * 0.6)); f64 slow = 1; for (int i = 0; i < (cut ? NS : 28) && slow == 1; i++) { const f64 k = i % 4 < 2 ? 1 : i % 4 == 2 ? 0.5 : 0, h = i % 4 == 1 ? 0 : i % 4 == 2 ? 0.5 : 1; if (const Perch q = !i ? to : cut ? here(XS[i % NX], YS[i / NX]) : part(k, h, near * (i / 4)); fits(q, true) && (!(i || cut) || !dark(q))) { to = q; slow = !i || (k && fabs(end.a - was.a) > 1e-3) ? 0 : 0.25; } } jam_ = !slow || cut ? 0 : jam_ + dt * slow; if (slow == 1 && !cut) to = was;
                stood_ = to; p = perch(g, to, &o); if (jam_) p = b; me.pull = len(p - o) / fmax(me.dist, 1e-3); hid_ = hid_ < 0 ? fmin(0, hid_ + dt) : masked(g, p, false) ? hid_ + dt : 0; }
                me.at = stood_.a - way(); me.lean = stood_.x; me.rise = stood_.y;
                auto shut = [&](const Near& n) { return kind(n.actor) == MK_THING && by(n, g.head, 1) && hides(n, g.head, p) && (me.tilt < 0.6 || hides(n, g.head, D3(p.x, g.head.y, p.z))); }; if (!stop) { bool any = false; if (mine_ || !play) for (auto& n : gear_) any |= shut(n); veil_ = !any ? 0 : cut ? 1 : veil_ + dt; }      // 自己拖到這個角度，他正推著的門、撐著的傘整片擋住他。播著、沒有拖的時候，鏡頭自己會換角度。從高處往下看，要平平地看過去也擋住的才算：門是，頭上的傘不是
                for (auto& n : gear_) if (kind(n.actor) == MK_THING && (by(n, p, 0.2) || ((stood_.y > 0.05 || len(p - g.head) < 1.6) && hides(n, g.head, p)) || (veil_ > 0.3 && shut(n)))) bare_ |= bit(n.actor);      // 只剩傘底下、門後面可以站：擋住他的那一把傘、那一扇門不畫。自己抬高看下去的，看到傘是自然的
            } else p.y = fmax(p.y, land->ground(p.x, p.z) + 0.25);
            c = lookAt(p, o, 0, 0); if (const f64 w = gap_ * smooth((asin(clamp((p.y - o.y) / fmax(len(p - o), 1e-3), -1, 1)) - 0.95) / 0.35); w != 0) { const D3 u = c.U, r = c.R; c.U = u * cos(w) + r * sin(w); c.R = r * cos(w) - u * sin(w); }      // 站在門框裡、頭上又有門楣，鏡頭只能待在旁邊那個角度：往下看的畫面照樣跟著手轉
            c.focus = free.focus ? free.focus : len(o - p); c.room[0] = o.x; c.room[1] = o.y; c.room[2] = o.z; c.room[3] = 0.85; c.face = g.head;
        }
        c.fov = fovOf(free.mm); c.lens = lensOf(free.mm, free.stop); const f64 e = eyes(c); me.eye = (cut && !stay_) || fabs(e - me.eye) < 4e-3 ? e : me.eye + (e - me.eye) * soft(dt, 1.3); if (cut) stay_ = false; c.exposure = me.ex * exp(me.eye) * pow(2, free.ev); c.shot = -1;
    }
    c.fov0 = c.fov; c.fov = fit(c.fov, f ? asp : 1); return c;
}
// 眼睛適應的底：影片這一刻的曝光，和那裡有多亮。只有從影片換過來的時候定一次：走路、飛、繞著看、跟著走之間互換如果也重定，在暗處調亮的那一份就回不去，一次一次疊上去，最後整片發白
void Player::adapt() { const Cam c = film ? filmCamera(*film, t) : first; me.ex = c.exposure * pow(2, own.ev); me.lit = lit(c); me.eye = 0; litOn_ = true; }
void Player::go(int m, bool hint) {                                          // 換一種看法：從現在看到的地方接過去
    fresh(); const Cam c = has ? seen : camera(0); touched = true; if (m == GO_FILM) track.clear(); else {
        me.yaw = atan2(-c.F.x, -c.F.z); me.pitch = clamp(asin(clamp(c.F.y, -1, 1)), -1.35, 1.35); me.v = D3(); stay_ = (mode == GO_WALK || mode == GO_FLY) && (m == GO_WALK || m == GO_FLY); if (mode == GO_FILM) { adapt(); free = loose(); if (m == GO_FLY) free.mm = clamp(mmOf(c.fov0), 14, 200); }
        if (m == GO_WALK) { if (land_.size() != map.h.size()) land_ = map.empty() ? std::vector<u8>() : map.mainland(); const D3 f = !map.empty() ? D3(map.near(Vec3((f32)c.pos.x, (f32)(c.pos.y - EYE), (f32)c.pos.z), &land_)) : D3(c.pos.x, land->ground(c.pos.x, c.pos.z), c.pos.z); me.foot = f; me.p = D3(f.x, fabs(c.pos.y - f.y - EYE) < 1.2 ? c.pos.y : f.y + EYE, f.z); }
        else if (m == GO_FLY) { me.p = c.pos; if (mode == GO_FILM) { free.stop = stopOf(c); free.focus = c.focus; } }
        else { const Target g = target(); const D3 d = c.pos - g.at; const f64 l = len(d); me.dist = clamp(l, 2.2, 5.5); me.tilt = clamp(asin(clamp(d.y / (l ? l : 1), -1, 1)), 0.05, 0.9); me.head = g.yaw; me.turn = atan2(d.x, d.z) - (m == GO_FOLLOW ? g.yaw : 0); if (m == GO_FOLLOW && mode != GO_FOLLOW) { const f64 r = turnTo(0, me.turn); me.turn = fabs(r) < 1 ? r : r < 0 ? -0.55 : 0.55; me.tilt = clamp(me.tilt, 0.12, 0.4); me.dist = clamp(me.dist, 3, 4.6); } }
    }
    if (m != GO_FLY || mode != GO_FILM) cut = true; mode = m; let_ = 0; push_ = 0; haven_ = false; if (m == GO_ORBIT || m == GO_FOLLOW) settle(); if (hint) tell(m);      // SAY_WALK… 的次序和 GO_WALK… 一樣
}
void Player::pick(int i) { if (i < 0 || (size_t)i >= people.size()) return; who = i; fresh(); if (cast) me.head = target().yaw; cut = true; if (mode == GO_ORBIT || mode == GO_FOLLOW) settle(); }
// 人還沒到就按了「繞著看」「跟著走」：看的是影片鏡頭前面四公尺那個空的地方。人到了就當成這時候才按，挑好第一眼；不然鏡頭一格跳好幾公尺，畫面還以為是同一個鏡頭（殘影、動態模糊拉成一片）
// 名單來自場景的目錄，身體來自時間軸那一包，兩份都是別人給的：名單上有、時間軸裡沒有的人不算，不然會讀到別的記憶體
void Player::meet(const LiveCast* c, const CastFrame* f) { cast = c; now = f; people.erase(std::remove_if(people.begin(), people.end(), [&](const Body& b) { return b.i < 0 || (size_t)b.i >= c->actors.size(); }), people.end()); if ((size_t)who >= people.size()) who = 0; if (mode == GO_FILM) cut = true; else if (mode == GO_ORBIT || mode == GO_FOLLOW) { const int m = mode; mode = GO_ORBIT; go(m, false); } }
void Player::tell(int what) { say = what; told_ = what ? at_ : 0; more_ |= PT_SAY; }

// ── 手 ──
void Player::look(f64 dx, f64 dy, f64 k) {
    if (mode == GO_FILM) { go(GO_FLY, false); tell(SAY_HANDS); } const f64 a = fit(fovOf(free.mm), 1) * RAD / ih_ * k;
    if (mode == GO_WALK || mode == GO_FLY) { me.yaw += dx * a; me.pitch = clamp(me.pitch + dy * a, -1.4, 1.4); } else {
        me.turn += aside_ - dx * 0.006 * k; aside_ = 0; mine_ = true; me.tilt = clamp(me.tilt + dy * 0.005 * k, -0.35, 1.45);
    }
}
void Player::closer(f64 k) { if (mode == GO_ORBIT || mode == GO_FOLLOW) { if (k < 1) { me.dist *= fmin(1, me.pull); me.pull = 1; stood_.far = me.dist; stood_.x = 0; } me.dist = clamp(me.dist * k, target().least, 14); } else if (mode != GO_FILM) free.mm = clamp(free.mm / k, 14, 200); }
void Player::wheel(f64 d) { wake(); closer(exp(clamp(d, -120, 120) * 0.0015)); }
void Player::push(f64 x, f64 y) { const f64 r = 42, dx = x - ox_, dy = y - oy_; f64 l = sqrt(dx * dx + dy * dy); if (l == 0) l = 1; const f64 k = fmin(1, r / l); panel.stickX = dx * k; panel.stickY = dy * k; sx_ = dx * k / r; sy_ = dy * k / r; more_ |= PT_STICK; }
void Player::down(int id, f64 x, f64 y, bool mouse, const f64* s) {
    wake(); if (!mouse && s[2] > 0 && stickId_ < 0) { const f64 a = x - s[0], b = y - s[1]; if (sqrt(a * a + b * b) < s[2] * 0.95) { stickId_ = id; ox_ = s[0]; oy_ = s[1]; push(x, y); return; } }
    fingers_.push_back({id, x, y, 0, at_, fingers_.size(), mouse}); wide_ = 0;
}
void Player::drag(int id, f64 x, f64 y) {
    if (id == stickId_) return push(x, y); Finger* f = nullptr; for (auto& q : fingers_) if (q.id == id) f = &q; if (!f) return; const f64 dx = x - f->x, dy = y - f->y; f->far += sqrt(dx * dx + dy * dy); f->x = x; f->y = y;
    if (fingers_.size() > 1) { const f64 a = fingers_[0].x - fingers_[1].x, b = fingers_[0].y - fingers_[1].y, d = sqrt(a * a + b * b); if (wide_ && d) closer(wide_ / d); wide_ = d; return; } if (f->far > 6) look(dx, dy, f->mouse ? 1.05 : 1.5);
}
void Player::up(int id, bool ok, f64 u, f64 v) {
    if (id == stickId_) { stickId_ = -1; ox_ = oy_ = 0; push(0, 0); return; } for (size_t i = 0; i < fingers_.size(); i++) if (fingers_[i].id == id) { const Finger f = fingers_[i]; fingers_.erase(fingers_.begin() + (std::ptrdiff_t)i); wide_ = 0; if (ok && f.far <= 6 && f.n == 0 && at_ - f.at < 400) tap(f.x, f.y, !f.mouse, u, v); return; }
}
void Player::tap(f64 x, f64 y, bool finger, f64 u, f64 v) {
    if (sheet == 1) { tapAsk_ = true; tapU_ = u; tapV_ = v; tapX_ = x; tapY_ = y; } else if (sheet) open(0); else if (finger) shown = panel.quiet > 0; else if (mode == GO_FILM) toggle();      // 鏡頭設定開著：點哪裡就對焦在哪裡
}
bool Player::ask(f64* u, f64* v, int* who) { if (tapAsk_) { *u = tapU_; *v = tapV_; *who = 1; tapAsk_ = false; return true; } if (afAsk_) { *u = *v = 0.5; *who = 0; afAsk_ = false; return true; } return false; }
void Player::far(int who, f64 z) { if (!who) { me.to = clamp(z < 0 ? 40 : z, 0.3, 40); return; } dials().focus = clamp(z < 0 ? 100 : z, 0.2, 100); panel.ringX = tapX_; panel.ringY = tapY_; more_ |= PT_RING; }
void Player::focusing(f64 dt) {                                              // 沒有指定對焦：看畫面中間的東西有多遠，慢慢對過去
    if (free.focus || !free.stop || (mode != GO_WALK && mode != GO_FLY)) return; if (at_ - asked_ > 120) { asked_ = at_; afAsk_ = true; } if (me.to) { const f64 k = log(me.to / me.af); if (fabs(k) >= 0.01) me.af *= exp(k * soft(dt, 5)); }
}
void Player::move(f64 dt) {
    if (mode != GO_WALK && mode != GO_FLY) return; auto on = [&](u32 k) { return keys_ & k ? 1.0 : 0.0; }; const bool fly = mode == GO_FLY; f64 f = on(HK_FORTH) - on(HK_BACK) - sy_, s = on(HK_RIGHT) - on(HK_LEFT) + sx_; const f64 l = sqrt(f * f + s * s); if (l > 1) { f /= l; s /= l; }
    const f64 h = fly ? on(HK_UP) - on(HK_DOWN) + lift : 0, v = (fly ? 2.4 : 1.55) * (keys_ & HK_FAST ? 2.6 : 1), k = soft(dt, 9); const D3 F = aimed(me.yaw, fly ? me.pitch : 0), R(cos(me.yaw), 0, -sin(me.yaw)); for (int i = 0; i < 3; i++) { me.v[i] += ((F[i] * f + R[i] * s + (i == 1 ? h : 0)) * v - me.v[i]) * k; if (fabs(me.v[i]) < 1e-4) me.v[i] = 0; }
    if (fly) { const Land::Grid& g = land->grid[0]; const f64 m = 6; me.p = D3(clamp(me.p.x + me.v.x * dt, g.lo[0] - m, g.lo[0] + (g.n[0] - 1) * g.step + m), me.p.y + me.v.y * dt, clamp(me.p.z + me.v.z * dt, g.lo[1] - m, g.lo[1] + (g.n[2] - 1) * g.step + m)); const f64 e = land->ground(me.p.x, me.p.z); me.p.y = clamp(me.p.y, e + 0.15, e + 24); return; }
    stroll(dt); const f64 e = me.foot.y + EYE - me.p.y; me.p.y = fabs(e) < 5e-4 ? me.foot.y + EYE : me.p.y + e * soft(dt, 11);
}

// ── 走路的時候，會動的東西也擋 ──
// 門、車是硬的，走不過去；人和馬是軟的，會繞著他滑開，頂著半秒還過不去就擠過去。
// 絕對不能被困住：東西動過來就被推開；夾在它和牆中間、或它一下子跳到身上（拖時間軸、從頭再播），就先讓它穿過去、再滑到最近的空位；被關在門裡面，推一下門就讓開
const f64 PUSH = 0.6, GLIDE = 1.6;                                            // 頂著門幾秒才想想是不是被關住了；滑到空位一秒幾公尺
D3 Player::paced(D3 p, f64 x, f64 z) const { return !map.empty() ? D3(map.move(p.v3(), (f32)x, (f32)z)) : D3(p.x + x, land->ground(p.x + x, p.z + z), p.z + z); }      // 從 p 走這麼遠（場景裡不動的東西在這裡擋）
const Block* Player::stuck(D3 p, u64 let, f64* deep, Spot* out) const { const Block* o = nullptr; *deep = 1e-5; for (auto& b : block_) if (!(let & bit(b.actor))) { Spot n; if (const f64 d = b.deep(p.x, p.z, &n); d > *deep) { *deep = d; o = &b; if (out) *out = n; } } if (!o) *deep = 0; return o; }      // 疊在一起最深的是哪一塊
bool Player::haven(D3* to) const {                                            // 最近的、走得過去又沒有疊著東西的地方
    f64 d; for (f64 r = 0.1; r < 3; r += 0.1) for (int i = 0; i < 24; i++) { const f64 a = i * PI2 / 24, x = sin(a) * r, z = cos(a) * r; if (stuck(me.foot + D3(x, 0, z), 0, &d, nullptr)) continue; const D3 p = paced(me.foot, x, z); if (fabs(p.x - me.foot.x - x) + fabs(p.z - me.foot.z - z) < 0.04) { *to = p; return true; } } return false;
}
bool Player::beyond(f64 x, f64 z) const {                                     // 往這個方向擠過去，兩公尺內有沒有站得住的空位（後面是關著的門就不要擠，會停在他身體裡）
    f64 d; for (f64 r = 0.1; r < 2; r += 0.1) { const D3 p = paced(me.foot, x * r, z * r); if (fabs(p.x - me.foot.x - x * r) + fabs(p.z - me.foot.z - z * r) > 0.3) return false; const Block* b = stuck(p, let_, &d, nullptr); if (!b) return true; if (!b->soft) return false; } return false;
}
bool Player::caged() const {                                                  // 被關住了：門、車都當成牆，走得到的地方剩四十平方公尺以下，也不到原本的四成
    if (map.empty()) return false; std::vector<Block> all; blocksAt(*cast, *now, lump_, make, me.foot, 1e3, all); all.erase(std::remove_if(all.begin(), all.end(), [&](const Block& b) { return b.soft || (let_ & bit(b.actor)); }), all.end()); const size_t most = (size_t)(40 / (map.step * map.step)), n = reachOf(map, me.foot, all, most), all0 = n * 5 / 2; return n < most && reachOf(map, me.foot, {}, all0 + 1) > all0;
}
// 有人、馬、車走過來碰到了：往旁邊讓開。一起走的（並肩的兩個人、牽著的馬和人、馬和車）當成一整塊來算：一個一個算的話，兩邊各推一下剛好抵銷，只剩一路往後退。
// 往比較近、比較空的那一側；兩邊都沒有空位（窄巷、牆角），或推了一秒多還讓不開，就讓他們穿過去。回傳正在讓誰
u64 Player::dodge(const std::vector<Was>& was, f64 dt) {
    struct Go { const Block* b; f64 x, z, v; }; std::vector<Go> go; const bool on = dodge_.x != 0 || dodge_.z != 0; const Go* g = nullptr; f64 d, most = on ? -0.3 : 1e-5; for (auto& b : block_) for (auto& w : was) if (w.actor == b.actor && w.bone == b.bone) { const Vec3 r = now->root[(size_t)b.actor].p; const f64 x = (r.x - w.at.x) / dt, z = (r.z - w.at.z) / dt, v = sqrt(x * x + z * z); if (v < 0.3 * SPEEDS[speed]) pass_ &= ~bit(b.actor); else if (!(let_ & bit(b.actor))) go.push_back({&b, x, z, v}); break; }      // 門是轉的，站的地方沒有動：不算走過來
    for (auto& q : go) { Spot n; const f64 k = q.b->deep(me.foot.x, me.foot.z, &n); if (k > most && (on || n.x * q.x + n.z * q.z > 0.3 * q.v)) { most = k; g = &q; } }
    u64 who = 0; if (g) {
        const f64 ux = g->x / g->v, uz = g->z / g->v; f64 lo = 0, hi = 0; Block all; all.w = GIRTH; std::vector<u8> in(go.size()); for (bool more = true; more;) { more = false; for (size_t i = 0; i < go.size(); i++) { const Block& b = *go[i].b; if (in[i] || sqrt(sq(go[i].x - g->x) + sq(go[i].z - g->z)) > 0.5 * g->v) continue;      // lo、hi：這一整塊的左右兩邊離我多遠；all：把它包起來的凸多邊形
            f64 a = 1e9, c = -1e9, front = -1e9, back = 1e9; for (Spot p : b.pt) { const f64 x = p.x - me.foot.x, z = p.z - me.foot.z, s = z * ux - x * uz, l = x * ux + z * uz; a = fmin(a, s - b.w); c = fmax(c, s + b.w); front = fmax(front, l + b.w); back = fmin(back, l - b.w); } if (back > 0 || front < -0.8 || a >= hi + (lo == hi ? 0 : 1e-9) || c <= lo) continue;
            in[i] = 1; more = true; lo = fmin(lo, a); hi = fmax(hi, c); who |= bit(b.actor); const int n = b.w > GIRTH ? 8 : 1; for (Spot p : b.pt) for (int e = 0; e < n; e++) all.pt.push_back({p.x + cos(e * PI2 / n) * (b.w - GIRTH), p.z + sin(e * PI2 / n) * (b.w - GIRTH)}); } }
        if (who) {
            const f64 want = me.v.z * ux - me.v.x * uz; auto cost = [&](int s) {      // want：自己正往哪一側走
                const f64 need = (s > 0 ? hi : -lo) + 0.04, x = -uz * s, z = ux * s; const D3 p = paced(me.foot, x * need, z * need), q = paced(me.foot, x * (need + 0.6), z * (need + 0.6)); const f64 got = (q.x - me.foot.x) * x + (q.z - me.foot.z) * z; if (need > 1.6 || got < need - 0.06 || stuck(p, let_ | who, &d, nullptr)) return 1e9;
                f64 c = need - 0.5 * fmin(0.6, got - need) - 0.5 * clamp(want * s, -1, 1); for (auto& o : go) if (!(who & bit(o.b->actor))) for (f64 t : {0.3, 0.6, 0.9, 1.2}) if (o.b->deep(p.x - o.x * t, p.z - o.z * t) > 0) { c += 0.8; break; } return c; };      // 讓過去的地方正好有別人要走過來，就挑另一側
            const f64 a = cost(1), b = cost(-1); int s = dodge_.z * ux - dodge_.x * uz >= 0 ? 1 : -1; if (!on || (s > 0 ? a : b) > 1e8 || want * s < -0.6) s = a <= b ? 1 : -1; if (most > 0) late_ += dt;
            if (fmin(a, b) > 1e8 || late_ > 1.3) { let_ |= who; pass_ |= who; who = 0; } else {
                dodge_ = {-uz * s, ux * s}; const f64 need = (s > 0 ? hi : -lo) + 0.02; slip_ += (clamp(g->v, 1.7, 2.4) - slip_) * soft(dt, 14); const f64 l = fmin(need, fmax(0, fmin(slip_, 0.6 + need * 6) - fmax(0, want * s)) * dt); me.foot = paced(me.foot, dodge_.x * l, dodge_.z * l);
                hull(all.pt); Spot n; if (f64 k = all.deep(me.foot.x, me.foot.z, &n); k > 0) { if (n.x * dodge_.x + n.z * dodge_.z < 0) { k /= fmax(0.35, n.x * ux + n.z * uz); n = {ux, uz}; } k = fmin(k, (g->v + 1.2) * dt); me.foot = paced(me.foot, n.x * k, n.z * k); } } }      // 不會被推向另一側
    }
    if (!who) { dodge_ = Spot(); slip_ = late_ = 0; } return who;
}
void Player::stroll(f64 dt) {
    if (land_.size() != map.h.size()) go(GO_WALK, false);                     // 先按了「走路」，走路的圖才到：重新站到走得到的地方，不然停在圖外面，一步都走不動
    const f64 x = me.v.x * dt, z = me.v.z * dt, L = sqrt(x * x + z * z); if (!cast || !now || make.empty()) { block_.clear(); if (L > 0) me.foot = paced(me.foot, x, z); return; }
    fresh(); lumps(); blocksAt(*cast, *now, lump_, make, me.foot, 2.5, block_); const bool leap = cut || fabs(t - walkT_) > 0.25; walkT_ = t; f64 d; Spot n;
    { u64 on = 0; for (auto& b : block_) if (b.deep(me.foot.x, me.foot.z) > (b.soft ? -0.15 : -0.05)) on |= bit(b.actor); let_ &= on; pass_ &= let_; }      // 離開了的，下次又會擋
    if (cut && stuck(me.foot, 0, &d, nullptr)) { D3 to; if (haven(&to)) me.foot = to; }
    // 東西動過來
    std::vector<Was> was; was.swap(was_); for (auto& b : block_) was_.push_back({b.actor, b.bone, b.mid, {now->root[(size_t)b.actor].p.x, now->root[(size_t)b.actor].p.z}}); if (leap) { dodge_ = Spot(); slip_ = late_ = 0; while (const Block* b = stuck(me.foot, let_, &d, nullptr)) let_ |= bit(b->actor); } else {
        const u64 who = dt > 0 ? dodge(was, dt) : 0; for (auto& b : block_) if (dt > 0 && !((let_ | who) & bit(b.actor)) && b.deep(me.foot.x, me.foot.z) > 1e-5) for (auto& w : was) if (w.actor == b.actor && w.bone == b.bone) { const f64 vx = (b.mid.x - w.mid.x) / dt, vz = (b.mid.z - w.mid.z) / dt, v = sqrt(vx * vx + vz * vz); if (v < (b.soft ? 0.3 : 1.2)) continue; const f64 s = ((me.foot.x - b.mid.x) * -vz + (me.foot.z - b.mid.z) * vx < 0 ? -1 : 1) * (b.soft ? 1.0 : 2.2) * dt / v; me.foot = paced(me.foot, -vz * s, vx * s); }      // 只擦到邊的：一邊被帶著走，一邊往旁邊讓
        u64 slow = 0; for (auto& b : block_) if (b.soft) slow |= who & bit(b.actor); for (int k = 0; k < 6; k++) { if (!stuck(me.foot, let_ | slow, &d, &n)) break; me.foot = paced(me.foot, n.x * d, n.z * d); } while (const Block* b = stuck(me.foot, let_, &d, nullptr)) { if (d < (who & bit(b->actor) ? 0.14 : 0.03)) break; let_ |= bit(b->actor); }      // 正在往旁邊讓的，背後是牆也先讓他貼近一點
    }
    // 自己走
    if (L > 0) {
        const D3 from = me.foot; const f64 fx = x / L, fz = z / L; const int N = (int)clamp(ceil(L / 0.06), 1, 64); bool hit = false;
        for (int k = 0; k < N; k++) {
            f64 d0; stuck(me.foot, let_, &d0, nullptr); D3 p = paced(me.foot, x / N, z / N); for (int e = 0; e < 4; e++) {
                const Block* b = stuck(p, let_, &d, &n); if (!b) break; hit = true; bump_ = b->actor; soft_ = b->soft; p = paced(p, n.x * d, n.z * d); if (!b->soft || e) continue;
                const f64 on = -(fx * n.x + fz * n.z); if (on < 0.5) continue; if (dodge_.x != 0 || dodge_.z != 0) side_ = n.x * dodge_.z - n.z * dodge_.x >= 0 ? 1 : -1; if (!side_) { const f64 lean = -n.z * fx + n.x * fz; auto far = [&](D3 q) { const D3 v = paced(q, fx * 1.6, fz * 1.6); return (v.x - q.x) * fx + (v.z - q.z) * fz; }; f64 open[2]; for (int s = 0; s < 2; s++) { const f64 w = s ? -0.6 : 0.6; const D3 u = paced(p, -n.z * w, n.x * w); f64 du; stuck(u, let_, &du, nullptr); open[s] = fmin(len(u - p) - du, 0.6) - 0.6 + far(u) + (s ? -1 : 1) * lean * 0.6; } if (fmax(open[0], open[1]) < far(p) - 0.3) continue; side_ = open[0] >= open[1] ? 1 : -1; } const f64 s = side_ * on * 0.8 * L / N; p = paced(p, -n.z * s, n.x * s);      // 正對著人走：往比較空的那一邊滑開。兩邊都沒有路（他站在門口）就不滑，頂一下擠過去
            } stuck(p, let_, &d, nullptr); if (d > fmax(d0, 0.01) + 1e-4) break; me.foot = p; }
        const f64 went = ((me.foot.x - from.x) * fx + (me.foot.z - from.z) * fz) / L; if (hit) met_ = 0.3; else met_ -= dt; if (met_ <= 0) side_ = bump_ = 0; const bool try_ = L > 0.3 * dt; going_ += (went - going_) * soft(dt, 8); if (!try_ || going_ > (exit_ ? 0.8 : 0.3)) { push_ = 0; tried_ = false; exit_ = 0; } else push_ += dt;
        if (push_ > 0.2 && !tried_ && !(met_ > 0 && soft_)) { tried_ = true; if (caged()) for (auto& b : block_) if (!b.soft) exit_ |= bit(b.actor); }
        if (try_ && push_ > 0.1 && !(met_ > 0 && soft_)) {                    // 差一點點沒對準門口：滑過去對準。門口有人站著，頂半秒以後連他們一起擠過去。被關住的時候，推著牆也會滑到旁邊推得開的那扇門（兩扇門常常只有一扇會開），門頂夠久就讓他出去
            u64 folk = 0; if (push_ > 0.5) for (auto& b : block_) if (b.soft) folk |= bit(b.actor); const u64 let = let_ | folk | exit_; const f64 most = exit_ ? fmin(L, 1.6 * dt) : 0.6 * L; bool done = false; for (f64 o = exit_ ? 0 : 0.08; o < (exit_ ? 1.6 : 0.42) && !done; o += 0.08) for (int s : {1, -1}) { const D3 q = paced(me.foot, -fz * o * s, fx * o * s), v = paced(q, fx * 0.35, fz * 0.35); if (len(q - me.foot) < o * 0.9 || (v.x - q.x) * fx + (v.z - q.z) * fz < 0.31 || stuck(q, let, &d, nullptr) || stuck(v, let, &d, nullptr)) continue; if (!exit_ || push_ > PUSH) let_ = let; me.foot = paced(me.foot, -fz * s * fmin(o, most), fx * s * fmin(o, most)); done = true; break; }
        }
        if (met_ > 0 && soft_ && (push_ > (play ? 3 : 1.5) || (push_ > 0.5 && beyond(fx, fz)))) { for (auto& b : block_) if (b.soft && b.deep(me.foot.x, me.foot.z) > -0.1) let_ |= bit(b.actor); push_ = 0; } else if (met_ > 0 && !soft_ && push_ > PUSH) let_ |= exit_ & bit(bump_);
    } else { push_ = met_ = 0; going_ = 1; side_ = 0; }
    // 停在別的東西中間：滑到最近的空位
    if (const Block* b = L < 1e-6 && let_ ? stuck(me.foot, 0, &d, nullptr) : nullptr; b && !(play && (pass_ & bit(b->actor)))) { if (!haven_ && at_ > again_) { haven_ = haven(&to_); again_ = at_ + 400; } if (haven_) { const D3 v(to_.x - me.foot.x, 0, to_.z - me.foot.z); const f64 l = len(v), s = fmin(1, GLIDE * dt / fmax(l, 1e-6)); me.foot = paced(me.foot, v.x * s, v.z * s); if (l < 0.02) haven_ = false; } } else haven_ = false;
}
u64 Player::within(D3 p) const {                                              // 鏡頭在誰的身體裡
    u64 o = 0; if (!cast || !now) return 0; for (size_t a = 0; a < cast->actors.size() && a < now->root.size(); a++) if (kind((int)a) == MK_HUMAN) { const D3 f(now->root[a].p), h(now->bone[(size_t)cast->actors[a].bone].pt(cast->actors[a].at)); const f64 k = clamp((p.y - f.y) / fmax(0.1, h.y - f.y), 0, 1), x = p.x - mix(f.x, h.x, k), z = p.z - mix(f.z, h.z, k); if (p.y < h.y + 0.25 && p.y > f.y - 0.1 && x * x + z * z < 0.34 * 0.34) o |= bit((int)a); }
    std::vector<Near> v(1); for (size_t b = 0; b < lump_.size() && b < now->bone.size(); b++) { const Lump& q = lump_[b]; if (q.actor < 0 || !q.has || kind(q.actor) == MK_HUMAN) continue; v[0] = block(q, now->bone[b]); if (touches(v, p, 0.1)) o |= bit(q.actor); } return o;
}

// ── 時間 ──
void Player::span(f64* a, f64* b) const { *a = track.empty() ? 0 : track.front().t; *b = track.empty() ? seconds : track.back().t; }
void Player::toggle() { play = !play; }
void Player::seek(f64 x) { f64 a, b; span(&a, &b); t = clamp(x, a, b); touched = true; }
void Player::step(int n) { play = false; seek((round0(t * fps) + n) / fps); }
void Player::nextSpeed() { speed = (speed + 1) % 4; }
void Player::turnBack() { back = !back; play = true; }
void Player::scrub(int phase, f64 k) { if (phase == 0) { drag_ = play; play = false; } if (drag_ < 0) return; if (phase == 2) { play = drag_ > 0; drag_ = -1; return; } track.clear(); seek(clamp(k, 0, 1) * seconds); touched = true; }
void Player::pass(f64 dt) {
    f64 a, b; span(&a, &b); const f64 end = !play || mode < GO_ORBIT ? 1e9 : (back ? t - a : b - t) / SPEEDS[speed]; dusk_ = clamp(dusk_ + (end < fmin(BLINK, (b - a) / SPEEDS[speed] / 4) || (hop_ && mode >= GO_ORBIT) ? -dt : dt) / BLINK, 0, 1); if (!play) return; t += dt * SPEEDS[speed] * (back ? -1 : 1); const f64 was = t; if (t >= b) t = a; else if (t < a) t = b - 1e-3; if (t != was && mode >= GO_ORBIT) { cut = true; me.lean = -1; } }      // 從頭再播，每個人都一下子回到原來的地方：繞著看、跟著走的鏡頭也直接換過去，不要甩過整個場景去追。前後各 BLINK 秒暗下去再亮起來；影片比這個還短的時候，最多暗四分之一的時間，不然一路都是黑的

// ── 旋鈕、存好的鏡頭 ──
void Player::open(int which) { sheet = which == sheet ? 0 : which; more_ |= PT_SHEET | PT_DIALS; }
void Player::dial(int k, f64 v) { Dials& o = dials(); if (k == 0) o.mm = MM.of(v); else if (k == 1) o.stop = v ? STOP.of(v) : 0; else if (k == 2) o.focus = v ? FOCUS.of(v) : 0; else o.ev = v; }
void Player::reset() { if (mode == GO_FILM) own = Dials(); else free = loose(); }
Key Player::here() const { Key k; k.t = t; k.at = seen.pos; k.focus = seen.lens ? seen.focus : 3; k.look = seen.pos + seen.F * k.focus; k.fov = seen.fov0; k.lens = seen.lens; k.exposure = seen.exposure; return k; }
void Player::recall(const Key& c) {
    const Cam d = lookAt(c.at, c.look, c.fov, c.exposure); if (!litOn_ || (mode == GO_FILM && track.empty())) adapt(); mode = GO_FLY; stay_ = false; track.clear(); touched = cut = true; play = false; t = c.t; me.p = c.at; me.v = D3(); me.yaw = atan2(-d.F.x, -d.F.z); me.pitch = asin(clamp(d.F.y, -1, 1)); Cam l; l.fov = c.fov; l.lens = c.lens; free.mm = mmOf(c.fov); free.stop = stopOf(l); free.focus = c.focus; free.ev = 0; const f64 e = log2(c.exposure / (me.ex * exp(eyes(d)))); if (fabs(e) > 0.02) free.ev = e;      // 看起來要和存的時候一模一樣；當時另外轉過的曝光，回到旋鈕上
}
void Player::run(std::vector<Key> k) { if (k.size() < 2) return; track = std::move(k); mode = GO_FILM; own = Dials(); touched = cut = play = true; back = false; t = track[0].t; if (sheet) open(0); tell(SAY_TRACK); }

// ── 畫多大 ──
void Player::size(f64 a) { const f64 s = fmin(1, sqrt(a / ((f64)cw * ch))); rw = (int)fmax(64, round0(cw * s / 2) * 2); rh = (int)fmax(64, round0(ch * s / 2) * 2); }
void Player::layout(f64 w, f64 h, f64 dpr, f64 bar) { const f64 s = fmin(fmin(2, dpr), sqrt((touch ? 1.8e6 : 3.7e6) / (w * h))); iw_ = w; ih_ = h; bar_ = fmax(100, bar); cw = (int)round0(w * s); ch = (int)round0(h * s); if (!rw && touch) pacer.area = 0.45e6; pacer.most = fmin(most(), (f64)cw * ch); pacer.clear(); size(pacer.area); fine = false; calm_ = 0; panel.w = cw; panel.h = ch; more_ |= PT_PIN; dirty = true; }

// ── 每一格 ──
int Player::tick(f64 clock, int fineDone) {
    const f64 gone = clock - last_, dt = clamp(gone / 1000, 0, 0.1); at_ = last_ = clock; pass(dt); move(dt); focusing(dt); Cam c = camera(dt); c.cut = cut || c.shot != shot_; c.fade = mode < GO_ORBIT ? 1 : dusk_ * dusk_ * (3 - 2 * dusk_); shot_ = c.shot; cut = false; seen = c; has = true; inside = mode == GO_WALK || mode == GO_ORBIT || mode == GO_FOLLOW ? within(c.pos) : 0; if (mode == GO_ORBIT || mode == GO_FOLLOW) inside |= bare_; if (mode != GO_WALK && !people.empty()) inside &= ~bit(people[(size_t)who].i);
    const Cam& d = drawn_; const bool quiet = hasDrawn_ && !dirty && drawnT_ == t && d.fov == c.fov && d.lens == c.lens && d.focus == c.focus && d.exposure == c.exposure && d.fade == c.fade && d.pos == c.pos && d.F == c.F && d.U == c.U; drawn_ = c; drawnT_ = t; hasDrawn_ = true; dirty = false; if (quiet) calm_ += dt; else calm_ = 0; int n = 1;
    if (calm_ > 0.3) { if (!fine) { fine = true; fineDone = 0; if ((f64)rw * rh < fmin(most(), (f64)cw * ch) * 0.95) size(most()); } if (fineDone >= FINEST) n = 0; } else if (fine) { fine = false; size(pacer.area); pacer.clear(); } else if (pacer.step(gone, busy, loading)) size(pacer.area);
    if (play && rest > 0 && clock - woke_ > rest * 1000) { play = false; rested_ = true; tell(SAY_REST); told_ = 0; } else if (rested_ && clock - woke_ < 1000) { rested_ = false; told_ = clock; }      // 播放時顯示卡幾乎滿載，忘在一旁的分頁會一直吃電。這句話留到有人回來
    if (told_ && clock - told_ > 4500) tell(SAY_NOTHING); return n;
}
u32 Player::paint() {
    Panel& P = panel; u32 o = more_; more_ = 0; auto put = [&](f64& a, f64 v, u32 bit) { if (a != v) { a = v; o |= bit; } }; put(P.mode, mode, PT_KNOBS | PT_MODE); put(P.who, who, PT_KNOBS); put(P.play, play, PT_KNOBS); put(P.back, back, PT_KNOBS); put(P.speed, SPEEDS[speed], PT_KNOBS); P.say = say; P.sheet = sheet; P.t = t; P.ms = pacer.ms; P.fine = fine;
    const bool idle = mode == GO_FILM && play && at_ - woke_ > 3500 && !sheet && !touch, hide = !shown || idle; put(P.quiet, hide, PT_QUIET); if (hide) return o;      // 看影片的時候沒有動，幾秒後按鈕自己收起來
    if (fabs(t / seconds - P.pin) * bar_ >= 0.5 || (o & PT_PIN)) { P.pin = t / seconds; o |= PT_PIN; } put(P.clock, round0(t * 10), PT_CLOCK); f64 s = -1; for (size_t i = 0; i < shots.size() && s < 0; i++) if (t >= shots[i].from && t < shots[i].to) s = (f64)i; put(P.shot, s, PT_CLOCK); if (sheet != 1) return o;
    const Cam& c = seen; const bool f = mode == GO_FILM; const Dials& d = f ? own : free; Cam l; l.fov = c.fov0; l.lens = c.lens; const f64 mm = mmOf(c.fov0), st = stopOf(l); put(P.mm, mm, PT_DIALS); put(P.stop, st, PT_DIALS); put(P.focus, c.lens ? c.focus : 0, PT_DIALS); put(P.ev, d.ev, PT_DIALS); put(P.atMm, MM.to(clamp(mm, 14, 200)), PT_DIALS); put(P.atStop, st ? clamp(STOP.to(st), 1, 100) : 0, PT_DIALS); put(P.atFocus, d.focus ? FOCUS.to(clamp(d.focus, 0.3, 60)) : 0, PT_DIALS);
    put(P.own, (f && d.mm ? 1 : 0) + (f && d.stop >= 0 ? 2 : 0) + (d.focus ? 4 : 0) + (f && d.ev ? 8 : 0), PT_DIALS); return o;
}

FAST_
}  // namespace i2m
