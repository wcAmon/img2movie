// 臉的資料：16 張預設臉（assets/human/faces.bin）和照著臉模貼出來的 .face 檔，兩者同一種格式。
//
// 一張臉＝底模頭部的每個頂點往哪裡移（在平均臉的座標裡）＋臉上的顏色（膚色的幾倍）＋細紋（沿著皮膚凸出、凹進多少）。
// 都是線性的，所以幾張臉可以照比例混合；混好以後還可以再加公分數和 edit。頂點還是底模的頂點，表情、眼皮、骨架、頭髮照常能用。
//
// 臉和身體分開：放到某個人身上時，照他的頭有多大等比縮放，往下到脖子慢慢接回他自己的。
#pragma once
#include "../geo/subdiv.h"
#include "body.h"

namespace i2m {

struct HeadFine {                                                             // 頭部的皮膚細分一層：顏色和細紋存在這些點上
    Subdiv sd; std::vector<u32> slot, quad, keep;                              // slot：底模的第幾個四邊形 → 這裡的第幾個（~0：不是頭部的皮膚）；quad：反過來；keep：存檔要留的點（臉、耳朵、脖子前面）
    static const HeadFine& get();
    // 別的細分（同一個底模的一部分，of：它的每個粗四邊形是底模的第幾個）的每個點 → 這裡的哪個點
    std::vector<u32> match(const Subdiv& o, const std::vector<u32>& of) const;
};
struct FaceData {
    std::string name, zh; f32 male = 0, age = 30;
    Vec3 skin, lips, brow, iris; bool tones = false;                          // 建議的膚色、唇色、眉色、虹膜（線性）；tones：有沒有
    std::vector<f32> arch;                                                    // 眉毛（18 個數）：標準臉上六個點的 x、y，五處的粗細（眉頭到眉尾），濃淡 0–1。空的＝用平常的弧
    std::vector<Vec3> d;                                                      // 每個頭部頂點（BodyBase::head 的次序）離平均臉多遠，公尺
    std::vector<Vec3> tint; std::vector<f32> crease;                          // HeadFine 的每個點：膚色的幾倍、沿法線凸出多少公尺。空的＝沒有
};
std::string hexOf(Vec3 c);                                                    // 線性的顏色 → "#rrggbb"
bool loadFaces(const std::string& path, std::vector<FaceData>& out, std::string* err);
bool saveFaces(const std::string& path, const std::vector<FaceData>& f);
struct FaceLib {
    std::vector<FaceData> face; static const FaceLib* get(std::string* err = nullptr);      // 預設臉；第一次用到才讀檔
    const FaceData* find(const std::string& name) const;                      // 英文名（woman-1）或中文名（成年女1）
    std::string names() const;
};

struct FaceMix {                                                              // 某個人的臉是哪幾張混起來的
    std::vector<std::pair<std::shared_ptr<const FaceData>, f32>> of; bool given = false;      // given：film.json 自己指定的（不是照性別、年紀挑的）
    bool on() const { return !of.empty(); }
    f32 age() const, male() const; Vec3 tone(Vec3 FaceData::*what, Vec3 none) const;         // 建議的年紀和顏色（混合後）
    std::vector<f32> arch() const;                                             // 混合後的眉形；有一張沒有就是空的
    std::vector<Vec3> offsets() const; std::vector<Vec3> tint() const; std::vector<f32> crease() const;
    // v：這個人的身體加上平均的頭。回傳頭部每個頂點還要移多少，移完就是這張臉、長在他的脖子上
    std::vector<Vec3> onto(const BodyBase& B, const std::vector<Vec3>& v) const;
};
const std::vector<f32>& faceFade(const BodyBase& B);                          // 每個頭部頂點有幾成是臉（1）、幾成是身體的脖子（0）
// face.from：預設臉的名字、.face 檔、或 { 名字: 比例 }。沒寫就照性別、年紀和 seed 從預設臉裡挑兩張混合
FaceMix pickFace(GenCtx& c, const Json& def, f32 male, f32 age, u32 seed, const std::string& where);
std::string faceFiles(const Json& def, const std::string& dir);              // face.from 用到的 .face 檔的內容雜湊：重貼過的臉，快取要重做

}  // namespace i2m
