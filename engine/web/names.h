// 著色器裡的名字。貼圖每一種固定插在一格：換程式的時候不必重插；不會在同一個程式裡出現的才共用一格（tests/engine.cpp 會檢查）
#pragma once
#include "../core/base.h"

namespace i2m {

// 名字、幾個數
#define I2M_UNI(X) X(uWind, 4) X(uPart, 4) X(uMat, 1) X(uBack, 3) X(uHead, 3) X(uNeck, 3) X(uMouth, 4) X(uSlab, 4) X(uSpan, 4) X(uH0, 4) X(uH1, 4) X(uH2, 4) X(uH3, 4) X(uLitAt, 1) X(uKeep, 1) X(uGrow, 1) X(uLens, 4) X(uUnder, 4) X(uTexel, 2) X(uFirst, 1) \
    X(uP0, 4) X(uP1, 4) X(uLift, 4) X(uGain, 4) X(uOut, 2) X(uAt, 4) X(uGN, 4) X(uGlow, 0) X(uR, 4) X(uUp, 4) X(uF, 4) X(uSize, 1) X(uZ, 1) X(uKind, 1)
// 名字、第幾格。0–13：光照要的，整格畫面只接一次；14–18：這份場景的（後面整個畫面的那幾道借用）；19–26：人物；27–30：這一格畫出來的東西；31 留給搬資料用
#define I2M_SMP(X) X(tN, 0) X(tW, 1) X(tVR, 2) X(tVG, 3) X(tVB, 4) X(tVS, 5) X(tFloor, 6) X(tShadow, 7) X(tShadowD, 8) X(tCastS, 9) X(tCastD, 10) X(tSky, 11) X(tLampD, 12) X(tEnv, 13) \
    X(tItem, 14) X(tLimb, 15) X(tWind, 16) X(tStyle, 17) X(tLight, 18) X(tRec, 18) X(tBone, 19) X(tBone0, 20) X(tMove, 21) X(tMove0, 22) X(tLit, 23) X(tPts, 24) X(tPts0, 25) X(tStrand, 26) X(tLeafy, 26) X(tDepth, 27) X(tNr, 28) X(tSeen, 29) X(tBack, 30) X(tFog, 25) \
    X(tA, 14) X(tE, 15) X(tAO, 16) X(tSkyA, 17) X(tUnder, 18) X(tCur, 14) X(tHist, 15) X(tVel, 16) X(tSrc, 14) X(tC, 15) X(tTile, 16) X(tF, 17) X(tHdr, 14) X(tBloom, 15) X(tSlab, 14) X(tVeil, 14) X(tBody, 14) X(tGuide, 14) X(tRoot, 15) X(tGlow, 14)

#define I2M_E(n, x) n,
enum Uni : u8 { I2M_UNI(I2M_E) UNI_COUNT };
enum Smp : u8 { I2M_SMP(I2M_E) SMP_COUNT };
#undef I2M_E
#define I2M_E(n, x) {#n, x},
struct NameNum { const char* name; int n; };
const NameNum UNI[] = {I2M_UNI(I2M_E)}, SMP[] = {I2M_SMP(I2M_E)};
#undef I2M_E
const int UNIT_SPARE = 31;

}  // namespace i2m
