// 解開 EXT_meshopt_compression（glTF 的一種壓縮，Tripo、gltfpack 匯出的檔常用）。照公開的規格自己寫的，只做解碼。
#pragma once
#include "../core/base.h"

namespace i2m {
// mode：ATTRIBUTES、TRIANGLES、INDICES；filter：空的、NONE、OCTAHEDRAL、QUATERNION、EXPONENTIAL。out 會是 count × stride 個位元組；資料壞了回 false
bool meshoptDecode(const u8* d, size_t n, size_t count, size_t stride, const std::string& mode, const std::string& filter, std::string& out);
}  // namespace i2m
