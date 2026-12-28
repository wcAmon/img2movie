// 瀏覽器（WASM）的入口：網頁叫得到的函式，和開場的步驟。背景執行緒裡也是同一個檔，只用 pk_ 開頭的那幾個
#ifdef __wasm__
#include <coroutine>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include "../core/json.h"
#include "page.h"
#include "player.h"
#include "render.h"
#define EX(ret, name, ...) extern "C" __attribute__((export_name(#name), used)) ret x_##name(__VA_ARGS__)
using namespace i2m;

namespace i2m { void parallelFor(size_t n, const std::function<void(size_t)>& f, size_t) { for (size_t i = 0; i < n; i++) f(i); } }      // 瀏覽器版只有一條執行緒
namespace i2m { std::string strf(const char* f, ...) { va_list a, b; va_start(a, f); va_copy(b, a); const int n = vsnprintf(nullptr, 0, f, a); va_end(a); std::string s((size_t)(n < 0 ? 0 : n), 0); vsnprintf(&s[0], s.size() + 1, f, b); va_end(b); return s; } }
EX(void*, alloc, u32 n) { return malloc(n); }
EX(void, release, void* p) { free(p); }

// ── 背景執行緒：收包、解開、排成一整塊 ──
static Crater* Cr;
EX(u32, pk_take, u32 kind, u32 index, const void* p, u32 n) { if (!Cr) Cr = new Crater; return Cr->take(kind, index, p, n); }
EX(const void*, pk_build, u32 fence) { if (!Cr) Cr = new Crater; Cr->build(fence != 0); return Cr->out.data(); }
EX(u32, pk_size) { return Cr ? (u32)Cr->out.size() : 0; }

// ── 場景 ──
static Renderer* R; static Player P; static People K; static Stage Z[2]; static Crate* box[2]; static u32 boxes, first; struct Piece { u32 kind; void* p; u32 n; }; static std::vector<Piece> folk; static size_t folkAt, folkAll; static std::vector<u32> kinds; static bool allIn, sceneUp, some; static int wish;      // wish：網址指定要繞著人看，可是人還沒到。等人到了再換；這之前自己選過看法就不換
static f64 laps[10], t0; enum { LAP_LIST, LAP_OPEN, LAP_SCENE, LAP_CODE, LAP_SUN, LAP_LAMPS, LAP_PEOPLE, LAP_OPEN2, LAP_FINE, LAP_ALL }; static void lap(int k) { laps[k] = round0(page_now() - t0); }
static bool body(u32 k) { return k >= PK_TIME && k <= PK_HAIR; } static bool own(u32 k) { return body(k) || k == PK_WALK; }      // own：不必進背景執行緒的

// 開場的步驟：寫成一條一條「做一點、等一下」的工作，等的時候瀏覽器可以做別的事
enum Wait : u32 { W_BREATH = 1, W_FRAME = 2, W_NAP = 4, W_NEWS = 8 };         // 喘口氣、下一格畫面、8 毫秒、有新東西（每次 work 都看一下）
struct Task {
    struct promise_type { u32 w = W_BREATH; Task get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; } std::suspend_always initial_suspend() noexcept { return {}; } std::suspend_always final_suspend() noexcept { return {}; } void return_void() {} void unhandled_exception() {} std::suspend_always await_transform(Wait k) { w = k; return {}; } };
    std::coroutine_handle<promise_type> h;
};
static std::vector<Task> jobs; static void say(int what, f64 k) { if (P.panel.up) return; P.panel.doing = what; P.panel.part = k; }
struct Shade { f64 grow, top, quick, slow, n = 2.5e5, a = page_now(), k = 0; bool on = false; bool more() { if (on) { const f64 b = page_now(), d = b - a; n = clamp(n * (d < quick ? grow : d > slow ? 0.6 : 1), 2.5e5, top); a = b; } on = true; if (k >= 1) return false; k = R->shadowStep(n); gl_flush(); return true; } };      // 太陽的影子一次畫多少看機器快慢：畫面還沒出來的時候盡量快，在背後換細的那一份時不能讓畫面頓
// 一格做幾件看機器快慢：上一格很快就多做一倍，頓了就少做一半；這一格自己也不能做太久。step：做一件，全部做完回 true
struct Pace { int top, n = 2; f64 a = 0; template <class F> bool run(F step) { const f64 b = page_now(), d = b - a; if (a > 0) n = d < 24 ? mmin(n * 2, top) : d > 45 ? mmax(1, n / 2) : n; a = b; for (int i = 0; i < n && (!i || page_now() - b < 12); i++) if (step()) return true; gl_flush(); return false; } };
static size_t readyOf(const std::vector<Prog*>& v) { size_t n = 0; for (Prog* p : v) n += p->ready(); return n; }
static bool openSome(const std::vector<Prog*>& v, size_t& i) { for (const f64 a = page_now(); i < v.size() && page_now() - a < 6; i++) v[i]->use(); return i < v.size(); }      // 編好的程式第一次拿來用要查對錯、問名字：一次做六毫秒，做完回 false

