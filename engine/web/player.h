// 鏡頭在哪、時間多少：播放和倒轉、走路、飛、繞著人看、跟著人走、對焦、曝光、裡面畫多大。不碰顯示卡也不碰網頁（測試直接用原生程式跑）
#pragma once
#include "../live/cast.h"
#include "../live/walk.h"
#include "crate.h"
#include "pace.h"

namespace i2m {

const f64 EYE = 1.6;                                                          // 走路時眼睛多高
enum Mode : int { GO_FILM, GO_WALK, GO_FLY, GO_ORBIT, GO_FOLLOW, GO_COUNT };
enum Say : int { SAY_NOTHING, SAY_WALK, SAY_FLY, SAY_ORBIT, SAY_FOLLOW, SAY_HANDS, SAY_SAVED, SAY_TRACK, SAY_REST };      // 畫面上方的一句話是第幾句（文字在 walk.mjs 的 SAY）
enum Paint : u32 { PT_KNOBS = 1, PT_SAY = 2, PT_QUIET = 4, PT_PIN = 8, PT_CLOCK = 16, PT_DIALS = 32, PT_STICK = 64, PT_RING = 128, PT_SHEET = 256, PT_NET = 512, PT_MODE = 1024 };      // 這一格有哪些東西要網頁重畫
constexpr int FINEST = 256;                                                 // 停著的時候疊幾張就算最細，不再畫
enum Held : u32 { HK_FORTH = 1, HK_BACK = 2, HK_LEFT = 4, HK_RIGHT = 8, HK_UP = 16, HK_DOWN = 32, HK_FAST = 64 };      // 按著的鍵

// 網頁照著畫按鈕和文字的那一塊；次序和 web/live/engine.mjs 的 PANEL 一樣（tests/engine.cpp 會比對）
#define I2M_PANEL(X) X(mode) X(who) X(play) X(back) X(speed) X(say) X(quiet) X(sheet) X(t) X(pin) X(shot) X(mm) X(stop) X(focus) X(ev) X(atMm) X(atStop) X(atFocus) X(own) X(stickX) X(stickY) X(ringX) X(ringY) X(w) X(h) X(ms) X(fine) X(clock) X(doing) X(part) X(up) X(done)
struct Panel {
#define I2M_E(n) f64 n = 0;
    I2M_PANEL(I2M_E)
#undef I2M_E
};

// 自己走的時候：腳、眼睛、速度、朝哪看；繞著人看的時候離多遠、什麼角度；對焦、曝光。全部是 f64：檢查用的網頁程式直接照位置讀
struct Me { D3 foot, p{0, EYE, 0}, v; f64 yaw = 0, pitch = 0, dist = 4, turn = 0, tilt = 0.15, head = 0, af = 4, to = 0, pull = 1, ex = 1, lit = 0, eye = 0; };
struct Key { f64 t = 0; D3 at, look; f64 fov = 40, lens = 0, focus = 5, exposure = 1; };      // 存好的一個鏡頭
Cam along(const std::vector<Key>& K, f64 t);                                  // 連成一段路：和 engine/scene/film.cpp 的 Film::camera 同一條曲線
Cam filmCamera(const LiveCast& C, f64 t);                                     // 影片在第 t 秒的鏡頭
f64 mmOf(f64 fov); f64 fovOf(f64 mm); f64 lensOf(f64 mm, f64 stop); f64 stopOf(const Cam& c);      // 焦距（底片高 24 公釐）、光圈值 ↔ 視角、光圈半徑（公尺；0＝全部清楚）

// 人、馬、車擋不擋得住鏡頭：每根骨頭帶著的那一塊（靜止座標）分成 4 × 4 × 4 小格，has 記哪幾格裡有表面——傘底下、車窗這種空的地方看得過去。布不算，它自己飄
struct Lump { Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; u64 has = 0; i32 actor = -1; };
std::vector<Lump> lumpsOf(const LiveCast& C);
struct Player {
    // 場景給的
    struct Body { int i; bool horse; }; struct Shot { f64 from, to; };
    Land* land = nullptr; WalkMap map; const LiveCast *film = nullptr, *cast = nullptr; const CastFrame* now = nullptr; Cam first;      // film：影片的鏡頭（還沒到就一直是 first）；cast、now：人物這一刻在哪
    f64 seconds = 1, fps = 24, asp = 16 / 9.0, t0 = 0, rest = 600; bool touch = false; std::vector<Shot> shots; std::vector<Body> people;      // rest：幾秒沒有人碰就自己暫停（0：不停）

    // 現在的樣子
    struct Dials { f64 mm = 0, stop = -1, focus = 0, ev = 0; }; static Dials loose() { Dials d; d.mm = 28; d.stop = 0; return d; }      // 自己轉的旋鈕。看影片的時候：mm 0、stop −1、focus 0 是「照影片」
    int mode = GO_FILM, who = 0, speed = 0, sheet = 0, say = 0; f64 t = 0; bool play = true, back = false, touched = false, cut = true, fine = false, shown = true, dirty = false; Dials own, free = loose(); std::vector<Key> track;      // sheet：開著哪個面板（1 鏡頭設定、2 存好的）；touched：有人動過
    Me me; Cam seen; bool has = false; Panel panel;                           // seen：這一格的鏡頭

