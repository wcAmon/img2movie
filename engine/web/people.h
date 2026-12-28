// 人、馬、布、頭髮：每一刻的姿勢由 engine/live/cast.cpp 算，這裡搬進顯示卡、展開髮絲、畫出來
#pragma once
#include "../live/comb.h"
#include "gl.h"
#include "mat.h"

namespace i2m {

struct CastVtx { Vec3 p; i16 n[2]; u32 c, aux; Vec2 uv; u16 j[4]; u8 w[4]; }; static_assert(sizeof(CastVtx) == 44);
struct People {
    struct Run { u32 kind, at, n; bool shut; };                               // 同一種材質的三角形；shut：是包起來的面（布的裡面要另外畫一次）
    struct Part { u32 first, moving, move, mat; int cloth, actor; f64 back; std::vector<Run> runs; };
    struct Lock { int at, max, n = 0, from = 0; D3 c; f64 r = 0, more = 0; bool seen = true, was = true; std::vector<u32> g; };      // 一叢裡長在一起的一束：從第幾根開始、有幾根（次序是亂的，只畫前面 n 根也均勻）；c、r：包住它的球；more：離引導髮最多多遠；seen、was：這一格、上一格看不看得到；g：用到哪幾根引導髮
    struct Hair { int pts, segs, bone, actor, max, per, at, row, n = 0, step = 1; f64 mat, mat2, clump, wave, width, taper, guide, root, lit, w; f64 count, seg = 0, all = 0, wide = 0; std::vector<Lock> locks; };      // seg：一段多長；step：隔幾段接一段；all：擲了幾根（max 是其中看得到的）；wide：看得到的全部都畫的時候，一根多寬
    LiveCast C; CastFrame now; std::vector<Part> parts; std::vector<Hair> hairs; std::vector<D3> heads; bool timed = false, up = false; u64 gone = 0;      // gone：鏡頭正穿過誰（第幾個角色就是第幾位），這一格不畫他。timed：時間軸到了（鏡頭問得到）；up：全部搬上去了

