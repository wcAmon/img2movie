// 走得到哪裡：打包時把「人站得住的地方」算成一張格子圖（同一格可以有上下好幾層：橋上、橋下），走路的時候只要查表，不必拿三角形來撞。
#pragma once
#include "../geo/mesh.h"

namespace i2m {

struct WalkOpt { f32 step = 0.125f, body = 0.26f, tall = 1.72f, up = 0.34f, slope = 0.62f; };      // 一格多大；身體半徑；多高；一步跨得上多高；多陡站得住（法線朝上的分量）
struct WalkMap {
    f32 x = 0, z = 0, step = 0.125f; int nx = 0, nz = 0;                      // 第 (i, k) 格的中心在 x + i·step、z + k·step
    std::vector<u32> at; std::vector<f32> h;                                  // 每一格有哪幾層（從第幾個開始；由低到高）
    bool empty() const { return h.empty(); }
    f32 level(int i, int k, f32 y, f32 up, f32 down) const;                   // 這一格裡離 y 最近、搆得到的那一層；沒有就回 1e9
    bool floor(Vec3 p, f32 up, f32 down, f32* y) const;                       // 這個位置的地面多高（旁邊幾格內插）
    Vec3 move(Vec3 p, f32 dx, f32 dz) const;                                  // 從腳底 p 走這麼遠：撞到東西就沿著它滑，高低跟著地面
    Vec3 near(Vec3 p, const std::vector<u8>* ok = nullptr) const;             // 離 p 最近、站得住的地方；ok：只挑這幾個（看 mainland）
    std::vector<u8> mainland() const;                                         // 哪些是走得開的（一層記一個 1）：椅子上、桌子上那種孤零零的一小塊不算，站上去就下不來了
};
// tri：全部的地面和擋路的東西（世界座標）；from：從哪裡開始走得到（鏡頭底下、人物走過的路）；走不到的地方不留
WalkMap walkMap(const Bvh& tri, const Box3& area, const std::vector<Vec3>& from, const WalkOpt& o = WalkOpt());
std::string packWalk(const WalkMap& w);
bool unpackWalk(const void* d, size_t n, WalkMap& w);

}  // namespace i2m
