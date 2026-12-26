// 網格編碼：把一塊三角網格壓成最少的位元組，瀏覽器收到再解開。
// 做法：從一個三角形開始往外長，每一步只說「旁邊那個三角形的頂點是新的、還是接回左邊或右邊」；新頂點的位置、法線、顏色都先用鄰居猜，只存猜錯多少。
#pragma once
#include "../geo/mesh.h"
#include "coder.h"

namespace i2m {

// 量化過的網格：編碼器吃它、解碼器吐它
struct GeoQ {
    Vec3 org; f32 step = 0.002f;                                              // 位置＝org + x * step
    int nbits = 7, chans = 0;                                                 // 法線（八面體映射）每個數幾位元；每個頂點另外帶幾個小整數（顏色、苔、光…）
    std::vector<i32> x; std::vector<i8> n; std::vector<u8> at;                // 每個頂點 3 個、2 個、chans 個
    std::vector<u32> idx;
    size_t verts() const { return x.size() / 3; }
    size_t tris() const { return idx.size() / 3; }
};
std::string encodeGeo(GeoQ g, std::vector<u32>* order = nullptr);             // order：新的第 i 個頂點＝原本的第幾個
bool decodeGeo(const void* data, size_t n, GeoQ& out);
struct GeoCost { f64 conn = 0, pos = 0, nrm = 0, at = 0; u32 split = 0; };      // 各部分花了幾個位元組（量大小用）
extern GeoCost gGeoCost;

}  // namespace i2m
