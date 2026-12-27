// 停下來細修：每一格換一個光圈上的位置、一個像素裡的位置，全部平均起來。和電影版同一個做法，所以景深和鋸齒是真的
#include "frame.glsl"
#include "lens.glsl"
uniform highp sampler2D tCur, tHist, tDepth; uniform float uKeep; out vec4 oC;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), hi = ivec2(uRes.xy) - 1; float top = 6.0 / uMisc.z, R = 2.0 * abs(cocOf(zOf(texelFetch(tDepth, p, 0).r))); vec3 c = min(texelFetch(tCur, p, 0).rgb, vec3(top));
    // 光圈上的點還不夠密的時候，糊掉的窗框是幾條分開的線：糊的地方自己先散開一點補滿（mat.h 的 lensPt）。清楚的東西不散，也不讓它的顏色跑出來，臉的邊才會乾淨
    if (R > 0.6) { float a = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)) * 6.2831853, w = 1.0; for (int i = 0; i < 8; i++) { float r = sqrt((float(i) + 0.5) / 8.0) * R, t = a + float(i) * 2.39996; ivec2 q = clamp(p + ivec2(round(vec2(cos(t), sin(t)) * r)), ivec2(0), hi); if (2.0 * abs(cocOf(zOf(texelFetch(tDepth, q, 0).r))) + 0.8 < r) continue; c += min(texelFetch(tCur, q, 0).rgb, vec3(top)); w += 1.0; } c /= w; }
    if (uKeep > 0.0) c = mix(c, texelFetch(tHist, p, 0).rgb, uKeep); oC = vec4(c, 1.0);
}
