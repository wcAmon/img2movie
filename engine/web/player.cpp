#include "player.h"

namespace i2m {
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
Player::Target Player::target() const { Target o; if (!cast || people.empty()) { o.at = first.pos + first.F * 4; return o; } D3 h; o = where(people[(size_t)who].i, &h); o.head = h; o.at = D3(o.foot.x, mix(o.foot.y, h.y, 0.62), o.foot.z); return o; }
f64 Player::eyes(const Cam& c) const { return litOn_ ? clamp((me.lit - lit(c)) * 0.7, -0.7, 1.7) : 0; }      // 在這裡，眼睛要把曝光調亮多少（e 的幾次方）
f64 Player::lit(const Cam& c) const { f64 s = 0; for (f64 d : {0.4, 1.5, 3.5, 7.0}) s += log(land->dim(c.pos + c.F * d)); return s / 4; }      // 這附近有多亮：走到暗處曝光慢慢跟上，像眼睛一樣
// 繞著人看、跟著人走的鏡頭不進牆：站的地方要放得下，而且看得到他的頭。正中間被擋住、左右各讓三十五公分都通的也算看得到：細柱子、欄杆從前面掠過是自然的；牆角只通一邊，不算
D3 Player::spot(const Target& g, f64 turn, f64 x) const { const f64 a = turn + (mode == GO_FOLLOW ? me.head : 0), h = cos(me.tilt); D3 p = g.at + D3(sin(a) * h, sin(me.tilt), cos(a) * h) * x; p.y = fmax(p.y, land->ground(p.x, p.z) + 0.25); return p; }
bool Player::sees(const Target& g, D3 p) const {
    if (!land->room(p)) return false; const D3 d = p - g.head; const f64 m = sqrt(d.x * d.x + d.z * d.z), l = len(d); if (land->clear(g.head, p) >= l) return true; if (m < 0.1) return false;
    for (f64 w : {0.35, -0.35}) { const D3 s(d.z / m * w, 0, -d.x / m * w); if (land->clear(g.head, g.head + s) < 0.349 || land->clear(p, p + s) < 0.349 || land->clear(g.head + s, p + s) < l * 0.999) return false; } return true;
}
f64 Player::reach(const Target& g, f64 turn, f64 least) const { for (f64 x = me.dist;; x = fmax(least, x * 0.75)) { if (sees(g, spot(g, turn, x))) return x; if (x <= least) return 0; } }      // 這個角度，鏡頭最遠放得到離他幾公尺；least 公尺以上都放不下就是 0
f64 Player::dodge(const Target& g, f64 want) const {                          // 這個角度是牆：最少要轉開多少，鏡頭才放得下（離他至少 want 公尺；到處都不行就湊合近一點）。只試整數的兩度：一直往牆裡拖，停的地方才不會抖。先六度六度找，找到了再往回看
    const f64 S = 2 * RAD; const int n = (int)lround(me.turn / S);
    if (g.on) for (f64 q : {want, 0.7, 0.45}) { const f64 x = fmin(q, me.dist); if (reach(g, me.turn, x) > 0) return 0; for (int i = 3; i <= 90; i += 3) { f64 d = 9; for (int s : {1, -1}) if (reach(g, (n + s * i) * S, x) > 0) { int k = i; while (k > i - 2 && reach(g, (n + s * (k - 1)) * S, x) > 0) k--; const f64 e = (n + s * k) * S - me.turn; if (fabs(e) < fabs(d)) d = e; } if (d != 9) return d; } } return 0;
}
Cam Player::camera(f64 dt) {
    Cam c; const bool f = mode == GO_FILM; if (f) {
        c = !track.empty() ? along(track, t) : film ? filmCamera(*film, t) : first; const f64 st = own.stop >= 0 ? own.stop : stopOf(c); if (own.mm) c.fov = fovOf(own.mm); if (own.mm || own.stop >= 0) c.lens = lensOf(mmOf(c.fov), st); if (own.focus) c.focus = own.focus; if (own.ev) c.exposure *= pow(2, own.ev);
    } else {
        if (mode == GO_WALK || mode == GO_FLY) { const D3 p = mode == GO_WALK ? D3(me.foot.x, me.p.y, me.foot.z) : me.p; c = lookAt(p, p + aimed(me.yaw, me.pitch), 0, 0); c.focus = free.focus ? free.focus : me.af; } else {
            const Target g = target(); if (mode == GO_FOLLOW) me.head += cut || !play ? turnTo(me.head, g.yaw) : turnTo(me.head, g.yaw) * soft(dt, 2.5);
            const f64 off = dodge(g, cut ? 1.8 : 0.7), e = off - aside_, least = fmin(me.dist, 0.45); if (cut) { me.turn += off; aside_ = 0; } else if (e) { aside_ += e * soft(dt, 5); if (fabs(e) < 1e-3 || !reach(g, me.turn + aside_, least)) aside_ = off; }      // 剛開始看：挑看得開的角度。之後他自己走到牆邊：讓一下，離開了再回來；中間隔著牆就直接跨過去
            const f64 turn = me.turn + aside_; f64 x = me.dist; if (g.on) {
                x = reach(g, turn, fmin(me.dist, 0.7)); if (!x) x = reach(g, turn, least); if (!x) x = least; else while (x + 0.1 < me.dist && sees(g, spot(g, turn, x + 0.1))) x += 0.1;
                const f64 k = x / me.dist, one = 0.1 / me.dist; f64& q = me.pull; q = cut ? k : fmin(q, k + one); q = fabs(k - q) < 2e-3 ? k : q + (k - q) * soft(dt, k < q ? 10 : 1.6); if (q > k && !land->room(spot(g, turn, me.dist * q), 0.05)) q = k; while (q < k && !sees(g, spot(g, turn, me.dist * q))) q = fmin(k, q + one); x = me.dist * q;      // 拉近要快（最多差十公分，不會進牆），退回去慢慢來；中間隔著牆角就直接跨過去
            } D3 p = spot(g, turn, x);
            if (cast) for (size_t q = 0; q < people.size(); q++) if ((int)q != who) { D3 hd; const D3 at = where(people[q].i, &hd).foot; const f64 x = p.x - at.x, z = p.z - at.z, r = people[q].horse ? 1.15 : 0.6; f64 l = sqrt(x * x + z * z); if (l == 0) l = 1e-3; if (const D3 b(at.x + x * r / l, p.y, at.z + z * r / l); l < r && p.y < fmax(hd.y, at.y + 1) + 0.3 && sees(g, b)) p = b; }      // 不要鑽進旁邊的人或馬裡
            p.y = fmax(p.y, land->ground(p.x, p.z) + 0.25); c = lookAt(p, g.at, 0, 0); c.focus = free.focus ? free.focus : len(g.at - p); c.room[0] = g.at.x; c.room[1] = g.at.y; c.room[2] = g.at.z; c.room[3] = 0.85;
        }
        c.fov = fovOf(free.mm); c.lens = lensOf(free.mm, free.stop); const f64 e = eyes(c); me.eye = (cut && !stay_) || fabs(e - me.eye) < 4e-3 ? e : me.eye + (e - me.eye) * soft(dt, 1.3); if (cut) stay_ = false; c.exposure = me.ex * exp(me.eye) * pow(2, free.ev); c.shot = -1;
    }
    c.fov0 = c.fov; c.fov = fit(c.fov, f ? asp : 1); return c;
}
// 眼睛適應的底：影片這一刻的曝光，和那裡有多亮。只有從影片換過來的時候定一次：走路、飛、繞著看、跟著走之間互換如果也重定，在暗處調亮的那一份就回不去，一次一次疊上去，最後整片發白
void Player::adapt() { const Cam c = film ? filmCamera(*film, t) : first; me.ex = c.exposure * pow(2, own.ev); me.lit = lit(c); me.eye = 0; litOn_ = true; }
void Player::go(int m, bool hint) {                                          // 換一種看法：從現在看到的地方接過去
    const Cam c = has ? seen : camera(0); touched = true; if (m == GO_FILM) track.clear(); else {
        me.yaw = atan2(-c.F.x, -c.F.z); me.pitch = clamp(asin(clamp(c.F.y, -1, 1)), -1.35, 1.35); me.v = D3(); stay_ = (mode == GO_WALK || mode == GO_FLY) && (m == GO_WALK || m == GO_FLY); if (mode == GO_FILM) { adapt(); free = loose(); if (m == GO_FLY) free.mm = clamp(mmOf(c.fov0), 14, 200); }
        if (m == GO_WALK) { const D3 f = !map.empty() ? D3(map.near(Vec3((f32)c.pos.x, (f32)(c.pos.y - EYE), (f32)c.pos.z))) : D3(c.pos.x, land->ground(c.pos.x, c.pos.z), c.pos.z); me.foot = f; me.p = D3(f.x, fabs(c.pos.y - f.y - EYE) < 1.2 ? c.pos.y : f.y + EYE, f.z); }
        else if (m == GO_FLY) { me.p = c.pos; if (mode == GO_FILM) { free.stop = stopOf(c); free.focus = c.focus; } }
        else { const Target g = target(); const D3 d = c.pos - g.at; const f64 l = len(d); me.dist = clamp(l, 2.2, 5.5); me.tilt = clamp(asin(clamp(d.y / (l ? l : 1), -1, 1)), 0.05, 0.9); me.head = g.yaw; me.turn = atan2(d.x, d.z) - (m == GO_FOLLOW ? g.yaw : 0); if (m == GO_FOLLOW && mode != GO_FOLLOW) { const f64 r = turnTo(0, me.turn); me.turn = fabs(r) < 1 ? r : r < 0 ? -0.55 : 0.55; me.tilt = clamp(me.tilt, 0.12, 0.4); me.dist = clamp(me.dist, 3, 4.6); } }
    }
    if (m != GO_FLY || mode != GO_FILM) cut = true; mode = m; if (hint) tell(m);      // SAY_WALK… 的次序和 GO_WALK… 一樣
}
void Player::pick(int i) { if (i < 0 || (size_t)i >= people.size()) return; who = i; if (cast) me.head = target().yaw; cut = true; }
void Player::tell(int what) { say = what; told_ = what ? at_ : 0; more_ |= PT_SAY; }

// ── 手 ──
void Player::look(f64 dx, f64 dy, f64 k) {
    if (mode == GO_FILM) { go(GO_FLY, false); tell(SAY_HANDS); } const f64 a = fit(fovOf(free.mm), 1) * RAD / ih_ * k;
    if (mode == GO_WALK || mode == GO_FLY) { me.yaw += dx * a; me.pitch = clamp(me.pitch + dy * a, -1.4, 1.4); } else {
        const f64 d = -dx * 0.006 * k; if (d * aside_ > 0) { me.turn += aside_; aside_ = 0; } me.turn += d; me.tilt = clamp(me.tilt + dy * 0.005 * k, -0.35, 1.45);      // 拖到牆就停在牆邊；往回拖馬上動；柱子那麼窄的，再拖一點就跳到另一邊
        const f64 a = dodge(target(), 0.7), m = clamp(a, -0.7, 0.7); me.turn += a - m; aside_ = m;
    }
}
void Player::closer(f64 k) { if (mode == GO_ORBIT || mode == GO_FOLLOW) { if (k < 1) { me.dist *= me.pull; me.pull = 1; } me.dist = clamp(me.dist * k, 0.45, 14); } else if (mode != GO_FILM) free.mm = clamp(free.mm / k, 14, 200); }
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
    if (me.v.x || me.v.z) me.foot = !map.empty() ? D3(map.move(me.foot.v3(), (f32)(me.v.x * dt), (f32)(me.v.z * dt))) : D3(me.foot.x + me.v.x * dt, land->ground(me.foot.x, me.foot.z), me.foot.z + me.v.z * dt); const f64 e = me.foot.y + EYE - me.p.y; me.p.y = fabs(e) < 5e-4 ? me.foot.y + EYE : me.p.y + e * soft(dt, 11);
}

