// 鏡頭在哪、時間多少：播放和倒轉、走路、飛、繞著人看、跟著人走、對焦、曝光、裡面畫多大。不碰顯示卡也不碰網頁（測試直接用原生程式跑）
#pragma once
#include <array>
#include "../live/cast.h"
#include "../live/walk.h"
#include "crate.h"
#include "pace.h"
#include "things.h"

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
struct Me { D3 foot, p{0, EYE, 0}, v; f64 yaw = 0, pitch = 0, dist = 4, turn = 0, tilt = 0.15, head = 0, af = 4, to = 0, pull = 1, ex = 1, lit = 0, eye = 0, at = 0, lean = -1, rise = 0; };
struct Key { f64 t = 0; D3 at, look; f64 fov = 40, lens = 0, focus = 5, exposure = 1; };      // 存好的一個鏡頭
Cam along(const std::vector<Key>& K, f64 t);                                  // 連成一段路：和 engine/scene/film.cpp 的 Film::camera 同一條曲線
Cam filmCamera(const LiveCast& C, f64 t);                                     // 影片在第 t 秒的鏡頭
f64 mmOf(f64 fov); f64 fovOf(f64 mm); f64 lensOf(f64 mm, f64 stop); f64 stopOf(const Cam& c);      // 焦距（底片高 24 公釐）、光圈值 ↔ 視角、光圈半徑（公尺；0＝全部清楚）

struct Player {
    // 場景給的
    struct Body { int i; bool horse; }; struct Shot { f64 from, to; };
    Land* land = nullptr; WalkMap map; const LiveCast *film = nullptr, *cast = nullptr; const CastFrame* now = nullptr; Cam first;      // film：影片的鏡頭（還沒到就一直是 first）；cast、now：人物這一刻在哪
    f64 seconds = 1, fps = 24, asp = 16 / 9.0, t0 = 0, rest = 600; bool touch = false; std::vector<Shot> shots; std::vector<Body> people;      // rest：幾秒沒有人碰就自己暫停（0：不停）
    std::vector<u8> make; CastFrame pose;                                     // make：每個角色是人、馬還是東西（Make）；pose：這一刻的骨頭，自己算的。now 指著它就每一格自己更新（檢查用的程式可以指到別的地方）

