// 年紀。底模是成人；小孩的身體＝把它照生長資料一節一節縮短、變細：每根骨頭沿著自己的方向乘一個倍率、橫著乘另一個，頭是整顆等比。
// 頂點跟著原本的關節權重走，所以衣服、表情、動作用的權重一個都不必改。倍率對形狀是線性的，量尺寸時可以隨時換算，寫的公分就是小孩身上真正的公分。
#pragma once
#include "body.h"

namespace i2m {

struct Grow {
    f32 teen = 0, tall = 0, head = 1;                                         // teen：長成大人的進度（10 歲以前 0、18 歲 1）；tall：這個年紀平均多高（公分數是大人的幾倍）；head：頭是大人的幾倍大
    Vec3 m[HB_COUNT][3];                                                      // 每根骨頭的倍率：3×3，檔案姿勢的座標
    std::vector<Vec3> skull;                                                  // 頭部每個頂點另外往外多少（倍率）：小孩的臉小，後腦和兩側相對比較大
    void set(const BodyBase& B, const Vec3* J, f32 age, f32 male);             // J：這個人長成大人的關節（只用來決定骨頭的方向）
    void neck(f32 along);                                                     // 脖子長度的倍率（由身高倒推）
    void scale(f32 k);                                                        // 整個人再乘 k
    void joints(const Vec3* J, Vec3* O) const;                                // 大人的關節 → 小孩的關節
    Vec3 pt(const BodyBase& B, u32 v, Vec3 p, const Vec3* J, const Vec3* O) const;      // 大人的第 v 個頂點 → 小孩的
private:
    f32 neckW_ = 1, k_ = 1;
};

}  // namespace i2m