// ── 時間 ──
void Player::span(f64* a, f64* b) const { *a = track.empty() ? 0 : track.front().t; *b = track.empty() ? seconds : track.back().t; }
void Player::toggle() { play = !play; }
void Player::seek(f64 x) { f64 a, b; span(&a, &b); t = clamp(x, a, b); touched = true; }
void Player::step(int n) { play = false; seek((round0(t * fps) + n) / fps); }
void Player::nextSpeed() { speed = (speed + 1) % 4; }
void Player::turnBack() { back = !back; play = true; }
void Player::scrub(int phase, f64 k) { if (phase == 0) { drag_ = play; play = false; } if (drag_ < 0) return; if (phase == 2) { play = drag_ > 0; drag_ = -1; return; } track.clear(); seek(clamp(k, 0, 1) * seconds); touched = true; }
void Player::pass(f64 dt) { if (!play) return; f64 a, b; span(&a, &b); t += dt * SPEEDS[speed] * (back ? -1 : 1); if (t >= b) t = a; else if (t < a) t = b - 1e-3; }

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
void Player::layout(f64 w, f64 h, f64 dpr, f64 bar) { const f64 s = fmin(fmin(2, dpr), sqrt((touch ? 1.8e6 : 3.7e6) / (w * h))); iw_ = w; ih_ = h; bar_ = fmax(100, bar); cw = (int)round0(w * s); ch = (int)round0(h * s); if (!rw && touch) area_ = 0.45e6; size(area_); fine = false; calm_ = 0; panel.w = cw; panel.h = ch; more_ |= PT_PIN; dirty = true; }
void Player::pace(f64 dt) {
    spent_ += dt; count_++; since_ += dt; hold_ -= dt; if (spent_ < 0.5) return; const f64 ms = ms_ = spent_ / count_ * 1000; spent_ = count_ = 0; if (since_ < 1.5) return; since_ = 0;
    const f64 a = ms > 36 ? fmax(0.18e6, area_ * 0.78) : ms < 19 && hold_ <= 0 ? fmin(most(), area_ * 1.18) : area_; if (ms > 36) hold_ = 12; if (fabs(a - area_) > 1e4 && a < (f64)cw * ch * 1.3) { area_ = a; size(a); }
}