    // 現在的樣子
    struct Dials { f64 mm = 0, stop = -1, focus = 0, ev = 0; }; static Dials loose() { Dials d; d.mm = 28; d.stop = 0; return d; }      // 自己轉的旋鈕。看影片的時候：mm 0、stop −1、focus 0 是「照影片」
    int mode = GO_FILM, who = 0, speed = 0, sheet = 0, say = 0; f64 t = 0; bool play = true, back = false, touched = false, cut = true, fine = false, shown = true, dirty = false; Dials own, free = loose(); std::vector<Key> track;      // sheet：開著哪個面板（1 鏡頭設定、2 存好的）；touched：有人動過
    Me me; Cam seen; bool has = false; Panel panel; u64 inside = 0;           // seen：這一格的鏡頭；inside：鏡頭正穿過誰（第幾個角色就是第幾位）：這一格不畫他，才不會看到破碎的裡面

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
    void meet(const LiveCast* c, const CastFrame* f);                         // 人物到了：之前看的是猜的地方，從這裡接到真的那個人
    void know(const LiveCast* c, std::vector<Lump> v);                        // 每個角色一塊一塊佔多大，已經量好了（沒給的話，第一次用到才量）
    bool held() const { return mode == GO_WALK && met_ > 0 && !soft_; }       // 走路正被門或車擋著（網頁拿來說為什麼過不去）
    Cam camera(f64 dt); const Lump& lumpOf(int actor) { static const Lump none; lumps(); for (auto& q : lump_) if (q.actor == actor) return q; return none; }      // lumpOf：檢查用
private:
    struct Target { D3 at, foot, head; f64 yaw = 0, snug = 1.35, least = 0.6, face = 1; bool on = false; }; struct Finger { int id; f64 x, y, far, at; size_t n; bool mouse; };
    bool litOn_ = false, stay_ = false; u32 keys_ = 0; f64 iw_ = 1280, ih_ = 720, bar_ = 800, sx_ = 0, sy_ = 0, ox_ = 0, oy_ = 0, wide_ = 0; int stickId_ = -1; std::vector<Finger> fingers_; int drag_ = -1;
    f64 at_ = 0, last_ = 0, woke_ = 0, told_ = 0, asked_ = 0; int shot_ = -2; bool rested_ = false, tapAsk_ = false, afAsk_ = false; f64 tapU_ = 0, tapV_ = 0, tapX_ = 0, tapY_ = 0; Cam drawn_; f64 drawnT_ = 0; bool hasDrawn_ = false; u32 more_ = PT_KNOBS | PT_QUIET | PT_CLOCK | PT_PIN;
    // 繞著人看、跟著人走（怎麼讓開牆，看 player.cpp 的 perch）
    struct Perch { f64 a = 0, tilt = 0, far = 4, x = 0, y = 0; } stood_; f64 aside_ = 0, gap_ = 0, slack_ = 0, edge_ = 0, from_ = 0, rush_[2] = {}; u64 bare_ = 0; f64 dusk_ = 1; bool hop_ = false; f64 jam_ = 0, wait_ = 0; bool still_ = false; f64 veil_ = 0;      // Perch：鏡頭怎麼站（角度、原本要多高多遠、靠近幾成、抬高幾成）；stood_：上一格真的這樣站；aside_：自己換角度，還有幾度沒轉到；gap_：這個角度怎麼都看不到，先看旁邊那個（edge_、from_：上一格停在哪個角度等、手在哪個角度；slack_：正滑到另一邊，還差多少）；rush_：補差額的速度；bare_：擋住他的傘和門，這一格不畫；dusk_：畫面多亮（1 照常、0 全黑）；hop_：正要換到門框的另一邊，暗下去；still_：按下暫停以後還沒有人動過，鏡頭停在那一刻；veil_：貼著他的門、傘擋住他的頭幾秒了
    std::vector<D3> trail_; f64 trailT_ = 0; u64 away_ = 0;                   // away_：播放著、正走過去的別人（和他走在一起的不算）：讓他們走過去，鏡頭不躲，碰到了就不畫；trail_：一會兒以前大家在哪裡
    typedef std::array<u64, 64> Fine; std::vector<Fine> fine_; std::vector<int> fines_; struct Near { D3 at, ax[3], lo; f64 w[3]; const Fine* fine = nullptr; u64 has; f64 r; D3 mid; int actor; bool still = true; }; std::vector<Lump> lump_; std::vector<Near> near_, own_, gear_; struct Pole { D3 foot, head; }; std::vector<Pole> folk_; const LiveCast* lumped_ = nullptr; std::vector<f64> bulk_; bool mine_ = false; f64 hid_ = 0, poseT_ = -1e30; const LiveCast* posed_ = nullptr;      // fine_：傘、門、車分得更細，16 × 16 × 16 格（傘底下看得到人，粗的格子看不出來）；fines_：第幾塊用第幾份；near_：這一刻在他附近的別人、馬、車；folk_、gear_：其中的人（一個當成一根柱子）、其他的東西，不算正走過去的；own_：他自己；mine_：角度是自己拖的，不要再幫忙換；hid_：被擋住幾秒了
    void lumps(); void drift(); void crowd(const Target& g); bool masked(const Target& g, D3 p, bool all) const; static bool by(const Near& n, D3 p, f64 r); static bool touches(const std::vector<Near>& v, D3 p, f64 r) { for (auto& n : v) if (by(n, p, r)) return true; return false; } static bool pierces(const Near& n, D3 a, D3 b); static bool hides(const Near& n, D3 head, D3 p); D3 perch(const Target& g, const Perch& s, D3* aim) const; f64 score(const Target& g, D3 p, D3 o, bool all) const; f64 rate(const Target& g, int n, int s, int old) const; void plan(const Target& g, f64 a, int wing, f64 stay); void on(f64 a, f64* x, f64* y) const; f64 hole(const Target& g, f64 a, f64 way = 0) const; D3 ahead(f64 dt) const; void sight(const Target& g); void settle(); u8 kind(int i) const { return (size_t)i < make.size() ? make[(size_t)i] : (u8)MK_HUMAN; } f64 choose(const Target& g); f64 jammed(D3 p, D3 aim) const; f64 way() const { return mode == GO_FOLLOW ? me.head : 0; } f64 wide() const { return (f64)cw / ch * free.mm; }
    mutable f32 cost_[72][54]; mutable int born_[72][54] = {}; int age_ = 1000, calmed_ = 0; mutable u64 blind_[72] = {}; f32 base_[54]; std::vector<u8> way_; int mid_ = 0; D3 soon_[3]; u64 seenAway_ = 0; D3 seenAt_, seenHead_, seenSoon_; f64 seenDist_ = -1, seenTilt_ = 0, seenT_ = 0, seenWide_ = 0; int seenWho_ = -1; size_t seenLand_ = 0;      // cost_：每五度、每種站法幾分（−1：還沒量）；blind_：哪幾種看不到頭；base_：每種站法本來就要扣的；way_：挑好的路，從第 mid_ 個五度開始；soon_：再過一下子他走到哪裡；seen…：是照什麼量的
    // 走路：門、車、人擋在前面
    struct Was { int actor, bone; Spot mid, at; }; std::vector<Block> block_; std::vector<Was> was_; std::vector<u8> land_; u64 let_ = 0; f64 push_ = 0, going_ = 1, met_ = 0, walkT_ = 0, again_ = 0; int bump_ = 0, side_ = 0; bool soft_ = false; bool haven_ = false, tried_ = false; D3 to_; Spot dodge_; f64 slip_ = 0, late_ = 0; u64 pass_ = 0, exit_ = 0;      // block_：身邊擋路的；was_：上一格在哪裡（at：他站的地方）；land_：走路的圖上哪些是走得開的；let_：正穿過誰（不擋，離開了才又擋）；push_：走不動幾秒了；going_：最近走成幾成；bump_、soft_、met_：剛剛碰到誰、是不是人、還記著多久；side_：正往哪一邊繞開；tried_：想過是不是被關住了；to_：最近的空位；again_：找不到的話，幾點再找一次；dodge_：有人走過來，正往哪個方向讓開（0：沒有）；slip_、late_：讓得多快、被推了幾秒；pass_：沒有空位可以讓，正讓誰穿過去；exit_：被關住了，哪幾扇門推得開
    void fresh(); void stroll(f64 dt); u64 dodge(const std::vector<Was>& was, f64 dt); D3 paced(D3 p, f64 x, f64 z) const; const Block* stuck(D3 p, u64 let, f64* deep, Spot* out) const; bool haven(D3* to) const; bool beyond(f64 x, f64 z) const; bool caged() const; u64 within(D3 p) const; static Near block(const Lump& q, const Mat34& M);
    f64 calm_ = 0;
    Target target() const; Target where(int i, D3* head) const; f64 lit(const Cam& c) const; f64 eyes(const Cam& c) const; void adapt(); f64 fit(f64 fov, f64 want) const; D3 aimed(f64 yaw, f64 pitch) const; Dials& dials() { return mode == GO_FILM ? own : free; } void span(f64* a, f64* b) const;
    void push(f64 x, f64 y); void tap(f64 x, f64 y, bool finger, f64 u, f64 v); void move(f64 dt); void pass(f64 dt); void focusing(f64 dt); void size(f64 a); f64 most() const { return touch ? 1.3e6 : 3.7e6; }
};

}  // namespace i2m
