// 沒有光追電路的顯示卡用的樹：CPU 把包圍盒樹建好放進緩衝區，著色器自己一層一層走（shaders/soft.glsl）。
//   兩層：上層裝「擺放」（一個東西一次擺放算一筆），下層裝一個網格的三角形（物件座標）。
//   不會動的網格建一次；會動的人物、布、髮絲形狀差不多，樹的排法不變，每格只在顯示卡上重算包圍盒（shaders/refit.comp）。
#pragma once
#include "../geo/mesh.h"

namespace i2m {

const u32 SOFT_NONE = 0xffffffffu, SOFT_LEAF = 0x80000000u;  // 孩子的寫法：沒有／SOFT_LEAF | (幾個-1)<<27 | 第一個／節點編號。著色器裡也有一份
const int SOFT_STACK = 128;                                  // 著色器走樹時最多記住幾個「等一下再走」的節點
struct SoftNode { f32 lx[4], hx[4], ly[4], hy[4], lz[4], hz[4]; u32 c[4]; };      // 四個孩子的包圍盒，一次測四個
struct SoftTri { Vec3 a, b, c; u32 prim; };                  // 照樹葉的順序排；prim：原來是第幾個
struct SoftInst { f32 w[3][4], o[3][4]; u64 node, tri; u32 id, mask, pad[2]; };   // w：世界→物件；o：物件→世界
struct SoftTree {
    std::vector<SoftNode> node;                              // 照層排：第一個是根
    std::vector<u32> level;                                  // 每一層從第幾個開始；最後多一個總數
    std::vector<u32> order;                                  // 樹葉裡依序是原來的第幾個
    int stack = 0;                                           // 最壞的情況要記住幾個
    Box3 box;
};
void softTree(const std::vector<Vec3>& p, const std::vector<u32>& idx, SoftTree& out);      // 一個網格
void softTree(const std::vector<Box3>& boxes, SoftTree& out);                               // 很多個盒子（上層），每片葉子一個

}  // namespace i2m
