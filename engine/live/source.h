// 一個走得進去的場景的內容：打包程式寫出來、瀏覽器讀回去的就是這些。還沒有分叢，也跟顯示卡無關。
#pragma once
#include "plant.h"

namespace i2m {

const u32 LIVE_DARK = 0x80000000u;                                            // 沒有自己的光，查空間裡的光點

// 空間裡的光點：水平等距，往上越高越疏，高度從地面算起（草和蕨類那半公尺裡，明暗變化最快）
struct LiveGrid {
    f32 x = 0, z = 0, step = 1, a = 1, b = 2, c = 0; int nx = 0, ny = 0, nz = 0;      // 第 k 層離地 c + a (b^k - 1)
    std::vector<f32> floor, sh;                                               // 每一格的地面高；每一點 12 個數：rgb ×（平均、偏 x、偏 y、偏 z）
    f32 up(int k) const { return c + a * (powf(b, (f32)k) - 1); }
    size_t id(int i, int j, int k) const { return ((size_t)k * ny + j) * nx + i; }
    bool has(Vec3 p, f32 m = 0) const { const f32 u = (p.x - x) / step, v = (p.z - z) / step; return nx > 0 && u >= m && v >= m && u <= nx - 1 - m && v <= nz - 1 - m; }
    void sample(Vec3 p, Vec3 o[4]) const;                                     // 和 web/live/glsl/volume.glsl 的 lvol 同一個算法
};
inline Vec3 liveIrr(const Vec3 l[4], Vec3 n) { return vmax(l[0] + (l[1] * n.x + l[2] * n.y + l[3] * n.z) * 0.6667f, l[0] * 0.05f); }      // 照到朝 n 的面上多少（已除以 π）；同 lirr
inline f32 liveGrassAO(f32 h) { return 0.75f + 0.35f * msat(h * 3.3f); }      // 草：離根越近越暗（光點量到的是一帶的平均）；同 plant.vert.glsl

struct LiveSrcModel {
    std::string name; Foliage f; Mesh solid;                                  // solid.uv.x＝第幾塊會擺動的枝（0 是本體）
    Mesh rough;                                                               // 粗的一份：先送這個，畫面就先有了（只有自己有光的才做）
    std::vector<u32> kinds; std::vector<Vec4> limbs; u32 mat = 0;             // 每個材質槽的種類；枝的支點與風（[0] 是本體）；材質在總表裡從第幾個開始
    bool lit = false;                                                         // 固定網格的每個頂點有自己的光
    f32 back = 1;                                                             // 葉子有自己的亮度時：背面大約是正面的幾成
};
struct LiveSrcItem { Mat34 xf; u32 model = 0, seed = 0; Vec3 tint{1, 1, 1}; f32 wind = 0, cal = 1; u32 mask = 7, light = LIVE_DARK; };      // cal：這一帶、這種東西的光點校正；light：頂點的光從第幾個開始
struct LiveSrc {
    std::vector<LiveSrcModel> models; std::vector<LiveSrcItem> items; std::vector<f32> mats;      // 材質一筆 24 個數
    std::vector<Vec3> vert; LiveGrid grid[2];                                 // 頂點的光（照到表面的，已除以 π）；近處密、外圍疏的兩層光點
    void sample(Vec3 p, Vec3 o[4]) const { grid[grid[0].has(p, 0.5f) ? 0 : 1].sample(p, o); }
};
// 葉子自己帶的亮度（1–31，0＝沒有）↔ 照到多少
inline u8 litCode(f32 e) { return (u8)mclamp(floorf((log2f(mmax(e, 1e-5f)) + 9) * 3 + 1.5f), 1.0f, 31.0f); }
inline f32 litValue(u32 c) { return exp2f(((f32)c - 1) / 3 - 9); }

}  // namespace i2m
