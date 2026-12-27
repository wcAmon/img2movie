// 共用：資料結構、取樣、數學。C++ 端的對應結構在 engine/gfx/render.h，兩邊要一起改。
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#ifndef SOFT
#extension GL_EXT_ray_query : require
#endif
#extension GL_EXT_control_flow_attributes : require
#extension GL_EXT_shader_image_load_formatted : require

const float PI = 3.14159265359;

layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer PosBuf { vec3 v[]; };
layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer IdxBuf { uint v[]; };
struct Attr { uint n, c, uv, aux; };
layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer AttrBuf { Attr v[]; };
struct Inst {
    PosBuf pos; PosBuf prev; AttrBuf attr; IdxBuf idx; PosBuf rest; uvec2 pad8;
    uint matBase, seed, flags, pad;     // flags 1：會變形的網格（頂點是世界座標，rest 是靜止時的形狀）
    vec4 tint;
    vec4 p0, p1, p2;                    // 上一格的物件→世界（算移動向量用）
};
layout(buffer_reference, scalar, buffer_reference_align = 8) readonly buffer InstBuf { Inst v[]; };
struct Mat {
    vec4 base;                          // rgb、粗糙度
    vec4 base2;                         // 第二色 rgb、金屬度
    vec4 a;                             // 凹凸強度、花樣大小（倍率）、苔、透光
    vec4 b;                             // 絨毛光、鏡面強度、自由 1、自由 2
    vec4 c3;                            // 第三色 rgb（苔／葉背／唇色…）、自由 3
    uvec4 k;                            // 種類、旗標
};
layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer MatBuf { Mat v[]; };

struct Lamp { vec4 p, e, d; };         // 位置與半徑；強度 rgb（照度＝強度 / 距離²）與內錐角的 cos；方向與外錐角的 cos（-1：四面八方）
layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer LampBuf { Lamp v[]; };

#ifdef SOFT                                                          // 沒有光追電路：樹放在緩衝區裡（engine/gfx/soft.h）
const uint S_NONE = 0xffffffffu, S_LEAF = 0x80000000u; const int S_STACK = 128;
struct SNode { vec4 lx, hx, ly, hy, lz, hz; uvec4 c; };
struct STri { vec3 a, b, c; uint prim; };
layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer SNodes { SNode v[]; };
layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer STris { STri v[]; };
struct SInst { vec4 w0, w1, w2, o0, o1, o2; SNodes n; STris t; uint id, mask, pad0, pad1; };
layout(buffer_reference, scalar, buffer_reference_align = 8) readonly buffer SInsts { SInst v[]; };
#ifdef METAL
layout(set = 0, binding = 0) uniform SPad { uint x; } sPad;          // 參數緩衝區照宣告的次序排（tools/msl.cmake）：第一格要有東西佔著
#endif
#else
layout(set = 0, binding = 0) uniform accelerationStructureEXT tlas;
#endif
layout(set = 0, binding = 1, scalar) uniform FrameU {
    vec4 camPos, camR, camU, camF;      // pos.w 光圈半徑；R、U 已乘上半個視野的正切；F.w 對焦距離
    vec4 prvPos, prvR, prvU, prvF;
    vec4 sunDir, sunE;                  // dir.w 太陽角半徑（弧度）；E：垂直照度
    vec4 fogA;                          // 密度、起算高度、衰減高度、前向散射 g
    vec4 fogB;                          // 散射色 rgb、最遠距離
    vec4 fogC;                          // 環境散射的倍率、噪聲量、噪聲大小、時間
    vec4 post0;                         // 曝光、泛光、暗角、顆粒
    vec4 post1;                         // 對比、飽和、色溫、綠紅偏移
    vec4 lift, gain;                    // 暗部／亮部的顏色
    vec4 misc;                          // 像素張角、間接光上限、時間、去噪強度
    uvec4 size;                         // 寬、高、這一批的第一個取樣編號、亂數種子
    uvec4 opt;                          // 反彈次數、這次畫幾個取樣、旗標、除錯畫面
    InstBuf insts; MatBuf mats;
    vec4 skyAvg;                        // 天空的平均亮度（給霧與遠處反彈的估計）
    LampBuf lamps; uint nLamps, glow0;  // 燈；烘光時從第 glow0 個開始是發亮的東西
    vec4 sky2;                          // 星星的亮度、看不看得到太陽圓盤
#ifdef SOFT
    SNodes sTop; SInsts sWho;
#endif
} F;
layout(set = 0, binding = 2) uniform sampler3D tN;      // 梯度噪聲：值、梯度
layout(set = 0, binding = 3) uniform sampler3D tW;      // 胞狀噪聲：最近距離、梯度
layout(set = 0, binding = 4) uniform sampler2D tSky;    // 天空（經緯圖）

