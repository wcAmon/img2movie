// 照著一個臉模（GLB、OBJ）做出一張臉：把底模的頭貼到臉模的表面上，存成 .face（facelib.h）。
//
// 臉模可以是任何單位、任何朝向、任何接法，連著頭髮、帽子、衣服也可以；只要是一整顆頭或半身像，頭大致直立。
//   1. 對齊：拿平均臉的正面，在臉模上試幾百種位置、大小、朝向，每一種往最近的表面靠幾次，留下最貼的
//   2. 近似：臉只能是底模本來的變化方向和 16 張預設臉的組合，解出最像的組合（同時微調位置、大小）
//   3. 貼合：每個頂點往臉模的表面靠，同時盡量維持它和鄰居的相對關係（允許局部旋轉、縮放），由硬到軟
//   4. 看不到的地方照推算：頭髮底下的頭形、眼窩和口腔的內壁、眼球、牙齒
// 給了特徵點（正面、側面圖上的像素）就更準：眼角、眼皮、嘴角、唇線會剛好對到。
#pragma once
#include "facelib.h"

namespace i2m {

struct FaceScan {                                                             // 臉模。讀進來是檔案的座標；貼合的時候換成平均臉的座標
    std::vector<Vec3> p, n; std::vector<Vec2> uv; std::vector<Vec3> col; std::vector<u32> idx; std::vector<u16> mt;      // col：頂點顏色（線性）；mt：每個三角形用第幾張貼圖
    struct Tex { int w = 0, h = 0, ch = 4; std::vector<u8> px; Vec2 off, sc{1, 1}; Vec3 k{1, 1, 1}; }; std::vector<Tex> tex; bool painted = false;      // painted：有貼圖或頂點顏色
    Bvh bvh; std::vector<std::string> notes;
    bool load(const std::string& path, std::string* err);
    void build();                                                             // 算法線和查詢用的樹
    Vec3 color(u32 tri, f32 u, f32 v) const;                                  // 第 tri 個三角形（idx 的次序）上的顏色，線性
    void turn(const Xf& x);                                                   // 整個搬動
};

// 從正前方、正左方看過去的圖：正交投影，一個像素多大是固定的，所以圖上的點可以換回立體的位置
struct FaceView {
    int px = 0; Quat q; Vec3 at; f32 half = 0.13f; std::vector<f32> z; std::vector<u32> tri; std::vector<Vec2> uv;      // half：畫面的一半是多少（檔案的單位）；tri：每個像素看到第幾個三角形（~0 沒有）
    void draw(const std::vector<Vec3>& p, const std::vector<u32>& idx);
    Vec3 ray(Vec2 pixel) const { const f32 k = 2 * half / px; return at + rot(q, Vec3((pixel.x - 0.5f * px) * k, (0.5f * px - pixel.y) * k, 0)); }      // 這個像素那條線上的一點；線的方向是 rot(q, (0, 0, -1))
    Vec2 pixel(Vec3 p) const { const Vec3 v = rot(conj(q), p - at); const f32 k = px / (2 * half); return {0.5f * px + v.x * k, 0.5f * px - v.y * k}; }
};
enum { FACE_FRONT, FACE_LEFT };                                               // 臉模正面、他自己的左側（臉朝畫面左邊）
FaceView faceView(const FaceScan& s, int which, int px, char up, f32 turn);    // 還沒對齊之前：照檔案的座標框出頭。up：檔案裡哪一軸朝上（y、z；0＝自己判斷）；turn：正面偏了幾度

struct FaceFitOpt {
    char up = 0; f32 turn = 0; int px = 900;                                  // 標特徵點那張圖的設定（faceView）
    struct Mark { std::string name; int view; std::vector<Vec2> at; }; std::vector<Mark> marks;      // 名字是底模的點（eye.in.R）或線（lidUp.R、lipOutUp…，給一串點）
    f32 hair = -1;                                                            // 頭髮或帽子有多厚（公尺）；負的＝不知道，頭頂的形狀照臉推算
    Vec2 hue;                                                                 // 膚色的紅／綠、綠／藍（線性光的 ln）；0＝照臉模的貼圖估。照片量得到的時候用這個，比貼圖準
    f32 asym = 0.25f; bool shape = true, look = true, fresh = false; int steps = 36;      // asym：左右的差異留幾成；shape：要不要做非剛性貼合；look：要不要顏色和細紋；fresh：不拿預設臉當參考（做預設臉自己的時候）
};
struct FaceFitResult {
    FaceData face; Xf x; std::vector<Vec3> head;                               // x：臉模 → 平均臉的座標；head：貼好的頭部頂點（平均臉的座標）
    f32 mean = 0, worst = 0; std::vector<std::pair<std::string, Vec2>> part;   // 離臉模多遠（公尺）；每一區的平均和最大
    f32 rough = 0; std::vector<std::string> notes;                            // rough：只用底模的變化方向時差多少
};
// 臉模會被搬到平均臉的座標。回 false：對不起來（err 說明怎麼辦）
bool fitFace(FaceScan& s, const FaceFitOpt& o, FaceFitResult& r, std::string* err);
std::vector<std::pair<std::string, f32>> faceSizes(const std::vector<Vec3>& head, f32 headHeight);      // 頭部頂點 → film.json 的 face 欄位（公尺）；headHeight：頭頂到下巴要當成多高
bool saveHead(const std::string& path, const FaceData& f);                    // 一張臉存成帶顏色的 OBJ：拿去別的軟體改形狀，再用 fitFace 貼回來
// 最接近的預設臉的組合：比例加起來是 1，最多 most 張。只在同一個性別、年齡層（小孩、大人、老人）裡混，不然皺紋和膚色會混進來；male、age 沒給（負的）就跟最像的那一張同一類
std::vector<std::pair<const FaceData*, f32>> nearestFaces(const std::vector<Vec3>& d, int most, f32* left, f32 male = -1, f32 age = -1);

}  // namespace i2m
