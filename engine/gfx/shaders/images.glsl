// 所有的儲存影像放在同一個陣列（一律 GENERAL 配置）。編號要和 render.cpp 的 enum 一致
layout(set = 0, binding = 5) uniform image2D img[24];
layout(set = 0, binding = 6) uniform sampler2D tHdr;
layout(set = 0, binding = 7) uniform sampler2D tBloom[6];
layout(set = 0, binding = 8, scalar) buffer OutB { uint px[]; } outB;
#define accC img[0]
#define accS img[1]
#define accF img[2]
#define accA img[3]
#define accN img[4]
#define imgMV img[5]
#define imC0 img[6]
#define imC1 img[7]
#define imS0 img[8]
#define imS1 img[9]
#define imF0 img[10]
#define imF1 img[11]
#define imHdr img[12]
#define hisC img[13]
#define hisS img[14]
#define hisF img[15]
#define hisN img[16]
#define hisM img[17]
#define BLOOM0 18