const uint OPT_FOG_SKY = 1u, OPT_FAST = 2u, OPT_NOFOG = 4u;

// ── 亂數：Owen 打亂的 Sobol（Burley 2020） ──
uint hash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
uint lk(uint x, uint s) { x += s; x ^= x * 0x6c50b47cu; x ^= x * 0xb82f1e52u; x ^= x * 0xc7afe638u; x ^= x * 0x8d22f6e6u; return x; }
uint owen(uint x, uint s) { return bitfieldReverse(lk(bitfieldReverse(x), s)); }
uint gSeed, gIdx, gDim;
vec2 rnd2() {
    uint s = hash(gSeed ^ (gDim++ * 0x9e3779b9u));
    uint i = owen(gIdx, s);
    uint x = bitfieldReverse(i), y = 0u;
    for (uint v = 1u << 31, k = i; k != 0u; k >>= 1, v ^= v >> 1) if ((k & 1u) != 0u) y ^= v;
    x = owen(x, hash(s + 1u)); y = owen(y, hash(s + 2u));
    return vec2(x >> 8, y >> 8) * (1.0 / 16777216.0);
}
float rnd1() { return rnd2().x; }
float sq1(float x) { return x * x; }

vec3 octDec(vec2 e) { vec3 v = vec3(e, 1.0 - abs(e.x) - abs(e.y)); if (v.z < 0) v.xy = (1.0 - abs(v.yx)) * vec2(v.x >= 0 ? 1.0 : -1.0, v.y >= 0 ? 1.0 : -1.0); return normalize(v); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
float sat(float x) { return clamp(x, 0.0, 1.0); }
vec3 sat(vec3 x) { return clamp(x, 0.0, 1.0); }
float sq(float x) { return x * x; }
vec3 toLin(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c)); }
void basis(vec3 n, out vec3 t, out vec3 b) { float s = n.z >= 0.0 ? 1.0 : -1.0, a = -1.0 / (s + n.z), c = n.x * n.y * a; t = vec3(1.0 + s * n.x * n.x * a, s * c, -s * n.x); b = vec3(c, s + n.y * n.y * a, -n.y); }
vec2 disk(vec2 u) { u = u * 2.0 - 1.0; if (u.x == 0.0 && u.y == 0.0) return vec2(0); float r, p; if (abs(u.x) > abs(u.y)) { r = u.x; p = PI / 4 * (u.y / u.x); } else { r = u.y; p = PI / 2 - PI / 4 * (u.x / u.y); } return r * vec2(cos(p), sin(p)); }
vec3 cosHemi(vec3 n, vec2 u) { vec2 d = disk(u); vec3 t, b; basis(n, t, b); return normalize(t * d.x + b * d.y + n * sqrt(max(0.0, 1.0 - dot(d, d)))); }
vec3 uniSphere(vec2 u) { float z = 1.0 - 2.0 * u.x, r = sqrt(max(0.0, 1.0 - z * z)), p = 2.0 * PI * u.y; return vec3(r * cos(p), z, r * sin(p)); }
vec3 skyL(vec3 d) { return textureLod(tSky, vec2(atan(d.x, -d.z) / (2.0 * PI) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / PI), 0.0).rgb; }
vec4 skyLA(vec3 d) { return textureLod(tSky, vec2(atan(d.x, -d.z) / (2.0 * PI) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / PI), 0.0); }      // a：沒有被雲遮住多少
// 自交點位移（Wächter & Binder 2019）
vec3 offsetRay(vec3 p, vec3 n) {
    ivec3 oi = ivec3(256.0 * n);
    vec3 pi = vec3(intBitsToFloat(floatBitsToInt(p.x) + (p.x < 0 ? -oi.x : oi.x)), intBitsToFloat(floatBitsToInt(p.y) + (p.y < 0 ? -oi.y : oi.y)), intBitsToFloat(floatBitsToInt(p.z) + (p.z < 0 ? -oi.z : oi.z)));
    return vec3(abs(p.x) < 1.0 / 32.0 ? p.x + n.x / 65536.0 : pi.x, abs(p.y) < 1.0 / 32.0 ? p.y + n.y / 65536.0 : pi.y, abs(p.z) < 1.0 / 32.0 ? p.z + n.z / 65536.0 : pi.z);
}
