// 場景資料（scene.json 和它的每一包）是第幾版。任何一種包的寫法改了就加一：讀的人要在解第一包之前就知道讀不懂，
// 不然會解到一半才壞掉，看不出原因。網頁那邊的同一個數字在 web/live/parcel.mjs 和 web/nomen/code.mjs，測試會核對三邊一樣。
//   1：第二階段的格式　2（2026-12-27）：頭髮每一根多 2 個位元
#pragma once
#include <cstddef>

namespace i2m {
constexpr int LIVE_FORMAT = 2;

// 材質表放在著色器的 uniform 裡：蘋果的顯示卡一塊只給 16 KB，剛好 170 種（一種 96 位元組），超過就分成好幾塊（web/live/glsl/mats.glsl）。
// WebGL2 保證一個著色器用得到 12 塊，扣掉每一格的數值和燈，還有 10 塊
constexpr unsigned MATS_BLOCK = 170, MATS_MOST = 1700;
constexpr unsigned matBlocks(size_t mats) { return mats <= MATS_BLOCK ? 1 : (unsigned)((mats + MATS_BLOCK - 1) / MATS_BLOCK); }
}