    bool take(u32 kind, const void* p, size_t n);                             // 收一包：0 時間軸、1 一塊表面、2 一叢頭髮
    bool step(const std::vector<f32>& mats, u32 castMat, int hairMax);         // 搬一段；還有就回 true
    void keep(const std::vector<u32>& hit);                                   // hit：每一根髮絲露出幾個像素；看不到的丟掉（step 搬完之後、開始畫之前叫一次）
    bool pose(f64 t, bool jump);                                              // 換到第 t 秒的樣子；回傳有沒有變。jump：換鏡頭或拖時間軸，不要算移動量
    template <class F> bool lod(D3 eye, f64 ppm, f64 hairPx, int hairMin, F seen) {      // 這一格要畫幾根髮絲：越遠越少、每根越寬，蓋住的面積不變；一根分幾段也是。seen(第幾束、中心、半徑)：看不到的一束不畫
        bool ch = false; size_t k = 0; for (auto& h : hairs) {
            const f64 d = fmax(0.3, len(heads[(size_t)h.actor] - eye) - 0.3), px = h.wide * ppm / d; f64 n = round0(h.max * fmin(1, fmax(hairMin / h.all, px / hairPx)) / 64) * 64, near = 1e9; if (n == 0) n = h.max; if (fabs(n - h.n) > h.n * 0.06 || !h.n) { h.n = (int)fmin(n, h.max); ch = true; } h.w = h.wide * h.max / h.n;
            for (Lock& l : h.locks) { l.was = l.seen; l.seen = seen(k++, l.c, l.r); if (l.seen && !l.was) ch = true; l.n = part(h, l, h.n); if (l.seen) near = fmin(near, len(l.c - eye) - l.r); } h.step = stepOf(h, 10 * fmax(0.3, near) / ppm);      // 一段在畫面上不到十個像素：隔一段接一段
        } return ch;
    }
    static int part(const Hair& h, const Lock& l, int n) { return (int)fmin(l.max, ceil((f64)l.max * n / h.max)); }      // 整叢畫 n 根的時候，這一束畫幾根
    static int stepOf(const Hair& h, f64 most) { return (int)clamp(floor(fmin(most, h.wave / 5) / h.seg), 1, 4); }      // 一段最長可以多長（公尺）→ 隔幾段接一段；捲的頭髮一圈至少五段
    bool turn(int k);                                                         // 停下來細修的第幾次：每次換下一批髮絲
    void light(Prog* p);                                                      // 身上的光：這一刻的十幾個顏色 × 每一點的係數
    void points(Prog* p, int most);                                           // 髮絲上的每一點在哪裡（畫成一張貼圖）；不在畫面裡的只算 most 根（影子要用）
    template <class F> void mesh(F pick, size_t only = ~(size_t)0) { begin(); for (auto& p : parts) if (!(gone >> (p.actor & 63) & 1) && (only == ~(size_t)0 || &p == &parts[only])) for (size_t i = 0; i < p.runs.size();) { Prog* q = pick(p.runs[i]); Run r = p.runs[i++]; while (i < p.runs.size() && pick(p.runs[i]) == q && p.runs[i].at == r.at + r.n) r.n += p.runs[i++].n; if (q) run(p, r, q); } }      // 用同一個程式畫、又連在一起的，併成一次。only：只畫第幾塊
    void strands(Prog* p);                                                    // 畫面
    void body(Prog* p, int actor);                                            // 一個人的身體，不要衣服（會飄開的不能算擋住）
    void every(Prog* p, const Hair& h);                                       // 一叢的每一根，不分遠近
    void shade(Prog* p, int most, f64 minW, f64 wide = 0);                    // 影子圖：畫 most 根，每根至少 minW 寬。wide：疊「擋掉多少」的那一張，一根攤開多寬
    void box(const D3 ax[3], f64 o[6]) const;                                 // 這一格的人物在三個方向上各佔多寬
    void span(size_t hair, D3 X, D3 Y, f64 o[4]) const;                       // 一叢頭髮在兩個方向上各佔多寬
    f64 seconds() const { return C.frames > 1 ? (C.frames - 1) / (f64)C.fps : 0; }
private:
    std::vector<CastVtx> Vb_; std::vector<u32> Ib_, Mv_; std::vector<Vec4> Bn_, Gd_, Rt_, Gl_; std::vector<i16> Gw_; struct Bound { Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; }; std::vector<Bound> Bx_; std::vector<D3> mids_, necks_;      // 每個人的頭的中心、從那裡到脖子底
    struct Lips { int part = -1, bone = -1; Vec3 eye; u32 up = 0, low = 0; f32 shut = 0; D3 at; f64 open = 1; }; std::vector<Lips> lips_;      // 每個人的臉：跟著哪根骨頭、靜止時兩眼中間往前四公分的那一點；嘴：上唇、下唇正中間的兩點，閉著的時候離多遠；這一格嘴在哪、張開幾成
    void face(const std::vector<f32>& mats);
    Tex bone_[3], move_[3], guide_[3], root_, glow_, lit_, strand_, pts_[3]; Fbo litF_, ptsF_[3]; u32 va_ = 0, at_ = 0, sn_ = 0; int cur_ = 0, prev_ = -1, gk_ = 0, gr_ = 0; bool still_ = false, all_ = false; f64 t_ = -1e30, litAt_ = -1e30, allAt_ = -1e30; std::vector<std::vector<CastStrand>> roll_; std::vector<std::vector<HairLock>> lock_;
    void build(const std::vector<f32>& mats, u32 castMat); void begin(); void run(const Part& p, const Run& r, Prog* q); void hair(Prog* p, const Hair& h); void ribbon(Prog* p, const Hair& h, const Lock& l, int n, int step); void lay();
};

}  // namespace i2m
