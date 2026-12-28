// 材質總表（一種 24 個數＝96 位元組）和兩塊噪聲。matOf(第幾種)：拿那一種材質。
// 蘋果的顯示卡一塊 uniform 只給 16 KB，剛好放 170 種；超過就分成好幾塊（WebGL2 保證用得到 12 塊，扣掉每一格的數值和燈，最多 10 塊＝1700 種）
// MATS：這個場景放得下幾種。超過 170 的，引擎給的一定是 170 的倍數
struct Mat { vec4 base, base2, a, b, c3; vec4 k; };
#ifndef MATS
#define MATS 160
#endif
#if MATS <= 170
layout(std140) uniform Mats { Mat uMats[MATS]; };
#define matOf(i) uMats[i]
#else
layout(std140) uniform Mats { Mat uMats[170]; };
layout(std140) uniform Mats1 { Mat uMats1[170]; };
#if MATS > 340
layout(std140) uniform Mats2 { Mat uMats2[170]; };
#endif
#if MATS > 510
layout(std140) uniform Mats3 { Mat uMats3[170]; };
#endif
#if MATS > 680
layout(std140) uniform Mats4 { Mat uMats4[170]; };
#endif
#if MATS > 850
layout(std140) uniform Mats5 { Mat uMats5[170]; };
#endif
#if MATS > 1020
layout(std140) uniform Mats6 { Mat uMats6[170]; };
#endif
#if MATS > 1190
layout(std140) uniform Mats7 { Mat uMats7[170]; };
#endif
#if MATS > 1360
layout(std140) uniform Mats8 { Mat uMats8[170]; };
#endif
#if MATS > 1530
layout(std140) uniform Mats9 { Mat uMats9[170]; };
#endif
Mat matOf(int i) {
    int b = i / 170, k = i - b * 170;
#if MATS > 1530
    if (b == 9) return uMats9[k];
#endif
#if MATS > 1360
    if (b == 8) return uMats8[k];
#endif
#if MATS > 1190
    if (b == 7) return uMats7[k];
#endif
#if MATS > 1020
    if (b == 6) return uMats6[k];
#endif
#if MATS > 850
    if (b == 5) return uMats5[k];
#endif
#if MATS > 680
    if (b == 4) return uMats4[k];
#endif
#if MATS > 510
    if (b == 3) return uMats3[k];
#endif
#if MATS > 340
    if (b == 2) return uMats2[k];
#endif
    if (b == 1) return uMats1[k];
    return uMats[k];
}
#endif
#ifdef NO_CELL
uniform highp sampler3D tN;
#define tW tN
#else
uniform highp sampler3D tN, tW;
#endif
