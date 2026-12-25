// 天空：單次散射的大氣（瑞利＋米氏＋臭氧）加上多次散射的近似，烤成一張經緯圖；太陽穿過大氣後的顏色也在這裡算。
#pragma once
#include "../core/math.h"

namespace i2m {
struct SkyDesc {
    f32 azimuth = 210, elevation = 38;                      // 太陽方位（度；0＝-Z 北、90＝+X 東，順時針）與仰角
    f32 sunSize = 0.6f;                                     // 太陽的視半徑（度）；薄霧天可以大一點，影子邊緣比較軟
    f32 sunPower = 1, skyPower = 1;                         // 直射光、天空的倍率
    f32 haze = 1;                                           // 微塵（米氏散射）倍率：越大天空越白、太陽周圍光暈越大
    Vec3 sunTint{1, 1, 1}, skyTint{1, 1, 1};
    f32 clouds = 0, cloudScale = 1;                         // 薄雲的量 0–1
    u32 seed = 1;
    f32 puffy = 0;                                          // 雲的樣子：0 薄捲雲、1 一朵一朵的積雲
    bool paint = false;                                     // 自己指定顏色的天空（夜晚、插畫、室內）；不算大氣散射
    Vec3 zenith{0.1f, 0.25f, 0.6f}, horizon{0.6f, 0.7f, 0.8f}, ground{0.2f, 0.2f, 0.2f}, glow{0, 0, 0}; f32 glowSize = 20;      // 天頂、地平線、地平線以下、太陽周圍的光暈與它的大小（度）
    f32 stars = 0;                                          // 星星的亮度
    bool disc = true;                                       // 看不看得到太陽（月亮）的圓盤
};
struct SkyMap { int w = 512, h = 256; std::vector<Vec4> px;                       // a：沒有被雲遮住多少（太陽圓盤與星星用）
    f32 stars = 0; bool disc = true;
    Vec3 sunDir, sunE, avg; };
void bakeSky(const SkyDesc& d, SkyMap& out);
Vec3 sunDirection(f32 azimuth, f32 elevation);
}  // namespace i2m
