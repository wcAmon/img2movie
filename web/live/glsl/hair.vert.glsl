// 髮絲：每根一條面向鏡頭的細帶子。位置在 hairpt 算好了；每一點照得到多少光在這裡算（沿著頭髮變化很慢）
#include "frame.glsl"
#ifndef SHADOW
#include "volume.glsl"
#define CAST
#include "shadow.glsl"
uniform highp sampler2D tPts0, tLit; uniform float uLitAt; out vec3 vP, vT, vE, vL; out vec4 vQ; out vec3 vX; flat out ivec2 vM;
#endif
uniform highp sampler2D tPts; uniform highp usampler2D tStrand;
uniform vec4 uH0, uH1, uH3;                                                   // uH3：寬（公尺）、尖端收細、材質、第二種材質
vec3 at(sampler2D T, int s, int k) { int M = int(uH0.z); return texelFetch(T, ivec2((s % M) * (int(uH0.y) + 1) + k, s / M + int(uH0.w)), 0).xyz; }
void main() {
    int K = int(uH0.y), s = gl_InstanceID, k = gl_VertexID >> 1; float sd = float(gl_VertexID & 1) * 2.0 - 1.0; vec3 p = at(tPts, s, k), T = normalize(at(tPts, s, min(k + 1, K)) - at(tPts, s, max(k - 1, 0)) + 1e-9); float u = float(k) / float(K);
#ifdef SHADOW
    vec3 X = normalize(cross(T, uSun.xyz) + 1e-9); gl_Position = uCastVP * vec4(p + X * (sd * uH3.x * 0.5), 1.0) * vec4(2.0, 2.0, 2.0, 1.0) - vec4(1.0, 1.0, 1.0, 0.0);
#else
    vec3 V = normalize(uCam.xyz - p), X = normalize(cross(T, V) + 1e-9) * (sd * uH3.x * 0.5 * (k == K ? 0.12 : 1.0 - uH3.y * u)), P = p + X; gl_Position = uVP * vec4(P, 1.0); vQ = uPrevVP * vec4(at(tPts0, s, k) + X, 1.0);
    uint r = texelFetch(tStrand, ivec2(((s + int(uH1.z)) & 511) * 4 + 3, (s + int(uH1.z)) >> 9), 0).w; vP = P; vT = T; vX = vec3(u, float(r & 255u) / 255.0, r > 255u ? 1.0 : 0.0); vM = ivec2(int(r > 255u ? uH3.w : uH3.z), 0);
    float rnd = hash1(uint(s) * 31u + uint(k)); float vis = castThick(p, rnd, 4, 140.0); if (vis > 0.004) vis *= sunVis(p, uSun.xyz * 0.01, rnd, 4, 6); uvec4 g = texelFetch(tStrand, ivec2(((s + int(uH1.z)) & 511) * 4, (s + int(uH1.z)) >> 9), 0); uvec2 w12 = texelFetch(tStrand, ivec2(((s + int(uH1.z)) & 511) * 4 + 1, (s + int(uH1.z)) >> 9), 0).xy; vec3 w = vec3(uintBitsToFloat(g.w), uintBitsToFloat(w12)); int PN = int(uH0.x); float gx = u * float(PN - 1); int gi = min(int(gx), PN - 2); vec3 e = vec3(0.0); for (int n = 0; n < 3; n++) { int o = int(uLitAt) + int(g[n]) * PN + gi; e += w[n] * mix(texelFetch(tLit, ivec2(o & 2047, o >> 11), 0).rgb, texelFetch(tLit, ivec2((o + 1) & 2047, (o + 1) >> 11), 0).rgb, gx - float(gi)); }      // 三根引導髮量到的光
    Lv l = lvol(p, rnd); vL = vec3(vis); vE = e * vec3(l.r.x, l.g.x, l.b.x);
#endif
}
