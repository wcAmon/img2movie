// 會動的東西（人、馬、門、車）這一刻佔著哪裡：走路的時候擋在前面，繞著人看的時候鏡頭不鑽進去。
// 全部從骨頭的位置算，場景檔不必多帶東西。不碰顯示卡也不碰網頁（測試直接用原生程式跑）
#pragma once
#include "../live/cast.h"
#include "../live/walk.h"
#include "mat.h"

namespace i2m {

enum Make : u8 { MK_NONE, MK_HUMAN, MK_HORSE, MK_THING };                     // 這個角色是什麼（目錄裡的 make）。MK_NONE：韁繩這種，不擋

// 每根骨頭帶著的那一塊（靜止座標）分成 4 × 4 × 4 小格，has 記哪幾格裡有表面——傘底下、車窗這種空的地方過得去。布不算，它自己飄
struct Lump { Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; u64 has = 0; i32 actor = -1; };
struct Lumper { std::vector<Lump> out; size_t at = 0; bool step(const LiveCast& C); };      // 一次量一塊表面，量完回 true（三十幾毫秒的事，開場的時候在背後分著做）
inline std::vector<Lump> lumpsOf(const LiveCast& C) { Lumper l; while (!l.step(C)) {} return l.out; }

// 從上往下看，一樣東西佔的那一塊：凸多邊形（只有一個點就是圓的中心），再往外長 w 公尺——已經含了走路的人自己多胖
struct Spot { f64 x = 0, z = 0; };
struct Block {
    int actor = -1, bone = -1; bool soft = false; f64 w = 0; Spot mid; f64 r = 0; std::vector<Spot> pt;      // soft：人和馬，推得開、擠得過去；mid、r：包住它的圓（不含 w）
    f64 deep(f64 x, f64 z, Spot* out = nullptr) const;                        // 這一點陷進去多深（負的：還離多遠）；out：往哪邊出去最近
};
void hull(std::vector<Spot>& p);                                              // 包住這些點的凸多邊形（最多十六個角）
const f64 GIRTH = 0.2, ELBOW = 0.5;                                           // 眼睛離門、車的表面至少多遠；離一個人的正中間至少多遠
// 離 foot 不到 far 公尺的、站在這個高度會撞到的。跨得過去的、頭頂上的、拿在手上的小東西不算
void blocksAt(const LiveCast& C, const CastFrame& F, const std::vector<Lump>& L, const std::vector<u8>& make, D3 foot, f64 far, std::vector<Block>& o);
// 從 foot 走得到多少格；stop：這些東西當成牆。most：數到這麼多就好
size_t reachOf(const WalkMap& W, D3 foot, const std::vector<Block>& stop, size_t most = ~(size_t)0);

}  // namespace i2m
