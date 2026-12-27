// 開口的薄殼（管子、遮陽棚、一張紙）：影片兩面都畫、各照各的光；瀏覽器把光存在頂點上，一個頂點只有一份。
// 所以從背面看得到的，打包時往裡多做一層、邊緣封起來，變成真的有厚度的殼：裡外各有各的頂點，各量各的光
#pragma once
#include <functional>

#include "../geo/mesh.h"

namespace i2m {

std::vector<u32> weldIds(const std::vector<Vec3>& p);                         // 每個頂點的代表：位置相同的（差不到 0.01 公釐）是同一個
std::vector<u64> rimEdges(const std::vector<u32>& idx, const std::vector<u32>& rep);      // 只屬於一個三角形的邊（小的編號在前，排好序）
// 連在一起的三角形算一片。有開口、而且 back（給它這一片的三角形各從 idx 的哪裡開始）說背面看得到的，做成兩層，中間隔 gap。
// from：新的頂點接在原本的後面，各是從哪一個頂點來的。回傳做了幾片。做過的已經沒有開口，再做一次不會變
size_t thicken(Mesh& m, f32 gap, const std::function<bool(const std::vector<u32>& tris)>& back, std::vector<u32>* from = nullptr);

}  // namespace i2m
