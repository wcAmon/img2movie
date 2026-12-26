// 影片 → 走得進去的場景：認出植物、減面、烘光。只在打包時用（要路徑追蹤）
#pragma once
#include "../scene/film.h"
#include "source.h"

namespace i2m {

struct LiveGather {
    f32 rate = 2e-4f;                                                         // 減面的交換率：越大越省
    int rays = 512;                                                           // 每個點追幾條光線
    Vec4 area{0, 0, 0, 0};                                                    // 走得到的範圍（x0 z0 x1 z1）：這裡的光點比較密。全是 0＝從鏡頭和路線猜
    bool verbose = false;
};
void gatherLive(Film& f, LiveSrc& s, const LiveGather& o);                    // 會把影片的固定網格換成減面後的（烘光要看到同一個形狀）
bool bakeLive(Film& f, LiveSrc& s, const LiveGather& o, std::string* err);

}  // namespace i2m
