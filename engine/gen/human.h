// 人：骨架用 SOMA30（和 kimodo 的動作同一副）再加手指；身體是一副共用的底模（body.h）反解出來的，衣服與頭髮另外長上去。
// 三種姿勢：檔案姿勢（量尺寸、捏臉都在這裡）、綁定姿勢（網格存在這裡）、T 字（骨架的靜止姿勢；衣服在這裡裁）。面向 -Z，所以她的右手在 +X。
#pragma once
#include <array>
#include "../geo/subdiv.h"
#include "body.h"
#include "horse.h"
#include "sculpt.h"
#include "surface.h"

namespace i2m {

struct FaceShape {                                                            // 頭的座標 q＝(左右, 高, 前)，原點在兩眼高度、耳道的平面；小孩的頭先除以 hs，所以髮際線、眉毛、帽子用的數字和大人一樣
    static constexpr int NA = 96, NE = 48, EN = 64;
    f32 male = 0, k = 1, hs = 1; Vec3 O; bool swept = false; f32 line = 0; std::vector<f32> tab, ears, over;     // k：這顆頭是標準頭的幾倍大（不含 hs）；hs：見 BodyShape；O：原點在模型座標的位置；line：髮際線（額頭那一段）往上移多少
    void build(const BodyShape& s, const FaceShape* std = nullptr, Vec3 stdHead = Vec3());
    Vec3 toQ(Vec3 p) const { return {(p.x - O.x) / hs, (p.y - O.y) / hs, -(p.z - O.z) / hs}; }
    Vec3 toP(Vec3 q) const { return {q.x * hs + O.x, q.y * hs + O.y, O.z - q.z * hs}; }
    f32 skull(Vec3 dir) const;                                                // 從原點往 dir 看，頭的表面在多遠（沒有耳朵；脖子那邊補成圓的）
    f32 earOut(Vec3 dir, bool wide = false) const;                            // 這個方向的耳朵比頭皮凸出多少（沒有耳朵就是 0）；wide：往四周斜斜地攤開，蓋過耳朵的頭髮從它外面走
    f32 hairline(f32 az) const;                                               // 方位角（0 正前、π 正後）→ 髮際線高度
    f32 inHair(Vec3 q) const;                                                 // 從髮際線往頭皮裡走了多遠（公尺，外面是負的）；線有幾公釐的起伏，左右不一樣
};
enum BodyPart : u8 { BP_TRUNK = 1, BP_ARMR = 2, BP_ARML = 4, BP_LEGR = 8, BP_LEGL = 16, BP_HEAD = 32 };
struct Pin { u32 v[3]; f32 w[3]; template <class T> T of(const std::vector<T>& a) const { return a[v[0]] * w[0] + a[v[1]] * w[1] + a[v[2]] * w[2]; } };      // 釘在底模的一個三角形上：每個人臉上的同一點

// 裁衣服用的假人：標準身體擺成 T 字。衣服、臉上的顏色、眉毛鬍子的範圍都在它身上決定一次，再照頂點編號搬到每個人身上
struct Dummy {
    BodyShape b; FaceShape face; std::vector<Vec3> t; std::vector<u32> tri; std::vector<u8> part;      // t：T 字的頂點；tri：封閉的外表（皮膚、眼窩、口腔）；part：每個頂點屬於哪個部位
    std::vector<u32> cut, ring; MeshField trunk, skin;                         // cut：脖子以上切掉、往上接一段筒子蓋起來；領口和頭髮的碰撞都不要算到頭
    static const Dummy& get();
    std::vector<Vec3> neckless(const BodyShape& s, const std::vector<Vec3>& T) const;      // 配 cut 用的頂點（可以是別人的身體）
    void weights(Vec3 p, f32* w) const;                                       // 最近的那一點皮膚跟著哪些骨頭
    Pin pin(Vec3 p) const;
private:
    std::vector<std::array<f32, HB_COUNT>> soft; std::vector<u32> softAt;      // 布在軀幹上的權重（見 soften）；softAt：每個頂點是第幾筆，~0 是沒有改
    void soften();
};
// 眉毛在標準臉上的樣子：中間那條弧（頭座標的 x、y，眉頭到眉尾）、每一段多粗、要幾根
struct Brow { std::vector<Vec2> mid, th; f32 hairs = 520, dense = 0.6f; void build(const BodyShape& me); f32 at(f32 x, f32 y) const; };      // at：這一點有多濃（0–1），眉毛底下的皮膚照它塗深一點
struct Grip { f32 a[5][3]; f32 oppose, tuck; };                               // 五根手指各三節彎幾度；大拇指根部另外兩個轉法：oppose 往掌心前面轉、tuck 往食指靠（度）
struct HumanShape {
    BodyShape me; FaceShape face; f32 male = 0; Grip grip[2]; SurfaceWrap toBind; std::string hold[2];      // [0] 右手、[1] 左手
    bool build(GenCtx& c, const Json& j, const std::string& where);
    f32 trunk(Vec3 p) const { return Dummy::get().trunk(p); }                  // 標準身體（T 字）的表面：衣服照它裁
    void weights(Vec3 p, f32* w) const { Dummy::get().weights(p, w); }
    void wear(Mesh& m, bool pants = false, f32 hang = 0) const;               // 照標準身體（T 字）裁好的網格 → 穿到這個人身上（綁定姿勢）。hang：這個高度以下直直垂著（長裙不要被腳拉走）
    Vec3 toBindRigid(int bone, Vec3 p) const { return me.jb[bone] + rot(conj(me.c[bone]), p - me.jt[bone]); }      // T 字 → 綁定姿勢，整塊跟著一根骨頭
    const MeshField& own() const;                                             // 這個人自己的軀幹（T 字）：布和頭髮的碰撞用；第一次用到才算
private:
    struct Own { std::once_flag once; MeshField f; }; std::shared_ptr<Own> own_ = std::make_shared<Own>();
};
struct Garment {                                                              // 一件衣服（clothes.cpp）：dist 外表面、region 範圍（負的＝有布）、off 離皮膚多遠；都在標準身體的 T 字座標（帽子在自己的頭上）
    std::string kind; SdfFn dist, region, off, sole; Box3 box; f32 th = 0.003f, h = 0.0046f, hem = 0, top = 9, stripe = 0, bandY = 0, hang = 0; u32 mat = 0, mat2 = 0; Vec3 col{1, 1, 1}, col2{1, 1, 1}; Mesh made; bool skirt = false, foot = false, head = false, tuck = false;
};
struct Buttons { int n; SdfFn dist; f32 y0, y1; u32 mat; Vec3 col; };
struct Stuck { u32 v0, n; Pin at; bool lash; };                               // 眉毛、睫毛：第 v0 起 n 個頂點，根部釘在臉上（表情動的時候跟著走；睫毛還要跟著眼瞼轉）
struct Lap { u32 v; f32 x, dz; Vec3 n; };                                    // 坐下來的時候，裙子前片往腿上塌多少（靜止座標的 +Z）、法線因此改變多少
struct HumanBuild { std::vector<Lap> lap; std::vector<Vec2> lapTop;
    std::vector<Garment> wear; std::vector<Buttons> buttons;
    Model m; HumanShape shape; HairSet hair; bool noHead = false, shod = false;                // noHead：頭拿掉了（hide），頭髮、眉毛都不做；shod：腳底有鞋底（鞋子、涼鞋，或腳換成別的零件）
    Subdiv fine; std::vector<u32> fineOf; std::vector<Stuck> stuck; std::vector<std::pair<u32, Pin>> beard;            // beard：鬍子的引導髮（第幾根）釘在臉上的哪裡； fine：m.mesh 最前面的 fine.size() 個頂點就是底模細分的結果；fineOf：底模的頂點 → 它在網格裡的編號（被衣服蓋掉的是 ~0）
};
inline const std::vector<Vec2>& wrapEdge() { static const std::vector<Vec2> w = {{1.055f, -0.150f}, {1.10f, -0.118f}, {1.15f, -0.085f}, {1.22f, -0.034f}, {1.285f, 0.010f}, {1.34f, 0.038f}, {1.40f, 0.063f}, {1.478f, 0.086f}}; return w; }      // 洋裝交疊的領口：高度（不含鞋底）→ 離中線多遠；V 字最低點約在 1.27
bool buildHuman(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);
void planWear(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);           // 一般衣著：先決定每一件的範圍（身體的皮膚要避開），再做出網格
void buildWear(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);
bool wearCovers(const HumanBuild& B, Vec3 p);
void buildDress(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);          // 上衣、腰帶（貼身、跟著骨頭）
void buildHairdo(GenCtx& c, const Json& def, HumanBuild& out, const std::string& where);         // 頭髮、眉毛、睫毛

}  // namespace i2m