static f64 sunK; static bool dark;                                           // 太陽的影子畫了幾成；第一眼要的影子都好了
static Task shading() {                                                      // 太陽和燈的影子只用幾支很小的程式：別的還在編，就先畫
    while (!sceneUp) co_await W_NEWS; const auto v = R->programs(Renderer::DARK, &Z[0]); while (readyOf(v) < v.size()) co_await W_NAP; for (size_t i = 0; openSome(v, i);) co_await W_BREATH;
    for (Shade s{1.7, 4e6, 24, 45}; s.more();) { sunK = s.k; co_await W_FRAME; } lap(LAP_SUN); for (Pace p{24}; !p.run([] { return R->prepStep(0) >= 1; });) co_await W_FRAME; dark = true;
}
static Task opening() {                                                      // 第一眼的畫面
    while (!box[0]) co_await W_NEWS; lap(LAP_OPEN); R->W.take(*box[0]); P.land = &R->W.land; P.first = R->W.first; while (Z[0].step(*box[0])) {} free(box[0]); R->scene(&Z[0]); sceneUp = true; lap(LAP_SCENE);
    const auto v = R->programs(Renderer::FIRST, &Z[0]); for (size_t n = 0; (n = readyOf(v)) < v.size();) { say(1, (f64)n / (f64)v.size()); co_await W_NAP; } for (size_t i = 0; openSome(v, i);) co_await W_BREATH; lap(LAP_CODE);
    while (!dark) { say(2, sunK); co_await W_NEWS; } for (Pace p{24}; !p.run([] { const f64 k = R->prepStep(1); say(3, k); return k >= 1; });) co_await W_FRAME; lap(LAP_LAMPS); P.panel.up = 1;
}
static Task mirrors() { while (!P.panel.up) co_await W_NEWS; do co_await W_FRAME; while (R->prepStep() < 1); }      // 別的位置的倒影：第一眼只有離鏡頭最近的那一個，其他的在背後一格一張
static Task casting() {                                                      // 人物
    while (!sceneUp) co_await W_NEWS; for (;;) { while (folkAt < folk.size()) { const Piece q = folk[folkAt++]; if ((q.kind == PK_TIME || some) && !K.take(q.kind - PK_TIME, q.p, q.n)) fail("人物的資料解不開"); free(q.p); co_await W_BREATH; } if (folkAt == folkAll) break; co_await W_NEWS; }      // 人物的包到齊就開始做，不等細的石頭和樹
    if (some) { while (K.step(R->W.mats, R->W.castMat, R->Q.hairMax)) co_await W_BREATH; const auto v = R->programs(Renderer::CAST); while (readyOf(v) < v.size()) co_await W_NAP; for (size_t i = 0; openSome(v, i);) co_await W_BREATH; while (R->comb(K)) co_await W_BREATH; Lumper l; while (!l.step(K.C)) co_await W_BREATH; P.know(&K.C, std::move(l.out)); }
    while (!P.panel.up) co_await W_NEWS; if (some) { R->cast(&K); lap(LAP_PEOPLE); } if (K.timed) P.film = &K.C; if (some) P.meet(&K.C, &P.pose); P.dirty = true; if (!P.touched) { P.t = P.t0; P.cut = true; } if (wish && P.mode == GO_FILM) P.go(wish); wish = 0;
}
static Task finer() {                                                        // 細的石頭和樹
    while (!box[1]) { if (allIn && boxes < 2) co_return; co_await W_NEWS; } lap(LAP_OPEN2); R->W.take(*box[1]); while (Z[1].step(*box[1])) co_await W_BREATH; free(box[1]); while (!P.panel.up) co_await W_NEWS; { const auto v = R->programs(Renderer::REST, &Z[1]); while (readyOf(v) < v.size()) co_await W_NAP; for (size_t i = 0; openSome(v, i);) co_await W_BREATH; }
    R->scene(&Z[1]); for (Shade s{1.2, 1.5e6, 20, 30}; s.more();) co_await W_FRAME; while (R->prepStep() < 1) co_await W_FRAME; lap(LAP_FINE); P.dirty = true;
}

