// 人：骨架用 SOMA30（和 kimodo 的動作同一副），身體與臉是距離場雕塑，衣服與頭髮另外長上去。
// 靜止姿勢是 T 字；面向 -Z，所以她的右手在 +X。
#pragma once
#include "horse.h"
#include "sculpt.h"

namespace i2m {

enum HumanBone { HB_HIPS, HB_SPINE1, HB_SPINE2, HB_CHEST, HB_NECK1, HB_NECK2, HB_HEAD, HB_JAW, HB_EYEL, HB_EYER, HB_SHOULDERL, HB_ARML, HB_FOREARML, HB_HANDL, HB_THUMBL, HB_MIDL, HB_SHOULDERR, HB_ARMR, HB_FOREARMR, HB_HANDR, HB_THUMBR, HB_MIDR, HB_LEGL, HB_SHINL, HB_FOOTL, HB_TOEL, HB_LEGR, HB_SHINR, HB_FOOTR, HB_TOER, HB_LIDL, HB_LIDR, HB_COUNT };
constexpr f32 HUMAN_SOLE = 0.012f;                                            // 鞋底厚度：靜止姿勢的地面在鞋底

// 球面上的徑向基函數：給一些「頭表面經過這裡」的點，得到一個平滑的星形表面
struct LandmarkSurf {
    std::vector<Vec3> d; std::vector<f32> w; f32 lin[4] = {0, 0, 0, 0};
    void fit(const std::vector<Vec3>& pts, f32 smooth);                       // pts 相對於中心
    f32 eval(Vec3 dir) const;
};
struct FaceShape {                                                            // 頭的座標 q＝(左右, 高, 前)，原點在兩眼高度、耳道的平面
    f32 male = 0;                                                             // 0 女、1 男：眉骨、下巴、鼻子、嘴唇的差別
    LandmarkSurf skull; Vec3 O;                                               // O：原點在模型座標的位置
    Vec3 eye{0.0315f, 0, 0.0728f}, eyeR{0.0152f, 0.0121f, 0.0121f}; f32 eyeYaw = 8 * DEG;
    Vec3 toQ(Vec3 p) const { return {p.x - O.x, p.y - O.y, -(p.z - O.z)}; }
    Vec3 toP(Vec3 q) const { return {q.x + O.x, q.y + O.y, O.z - q.z}; }
    f32 lidU(f32 dx) const, lidL(f32 dx) const, crease(f32 dx) const;         // 上下眼瞼緣、雙眼皮的高度；dx＝離眼球中心往外多少
    f32 mouthY(f32 ax) const, lipTop(f32 ax) const, lipBot(f32 ax) const;
    f32 lipMask(Vec3 q) const;
    f32 hairline(f32 az) const;                                               // 方位角（0 正前、π 正後）→ 髮際線高度
    f32 base(Vec3 q) const;                                                   // 沒有五官的頭
    f32 dist(Vec3 q) const;
};
struct HumanShape {
    Sculpt body, handR, handL; Loft torso; FaceShape face; Skeleton* sk = nullptr; f32 male = 0; bool fist[2] = {true, true};      // fist：手是握著的（右、左）
    void build(Skeleton& k, const Json& j);
    f32 trunk(Vec3 p) const;                                                  // 軀幹＋四肢（沒有頭、手、腳趾細節）
    f32 all(Vec3 p) const;                                                    // 全部
    void weights(Vec3 p, f32* w) const;
};
struct Garment {                                                              // 一件衣服（clothes.cpp）：dist 外表面、region 範圍（負的＝有布）、off 離皮膚多遠
    std::string kind; SdfFn dist, region, off, sole; Box3 box; f32 th = 0.003f, h = 0.0046f, hem = 0, stripe = 0, bandY = 0; u32 mat = 0, mat2 = 0; Vec3 col{1, 1, 1}, col2{1, 1, 1}; Mesh made; bool skirt = false, foot = false, head = false, tuck = false;
};
struct Buttons { int n; SdfFn dist; f32 y0, y1; u32 mat; Vec3 col; };
struct HumanBuild {
    std::vector<Garment> wear; std::vector<Buttons> buttons;
    Model m; HumanShape shape;
    std::vector<std::pair<size_t, size_t>> eyeV;                              // 左右眼球的頂點範圍（視線靠改寫 uv 轉動）
    HairSet hair;
};
inline const std::vector<Vec2>& wrapEdge() { static const std::vector<Vec2> w = {{1.055f, -0.150f}, {1.10f, -0.118f}, {1.15f, -0.085f}, {1.22f, -0.034f}, {1.285f, 0.010f}, {1.34f, 0.038f}, {1.40f, 0.068f}, {1.478f, 0.104f}}; return w; }      // 洋裝交疊的領口：高度（不含鞋底）→ 離中線多遠；V 字最低點約在 1.27
bool buildHuman(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);
void planWear(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);           // 一般衣著：先決定每一件的範圍（身體的皮膚要避開），再做出網格
void buildWear(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);
bool wearCovers(const HumanBuild& B, Vec3 p);
void buildDress(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);          // 上衣、腰帶（貼身、跟著骨頭）
void buildHairdo(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);         // 頭髮、眉毛、睫毛

}  // namespace i2m
