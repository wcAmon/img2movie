// 植物的一筆紀錄怎麼解開：頂點程式擺位置、像素程式上色都用這一份。排法見 engine/live/live.cpp
uniform highp usampler2D tRec;
uvec4 recAt(int i) { return texelFetch(tRec, ivec2(i & 2047, i >> 11), 0); }
vec3 cellOf(uvec4 r) { return vec3(ivec3(int(r.x << 16) >> 16, int(r.x) >> 16, int(r.y << 16) >> 16)); }      // 在這一叢的格子裡的位置
void quatAxes(uint q, out vec3 X, out vec3 Y, out vec3 Z) {
    vec3 a = (vec3(float((q >> 2) & 1023u), float((q >> 12) & 1023u), float((q >> 22) & 1023u)) - 512.0) * (0.70710678 / 511.0); float d = sqrt(max(0.0, 1.0 - dot(a, a))); uint k = q & 3u;
    vec4 v = k == 0u ? vec4(d, a) : k == 1u ? vec4(a.x, d, a.yz) : k == 2u ? vec4(a.xy, d, a.z) : vec4(a, d); float x = v.x, y = v.y, z = v.z, w = v.w;
    X = vec3(1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y + w * z), 2.0 * (x * z - w * y)); Y = vec3(2.0 * (x * y - w * z), 1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z + w * x)); Z = vec3(2.0 * (x * z + w * y), 2.0 * (y * z - w * x), 1.0 - 2.0 * (x * x + y * y));
}
#if defined(LEAF7) || defined(LEAF13) || defined(LEAF2) || defined(LEAF1) || defined(PINNA)
#define LEAF
int styleOf(uint base, uvec4 r) { return int(base) + int(r.w >> 13 & 63u); }
vec4 style(int i, int k) { return texelFetch(tStyle, ivec2(i & 1023, (i >> 10) * 2 + k), 0); }
float curlOf(uvec4 r) { return float(r.w >> 8 & 31u) * (1.0 / 15.5) - 1.0; }
#endif
#if defined(LEAF2)
const float WIDE[5] = float[5](1.066, 1.064, 1.089, 1.301, 0.903);            // 遠的：一個菱形（兩個三角形），寬度調到面積和原本的葉形一樣
#elif defined(LEAF1)
const float WIDE[5] = float[5](1.333, 1.330, 1.361, 1.626, 1.129);            // 更遠：一個三角形，面積、重心都和菱形一樣
#elif defined(BLADE)
void bladeOf(uvec4 r, out vec3 o, out float e, out float bend) { float yaw = (float(r.y >> 16 & 255u) / 255.0 * 2.0 - 1.0) * PI; o = vec3(cos(yaw), 0.0, sin(yaw)); e = float(r.w & 255u) * (0.5 / 255.0); bend = float(r.w >> 8 & 255u) * (1.5 / 255.0); }      // 往哪邊倒、根部多斜、越往上彎多少
#endif
// 每個頂點只帶「第幾筆、第幾件、樣式從哪裡查」和葉子上的位置，其他的到像素那裡再查：這幾百萬個頂點帶的資料全部要先寫進記憶體再讀回來（手機和 Mac 的晶片都是），帶得多就慢
#ifndef SHADOW
#if defined(LEAF7) || defined(LEAF13) || defined(PINNA)
#define ON vec3
#elif defined(LEAF2) || defined(LEAF1) || defined(BLADE)
#define ON vec2
#else
#define ON float
#endif
uvec2 packRef(int rec, uint item, uint base) { return uvec2(uint(rec) | item << 24, item >> 8 | base << 16); }
void openRef(uvec2 v, out int rec, out int item, out uint base) { rec = int(v.x & 0xffffffu); item = int(v.x >> 24 | (v.y & 0xffffu) << 8); base = v.y >> 16; }
#endif