enum Flag : u32 { FL_LOW = 1, FL_TOUCH = 2, FL_NOBODY = 4, FL_STILL = 8, FL_FLOAT = 16, FL_FIRST = 32, FL_APPLE = 64 };      // 省一點的畫法、手機、不要人物、不要自己播、畫得到 11 位元的浮點貼圖、平塗的數值照第一個頂點、Apple 的顯示卡
EX(u32, open, const char* js, u32 n, u32 flags, u32 debug, f64 since) {      // js：場景的目錄（scene.json）。回傳 1：可以開；0：格式比較新、2：是舊版打包的、3：材質太多、4：沒有場景，這個引擎都不會開
    t0 = since; lap(LAP_LIST); const Json M = Json::parse(std::string(js, n)); if (const int f = M["format"].i(); f != LIVE_FORMAT) return f > LIVE_FORMAT ? 0 : 2; const Json& u = M["uses"]; Uses U; auto ints = [](const Json& a) { std::vector<int> v; for (auto& x : a.a) if (const int k = x.i(); k >= 0 && k < 32) v.push_back(k); return v; }; auto on = [&](const char* k) { return u[k].num() > 0; };
    U.solid = ints(u["solid"]); U.cast = ints(u["cast"]); U.plant = on("plant"); U.hair = on("hair"); U.gloss = on("gloss"); U.env = on("env"); U.fine = on("fine"); U.lamps = mclamp(u["lamps"].i(), 0, 255); U.mats = u["mats"].i(); if (U.mats < 0 || U.mats > (int)MATS_MOST) return 3; first = (u32)mmax(0, M["first"].i()); u32 last = 0; for (auto& p : M["pieces"].a) { kinds.push_back((u32)p[0].i()); if (!own(kinds.back())) last = (u32)kinds.size(); folkAll += body(kinds.back()); some = some || (kinds.back() == PK_PART && !(flags & FL_NOBODY)); }
    if (!last) return 4; if (first > last) first = last;                      // 沒有場景可以畫；第一眼要的包比全部還多（永遠等不到）
    P.seconds = M["seconds"].num(); P.fps = M["fps"].num(24); if (M["size"].size() == 2 && M["size"][0].num() > 0 && M["size"][1].num() > 0) P.asp = M["size"][0].num() / M["size"][1].num(); P.touch = flags & FL_TOUCH; P.play = !(flags & FL_STILL); for (auto& s : M["shots"].a) P.shots.push_back({s["from"].num(), s["to"].num()}); const auto& A = M["actors"].a; for (auto& a : A) { const std::string& m = a["make"].str(); P.make.push_back(m == "human" ? MK_HUMAN : m == "horse" ? MK_HORSE : m == "prop" ? MK_THING : MK_NONE); } for (int h = 1; h >= 0; h--) for (size_t i = 0; i < A.size(); i++) { const std::string& m = A[i]["make"].str(); if (!A[i]["name"].str().empty() && (m == "human") == (h > 0)) P.people.push_back({(int)i, m == "horse"}); }      // 人排在前面
    glStart(flags & FL_FLOAT, flags & FL_FIRST, flags & FL_APPLE); R = new Renderer(flags & FL_LOW, (int)debug, U); if (some) R->people(); jobs = {shading(), opening(), mirrors(), casting(), finer()}; return 1;
}
EX(u32, route, u32 i) { u32 last = 0, cast = 0; for (u32 k = 0; k < kinds.size(); k++) { if (!own(kinds[k])) last = k; cast |= kinds[k] == PK_PART; } if (i >= kinds.size()) return 0; const u32 now = i + 1 == first || (i == last && last >= first); return own(kinds[i]) | now * 2 | (now && cast && i >= last) * 4; }      // 第 i 包：1 直接交給 piece（不必進背景執行緒）；2 收完這包，背景執行緒就排一次；4 最後一次而且有人物：順便量哪裡會擋住鏡頭
EX(u32, piece, u32 kind, void* p, u32 n) { if (kind != PK_WALK) { folk.push_back({kind, p, n}); return 1; } const bool ok = unpackWalk(p, n, P.map); free(p); return ok; }      // p 從 alloc 來，這裡會還掉（crate 也是）
EX(void, crate, void* p) { if (boxes < 2) box[boxes++] = (Crate*)p; else free(p); }
EX(void, all) { allIn = true; }
EX(u32, work, u32 what) {
    u32 o = 0; for (size_t n = 0; n < jobs.size(); n++, what = 0) { o = 0; for (Task& j : jobs) { auto& h = j.h; if (!h) continue; if (what & h.promise().w || h.promise().w == W_NEWS) h.resume(); if (h.done()) { h.destroy(); h = nullptr; } else o |= h.promise().w; } if (o != W_NEWS) break; }      // 全部都在等「有新東西」：剛剛做完的那一件可能就是別人在等的，再問一輪，不然沒有人會再來叫
    if (!o && !P.panel.done) { lap(LAP_ALL); P.panel.done = 1; } return o;
}      // 做一點開場的工作；回傳接著要等什麼

