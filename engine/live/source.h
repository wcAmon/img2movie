// 一個走得進去的場景的內容：打包程式寫出來、瀏覽器讀回去的就是這些。還沒有分叢，也跟顯示卡無關。
#pragma once
#include "plant.h"

namespace i2m {

const u32 LIVE_DARK = 0x80000000u;                                            // 沒有自己的光，查空間裡的光點

// 空間裡的光點：水平等距，往上越高越疏，高度從地面算起（草和蕨類那半公尺裡，明暗變化最快）
struct LiveGrid {
    f32 x = 0, z = 0, step = 1, a = 1, b = 2, c = 0; int nx = 0, ny = 0, nz = 0;      // 第 k 層離地 c + a (b^k - 1)
    std::vector<f32> floor, sh, sky;                                          // 每一格的地面高；每一點 12 個數：rgb ×（平均、偏 x、偏 y、偏 z）；看得到多少天空（霧用的，BakeLight::sky）
    f32 up(int k) const { return c + a * (powf(b, (f32)k) - 1); }
    size_t id(int i, int j, int k) const { return ((size_t)k * ny + j) * nx + i; }
    bool has(Vec3 p, f32 m = 0) const { const f32 u = (p.x - x) / step, v = (p.z - z) / step; return nx > 0 && u >= m && v >= m && u <= nx - 1 - m && v <= nz - 1 - m; }
    void sample(Vec3 p, Vec3 o[4]) const;                                     // 和 web/live/glsl/volume.glsl 的 lvol 同一個算法
};
inline Vec3 liveIrr(const Vec3 l[4], Vec3 n) { return vmax(l[0] + (l[1] * n.x + l[2] * n.y + l[3] * n.z) * 0.6667f, l[0] * 0.05f); }      // 照到朝 n 的面上多少（已除以 π）；同 lirr
inline f32 liveGrassAO(f32 h) { return 0.75f + 0.35f * msat(h * 3.3f); }      // 草：離根越近越暗（光點量到的是一帶的平均）；同 plant.vert.glsl

// 固定網格的頂點除了顏色和材質槽，只剩四個位元組：[顏色的 a、aux 的三個]。大多數材質記髒、苔、縫、乾；木頭和布要的是紋路往哪裡走
//   LC_WEAR 照抄；LC_GRAIN 木紋的方向 x、次長邊的角度、方向 y、這根木料的亂數；LC_FLAT 平面座標 u、v 各 16 位元；LC_LEAF 葉片座標 x、y、亂數、乾；LC_FUR 毛的方向 x、aux.x、方向 y、aux.z
enum LiveCode : u8 { LC_WEAR, LC_GRAIN, LC_FLAT, LC_LEAF, LC_FUR };
inline LiveCode liveCode(u32 kind) { return kind == 16 ? LC_GRAIN : kind == 9 || kind == 12 ? LC_FLAT : kind == 4 || kind == 5 ? LC_LEAF : kind == 7 || kind == 8 ? LC_FUR : LC_WEAR; }
inline bool liveClear(u32 kind) { return kind >= 18 && kind <= 20; }          // 玻璃、水、發光體：不擋光，另外放一份
inline bool liveStop(u32 kind) { return !(kind == 4 || kind == 5 || kind == 7 || kind == 15 || kind == 19 || kind == 20); }      // 擋得住鏡頭的：葉子、草、毛髮、花瓣撥得開，水和光穿得過；玻璃和走路的時候一樣會擋
// 用哪一個程式畫（web/live/glsl/solid.frag.glsl 的 KIND）：算法接近的放一起。m：材質總表的一筆（24 個數）
inline u32 liveGroup(u32 kind, const f32* m) {
    switch (kind) {
        case 5: return 4;                                                     // 草和葉子
        case 7: return 8;                                                     // 髮絲和短毛
        case 10: case 13: return 0;                                           // 皮革、蹄：和一般的一樣
        case 14: case 15: case 20: return 11;                                 // 苔、花瓣、發光體：少見，和金屬放一起
        case 18: return m[15] > 0 ? 19 : 18;                                  // 薄玻璃照直看過去；實心的玻璃和水會折射
        case 0: return m[7] > 0 ? 11 : 0;                                     // 帶金屬光澤的漆
        default: return kind;
    }
}
inline u32 castGroup(u32 kind, const f32* m) { switch (kind) { case 1: case 2: case 3: case 4: case 6: case 8: case 9: case 12: case 16: case 17: case 19: return kind; case 5: return 4; case 18: return m[15] > 0 ? 19 : 18; default: return 0; } }      // 會動的東西（打包和 engine/web/people.cpp 都用這一個）
inline bool liveGloss(u32 kind, const f32* m) { const u32 g = liveGroup(kind, m); return kind == 11 || g == 18 || g == 19 || (g == 11 && kind == 0) || ((g == 0 || g == 16 || g == 17) && m[3] < 0.4f); }      // 照得出周圍的樣子（web/live/glsl/surf.glsl 的 glossy 要一樣）
struct LiveSrcModel {
    std::string name; Foliage f; Mesh solid; std::vector<u8> limb;            // limb：固定網格的每個頂點是第幾塊會擺動的枝（空的＝都是本體）
    f32 flat = 0;                                                             // 布的平面座標一格多大（公尺；0＝沒有布）。打包解開之後，solid 的顏色 a 和 aux 已經是上面說的那四個位元組
    Mesh rough;                                                               // 粗的一份：先送這個，畫面就先有了（只有自己有光的才做）
    std::vector<u32> kinds; std::vector<Vec4> limbs; u32 mat = 0;             // 每個材質槽的種類；枝的支點與風（[0] 是本體）；材質在總表裡從第幾個開始
    bool lit = false;                                                         // 固定網格的每個頂點有自己的光
    f32 back = 1;                                                             // 葉子有自己的亮度時：背面大約是正面的幾成
    std::vector<f32> imp; std::vector<u8> hid; u32 copies = 1; bool sparse = false, clear = false;      // 只在打包時用：每個頂點有多看得到、是不是埋著；copies：全場景擺了幾份（自己記光的）；sparse：大片的平面，頂點太少，要切細了才存得下光；clear：玻璃、水、發光體
};
// 燈。會動、會閃的有軌：每秒 fps 格
struct LiveLamp { Vec3 at, dir{0, -1, 0}, power; f32 radius = 0.05f, cosIn = -1, cosOut = -1, from = 0, to = 1e9f, fps = 0; std::vector<f32> k, move; std::vector<u8> open; };      // k：每一格亮幾成；move：每一格六個數（位置、朝向）；open：貼著燈的東西（燈罩的鐵圈、燈桿頭）讓每個方向剩幾成，16×16 個方向（八面體攤平）；空的＝沒擋到
inline f32 lampNear(f32 radius) { return radius * 2.2f > 0.03f ? radius * 2.2f : 0.03f; }       // 比這更近的東西影子圖畫不了，用 open
// 燈桿、燈架：自己帶著燈、從燈看過去又很細的東西，LiveSrcItem.mask 會加上這一位元。影子圖每個方向只記得最近的一層，貼著燈的細桿會佔滿正中間，
// 把後面的東西全蓋掉（靠在燈桿上的輪子就沒有影子），所以它不畫進自己那盞燈的影子圖，擋掉幾成光整件算在 open 裡。別的燈照它，照常有影子
const u32 LIVE_POST = 8;
inline bool postOf(Vec3 c, f32 r, Vec3 lamp) { return len2(lamp - c) < sq(r + 0.5f); }           // 那一件（外接球）是不是帶著這盞燈的
struct LiveExtra { std::vector<LiveLamp> lamps; std::vector<Vec3> env; };     // env：站在哪裡畫環境圖（給金屬、玻璃、水照周圍用）
struct LiveSrcItem { Mat34 xf; u32 model = 0, seed = 0; Vec3 tint{1, 1, 1}; f32 wind = 0, cal = 1; u32 mask = 7, light = LIVE_DARK; };      // cal：這一帶、這種東西的光點校正；light：頂點的光從第幾個開始
struct LiveSrc {
    std::vector<LiveSrcModel> models; std::vector<LiveSrcItem> items; std::vector<f32> mats;      // 材質一筆 24 個數
    bool fine = false;                                                        // 小場景：減面減得少、光也切得細（畫面上的遮蔽就不必再幫忙）
    f32 rate = 1e-4f, sun[3] = {0, 0, 0};                                     // 減面實際用的交換率；太陽影子圖的框（兩個方向的中心、半寬；0＝照範圍往外十六公尺）
    std::vector<Vec3> eye, stand;                                             // 影片的鏡頭每 0.25 秒在哪裡、角色站過哪裡：決定哪裡走得到、哪裡要留細節
    std::vector<Vec3> look;                                                   // 眼睛可能在的地方：影片的鏡頭，加上走得到的地方每隔一公尺一個（focusLive 填）
    std::vector<Vec3> vert; LiveExtra more; LiveGrid grid[2];                                 // 頂點的光（照到表面的，已除以 π）；近處密、外圍疏的兩層光點
    void sample(Vec3 p, Vec3 o[4]) const { grid[grid[0].has(p, 0.5f) ? 0 : 1].sample(p, o); }
};
// 葉子自己帶的亮度（1–31，0＝沒有）↔ 照到多少
inline u8 litCode(f32 e) { return (u8)mclamp(floorf((log2f(mmax(e, 1e-5f)) + 9) * 3 + 1.5f), 1.0f, 31.0f); }
inline f32 litValue(u32 c) { return exp2f(((f32)c - 1) / 3 - 9); }

}  // namespace i2m
