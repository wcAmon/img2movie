// 量動作：只算骨架、不算圖，一格一格看每個人有沒有突然跳一下、腳打滑、懸空、手穿進身體、走過東西裡面。
// 只看得到單張圖的人（例如代理人）靠這個找出影片裡才看得出來的毛病。
#pragma once
#include "film.h"

namespace i2m {
std::vector<std::string> checkMoves(const Film& f, int* people = nullptr);     // 一句一個毛病；people：量了幾個人
std::vector<std::string> walksOf(const Film& f);                               // 每個人什麼時候在走、從哪裡走到哪裡、停下來面向哪裡
std::vector<std::string> whereAt(const Film& f, f32 t);                        // 第 t 秒每個角色在哪裡、面向哪裡；人再加上頭、手、腳尖的位置
}  // namespace i2m
