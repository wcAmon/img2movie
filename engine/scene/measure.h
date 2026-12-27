// 從參考圖上量到的幾樣東西，反推拍這張圖的鏡頭：離地多高、低頭幾度、視角多大。
// 座標：鏡頭在原點正上方、朝 −Z 看，所以算出來的位置可以直接寫進 film.json。圖上的位置都是像素（左上角是 0, 0）。
#pragma once
#include "../core/image.h"
#include "../core/math.h"

namespace i2m {
struct Measure {
    struct Thing { f32 x = 0, foot = 0, top = -1, tall = 0, base = 0; };      // 站著的東西：左右位置、腳底、頂端；tall 是真的有幾公尺（0：不知道，要算出來）；base：站在離地多高的地方（人行道、台階、桌上）
    struct Gap { f32 x0 = 0, y0 = 0, x1 = 0, y1 = 0, len = 0; };              // 地上兩點，真的相距幾公尺
    struct Quad { f32 x[4] = {}, y[4] = {}, wide = 0, deep = 0; bool square = false; };      // 地上的長方形，四個角繞一圈；wide：第一條邊幾公尺、deep：第二條邊（0：不知道）；square：正方形，不知道多大也可以
    int w = 0, h = 0; std::vector<Thing> things; std::vector<Gap> gaps; std::vector<Quad> quads;
    f32 horizon = -1, fov = 0, high = 0;                                      // 已經知道的：地平線的 y、視角（垂直，度）、鏡頭離地幾公尺（沒寫就一起算）
};
struct MeasuredCam { f32 high = 1.6f, pitch = 0, fov = 40, err = 0; f32 dHigh = 0, dPitch = 0, dFov = 0; };      // pitch：低頭幾度（抬頭是負的）；err：平均差幾像素；d…：圖上量錯 2 像素時，答案大約差多少（很大＝量到的東西決定不了它）
bool solveCamera(const Measure& q, MeasuredCam* out, std::string* err);
bool groundAt(const MeasuredCam& c, int w, int h, f32 x, f32 y, Vec3* p, f32 base = 0);      // 畫面這一點在地上（或離地 base 的平面上）的哪裡；看到的是天空就回 false
bool project(const MeasuredCam& c, int w, int h, Vec3 p, f32* x, f32* y);
f32 tallAt(const MeasuredCam& c, int w, int h, const Measure::Thing& t);      // 照這個鏡頭，那樣東西有多高
void drawMeasure(const Measure& q, const MeasuredCam& c, Image& im);          // 在圖上畫出地平線、每公尺一格的地面、每樣東西，用眼睛對一次
}  // namespace i2m