// ── 每一格 ──
int Player::tick(f64 clock, int fineDone) {
    const f64 dt = clamp((clock - last_) / 1000, 0, 0.1); at_ = last_ = clock; pass(dt); move(dt); focusing(dt); Cam c = camera(dt); c.cut = cut || c.shot != shot_; shot_ = c.shot; cut = false; seen = c; has = true;
    const Cam& d = drawn_; const bool quiet = hasDrawn_ && !dirty && drawnT_ == t && d.fov == c.fov && d.lens == c.lens && d.focus == c.focus && d.exposure == c.exposure && d.pos == c.pos && d.F == c.F && d.U == c.U; drawn_ = c; drawnT_ = t; hasDrawn_ = true; dirty = false; if (quiet) calm_ += dt; else calm_ = 0; int n = 1;
    if (calm_ > 0.3) { if (!fine) { fine = true; n = 4; fineDone = 0; if ((f64)rw * rh < fmin(most(), (f64)cw * ch) * 0.95) size(most()); } if (fineDone >= 256) n = 0; } else { if (fine) { fine = false; size(area_); } pace(dt); }
    if (play && rest > 0 && clock - woke_ > rest * 1000) { play = false; rested_ = true; tell(SAY_REST); told_ = 0; } else if (rested_ && clock - woke_ < 1000) { rested_ = false; told_ = clock; }      // 播放時顯示卡幾乎滿載，忘在一旁的分頁會一直吃電。這句話留到有人回來
    if (told_ && clock - told_ > 4500) tell(SAY_NOTHING); return n;
}
u32 Player::paint() {
    Panel& P = panel; u32 o = more_; more_ = 0; auto put = [&](f64& a, f64 v, u32 bit) { if (a != v) { a = v; o |= bit; } }; put(P.mode, mode, PT_KNOBS | PT_MODE); put(P.who, who, PT_KNOBS); put(P.play, play, PT_KNOBS); put(P.back, back, PT_KNOBS); put(P.speed, SPEEDS[speed], PT_KNOBS); P.say = say; P.sheet = sheet; P.t = t; P.ms = ms_; P.fine = fine;
    const bool idle = mode == GO_FILM && play && at_ - woke_ > 3500 && !sheet && !touch, hide = !shown || idle; put(P.quiet, hide, PT_QUIET); if (hide) return o;      // 看影片的時候沒有動，幾秒後按鈕自己收起來
    if (fabs(t / seconds - P.pin) * bar_ >= 0.5 || (o & PT_PIN)) { P.pin = t / seconds; o |= PT_PIN; } put(P.clock, round0(t * 10), PT_CLOCK); f64 s = -1; for (size_t i = 0; i < shots.size() && s < 0; i++) if (t >= shots[i].from && t < shots[i].to) s = (f64)i; put(P.shot, s, PT_CLOCK); if (sheet != 1) return o;
    const Cam& c = seen; const bool f = mode == GO_FILM; const Dials& d = f ? own : free; Cam l; l.fov = c.fov0; l.lens = c.lens; const f64 mm = mmOf(c.fov0), st = stopOf(l); put(P.mm, mm, PT_DIALS); put(P.stop, st, PT_DIALS); put(P.focus, c.lens ? c.focus : 0, PT_DIALS); put(P.ev, d.ev, PT_DIALS); put(P.atMm, MM.to(clamp(mm, 14, 200)), PT_DIALS); put(P.atStop, st ? clamp(STOP.to(st), 1, 100) : 0, PT_DIALS); put(P.atFocus, d.focus ? FOCUS.to(clamp(d.focus, 0.3, 60)) : 0, PT_DIALS);
    put(P.own, (f && d.mm ? 1 : 0) + (f && d.stop >= 0 ? 2 : 0) + (d.focus ? 4 : 0) + (f && d.ev ? 8 : 0), PT_DIALS); return o;
}

}  // namespace i2m
