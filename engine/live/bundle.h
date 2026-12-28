// 一個場景切成一包一包，先到的先用：目錄（scene.json）說有哪些包、照什麼順序收；每一包用內容的雜湊命名，改了一塊只要重傳那一塊。
//   順序：小東西 → 光點 → 擺放 → 粗的石頭和地面 → 植物 →（這時候就有第一眼的畫面）→ 人物 → 細的石頭和地面
// 打包（原生）和解開（瀏覽器的 WASM）是同一份程式。
#pragma once
#include "../gfx/sky.h"
#include "cast.h"
#include "format.h"
#include "live.h"
#include "walk.h"

namespace i2m {

enum PieceKind : u32 { PK_HEAD, PK_GRID, PK_ITEMS, PK_PLANT, PK_LEAFLIGHT, PK_SOLID, PK_TIME, PK_PART, PK_HAIR, PK_WALK, PK_EXTRA, PK_COUNT };      // PK_EXTRA：燈、環境圖站在哪裡畫（有才放）
const u32 LIVE_KINDS = 21;                                                    // 材質有幾種（gfx/render.h 的 K_COUNT；tests/review.cpp 會對）
struct LivePiece { u32 kind = 0, index = 0, level = 0; std::string data; };   // level：固定網格 0 粗、1 細
struct LiveHead {
    SkyDesc sky; f32 fog[11] = {}, grade[8] = {}, wind[6] = {};               // 照 LiveLoad::json 裡的次序
    std::vector<f32> mats; u32 castMat = 0;                                   // 材質：一筆 24 個數；人物的從第 castMat 筆開始
    struct M { std::vector<u8> kinds; std::vector<Vec4> limbs; u32 mat = 0; f32 back = 1; bool lit = false; }; std::vector<M> models;
    f32 sun[3] = {0, 0, 0};                                                   // 太陽影子圖的框（LiveSrc::sun）
    CastCam first; Vec3 start; f32 yaw = 0;                                   // 第一眼的鏡頭；走路從哪裡開始（腳底）、面向哪裡（弧度，0＝−Z）
};
std::string packHead(const LiveHead& h);
bool unpackHead(const void* d, size_t n, LiveHead& h);
std::string packExtra(const LiveExtra& e);
bool unpackExtra(const void* d, size_t n, LiveExtra& e);

struct LiveLoad {
    LiveHead head; LiveSrc src; LiveCast cast; WalkMap walk; std::vector<std::vector<std::vector<Vec3>>> lit;      // lit：每個模型、每一次擺放、每個頂點照到多少
    bool take(u32 kind, u32 index, const void* d, size_t n);                  // 收下一包（同一個模型的細網格會換掉粗的）
    void build(LiveScene& out, bool all = true);                              // 目前收到的 → 可以畫的清單。all：連全場景的葉子互相遮多少也算（第一眼的畫面不等它）
    std::string json(const SkyMap& sky) const;                                // 網頁那邊要的數字
};
u32 rgb9e5(Vec3 c);                                                           // 顯示卡讀的 9995 格式

}  // namespace i2m
