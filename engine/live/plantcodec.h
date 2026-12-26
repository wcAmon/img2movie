// 植物編碼：莖照「誰長在誰上面」排，一節一節只存轉了多少；葉子掛在莖上，只存「從哪裡到哪裡、幾片」。
// 朝向、大小、捲曲、深淺這些當初擲骰子決定的量，存的是骰子（17 個分位數），不是每一次擲出多少：解開時自己再擲一遍。
// 葉子不多的模型（近看的蕨、花）才逐片存，每個量存它落在分布的哪一段。
#pragma once
#include "plant.h"

namespace i2m {

struct PlantOpt { u32 exact = 1500; f32 tol = 0.003f; bool twig = true; };    // 葉子不超過這麼多片就逐片存；莖的走線容許差多少；末梢細枝的彎法也只存分布
struct PlantCost { f64 table = 0, stem = 0, leaf = 0, loose = 0, blade = 0, fuzz = 0; u32 parents = 0, on = 0, free = 0, irregular = 0; };      // 各部分花了幾個位元組（量大小用）
std::string encodePlant(const Foliage& F, const std::vector<Vec4>& limbs, const PlantOpt& o, PlantCost* cost = nullptr);
bool decodePlant(const void* data, size_t n, const std::vector<Vec4>& limbs, Foliage& out);

}  // namespace i2m
