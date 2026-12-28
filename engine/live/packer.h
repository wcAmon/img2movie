// 影片 → 一整包走得進去的場景：目錄（scene.json）＋一塊一塊的位元組。只在打包時用（要讀影片檔、要顯示卡追光）
#pragma once
#include "bundle.h"
#include "castbake.h"
#include "gather.h"
#include "parcel.h"

namespace i2m {

struct PackOpt { LiveGather scene; CastBake cast; bool people = true, verbose = false, fresh = false; std::function<void(const std::string&)> told; };      // told：每做完一大步講一句（verbose 的時候不講：那邊印得更細）；fresh：不用上次留下來的光，全部重算
struct LivePack {
    std::vector<LivePiece> pieces;                                            // 照收的順序
    u32 first = 0;                                                            // 收到第幾塊，第一眼的畫面就畫得出來
    std::vector<std::string> notes;                                           // 這個場景在瀏覽器裡會和影片不一樣的地方（給人看的）
    u32 mats = 0;                                                             // 用了幾種材質（最多 MATS_MOST）
    u32 kept = 0;                                                             // 哪些直接用上次的：1 場景的光、2 人物的變形和光
    std::string list;                                                         // 目錄：格式 1（web/live/engine.mjs 和 engine/web/main.cpp 的 open 讀的就是這個）
    size_t bytes(u32 from, u32 to) const { size_t s = 0; for (u32 i = from; i < to && i < pieces.size(); i++) s += pieces[i].data.size(); return s; }
};
bool packFilm(const std::string& film, const PackOpt& o, LivePack& out, std::string* err);

}  // namespace i2m
