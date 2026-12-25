// 走路的動作片段（kimodo 輸出的 SOMA30 骨架，30 fps）→ 「走了幾公尺」就知道姿勢的循環。
// 片段裡的路線先攤成一條直線，播放時再彎到影片的路線上；踩在地上的腳在攤直的座標裡是不動的，所以不會滑。
#pragma once
#include "rig.h"

namespace i2m {
struct WalkClip {
    struct Frame { f32 s = 0; Vec3 hip; Quat hipQ; Quat q[30]; Vec3 toe[2]; Quat footQ[2]; f32 plant[2] = {0, 0}; };   // 座標（右, 高, 前）→ (x, y, -z)；toe 是路線座標（前＝相對 s=0）
    std::vector<Frame> f; f32 fps = 30, loop = 0;                             // 0…n-1 走完 loop 公尺後接回 0
    bool load(const std::string& dir, const Skeleton& sk, f32 strideScale, std::string* err);
    struct Sample { Vec3 hip; Quat hipQ; Quat q[30]; Vec3 toe[2]; Quat footQ[2]; f32 plant[2]; };                      // hip、toe 的 z 是相對目前位置（前方為負）
    void at(f32 dist, Sample& o) const;
};
}  // namespace i2m
