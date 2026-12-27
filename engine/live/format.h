// 場景資料（scene.json 和它的每一包）是第幾版。任何一種包的寫法改了就加一：讀的人要在解第一包之前就知道讀不懂，
// 不然會解到一半才壞掉，看不出原因。網頁那邊的同一個數字在 web/live/parcel.mjs 和 web/nomen/code.mjs，測試會核對三邊一樣。
//   1：第二階段的格式　2（2026-12-27）：頭髮每一根多 2 個位元
#pragma once

namespace i2m {
constexpr int LIVE_FORMAT = 2;
}
