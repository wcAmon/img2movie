// 每一格共用的數值（C++ 那邊是 engine/web/render.h 的 Frame：次序、大小要一樣）
layout(std140) uniform Frame {
    mat4 uVP, uPrevVP, uInvVP, uSunVP;                                        // uVP 帶著次像素偏移；uSunVP：世界 → 太陽影子圖的 0..1
    vec4 uCam;                                                                // 位置、時間
    vec4 uEye;                                                                // 上一格的位置；植物的莖至少畫幾個像素粗（半徑；0：照真的大小）
    vec4 uSun, uSunE;                                                         // 方向與視半徑；照度
    vec4 uSkyAvg;
    vec4 uFogA, uFogB, uFogC;                                                 // 和電影版的 F.fogA/B/C 同樣的排法
    vec4 uRes;                                                                // 寬、高、1/寬、1/高
    vec4 uMisc;                                                               // 一個像素張多大（弧度）、第幾格、曝光、一公尺遠的東西一公尺高是幾個像素
    vec4 uJit;                                                                // 這一格與上一格的次像素偏移（裁切空間）
    vec4 uShadow;                                                             // 影子圖一格多大（公尺）、解析度、深度範圍（公尺）、遠處那一張縮成幾分之一（shadow.glsl 的 sunFar）
    vec4 uSh[9];                                                              // 天空光的球諧係數
    vec4 uVol[9];                                                             // 光點：（角落 xz、1/間距、從貼圖第幾層開始）（幾格）（離地高怎麼換成第幾層）× 2；1/貼圖大小。後兩個是葉子一起算的遮蔽（tLeafy）：角落、1/一共多大
    mat4 uCastVP;                                                             // 世界 → 會動的東西自己的影子圖（跟著人物走，格子細得多）
    vec4 uCast;                                                               // 那張圖一格多大（公尺）、解析度（0：沒有）、深度範圍、—
    vec4 uRoom;                                                               // 繞著誰看：看著哪裡、中間的枝葉讓開多寬（0：中間的不用，貼近眼前的照樣讓；−1：影片的鏡頭，只讓貼到三十公分內的）
    vec4 uEnv[4];                                                             // 環境圖站在哪裡畫的
    vec4 uSkyX;                                                               // 星星多亮、看不看得到太陽的圓盤、有幾張環境圖、上一格的畫面能不能拿來照（剛換鏡頭：0）
};
const float PI = 3.14159265359;
float sq(float x) { return x * x; }
float sq1(float x) { return x * x; }
float sat(float x) { return clamp(x, 0.0, 1.0); }
vec3 sat(vec3 x) { return clamp(x, 0.0, 1.0); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
#include "hash.glsl"
vec3 octDec(vec2 e) { vec3 v = vec3(e, 1.0 - abs(e.x) - abs(e.y)); if (v.z < 0.0) v.xy = (1.0 - abs(v.yx)) * vec2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0); return normalize(v); }
vec2 octEnc(vec3 n) { n /= abs(n.x) + abs(n.y) + abs(n.z); return n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0); }
vec3 toLin(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 skyIrr(vec3 n) {                                                         // 整個天空照到朝 n 的面上的光
    return max(uSh[0].rgb + uSh[1].rgb * n.y + uSh[2].rgb * n.z + uSh[3].rgb * n.x + uSh[4].rgb * (n.x * n.y) + uSh[5].rgb * (n.y * n.z) + uSh[6].rgb * (3.0 * n.z * n.z - 1.0) + uSh[7].rgb * (n.x * n.z) + uSh[8].rgb * (n.x * n.x - n.y * n.y), vec3(0.0));
}
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }       // 交錯梯度雜訊：相鄰像素取樣錯開，時間累積時很快抹平
