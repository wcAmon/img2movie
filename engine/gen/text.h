// 一段字 → 平面上的形狀（shape、sculpt 的零件 text）
#pragma once
#include "font.h"
#include "model.h"

namespace i2m {

// 座標是模型的 x、y：讀字的人站在 −Z 那一側往 +Z 看，所以他的右手邊是 −X。原點在整塊字的中央
std::vector<Region> textArea(GenCtx& c, const Json& j, const std::string& where, f32 size);

}  // namespace i2m
