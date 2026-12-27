// 所有的儲存影像放在同一個陣列（一律 GENERAL 配置）。編號要和 render.cpp 的 enum 一致
#ifdef METAL                                                        // Metal 不能用編號挑可讀寫的影像：一張一張宣告（編號對應參數緩衝區的位置，見 tools/msl.cmake）
layout(set = 0, binding = 6) uniform sampler2D tHdr;
#define I(n) layout(set = 0, binding = 100 + n) uniform image2D
#define T(n) layout(set = 0, binding = 130 + n) uniform sampler2D
I(0) img0; I(1) img1; I(2) img2; I(3) img3; I(4) img4; I(5) img5; I(6) img6; I(7) img7; I(8) img8; I(9) img9; I(10) img10; I(11) img11;
I(12) img12; I(13) img13; I(14) img14; I(15) img15; I(16) img16; I(17) img17; I(18) img18; I(19) img19; I(20) img20; I(21) img21; I(22) img22; I(23) img23;
T(0) tBloom0; T(1) tBloom1; T(2) tBloom2; T(3) tBloom3; T(4) tBloom4; T(5) tBloom5;
#undef I
#undef T
ivec2 bloomSize(int i) { switch (i) { case 0: return imageSize(img18); case 1: return imageSize(img19); case 2: return imageSize(img20); case 3: return imageSize(img21); case 4: return imageSize(img22); default: return imageSize(img23); } }
vec3 bloomLoad(int i, ivec2 p) { switch (i) { case 0: return imageLoad(img18, p).rgb; case 1: return imageLoad(img19, p).rgb; case 2: return imageLoad(img20, p).rgb; case 3: return imageLoad(img21, p).rgb; case 4: return imageLoad(img22, p).rgb; default: return imageLoad(img23, p).rgb; } }
void bloomStore(int i, ivec2 p, vec3 c) { switch (i) { case 0: imageStore(img18, p, vec4(c, 1)); break; case 1: imageStore(img19, p, vec4(c, 1)); break; case 2: imageStore(img20, p, vec4(c, 1)); break; case 3: imageStore(img21, p, vec4(c, 1)); break; case 4: imageStore(img22, p, vec4(c, 1)); break; default: imageStore(img23, p, vec4(c, 1)); break; } }
vec3 bloomTex(int i, vec2 uv) { switch (i) { case 0: return textureLod(tBloom0, uv, 0.0).rgb; case 1: return textureLod(tBloom1, uv, 0.0).rgb; case 2: return textureLod(tBloom2, uv, 0.0).rgb; case 3: return textureLod(tBloom3, uv, 0.0).rgb; case 4: return textureLod(tBloom4, uv, 0.0).rgb; default: return textureLod(tBloom5, uv, 0.0).rgb; } }
ivec2 bloomTexSize(int i) { switch (i) { case 0: return textureSize(tBloom0, 0); case 1: return textureSize(tBloom1, 0); case 2: return textureSize(tBloom2, 0); case 3: return textureSize(tBloom3, 0); case 4: return textureSize(tBloom4, 0); default: return textureSize(tBloom5, 0); } }
#define accC img0
#define accS img1
#define accF img2
#define accA img3
#define accN img4
#define imgMV img5
#define imC0 img6
#define imC1 img7
#define imS0 img8
#define imS1 img9
#define imF0 img10
#define imF1 img11
#define imHdr img12
#define hisC img13
#define hisS img14
#define hisF img15
#define hisN img16
#define hisM img17
#else
layout(set = 0, binding = 5) uniform image2D img[24];
layout(set = 0, binding = 6) uniform sampler2D tHdr;
layout(set = 0, binding = 7) uniform sampler2D tBloom[6];
#define bloomSize(i) imageSize(img[BLOOM0 + (i)])
#define bloomLoad(i, p) imageLoad(img[BLOOM0 + (i)], p).rgb
#define bloomStore(i, p, c) imageStore(img[BLOOM0 + (i)], p, vec4(c, 1))
#define bloomTex(i, uv) textureLod(tBloom[i], uv, 0.0).rgb
#define bloomTexSize(i) textureSize(tBloom[i], 0)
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
#endif
layout(set = 0, binding = 8, scalar) buffer OutB { uint px[]; } outB;
#define BLOOM0 18
