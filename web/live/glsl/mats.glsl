// 材質總表（一筆 24 個數）和兩塊噪聲
struct Mat { vec4 base, base2, a, b, c3; vec4 k; };
#ifndef MATS
#define MATS 160
#endif
layout(std140) uniform Mats { Mat uMats[MATS]; };
uniform highp sampler3D tN, tW;
