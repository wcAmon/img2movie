#include "frame.glsl"
#include "gbuf.glsl"
#include "material.glsl"
#include "shade.glsl"
#include "hairsky.glsl"
#include "volume.glsl"
#define CAST
#define THICK
#include "shadow.glsl"
#include "strand.glsl"
#ifdef LAMPS
#include "lamps.glsl"
#endif
uniform highp sampler2D tPts0, tLit; uniform float uLitAt; flat in highp int vI; in highp float vU;
#ifndef DBG
#define DBG 0
#endif
float sunAt(vec3 p, int k) { float r = hash1(uint(vI) * 31u + uint(k)), v = castThick(p, r, 4, 140.0); return v > 0.004 ? v * sunVis(p, uSun.xyz * 0.01, r, 4, 6) : v; }      // 太陽穿過多厚的頭髮才到這一點
vec3 litAt(int i) { return texelFetch(tLit, ivec2(i & 2047, i >> 11), 0).rgb; }
void main() {
    vec4 q4 = uInvVP * vec4(vec3(gl_FragCoord.xy * uRes.zw, gl_FragCoord.z) * 2.0 - 1.0, 1.0); vec3 vP = q4.xyz / q4.w; int K = int(uH0.y), k = clamp(int(vU * float(K)), 0, K - 1); float f = clamp(vU * float(K) - float(k), 0.0, 1.0);
    vec3 a = at(tPts, vI, k), b = at(tPts, vI, k + 1), p = mix(a, b, f), T = normalize(mix(normalize(b - at(tPts, vI, max(k - 1, 0)) + 1e-9), normalize(at(tPts, vI, min(k + 2, K)) - a + 1e-9), f)); vec4 vQ = uPrevVP * vec4(mix(at(tPts0, vI, k), at(tPts0, vI, k + 1), f) + vP - p, 1.0);
    uvec4 d = strand(vI, 3); bool two = (d.w >> 8 & 1u) != 0u; Mat m = matOf(int(two ? uH3.w : uH3.z)); vec3 V = normalize(uCam.xyz - vP); Surf s; s.P = vP; s.T = T; s.N = normalize(V - s.T * dot(s.T, V)); s.Ng = s.N; s.kind = K_HAIR; s.front = true; mStrand(s, m, vec4(1.0), vec4(vU, float(d.w & 255u) / 255.0, two ? 1.0 : 0.0, 0.0)); vec3 D, S; directEval(s, V, uSun.xyz, D, S);
    // 照到多少光：太陽在這一段的兩頭各問一次再內插（沿著頭髮變化很慢，取樣的雜訊也才不會太粗）；天空光和反彈光用附近三根引導髮量到的
    float rnd = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)), vis = mix(sunAt(a, k), sunAt(b, k + 1), f); uvec4 g = strand(vI, 0); vec3 w = vec3(uintBitsToFloat(g.w), uintBitsToFloat(strand(vI, 1).xy)), e = vec3(0.0); int PN = int(uH0.x); float gx = vU * float(PN - 1); int gi = min(int(gx), PN - 2);
    for (int n = 0; n < 3; n++) { int o = int(uLitAt) + int(g[n]) * PN + gi; e += w[n] * mix(litAt(o), litAt(o + 1), gx - float(gi)); }
    Lv l = lvol(p, rnd); vec3 vE = e * vec3(l.r.x, l.g.x, l.b.x), vS = min(e * 2.0, vec3(1.0)) * lirr(l, s.N);      // 漫射：四面八方平均。反光：只看朝鏡頭這一側（同 path.glsl）；量的是整個球，頭那一側是黑的，所以這一側大約是兩倍
    vec3 E = vE * hairTint(s.diff);
#ifdef LAMPS
    for (int n = 0; n < int(uLampN.x); n++) { vec3 L2; float dl; vec3 E2 = lampE(n, p, L2, dl); if (max(E2.r, max(E2.g, E2.b)) < 1e-4) continue; float c = dot(T, L2); E += E2 * (sqrt(max(0.0, 1.0 - c * c)) * (0.5 + 0.25 * (1.0 + dot(V, L2))) / PI) * lampVis(n, p + L2 * 0.004, L2, dl, rnd); }      // 燈照在頭髮上：只算漫射
#endif
    vec3 D0 = D * uSunE.rgb * vis; D = D * uSunE.rgb * vis + s.diff * E; S = S * uSunE.rgb * vis + HAIR_SKY * vS; vec3 df = s.diff;
    vec3 c = DBG == 1 ? max(df, vec3(0.012)) : DBG == 4 ? D / max(df, vec3(0.012)) * 0.18 : DBG == 5 ? S : DBG == 10 ? D0 / max(df, vec3(0.012)) * 0.18 : DBG == 9 ? vE * 0.18 : D + S; if (DBG == 0) c *= 1.0 + (rnd - 0.5) * vec3(0.0156, 0.0156, 0.0312);
    oA = vec4(0.0); oN = vec4(octEnc(s.N) * 0.5 + 0.5, s.rough, 1.0); oE = vec4(c, 1.0); oV = vQ.xy / vQ.w * 0.5 + 0.5 - (gl_FragCoord.xy * uRes.zw - uJit.xy * 0.5);
}
