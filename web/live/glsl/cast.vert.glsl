// 人、馬、布：跟著骨頭動的網格。會變形的頂點（表情、布）這一格在哪裡，從貼圖拿
#include "frame.glsl"
layout(location = 0) in vec3 aP; layout(location = 1) in vec2 aN; layout(location = 2) in vec4 aC; layout(location = 3) in uvec4 aX; layout(location = 4) in vec2 aUV; layout(location = 5) in uvec4 aJ; layout(location = 6) in vec4 aW;
uniform highp sampler2D tBone; uniform highp usampler2D tMove; uniform vec4 uPart;      // uPart：頂點從第幾個開始、前幾個會變形、它們的資料從第幾筆開始、是不是布（已經是世界座標）
uniform float uMat;
#ifndef SHADOW
uniform highp sampler2D tBone0, tLit; uniform highp usampler2D tMove0; uniform float uBack;      // 上一格；身上的光（一點一格）；布的背面從第幾格開始
out vec3 vE, vF;
vec3 lit(int i) { return texelFetch(tLit, ivec2(i & 2047, i >> 11), 0).rgb; }
out vec3 vO, vP, vN, vA, vB; out vec4 vC, vQ; out vec3 vX; out vec2 vU; flat out ivec2 vM;
#endif
// 權重是 32 分之幾（同 engine/live/cast.h 的 CAST_WEIGHTS）：加起來要剛好是 1，差千分之四，離原點幾公尺的人就會歪好幾公分
void skin(sampler2D T, out vec4 a, out vec4 b, out vec4 c) { a = b = c = vec4(0.0); for (int i = 0; i < 4; i++) { float w = aW[i] * (1.0 / 32.0); if (w <= 0.0) continue; int j = int(aJ[i]); ivec2 p = ivec2((j & 255) * 3, j >> 8); a += texelFetch(T, p, 0) * w; b += texelFetch(T, p + ivec2(1, 0), 0) * w; c += texelFetch(T, p + ivec2(2, 0), 0) * w; } }
void main() {
    int k = gl_VertexID - int(uPart.x), q = k + int(uPart.z); bool mv = k < int(uPart.y), cloth = uPart.w > 0.5; vec3 p = aP, n = octDec(aN), P; vec4 a, b, c; skin(tBone, a, b, c); ivec2 at = ivec2(q & 1023, q >> 10);
    if (mv) { uvec4 d = texelFetch(tMove, at, 0); p = uintBitsToFloat(d.xyz); n = octDec(unpackSnorm2x16(d.w)); }
    P = mv && cloth ? p : vec3(dot(a, vec4(p, 1.0)), dot(b, vec4(p, 1.0)), dot(c, vec4(p, 1.0)));
#ifdef SHADOW
    gl_Position = uCastVP * vec4(P, 1.0) * vec4(2.0, 2.0, 2.0, 1.0) - vec4(1.0, 1.0, 1.0, 0.0);
#else
    vec3 p0 = aP; vec4 a0, b0, c0; skin(tBone0, a0, b0, c0); if (mv) p0 = uintBitsToFloat(texelFetch(tMove0, at, 0).xyz); vec4 h = vec4(p0, 1.0); vec3 P0 = mv && cloth ? p0 : vec3(dot(a0, h), dot(b0, h), dot(c0, h));
    vN = normalize(mv && cloth ? n : vec3(dot(a.xyz, n), dot(b.xyz, n), dot(c.xyz, n))); gl_Position = uVP * vec4(P, 1.0); vQ = uPrevVP * vec4(P0, 1.0); vO = aP; vP = P; float s = 1.0 / max(1e-6, length(a.xyz)); vA = a.xyz * s; vB = b.xyz * s;      // 靜止 → 現在的轉動：花紋的凹凸要跟著轉
    vC = vec4(toLin(aC.rgb), aC.a); vX = vec3(aX.yzw) / 255.0; vU = aUV; vM = ivec2(int(uMat) + int(aX.x), int(aX.x)); vE = lit(gl_VertexID); vF = cloth ? lit(int(uBack) + k) : vec3(-0.3);      // 天空光和反彈光露出幾成。不是布的：另一面（耳朵裡）沒有量，照正面的三成
#endif
}
