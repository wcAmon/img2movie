// 地形：一個高度函式。畫地面、擺東西、腳踩地，全部問同一個函式，所以不會浮空也不會陷進去。
#pragma once
#include "model.h"

namespace i2m {
struct Polyline {                                                             // 平面上的路線：走了幾公尺 → 位置與方向
    std::vector<Vec3> p; std::vector<f32> s;                                  // 已經加密過的點與累積長度
    void build(const std::vector<Vec3>& ctrl);                                // 控制點 → 平滑曲線
    f32 length() const { return s.empty() ? 0 : s.back(); }
    Vec3 at(f32 d) const; Vec3 dir(f32 d) const;                              // 超出頭尾就沿切線延伸
    f32 dist(Vec3 q, f32* along = nullptr) const;                             // 平面距離
};
struct Ground {
    struct Bump { Vec3 at; f32 r = 1, h = 0; };
    f32 size = 80, cell = 0.08f, inner = 18;                                  // 邊長；細格的大小與範圍（半徑）
    f32 base = 0, noiseH = 0.06f, noiseS = 2.5f; u32 seed = 1;
    std::vector<Bump> bumps;                                                  // 高斯丘／坑
    struct Road { Polyline line; f32 width = 1.8f, blend = 0.8f, sink = 0; std::string name; };
    std::vector<Road> roads;                                                  // 路：把雜亂的起伏壓平
    struct Flat { f32 x, z, r, h, blend; };
    std::vector<Flat> flats;                                                  // 整平的圓台
    f32 hillStart = 26, hillH = 3.0f;                                         // 離中心多遠開始隆起（擋住地平線）
    std::string material = "soil";
    f32 pave = 0;                                                             // 路面上的石板有多厚（腳踩的高度要加上它）
    void parse(const Json& j, GenCtx& c);
    f32 height(f32 x, f32 z) const;
    f32 walk(f32 x, f32 z) const;                                             // 腳踩的高度：地面，路上再加石板
    f32 roadDist(f32 x, f32 z) const;                                         // 離路緣多遠（路上是負的）
    Vec3 normal(f32 x, f32 z) const;
    void mesh(GenCtx& c, Model& m) const;
};
}  // namespace i2m
