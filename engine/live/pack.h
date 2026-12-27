// 走得進去的場景 → 一包一包的位元組，和反過來。每一包自己就能解開，先到的先用：
//   物件（packItems）：什麼東西放在哪裡；光點（packGrid）：空間裡的明暗；固定網格（packSolid）：形狀、顏色和烘好的光；植物（encodePlant，在 plantcodec.h）
#pragma once
#include "source.h"

namespace i2m {

struct PackCost { f64 a = 0, b = 0, c = 0, d = 0; };                           // 各部分幾個位元組（量大小用）
std::string packItems(const LiveSrc& S, PackCost* cost = nullptr);            // 放在哪裡、多大、轉幾度；還有每種東西共用的：風、遮罩、光點校正
bool unpackItems(const void* d, size_t n, LiveSrc& S);                        // S 裡要先有光點的地面高（packGrid 解出來的）；light 留給固定網格填
std::string packGrid(const LiveGrid& g, PackCost* cost = nullptr);
bool unpackGrid(const void* d, size_t n, LiveGrid& g);
std::string packLit(const Foliage& f, f32 back);                              // 只放一次的藤蔓：每片葉子的亮度（照解開之後的順序）；back：背面是正面的幾成
bool unpackLit(const void* d, size_t n, Foliage& f, f32& back);
// 固定網格：kinds 是每個材質槽的種類；limb 是每個頂點第幾塊枝（可以是空的）；light 是每一次擺放各自的光（每個頂點一個），沒有就給空的
std::string packSolid(const Mesh& m, const std::vector<u8>& limb, const std::vector<u32>& kinds, const std::vector<const Vec3*>& light, f32 step, std::vector<u32>* order = nullptr);
bool unpackSolid(const void* d, size_t n, const std::vector<u32>& kinds, Mesh& m, std::vector<u8>& limb, f32& flat, std::vector<std::vector<Vec3>>& light);

}  // namespace i2m
