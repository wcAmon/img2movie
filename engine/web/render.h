// 一格畫面：影子圖（只畫一次）→ 每個像素看到什麼 → 遮蔽、霧 → 光照 → 時間累積 → 泛光、底片
#pragma once
#include "people.h"
#include "stage.h"

namespace i2m {

struct Quality { LiveQuality cull; int shadow, fogDiv, fogN, cast; f64 hairPx; int hairMin, hairMax, hairS, dof, march, env, lamp, lamps, under; }; const Quality& quality(bool low);
struct Uses { std::vector<int> solid, cast; bool plant = true, hair = true, gloss = false, env = false, fine = false, any = false; int lamps = 0, mats = 0; };      // 這個場景用到哪些材質、有沒有亮面和燈（目錄裡寫的）：沒用到的程式不編
struct Knobs { i32 frame = 0, age = 0, fine = 0, occ = 1, hold = 1, jitter = 1, lens = 1, under = 1, nobody = 0, skip = 0, probeAt = 0, held = 0; f32 sharp = 0.35f, cullMs = 0; };      // 第幾格、離上次換鏡頭幾格、停下來細修了幾格；其他是檢查用的開關（skip：哪幾種形狀不畫）。網頁直接讀寫這一塊（web/live/peek.mjs）

struct Renderer {
    Knobs k; const Quality& Q; World W; People* K = nullptr; View* view = nullptr;
    Renderer(bool low, int debug, const Uses& u);
    void people();                                                            // 目錄裡有人物才編他們的程式
    enum Want { DARK, FIRST, CAST, REST }; std::vector<Prog*> programs(Want w, const Stage* s = nullptr) const;      // 畫影子的、第一眼的、人物的、其餘的。s：只要這份場景用得到的（一般的場景只有幾種植物的形狀）
    void scene(Stage* s);                                                     // 換上一份場景：先把它的太陽影子圖畫在背後，畫完才整份換過去
    f64 shadowStep(f64 most);                                                 // 畫這麼多個三角形；回傳完成幾成，1 就是已經換過去了
    f64 prepStep(int envs = 4);                                               // 燈的影子、倒影用的環境圖：每叫一次畫一張；回傳完成幾成。envs：環境圖做到第幾個位置為止（第一個離片頭的鏡頭最近；要等全部的程式編好）
    bool comb(People& p);                                                      // 人物搬上去之後、cast 之前：挑出看得到的髮絲。做一點，還有就回 true
    void cast(People* p);
    void resize(int w, int h); int w() const { return W_; } int h() const { return H_; }
    // 停下來慢慢算的時候：上一張畫完了才送下一張。還沒畫完的每一張，顯示卡都要留著它的三角形：以前一停下來就連送四張，電影院多吃 3 GB，再播也不還
    bool idle(); void sent() { road_ = gl_fenceSync(); gl_flush(); }          // idle：上一張畫完了；sent：這一張送出去了
    void thin(f64 to, bool now) { lean_ = now ? to : lean_ + clamp(to - lean_, -0.02, 0.02); }      // 跑不動的時候東西畫粗一點（pace.h 的 lean）：一格只換一點點，看不出是哪一刻換的
    void render(const Cam& cam, f64 t, int outW, int outH, bool fine = false, bool env = false);      // fine：時間和鏡頭都停著，每格換光圈上的一點、慢慢平均
    bool ask(f64 u, f64 v, int who);                                          // 畫面上某一點（從左下角算，0..1）的東西有多遠；上一次還沒回來就回 false
    bool answer(int* who, f64* z);                                            // 每一格叫一次（停下來不畫的時候也要叫）；有答案才回 true。z < 0：天空
    int scr[2] = {0, 0};                                                      // 畫布多大（瀏覽器說的）
private:
    struct Frame { f32 VP[16], prev[16], inv[16], sunVP[16], cam[4], eye[4], sun[4], sunE[4], avg[4], fogA[4], fogB[4], fogC[4], res[4], misc[4], jit[4], shadow[4], sh[36], vol[36], castVP[16], cast[4], room[4], env[16], skyX[4]; } D_ = {}; Ubo U_;
    struct LampRow { f32 at[4], power[4], dir[4], map[4]; }; struct Lights { LampRow lamp[16]; f32 cast[3][16], n[4], range[3][4]; u32 open[16][64]; } L_ = {}; Ubo LU_;
    static_assert(sizeof(Frame) == (16 * 4 + 4 * 30 + 24 + 20) * 4 && sizeof(Lights) == 1280 + 16 * 256);
    Uses uses_; Kit gbuf_, shadowKit_; Prog *solidS_ = nullptr, *castK_[32] = {}, *castZ_[32] = {}, *lining_ = nullptr, *castS_ = nullptr, *slabP_ = nullptr, *fillP_ = nullptr, *underP_ = nullptr, *glowP_ = nullptr, *hairPt_ = nullptr, *hair_ = nullptr, *hairS_ = nullptr, *veilP_ = nullptr, *who_ = nullptr; struct Comb { Fbo f; Tex x, z; struct { u32 b = 0, sync = 0; } ring[8]; std::vector<u32> hit; std::vector<u8> px; int at = 0, got = 0; } comb_;
    Prog *ao_, *far_, *fog_, *light_, *taa_, *acc_, *dofa_, *doft_, *dofg_, *dofu_, *down_, *up_, *post_, *probe_, *env_ = nullptr; struct Glass { Prog *tint = nullptr, *add = nullptr, *solid = nullptr, *back = nullptr; } still_, moving_; Defs defs_;
    // 太陽和場景
    struct Box { D3 c; f64 h, z, uv[2]; }; struct Job { Stage* s; Box box; Tex x; Fbo f; View* view; size_t at = 0; std::vector<f64> tri; bool cut = false, far = false; }; Job* job_ = nullptr; Stage* S_ = nullptr; View* side_ = nullptr; Tex shadow_; D3 sun_, sx_, sy_;
    // 會動的東西自己的影子圖、腳下擋住多少天空光
    Tex castD_, castH_, veil_, slab_, body_, under_, blankD_, blankR_, blankA_; Fbo castF_, castHF_, veilF_, slabF_, bodyF_, underF_;      // castD_：只有身體和衣服；castH_：再加頭髮；veil_：頭髮擋掉多少
    f64 half_ = 0, zr_ = 0, wide_ = 0, low_[4] = {};
    // 燈、環境圖
    struct Light { const Lamp* l; f64 e, half, near, far; bool wide; int n, layer; }; struct On { const Light* l; D3 pos; f64 e; }; std::vector<Light> LP_; std::vector<On> on_; Tex lampT_, envT_, envX_; std::vector<Fbo> lampZ_; int envN_ = 0; struct Todo { bool env; int a, b; View* v; }; std::vector<Todo> todo_; size_t all_ = 0;
    // 跟著解析度的畫布
    struct Bufs { Tex A, N, E, V, Z, ao, fog, hdr, h[2], far, bl[6], acc[2], dc, dt[2], df, dn, dout, seen, gz, gback; Fbo gF, farF, aoF, fogF, hdrF, hF[2], blF[6], accF[2], dcF, dtF[2], dgF, doF, seenF, gF2, gtF, gbackF; int nb = 0; bool on = false; } T_, envB_; int W_ = 0, H_ = 0; f64 lean_ = 0; f32 leaf_ = 0; u32 road_ = 0;
    struct Held { bool on = false; D3 pos, F, U; f64 cos, ppm; int W; bool occ, fine; int frame, seen; f32 leaf; } held_; std::vector<u32> off_; std::vector<u32> pots(const Cam& c) const;      // 上一次挑選時的鏡頭，葉子畫到幾個像素
    struct Seen { u32 b = 0, sync = 0, n = 0; M4 vp; D3 pos, R, U, F; f64 px, py; int w, h, frame, stay = 0; std::vector<Vec4> locks; } ring_[3], occ_; bool hasOcc_ = false; int stay_ = 0, stays_ = 0; std::vector<u8> read_;      // 上一兩格的深度讀回來（不等顯示卡：好了才拿）
    struct Probe { Tex x; Fbo f; u32 b = 0, sync = 0; bool ask = false; f64 u = 0, v = 0; int who = 0; } pr_;
    const Tex* look_ = nullptr;      // 播放時給人看的最後一張（在 T_ 裡）
    bool hasPrev_ = false; M4 prevVP_; D3 prevPos_; f64 prevT_ = 0, prevJ_[2] = {};
    void constants(const Box& b); void send() { U_.up(&D_, sizeof D_); } void lampsUp(View* v); void lampDraw(const Light& l, int f, View* v); void lampsAt(f64 t); void lampCast(); void envUp(); void envDraw(int k, int i); void wipe(Bufs& T); void castShadow(); void castMap(); void groundMap(); void lit(); void glassPass(); void occPoll(); void occSend(const M4& vp, const Cam& c, f64 px, f64 py); bool occNow(const Cam& c, const M4& P, Occ& o) const; void occForget();
    void cull(const Cam& c, const M4& V, const M4& P, f64 ppm, bool fine, bool moved, const Occ* o); bool unseen(size_t i, D3 c, const Occ& o) const; const Tex& lensDof(const Tex& src, const Cam& c, f64 ppm); Glass glass(const char* vs, const Defs& d, const std::vector<int>& g) const; bool has(const std::vector<int>& v, int k) const { return std::find(v.begin(), v.end(), k) != v.end(); }
};

}  // namespace i2m
