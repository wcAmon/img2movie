// 影片 → 走得進去的場景：認出植物、減面、烘光。只在打包時用（要路徑追蹤）
#pragma once
#include "../scene/film.h"
#include "source.h"
#include "walk.h"

namespace i2m {

struct LiveGather {
    size_t split = 220000;                                                    // 大片的平面切細來存光，全場景最多幾個頂點：超過就整體切粗一點
    f32 rate = 1e-4f, rough = 4.8e-3f, paint = 0.35f;                         // 減面的交換率（越大越省）：細的那份、先送的粗的那份；粗的那份顏色和法線的細節打幾折
    int rays = 512;                                                           // 每個點追幾條光線
    bool verbose = false;
};
void viewLive(Film& f, LiveSrc& s);                                           // 先做這一步。f 要連角色一起讀；後面幾步的 f 只有場景
void gatherLive(Film& f, LiveSrc& s, const LiveGather& o);                    // 會把影片的固定網格換成減面後的（烘光要看到同一個形狀）
Box3 areaOf(Film& f, const LiveSrc& s);                                      // 走得到的範圍最大到哪裡
WalkMap walkLive(Film& f, const LiveSrc& s);                                  // 哪裡走得到（影片檔的 explore.area 是範圍；沒寫就從鏡頭和路線猜）
void focusLive(Film& f, LiveSrc& s, const WalkMap& w, const LiveGather& o);   // 從走得到的地方看不到的、很遠的，再省一點；順便做粗的一份
bool bakeLive(Film& f, LiveSrc& s, const LiveGather& o, std::string* err);
void sunLive(LiveSrc& s, Vec3 sun);                                           // 太陽的影子圖要框住哪裡：越小，影子的邊緣越清楚
// 燈（會動、會閃的記成每秒幾格）；亮面照周圍用的環境圖要站在哪裡畫。film 要連角色一起讀（燈可以掛在角色身上）
void lampsLive(Film& f, LiveSrc& s);
void envLive(LiveSrc& s, const std::vector<Vec3>& moving);                    // moving：會動的亮面（車、盔甲）大概在哪裡

}  // namespace i2m
