#include "frame.glsl"
#include "gbuf.glsl"
#include "material.glsl"
#include "shade.glsl"
in vec3 vP, vT, vE, vL; in vec4 vQ; in vec3 vX; flat in ivec2 vM;
#ifndef DBG
#define DBG 0
#endif
void main() {
    Mat m = uMats[vM.x]; vec3 V = normalize(uCam.xyz - vP); Surf s; s.P = vP; s.T = normalize(vT); s.N = normalize(V - s.T * dot(s.T, V)); s.Ng = s.N; s.kind = K_HAIR; s.front = true; mStrand(s, m, vec4(1.0), vec4(vX, 0.0)); vec3 D, S; directEval(s, V, uSun.xyz, D, S);
    vec3 E = vE * pow(s.diff / max(1e-4, max(s.diff.r, max(s.diff.g, s.diff.b))), vec3(0.35));      // 光在髮絲之間多彈幾次，會偏頭髮的顏色（和電影對過）
    float rnd = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)); vec3 D0 = D * uSunE.rgb * vL.x; D = D * uSunE.rgb * vL.x + s.diff * E; S = S * uSunE.rgb * vL.x + pow(max(s.diff, vec3(0.002)), vec3(0.5)) * s.F0.x * 0.10 * E; vec3 df = s.diff;
    vec3 c = DBG == 1 ? max(df, vec3(0.012)) : DBG == 4 ? D / max(df, vec3(0.012)) * 0.18 : DBG == 5 ? S : DBG == 10 ? D0 / max(df, vec3(0.012)) * 0.18 : DBG == 9 ? vE * 0.18 : D + S; if (DBG == 0) c *= 1.0 + (rnd - 0.5) * vec3(0.0156, 0.0156, 0.0312);
    oA = vec4(0.0); oN = vec4(octEnc(s.N) * 0.5 + 0.5, s.rough, 1.0); oE = vec4(c, 1.0); oV = vQ.xy / vQ.w * 0.5 + 0.5 - (gl_FragCoord.xy * uRes.zw - uJit.xy * 0.5);
}
