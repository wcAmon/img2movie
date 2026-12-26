// 植物的紀錄：一片葉子、一根草、一根苔絨、一段莖。打包的程式（foliage.cpp）認出它們，瀏覽器端（live.cpp）拿來分叢。
#pragma once
#include "../geo/mesh.h"

namespace i2m {

struct LeafRec {                                                              // 一片葉子（花瓣、落葉、草籽也是）。座標系：+Y 往葉尖、+Z 葉面朝向、+X 橫向
    Vec3 p; Quat q; f32 L = 0, W = 0, fold = 0, curl = 0;
    u8 shape = 0, mat = 0, rnd = 0, dry = 0, tint = 255, flat = 0, lit = 0; u16 limb = 0; u32 stem = 0;      // lit：烘好的亮度（litCode），0＝沒有。shape：0 卵形、1 常春藤、2 長披針、3 圓、4 蕨的羽片。flat：整片用葉尖的顏色（草籽）。limb：0 是本體，k 是第 k-1 塊會擺動的枝。stem：網格裡在它前面有幾段莖（打包時猜它長在哪一段上）
};
struct BladeRec { Vec3 p; f32 h = 0, w = 0, yaw = 0, e0 = 0, bend = 0; u8 mat = 0, rnd = 0, tint = 255; };      // 一根草：根部、高、寬、倒的方向、起始傾角、彎多少
struct FuzzRec { Vec3 p, d; f32 w = 0; u8 mat = 0, c0 = 0, c1[3] = {0, 0, 0}; Vec3 n; };                         // 一根苔絨：根、尖端的位移、半寬、根部與尖端的顏色、地面法線
struct StemRec { std::vector<Vec3> p; std::vector<f32> r; u32 col = 0, aux = 0; u8 side = 3; u16 limb = 0; f32 v = -1; };      // 一段莖：中心線與半徑；v ≥ 0：整段用同一個葉片座標（材質是葉子的莖）
struct Foliage {
    std::vector<LeafRec> leaf; std::vector<BladeRec> blade; std::vector<FuzzRec> fuzz; std::vector<StemRec> stem;
    std::vector<Mesh> rest;                                                   // [0] 本體、[k] 第 k-1 塊枝：認不出來的三角形（模型座標，已加上支點）
    size_t count() const { return leaf.size() + blade.size() + fuzz.size() + stem.size(); }
};

}  // namespace i2m
