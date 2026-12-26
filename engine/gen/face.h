// 臉會動的部分：68 個基本表情（底模帶來的位移）、常用的組合、口型、眨眼、眼睛轉動時眼皮跟著走。
//
// 位移先在底模稀疏的頂點上加起來，再修正眼皮（剛好閉合、不穿過眼球），最後用細分表搬到畫面上的網格、重算法線。
// 細分是線性的，所以先加後細分和先細分後加的結果一樣，但只要算四分之一的點，也不必替每個人存一份細分好的位移。
#pragma once
#include "human.h"

namespace i2m {

struct FaceState {                                                            // 某一刻的臉
    std::vector<f32> w;                                                       // 每個基本表情的強度
    f32 shut[2] = {0, 0};                                                     // 眼皮閉多少：0 張開、1 閉緊（[0] 右眼、[1] 左眼）
    f32 gx = 0, gy = 0;                                                       // 眼睛往自己的左邊、往上轉多少（弧度）
    FaceState();
    bool add(const std::string& name, f32 k);                                 // 加上一個表情：組合（smile）、基本（jaw_drop）、兩側一起（cheek_puff）；加 .L／.R 只動一邊。不認得回 false
    static std::string known();                                               // 認得的名字：錯誤訊息和說明用
    static std::vector<std::pair<std::string, std::string>> mixes();          // 組合的名字和中文
    static const std::vector<std::string>& basic();                           // 68 個基本表情的名字
};

struct FaceRig {                                                              // 把 FaceState 變成網格
    std::vector<Vec3> p, n; std::vector<Vec2> uv;                             // 取代 B.m.mesh 的 p、n、uv（綁定姿勢；只有臉上會動的那些不一樣）
    void init(const HumanBuild& B);
    void pose(const HumanBuild& B, const FaceState& s);
    Vec3 moved(const HumanBuild& B, const Pin& at) const;                     // 釘在臉上的一點移動了多少（鬍子跟著下巴走）
    Vec2 lids(const HumanBuild& B, int e, f32 u) const { const f32 x = mlerp(eye[e].x0, eye[e].x1, u); return {edge(B, *eye[e].up, x).x, edge(B, *eye[e].lo, x).x}; }      // 從內眼角算起 u（0–1）的地方，上、下眼皮邊緣的高度
    f32 lidX(int e, f32 u) const { return mlerp(eye[e].x0, eye[e].x1, u); }
private:
    struct Edge { u32 v; f32 f, m; bool up; };                                // 眼睛附近的一個頂點：跟著眼皮邊緣走幾成、離眼球表面多遠、上眼皮還是下眼皮
    struct Eye { Vec3 c; f32 x0 = 0, x1 = 0, r = 0; const std::vector<u32>*up = nullptr, *lo = nullptr; std::vector<f32> prof; std::vector<Edge> e; std::vector<std::pair<u32, f32>> near; } eye[2];      // near：眼睛附近的細分頂點、原本離眼球表面多遠
    std::vector<Vec3> d; std::vector<u32> cv, fv, nv, nq, no, ni; std::vector<Vec3> qn;      // d：底模頂點的位移；cv、fv：會動的底模頂點、細分頂點；其餘是重算法線用的四邊形和鄰接表
    f32 ball(const Eye& e, f32 ang) const;                                    // 眼球在離視線 ang 的方向有多凸（公尺）
    Vec2 edge(const HumanBuild& B, const std::vector<u32>& L, f32 x) const;   // 眼皮邊緣在 x 這一欄的（高, 前後）
};

struct FaceTrack {                                                            // 時間軸：film.json 的 expression、blink
    bool load(GenCtx& c, const Json& actor, const std::string& where);
    void at(f32 t, FaceState& s, bool alive = true) const;                    // alive：自動眨眼和細微的動作
    void blinkAt(f32 t) { extra.push_back(t); }                               // 轉頭看別的地方時常會眨一下眼
private:
    struct Key { f32 t, v, over; }; struct Track { std::string name; std::vector<Key> k; }; struct Say { f32 t; int shape; f32 step; };
    std::vector<Track> tracks; std::vector<Say> say; std::vector<f32> extra; bool lively = true; u32 seed = 0;
};

}  // namespace i2m
