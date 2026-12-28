// 場景在顯示卡上的樣子，還有每一格「哪些小叢要畫」（真正的決定在 engine/live/live.cpp，這裡只搬資料、下繪製指令）
#pragma once
#include "crate.h"
#include "gl.h"
#include "mat.h"

namespace i2m {

// 兩份場景（先來的粗的、後來的細的）共用的：光點、天空、材質、燈、風、影片的設定
struct Lamp { D3 at, dir, p; f64 r = 0, ci = -1, co = -1, from = 0, to = 0, fps = 0; std::vector<f64> k, move; std::vector<u8> open; };      // 同 LiveLamp
struct World {
    Land land; std::vector<f32> mats;
    D3 sunDir, sunE, skyAvg, start; f64 sunSize = 0.5, fog[11] = {}, grade[8] = {}, wind[6] = {}, sunBox[3] = {}, stars = 0, yaw = 0; bool disc = true; u32 castMat = 0; Cam first; std::vector<D3> env; std::vector<Lamp> lamps;
    Tex vol[3], volS, floorT, sky, skyA, leafy, windT[3]; int gust = 0; std::vector<Ubo> matU; f64 windU[4] = {}, volU[36] = {};      // windU、volU：著色器要的那幾個數（uWind、uVol）。windT：三張輪著填，這一格用第 gust 張。只有一張的話，顯示卡要等上一格讀完才能填、填完才能開始這一格的植物，兩格就疊不起來
    void take(const Crate& c);
    void matUp();                                                             // 材質表搬上去
    void blow(f64 t);                                                         // 第 t 秒的風
private:
    f64 blown_ = -1e30;
};
struct Kit { Prog *solid[32] = {}, *plant[LS_COUNT] = {}; bool push = false; };      // 用哪個程式畫：固定網格看材質、植物看形狀。空的就跳過。push：影子圖用，實心的往後推一點，植物不推
struct Occ { M4 vp; f64 px, py, move, slack, side[4]; void put(LiveView& V) const { memcpy(V.ovp, vp.m, 64); V.px = (f32)px; V.py = (f32)py; V.move = (f32)move; V.slack = (f32)slack; for (int i = 0; i < 4; i++) V.side[i] = (f32)side[i]; V.occ = 1; } };                             // 前一兩格的深度是在哪裡畫的（LiveView 的 ovp 那幾個）
struct Shape { u32 va = 0; int per = 0; u32 buf = ~0u, at = ~0u; };             // 一種形狀：頂點陣列、一筆幾個索引；上次從哪個緩衝的哪裡開始讀擺放（一樣就不必再設）
struct Stage {
    LiveScene S; LiveCull K[2]; Tex leaf, stem, blade, fuzz, item, limb, style, light; u32 vb = 0, ib = 0; Shape solid; std::vector<std::pair<u32, u32>> pots;      // pots：哪幾件是盆栽、屬於哪個盆
    bool step(const Crate& c);                                                // 搬一段；還有就回 true（每段之間讓畫面喘口氣）
    void free();
private:
    u32 at_ = 0;
};
// 一個視角：鏡頭是 0，影子圖是 1
struct View {
    View(Stage* s, int k, const World* w) : S(s), W(w), k_(k) {} ~View(); Stage* S; const World* W; std::vector<LiveDraw> draws; f32 leafFit(f32 lo, f32 hi, f32 most, f32 room) const { return S->K[k_].leafFit(lo, hi, most, room); } u32 n = 0, seen = 0; f64 tris = 0;
    void cull(const Plane* pl, int np, const D3* eye, f64 ppm, const LiveQuality& q, u32 bit, f64 soft = 0, const Occ* occ = nullptr, const std::vector<u32>* off = nullptr);
    std::vector<f64> split(f64 most);                                         // 切成小份，每份最多這麼多個三角形（一口氣送太多，手機會以為顯示卡當了）；回傳每一份幾個
    void draw(const Kit& kit, size_t from = 0, size_t to = ~(size_t)0);
private:
    int k_, cur_ = 0; u32 buf_[3] = {}, cap_[3] = {};
};
f64 drawTris(const LiveDraw& d);                                              // 送進顯示卡的三角形（含縮成零的）

}  // namespace i2m
