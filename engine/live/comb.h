// 頭髮在瀏覽器裡怎麼省：一叢照髮根分成幾束（鏡頭外的、被擋住的整束不畫），再只留從外面看得到的髮絲（一叢有二十幾層，裡面的永遠看不到）。不碰顯示卡
#pragma once
#include "cast.h"

namespace i2m {

struct HairLock { u32 at = 0, n = 0; f32 more = 0; std::vector<u32> g; };     // 一束：從第幾根開始、幾根；髮絲離引導髮最多多遠；用到哪幾根引導髮
std::vector<HairLock> hairLocks(const CastHair& h, std::vector<CastStrand>& v);      // 把 v 排成一束一束的。束裡面的次序不變：本來就是亂的，只畫前面一部分也均勻
const f32 WIDER = 3;                                                          // 抽中的髮絲最多加寬到 1 + 這麼多倍。放在 rnd 的 16–23 位元：多寬幾個 1/64
size_t hairKeep(const u32* hit, f32 share, std::vector<HairLock>& k, std::vector<CastStrand>& v);      // hit：每一根在四面八方拍的照片裡露出幾個像素。最常露出來的（加起來佔全部像素的 share）全留，其他的抽籤；k、v 一起改，回傳剩幾根

}  // namespace i2m
