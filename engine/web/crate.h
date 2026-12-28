// 背景執行緒解開場景之後，排成一整塊交給畫圖的那一邊。每一段都已經是顯示卡要的樣子，那邊只要搬上去，畫面不會停住。
// 這個檔不碰顯示卡（測試也用得到）
#pragma once
#include "../live/bundle.h"
#include "mat.h"

namespace i2m {

enum CrateSpan : u32 {
    CR_LEAF, CR_STEM, CR_BLADE, CR_FUZZ, CR_VTX, CR_IDX, CR_CL, CR_MODELS, CR_ITEMS, CR_GROUPS, CR_LIMB, CR_STYLE, CR_RECS, CR_LIGHT, CR_LEAFY, CR_WALL, CR_WALLY,      // 形狀和擺放：每一份都有
    CR_VOL_R, CR_VOL_G, CR_VOL_B, CR_VOL_S, CR_VOL_F, CR_FLOOR, CR_AVG, CR_SKY, CR_SKYA, CR_HEAD, CR_EXTRA, CR_COUNT                       // 光、天空、材質：有變才有（細的那一份來的時候不必再搬一次）
};
struct Crate {
    u32 magic = 0x43523132, at[CR_COUNT] = {}, bytes[CR_COUNT] = {};
    struct Grid { f32 x, z, step, a, b, c; i32 nx, ny, nz; } grid[2] = {};     // 兩層光點（LiveGrid 的那幾個數）；在 3D 貼圖裡上下疊著
    struct Walls { f32 x, z, step; i32 nx, nz; } walls = {};                  // 哪裡有東西擋著（Land::Walls）
    f32 leafLo[3] = {}, leafCell = 1; i32 leafN[3] = {1, 1, 1};                // 全場景的葉子一起算的遮蔽（LeafField）
    i32 vw = 0, vh = 0, vz = 0, styleH = 0, skyW = 0, skyH = 0; f32 sunDir[3] = {}, sunE[3] = {}, skyAvg[3] = {}, stars = 0; u32 disc = 0;
    template <class T> const T* get(CrateSpan k) const { return (const T*)((const u8*)this + at[k]); }
    template <class T> size_t count(CrateSpan k) const { return bytes[k] / sizeof(T); }
    bool has(CrateSpan k) const { return bytes[k] > 0; }
};
struct Land {                                                                 // 地面多高、附近多亮：鏡頭要問的
    struct Grid { f64 lo[2], step, up[3]; int n[3]; } grid[2] = {}; std::vector<f32> floor, avg; f64 mean = 0;      // floor：每一格的地面；avg：每一點四面八方來的光平均多亮（紅綠藍）；mean：地面平均多高
    struct Walls { f64 x = 0, z = 0, step = 0.1; int nx = 0, nz = 0; std::vector<f32> y; std::vector<u64> bit; bool hit(D3 p) const; std::vector<f32> low; std::vector<u64> wide; void widen(); bool near(D3 p) const; } walls;      // 哪裡有東西擋著鏡頭：十公分一格，一格一柱六十四層，從 y（地面下四十公分）往上，一層十公分。wide：每四十公分一塊，方圓半公尺內哪幾層有東西（從 low 往上），clear 用它跳過空的地方
    void lay(const Crate& c, std::vector<f32> f); void take(const Crate& c); void fence(const Crate& c);
    void survey(const LiveSrc& s);                                            // 量哪裡有東西擋著（背景執行緒做，跟著 Crate 過來）
    f64 clear(D3 a, D3 b) const;                                              // 從 a 直直往 b，走幾公尺會碰到東西；一路都空著就是全長
    bool crosses(D3 a, D3 b) const;                                           // 鏡頭從 a 滑到 b 會不會穿過牆、玻璃，或停在裡面（a 本來就在裡面的，出來不算）
    bool room(D3 p, f64 r = 0.12) const;                                      // 這裡放得下鏡頭（四周 r 公尺沒有東西）
    f64 ground(f64 x, f64 z) const;
    f64 dim(D3 p) const;                                                      // 這一點的天空光和反彈光
    f64 step(D3 p) const;                                                     // 這一帶的光點隔幾公尺
};
inline bool byHand(u32 k) { return (k >= PK_TIME && k <= PK_HAIR) || k == PK_WALK; }      // 人物、走路的地圖：不必進背景執行緒的
enum Way : u32 { WAY_HAND = 1, WAY_BUILD = 2, WAY_FENCE = 4, WAY_LEAFY = 8 };
u32 wayOf(const std::vector<u32>& kinds, u32 first, u32 i);                   // 第 i 包（場景一共有哪幾種包、第一眼要幾包）收到之後做什麼：直接交給畫面那一邊；背景執行緒排一次；最後一次才做的：有人物就順便量哪裡會擋住鏡頭，全場景的葉子一起算遮蔽（有沒有人物都要）
struct Crater {                                                               // 收一包一包的資料；build 排成一塊
    LiveLoad L; LiveScene O; SkyMap sky; Land land; std::string head, extra; bool light = false; std::vector<u8> out;
    bool take(u32 kind, u32 index, const void* p, size_t n);
    void build(u32 way = WAY_FENCE | WAY_LEAFY);                              // wayOf 說要順便做的那兩件：第一眼的畫面用不到，等最後一次再做
};
u16 toHalf(f32 x);                                                            // 16 位元浮點：四捨六入、剛好一半取偶數（和瀏覽器自己轉的一樣）
f64 six(f32 x);                                                               // 六位有效數字

}  // namespace i2m