    // 手
    void go(int m, bool hint = true); void look(f64 dx, f64 dy, f64 k); void closer(f64 k); void toggle(); void seek(f64 x); void step(int n); void nextSpeed(); void turnBack(); void pick(int i); void dial(int which, f64 v); void reset(); void open(int which); void tell(int what);
    void scrub(int phase, f64 k);                                             // 拖時間軸：0 按下、1 拖、2 放開；k：0..1
    void key(u32 k, bool on) { keys_ = on ? keys_ | k : keys_ & ~k; } void letGo() { keys_ = 0; lift = 0; } f64 lift = 0; void clock(f64 now) { at_ = now; } void wake() { woke_ = at_; }      // clock：動手之前先說現在幾點（毫秒）
    void down(int id, f64 x, f64 y, bool mouse, const f64* stick); void drag(int id, f64 x, f64 y); void up(int id, bool tapOk, f64 u, f64 v); void wheel(f64 d);      // 指頭和滑鼠；stick：搖桿的中心和寬（沒有就 0）；u、v：放開的地方在畫面的幾成（左下角算起）
    void recall(const Key& k); void run(std::vector<Key> k); Key here() const;

    // 畫多大：畫布跟著螢幕；裡面算多大看跑不跑得動，停下來的時候算到最大
    void layout(f64 w, f64 h, f64 dpr, f64 barWidth); int cw = 1280, ch = 720, rw = 0, rh = 0; Pacer pacer; f64 busy = 0; bool loading = false;      // busy：上一格主執行緒算了幾毫秒；loading：背後還在收資料
    // 每一格：算好鏡頭；回傳要畫幾次（0：停著而且已經修到最細）。fineDone：細修過幾次了
    void begin(f64 now) { at_ = last_ = woke_ = now; } int tick(f64 now, int fineDone); u32 paint();      // paint：從上一次以來，哪些東西要網頁重畫
    bool ask(f64* u, f64* v, int* who); void far(int who, f64 z);              // 想知道畫面上某一點有多遠；有答案了（z < 0：天空）
    Cam camera(f64 dt);
private:
    struct Target { D3 at, foot, head; f64 yaw = 0; bool on = false; }; struct Finger { int id; f64 x, y, far, at; size_t n; bool mouse; };
    bool litOn_ = false, stay_ = false; u32 keys_ = 0; f64 iw_ = 1280, ih_ = 720, bar_ = 800, sx_ = 0, sy_ = 0, ox_ = 0, oy_ = 0, wide_ = 0; int stickId_ = -1; std::vector<Finger> fingers_; int drag_ = -1;
    f64 at_ = 0, last_ = 0, woke_ = 0, told_ = 0, asked_ = 0; int shot_ = -2; bool rested_ = false, tapAsk_ = false, afAsk_ = false; f64 tapU_ = 0, tapV_ = 0, tapX_ = 0, tapY_ = 0; Cam drawn_; f64 drawnT_ = 0; bool hasDrawn_ = false; u32 more_ = PT_KNOBS | PT_QUIET | PT_CLOCK | PT_PIN;
    f64 aside_ = 0;                                                           // 繞著人看、跟著人走：要去的角度是牆，現在讓開多少（弧度）
    struct Near { D3 at, ax[3], lo; f64 w[3]; u64 has; f64 r; }; std::vector<Lump> lump_; std::vector<Near> near_; const LiveCast* lumped_ = nullptr; bool folk_ = false, mine_ = false; f64 hid_ = 0;      // near_：這一刻在他附近的別人、馬、車；folk_：挑角度的時候也不能被他們擋住；mine_：角度是自己拖的，不要再幫忙換；hid_：被擋住幾秒了
    void crowd(const Target& g); bool masked(const Target& g, D3 p) const;
    f64 calm_ = 0;
    Target target() const; Target where(int i, D3* head) const; f64 lit(const Cam& c) const; f64 eyes(const Cam& c) const; void adapt(); f64 fit(f64 fov, f64 want) const; D3 spot(const Target& g, f64 turn, f64 x) const; bool sees(const Target& g, D3 p) const; f64 reach(const Target& g, f64 turn, f64 least) const; f64 dodge(const Target& g, f64 x) const; D3 aimed(f64 yaw, f64 pitch) const; Dials& dials() { return mode == GO_FILM ? own : free; } void span(f64* a, f64* b) const;
    void push(f64 x, f64 y); void tap(f64 x, f64 y, bool finger, f64 u, f64 v); void move(f64 dt); void pass(f64 dt); void focusing(f64 dt); void size(f64 a); f64 most() const { return touch ? 1.3e6 : 3.7e6; }
};

}  // namespace i2m