// ── 每一格 ──
static void hand() { P.clock(page_now()); }
static void fitSize() { R->scr[0] = P.cw; R->scr[1] = P.ch; if (P.rw != R->w() || P.rh != R->h()) R->resize(P.rw, P.rh); }
EX(void, start, f64 at, f64 rest, int mode) { P.t = P.t0 = at; P.rest = rest; P.begin(page_now()); if (mode >= GO_ORBIT && P.people.empty()) mode = 0; if (mode >= GO_ORBIT && some && !P.cast) wish = mode; else if (mode) P.go(mode); }
EX(void, layout, f64 w, f64 h, f64 dpr, f64 bar) { P.layout(w, h, dpr, bar); }
EX(u32, frame, f64 t) {
    const f64 a = page_now(); int who = 0; f64 z = 0, u, v; if (R->answer(&who, &z)) P.far(who, z); P.loading = !P.panel.done; int n = P.tick(t, R->k.fine); if (P.ask(&u, &v, &who)) R->ask(u, v, who); if (P.fine && n && !R->idle()) n = 0; R->thin(P.fine ? 0 : P.pacer.lean, P.fine); fitSize(); K.gone = P.inside;
    for (int i = 0; i < n; i++) R->render(P.seen, P.t, P.cw, P.ch, P.fine); if (P.fine && n) R->sent(); P.busy = page_now() - a; return P.paint();
}
EX(int, more) {                                                              // 停著慢慢變細的時候，兩格中間也來問：上一張畫完了就馬上送下一張，不讓顯示卡空等到下一格。回傳 1：等一下再來問
    if (!P.fine || R->k.fine >= FINEST) return 0; if (R->idle()) { R->render(P.seen, P.t, P.cw, P.ch, true); R->sent(); } return 1;
}
EX(void, again) { fitSize(); R->render(P.seen, P.t, P.cw, P.ch, P.fine); }     // 同一格再畫一次：存圖片之前叫（畫布的內容一交給螢幕就沒了）

