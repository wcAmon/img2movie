// 打包完數一次零件：影片裡每一個獨立的零件（連在一起、同一種材質的三角形），包裡原來的地方還有沒有。
// 少一支角、一朵火苗，看整張圖看不出來。看不到的不算（本來就會刪掉）；植物和頭髮不算（瀏覽器裡重新擲過）。
#pragma once
#include <string>
#include <vector>

#include "../scene/film.h"
#include "bundle.h"

namespace i2m {

// 回傳給人看的話，一個不見的零件一句；空的就是一個都沒少。people：包裡有沒有放人物。擺了四百件以上的大場景只數角色身上的
// last：數完就用不到這份影片了（打包的最後一步）。收進來一個角色就放掉一個，十個人可以省兩 GB
std::vector<std::string> countLive(Film& F, LiveLoad& L, bool people, bool last = false);

}  // namespace i2m
