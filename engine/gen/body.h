// 人物底模：讀 assets/human/base.bin，照「尺寸、把手、雕塑」做出一個人的皮膚網格和骨架。
//
// 形狀＝底模＋幾十個方向的組合；尺寸（腰圍、臉寬…）是形狀的函數。給了想要的尺寸，就反解出「剛好符合、又離底子最近」的形狀，沒寫的尺寸才不會亂跑。
// 把手（眼睛放大、鼻子縮小）和雕塑（在某一點推一下）是再疊上去的位移。
//
// 三個姿勢：
//   檔案  底模原本的樣子：手臂垂 45 度、兩腳微開。量尺寸、把手、雕塑都在這裡做
//   綁定  腿拉直、腳擺正，手臂不動。皮膚、衣服、頭髮的網格都存成這個姿勢；它離自然下垂最近，蒙皮的變形最小
//   T 字  骨架的靜止姿勢，和 kimodo 的動作同一副。衣服在這裡裁；布料、標記點、握東西的位置也用這個座標
#pragma once
#include "model.h"

namespace i2m {

// 0–29 是 SOMA30（和 kimodo 的動作同一副）；30–59 手指，左右各 15 節（拇指、食指、中指、無名指、小指，各由掌心往外三節）；60–83 扭轉用的副骨，跟著主骨走，讓皮膚沿著手臂、腿慢慢轉
enum HumanBone { HB_HIPS, HB_SPINE1, HB_SPINE2, HB_CHEST, HB_NECK1, HB_NECK2, HB_HEAD, HB_JAW, HB_EYEL, HB_EYER, HB_SHOULDERL, HB_ARML, HB_FOREARML, HB_HANDL, HB_THUMBL, HB_MIDL, HB_SHOULDERR, HB_ARMR, HB_FOREARMR, HB_HANDR, HB_THUMBR, HB_MIDR, HB_LEGL, HB_SHINL, HB_FOOTL, HB_TOEL, HB_LEGR, HB_SHINR, HB_FOOTR, HB_TOER, HB_FINGERL, HB_FINGERR = 45, HB_TWIST = 60, HB_COUNT = 84 };
constexpr f32 HUMAN_SOLE = 0.012f;                                            // 鞋底厚度：靜止姿勢的地面在鞋底
constexpr f32 HUMAN_HEIGHT = 1.775f;                                          // 內部座標裡，每個人（不含鞋底）都是這麼高；世界座標＝內部座標 × 身高 / 1.775

struct BodyBase {                                                             // 底模檔的內容；整個程式共用一份
    enum Mat : u8 { SKIN, SOCKET, SOCK, TEETH, GUMS, TONGUE, WHITE, IRIS, PUPIL, CORNEA };
    enum Kind : u8 { UP, BONES, AROUND, SPAN };                               // 站直時離地多高、骨頭長度、圍度（皮尺拉緊）、兩點的距離
    struct Point { std::string name; u32 v[3]; f32 w[3]; };                   // 具名的點：三個頂點的加權平均
    struct Measure { std::string name; Kind kind; std::vector<int> bones; std::vector<std::pair<int, int>> pairs; u32 a = 0, b = 0; int point = -1; char axis = 0; };      // pairs 是點的編號，-2＝右手腕的關節；axis：0 直線距離、x y z、Z＝前者比後者往前多少
    struct Expr { std::string name, mirror; std::vector<u32> v; std::vector<Vec3> d; };        // 有 mirror 的只存左邊，另一邊鏡射
    struct Handle { std::string name; Vec3 center; std::vector<f32> move; std::vector<Vec3> scale; };      // 一塊（只有頭部頂點）：移動和縮放各自的影響
    int nv = 0, nh = 0, nb = 0, nf = 0, na = 0;                                // 頂點、頭部頂點、身體方向、臉部方向、左右不對稱的方向
    std::vector<u32> mirror, head, quads; std::vector<int> headOf;             // headOf：頂點 → 頭部的第幾個（-1 不是頭）
    std::vector<Vec3> mean, body, face, asym, joint, bodyJ, faceJ; std::vector<f32> stdZ, womanZ, manZ;
    std::vector<Skin4> skin; std::vector<u8> mat; std::vector<std::vector<f32>> mask; Vec3 flex[60];      // mask：以頭部頂點編號；flex：手指彎曲的軸（檔案姿勢）
    std::vector<Point> points; std::vector<Measure> sizes, faceSizes; std::vector<u32> loopV; std::vector<f32> loopT; std::vector<Expr> expr; std::vector<Handle> handles;
    std::map<std::string, int> pointId, maskId; std::map<std::string, std::vector<u32>> lines;
    std::vector<std::vector<u32>> ring;                                        // 每個頂點的鄰居
    static bool load(const std::string& path, BodyBase& out, std::string* err);
    static const BodyBase* get(std::string* err = nullptr);                    // 第一次用到才讀檔；讀不到回 null
    int find(const std::vector<Measure>& m, const std::string& n) const { for (size_t i = 0; i < m.size(); i++) if (m[i].name == n) return (int)i; return -1; }
    const std::vector<f32>& maskOf(const char* n) const { return mask[(size_t)maskId.at(n)]; }
};

struct FaceMix;                                                               // 臉是哪幾張預設臉混起來的（facelib.h）
int boneParent(int j);                                                         // 這根骨頭接在哪一根上（-1 是髖部）
struct BodyShape {
    const BodyBase* b = nullptr; f32 male = 0, height = HUMAN_HEIGHT, k = 1, vary = 0; u32 seed = 0;      // k＝內部座標 / 公尺；seed 0＝平均的人
    f32 manly = 0; bool boy = false;                                           // manly：眉毛粗、鬍渣、睫毛短到什麼程度（大人＝male；小孩要到青春期才慢慢有）；boy：寫的性別偏男（沒寫髮型的時候用短髮）
    f32 age = 0, old = 0, sc = 1, hs = 1; bool young = false;                  // age：歲，0＝沒寫（成人）；old：老態 0–1（約 60 歲開始）；sc：公尺 / 內部座標；young：未滿 18 歲。hs：內部座標裡，頭是大人的幾倍大（小孩的內部座標讓脖子以下和大人對齊，頭就比較大）
    std::vector<f32> z;                                                       // 反解出來的係數（身體＋臉）
    std::vector<Vec3> raw; std::vector<Vec3> rawJ;                             // 檔案姿勢，真實的公尺
    std::vector<Vec3> p; std::vector<f32> local;                               // 綁定姿勢，內部座標；local：頭部每個頂點附近比底模放大多少（表情的位移跟著縮放，已含 k）
    std::shared_ptr<const FaceMix> mix;                                        // 沒有預設臉的檔案時是空的
    Vec3 jb[HB_COUNT], jt[HB_COUNT]; Quat c[HB_COUNT];                         // 綁定、T 字姿勢的關節；c：綁定 → T 字的旋轉（軀幹、腿、頭是單位）
    bool build(GenCtx& ctx, const Json& def, const std::string& where);        // def 裡用到：height、seed、body、face、edit、asymmetry
    void standard();                                                          // 標準身體：關節和原本的 SOMA30 骨架同位置；衣服在它身上裁
    f32 size(const BodyBase::Measure& m) const;                                // 量一個尺寸（公尺）
    Vec3 point(const std::string& name) const;                                 // 具名的點在綁定姿勢的位置
    std::vector<Vec3> line(const std::string& name) const;
    void skeleton(Skeleton& k) const;
    std::vector<Vec3> tpose() const;                                          // T 字姿勢的頂點
    void twist(Pose& P) const;                                                // 主骨擺好以後，算副骨
    void bones(const Pose& P, std::vector<Mat34>& M) const;                    // 綁定姿勢 → 世界：給 skinMesh
    void finish(f32 neck = 0);                                                // raw、rawJ → 其餘的欄位。neck：脖子根部在內部座標要多高（小孩用；0＝照身高縮放）
private:
    Quat f2t[30]; Vec3 ax0[8]; f32 an0[8];                                     // 八節手腳：檔案姿勢 → T 字的旋轉、骨頭的方向、綁定姿勢已經擰了多少
    f32 limbTwist(const Pose& P, int limb, Vec3* axis) const;
};

// 眼球的輪廓：離正前方（−Z）幾度的地方，表面離中心 c 多遠（61 格，0–180 度；角膜在正中央鼓起來）
std::vector<f32> eyeProfile(const BodyBase& B, const std::vector<Vec3>& p, bool right, Vec3 c);
inline f32 eyeRadius(const std::vector<f32>& prof, f32 a) { const f32 x = mclamp(a / PI, 0.0f, 1.0f) * (prof.size() - 1); const size_t i = mmin((size_t)x, prof.size() - 2); return mlerp(prof[i], prof[i + 1], x - i); }
}  // namespace i2m
