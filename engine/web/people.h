// 人、馬、布、頭髮：每一刻的姿勢由 engine/live/cast.cpp 算，這裡搬進顯示卡、展開髮絲、畫出來
#pragma once
#include "../live/cast.h"
#include "gl.h"
#include "mat.h"

namespace i2m {

struct CastVtx { Vec3 p; i16 n[2]; u32 c, aux; Vec2 uv; u16 j[4]; u8 w[4]; u8 pad[4]; }; static_assert(sizeof(CastVtx) == 48);      // pad[0]：離髮根多近
struct People {
    struct Run { u32 kind, at, n; bool shut; };                               // 同一種材質的三角形；shut：是包起來的面（布的裡面要另外畫一次）
    struct Part { u32 first, moving, move, mat; int cloth, actor; f64 back; std::vector<Run> runs; };
    struct Hair { int pts, segs, bone, actor, max, per, at, row, n = 0, from = 0; f64 mat, mat2, clump, wave, width, taper, guide, root, lit, w; f64 count; };
    LiveCast C; CastFrame now; std::vector<Part> parts; std::vector<Hair> hairs; std::vector<D3> heads; bool timed = false, up = false;      // timed：時間軸到了（鏡頭問得到）；up：全部搬上去了

    bool take(u32 kind, const void* p, size_t n);                             // 收一包：0 時間軸、1 一塊表面、2 一叢頭髮
    bool step(const std::vector<f32>& mats, u32 castMat, int hairMax);         // 搬一段；還有就回 true
    bool pose(f64 t, bool jump);                                              // 換到第 t 秒的樣子；回傳有沒有變。jump：換鏡頭或拖時間軸，不要算移動量
    bool lod(D3 eye, f64 ppm, f64 hairPx, int hairMin);                       // 這一格要畫幾根髮絲：越遠越少、每根越寬，蓋住的面積不變
    bool turn(int k);                                                         // 停下來細修的第幾次：每次換下一批髮絲
    void light(Prog* p);                                                      // 身上的光：這一刻的十幾個顏色 × 每一點的係數
    void points(Prog* p);                                                     // 髮絲上的每一點在哪裡（畫成一張貼圖）
    template <class F> void mesh(F pick) { begin(); for (auto& p : parts) for (auto& r : p.runs) if (Prog* q = pick(r)) run(p, r, q); }
    void strands(Prog* p, int most = 1 << 30, f64 minW = 0);
    void box(const D3 ax[3], f64 o[6]) const;                                 // 這一格的人物在三個方向上各佔多寬
    f64 seconds() const { return C.frames > 1 ? (C.frames - 1) / (f64)C.fps : 0; }
private:
    std::vector<CastVtx> Vb_; std::vector<u32> Ib_, Mv_; std::vector<Vec4> Bn_, Gd_, Rt_, Gl_; std::vector<i16> Gw_; struct Bound { Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; }; std::vector<Bound> Bx_;
    Tex bone_[2], move_[2], guide_, root_, glow_, lit_, strand_, pts_[2]; Fbo litF_, ptsF_[2]; u32 va_ = 0, at_ = 0, sn_ = 0; int cur_ = 0, prev_ = -1, gk_ = 0, gr_ = 0; bool still_ = false, all_ = false; f64 t_ = -1e30, litAt_ = -1e30, allAt_ = -1e30; std::vector<std::vector<CastStrand>> roll_;
    void build(const std::vector<f32>& mats, u32 castMat); void begin(); void run(const Part& p, const Run& r, Prog* q); void hair(Prog* p, const Hair& h);
};

}  // namespace i2m
