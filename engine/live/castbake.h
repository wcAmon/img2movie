// 影片裡會動的東西 → LiveCast：每一格都實際算一遍，再找出最省的寫法。只在打包時用
#pragma once
#include "../scene/film.h"
#include "cast.h"
#include "source.h"

namespace i2m {

struct CastBake {
    f32 rate = 2e-4f, body = 6, skin = 9, cloth = 30;                        // 減面的交換率；重要性（同一個交換率之下細幾倍）：人和馬、其中的皮膚再乘多少、布
    f32 eyes = 24, face = 3;                                                  // 眼皮一帶、整張臉再乘多少（特寫時看的就是這裡）
    f32 light = 2;                                                            // 減面時明暗的變化算多重
    int comps = 96, hairComps = 28, seeds = 7000, beardSeeds = 6000;                             // 布的一小塊、頭髮的變形最多用幾條曲線；存幾個髮根（頭髮、鬍子）
    int band = 600; f32 clothRate = 1.0e-4f;                                  // 布切成幾個點一小塊；多一條曲線，每個位元至少要省下多少誤差（面積 × 重要性 × 1080p 的像素平方）才加
    f32 clothStep = 0.0016f, faceStep = 0.00012f, hairStep = 0.0016f, step = 0.0005f;      // 變形和位置的一格（公尺）
    int glows = 24, glowEvery = 3, glowRays = 48, glowBlur = 4;                 // 身上的光：最多幾條曲線、每幾格量一次、每個點追幾條光線（頭髮加倍；0：不烘）、布往隔壁抹幾次
    const LiveSrc* probe = nullptr;                                          // 場景烘好的空間光點
    f64 room = 300e6;                                                         // 「每一格的頂點」一次最多放幾個位元組：放不下就一批一批角色來，結果一樣，只是慢一點
    std::function<void(const std::string&)> told;                             // 每做完一大步講一句（沒加 -v 的時候，才知道不是卡住）
    u32 matBase = 0; bool nobody = false, verbose = false;                    // nobody：只要電影的鏡頭
};
struct CastSteps { std::vector<f32> part, hair; std::vector<std::string> notes; };      // 每一塊、每一叢的變形用多大的格子（打包時要）；和影片不一樣的地方
bool bakeCast(Film& F, LiveCast& C, std::vector<Material>& mats, CastSteps& steps, const CastBake& o, std::string* err);

}  // namespace i2m
