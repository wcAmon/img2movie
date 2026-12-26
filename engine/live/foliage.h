// 植物＝清單。電影版的樹有幾百萬個三角形，其實只是幾種小形狀一直重複：一片葉子、一根草、一片蕨的羽片、一段細莖、一根苔絨。
// 這裡從「成品網格」把它們一個一個認出來（不必改產生器，新的植物只要用同樣的小形狀就認得），每一個變成一筆短短的紀錄；
// 瀏覽器收到清單，在頂點著色器裡把每一筆長成三角形，遠的少長幾筆、近的長得細一點。認不出來的部分留在 rest，照一般網格處理。
#pragma once
#include "../gen/model.h"
#include "plant.h"

namespace i2m {

Foliage findFoliage(const Model& m);
// 紀錄 → 網格（檢查用：要和原本的一樣；也是著色器版的對照）
void growLeaf(Mesh& m, const LeafRec& l);
void growBlade(Mesh& m, const BladeRec& b);
extern const f32 LEAF_UV[4][13][2]; extern const int LEAF_NV[5];               // 每種葉形的頂點（x 橫向 -1..1、y 柄 0 到尖 1）
extern const u8 LEAF_IX[4][36]; extern const int LEAF_NT[5];

}  // namespace i2m
