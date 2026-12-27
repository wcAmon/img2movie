// 只問「有沒有被擋住」的樹（打包時用：這一點看不看得到遠處）。
// 盒子的切法和 Bvh 一模一樣，所以答案也一模一樣；差別是一個三角形只要四十個位元組（Bvh 建的時候要一百一十），碰到第一個就回答，而且好幾個核心一起建。
// 十個人有兩千萬個三角形：差的就是放不放得下
#pragma once
#include "../geo/mesh.h"

namespace i2m {

struct Dark {
    void build(const std::vector<Vec3>& p, std::vector<u32> tri);             // p 只記位置，用到最後一次 hit 之前都要留著；tri 會重新排過（build 之後在 idx，同樣的三角形下次可以直接拿去用）
    bool hit(Vec3 o, Vec3 d, f32 most) const;                                 // 和 Bvh::ray(o, d, most).ok() 同一個答案
    std::vector<u32> idx;
private:
    const Vec3* p_ = nullptr; std::vector<Bvh::Node> top_;                    // 上面幾層；樹葉的 left 是 sub_ 的第幾棵
    struct Sub { std::vector<Bvh::Node> n; u32 a = 0; }; std::vector<Sub> sub_;      // a：這一棵的三角形從 idx 的第幾個開始
};

}  // namespace i2m