// ── 手 ── 名字照 player.h
EX(void, go, int m) { hand(); wish = 0; if (m >= GO_FILM && m < GO_COUNT && (m < GO_ORBIT || !P.people.empty())) P.go(m); }
EX(int, actor, u32 i) { return i < P.people.size() ? P.people[i].i : -1; }      // 第 i 顆「看誰」的按鈕是哪一個角色；-1：沒有了
EX(void, pick, int i) { hand(); P.pick(i); } EX(void, toggle) { hand(); P.toggle(); } EX(void, play, int on) { P.play = on > 0; } EX(void, seek, f64 t) { hand(); P.seek(t); } EX(void, step, int n) { hand(); P.step(n); } EX(void, nextSpeed) { P.nextSpeed(); } EX(void, turnBack) { P.turnBack(); } EX(void, scrub, int phase, f64 k) { hand(); P.scrub(phase, k); }
EX(void, dial, int k, f64 v) { P.dial(k, v); } EX(void, reset) { P.reset(); } EX(void, sheet, int k) { P.open(k); } EX(void, tell, int k) { hand(); P.tell(k); } EX(void, show, int on) { P.shown = on < 0 ? !P.shown : on > 0; } EX(void, wake) { hand(); P.wake(); } EX(void, dirty) { P.dirty = true; }
EX(void, key, u32 k, int on) { P.key(k, on > 0); } EX(void, letGo) { P.letGo(); } EX(void, lift, f64 v) { P.lift = v; } EX(void, wheel, f64 d) { hand(); P.wheel(d); } EX(void, look, f64 dx, f64 dy, f64 k) { hand(); P.look(dx, dy, k); }
EX(void, down, int id, f64 x, f64 y, int mouse, f64 sx, f64 sy, f64 sw) { const f64 s[3] = {sx, sy, sw}; hand(); P.down(id, x, y, mouse > 0, s); } EX(void, drag, int id, f64 x, f64 y) { hand(); P.drag(id, x, y); } EX(void, up, int id, int ok, f64 u, f64 v) { hand(); P.up(id, ok > 0, u, v); }
EX(const f64*, shown) { static f64 o[3]; o[0] = P.seen.cut; o[1] = P.seen.fade; o[2] = (f64)P.inside; return o; }      // 檢查用：這一格是不是換鏡頭、畫面多亮、哪幾個角色不畫（一個一位元）
static std::vector<Key> keys; EX(Key*, keysOf, u32 n) { keys.resize(n); return keys.data(); } EX(const Key*, here) { keys.assign(1, P.here()); return keys.data(); } EX(void, recall) { hand(); wish = 0; P.recall(keys[0]); } EX(void, run) { hand(); wish = 0; P.run(keys); }      // 存好的鏡頭：先要一塊放得下 n 個的地方，寫好再叫。一個十一個數：秒、站哪、看哪、視角、光圈、對焦、曝光
EX(const Panel*, panel) { return &P.panel; } EX(int, folk) { return P.cast ? 1 : 0; } EX(int, held) { return P.held(); }      // folk：人物到了沒有；held：走路正被門或車擋著

// ── 檢查用 ── 照指定的鏡頭畫一張、問影片在第幾秒的鏡頭……（web/live/peek.mjs）
static f64 cam[26]; static_assert(sizeof(Me) == 21 * 8);
static const f64* give(const Cam& c) { f64* o = cam; for (const D3* v : {&c.pos, &c.R, &c.U, &c.F}) for (int i = 0; i < 3; i++) *o++ = (*v)[i]; for (f64 x : {c.fov, c.lens, c.focus, c.exposure, c.room[0], c.room[1], c.room[2], c.room[3], c.fov0, (f64)c.shot, (f64)c.cut, c.face.x, c.face.y, c.face.z}) *o++ = x; return cam; }
EX(f64*, camSpot) { return cam; } EX(const f64*, film, f64 t) { return give(P.film ? filmCamera(*P.film, t) : P.first); } EX(const f64*, camera, f64 dt) { return give(P.camera(dt)); } EX(Knobs*, knobs) { return &R->k; } EX(Me*, me) { return &P.me; } EX(const f64*, lapsOf) { return laps; }
EX(void, render, f64 t, int w, int h, int fine) { Cam c; const f64* o = cam; for (D3* v : {&c.pos, &c.R, &c.U, &c.F}) for (int i = 0; i < 3; i++) (*v)[i] = *o++; c.fov = o[0]; c.lens = o[1]; c.focus = o[2]; c.exposure = o[3]; for (int i = 0; i < 4; i++) c.room[i] = o[4 + i]; c.fov0 = o[8]; c.shot = (int)o[9]; c.cut = o[10] > 0; c.face = D3(o[11], o[12], o[13]); R->render(c, t, w, h, fine > 0); }
EX(void, resize, int w, int h) { P.rw = w; P.rh = h; R->k.age = 0; R->resize(w, h); } EX(void, screen, int w, int h) { R->scr[0] = w; R->scr[1] = h; } EX(int, width) { return R->w(); } EX(int, height) { return R->h(); }
EX(const f64*, count) { static f64 o[LS_COUNT * 2 + 4]; for (f64& x : o) x = 0; for (auto& d : R->view->draws) { o[d.shape * 2] += drawTris(d); o[d.shape * 2 + 1]++; } f64* e = o + LS_COUNT * 2; e[0] = R->view->tris; e[1] = R->view->n; e[2] = R->view->seen; e[3] = gCalls; gCalls = 0; return o; }
#endif
