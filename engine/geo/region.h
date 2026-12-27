// 平面區域：一圈一圈的輪廓圍出來的一片，切成三角形、找出邊界。有洞的招牌、立體的字都靠它。
// 輪廓怎麼繞都可以，互相重疊、碰到、凹進去也可以（很多字型的筆畫是一塊塊疊起來的）。座標先貼到很細的格子上，方向用整數算，所以不會因為捨入而破面。
#pragma once
#include "mesh.h"

namespace i2m {

typedef std::vector<std::vector<Vec2>> Rings;
struct Region {
    std::vector<Vec2> p; std::vector<u32> tri;                                // 三角形逆時針
    std::vector<std::pair<u32, u32>> edge;                                    // 邊界：從 first 走到 second，區域在左手邊
    Vec2 lo, hi;
    bool empty() const { return tri.empty(); }
    f32 area() const;
    f32 sd(Vec2 q, f32 far = 1e9f) const;                                     // 有號距離（裡面是負的）；確定比 far 遠就不細算
};
Region region(const Rings& solid, const Rings& holes = {});                   // solid 圍到的地方扣掉 holes 圍到的地方
// 往 z 拉出厚度。z0 那一面朝 −Z。round：邊緣磨圓幾公尺（bit 0 磨 z0 那面、bit 1 磨 z1 那面）。側面轉彎不到 deg 度的當成曲面
Mesh mkPrism(const Region& r, f32 z0, f32 z1, f32 round = 0, int sides = 1, f32 deg = 32);

}  // namespace i2m
