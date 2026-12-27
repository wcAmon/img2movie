// 照時間播放的動作：第幾秒就是第幾秒（跳舞、坐下、揮手…）。來源是 kimodo 的片段（可以接好幾段），或用關節角度寫的姿勢關鍵格。
// 載入時就把整條時間軸烘成每秒 30 格：接段落、踩住的腳釘在原地、算出給鏡頭跟拍的平滑位置，之後查詢只跟時間有關。
#pragma once
#include "rig.h"

namespace i2m {
struct Take {
    struct Frame { Vec3 hip; Quat q[30]; Vec3 fix[2]; f32 yaw = 0; Vec3 mid; };                 // 角色自己的座標（地面 y＝0、一開始面向 -Z）；fix：腳趾要移多少才會踩穩；mid、yaw：平滑的位置與朝向
    std::vector<Frame> f; f32 fps = 30, t0 = -4;
    bool load(GenCtx& c, const Json& def, const World& w, const Skeleton& sk, const std::string& where, f32 sc = 1);      // sc：檔案裡寫的公尺，在內部座標是 1/sc（小孩用；大人是 1）
    void at(f32 t, Frame& o) const;
};
// 動作資料夾：先找影片旁邊，再找內建的 assets/motion
std::string motionDir(const std::string& filmDir, const std::string& name);
// 內建姿勢（stand、sit、tpose）：每個關節相對 T 字姿勢的旋轉；hip 是骨盆高度
bool presetPose(const std::string& name, Quat* q30, f32* hipY);
}  // namespace i2m
