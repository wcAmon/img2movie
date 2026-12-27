// 髮絲：每根一條面向鏡頭的細帶子。位置在 hairpt 算好了；頂點只帶「第幾根、沿著多遠」，照到多少光到像素那裡才算（看得到的像素比頂點少得多，每個頂點帶的資料也要寫進記憶體再讀回來）
#include "frame.glsl"
#include "strand.glsl"
#ifdef WHO
flat out highp uint vWho;
#endif
#ifdef VEIL
out float vA, vS;
#endif
#ifndef SHADOW
flat out highp int vI; out highp float vU;
#endif
void main() {
    int K = int(uH0.y), s = int(uH2.y) + (gl_InstanceID + int(uH2.z)) % int(uH2.w), k = min((gl_VertexID >> 1) * int(uH2.x), K); float sd = float(gl_VertexID & 1) * 2.0 - 1.0; vec3 p = at(tPts, s, k), T = normalize(at(tPts, s, min(k + 1, K)) - at(tPts, s, max(k - 1, 0)) + 1e-9); float u = float(k) / float(K);
#ifdef SHADOW
    float w = uH3.x;
#ifdef VEIL
    // 畫出來的一根代表好幾根，而且比一格窄得多：攤開來畫、邊緣淡出，真正的寬度 ÷ 攤開的寬度就是這裡擋掉幾成
    w *= (1.0 + float(strand(s, 3).w >> 16) / 64.0) * (k == K ? 0.12 : 1.0 - uH3.y * u); float wide = max(w * 2.0, uH3.z); vA = 2.0 * w / wide; vS = sd; w = wide;
#endif
    vec3 X = normalize(cross(T, uSun.xyz) + 1e-9); vec4 h = uCastVP * vec4(p + X * (sd * w * 0.5), 1.0); gl_Position = vec4(h.xyz * 2.0 - h.w, h.w);
#ifdef WHO
    vWho = uint(s + int(uH1.z)) + 1u;
#endif
#else
    vec3 V = normalize(uCam.xyz - p); p += normalize(cross(T, V) + 1e-9) * (sd * uH3.x * (0.5 + float(strand(s, 3).w >> 16) / 128.0) * (k == K ? 0.12 : 1.0 - uH3.y * u)); gl_Position = uVP * vec4(p, 1.0); vI = s; vU = u;
#endif
}
