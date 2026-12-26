// 播放時的景深一：縮成一半大小，每一格記下顏色和模糊圈半徑
#include "frame.glsl"
#include "lens.glsl"
uniform highp sampler2D tSrc, tDepth; out vec4 oC;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy) * 2, m = ivec2(uRes.xy) - 1; float c[4]; vec3 s[4]; float k = 1e9; for (int i = 0; i < 4; i++) { ivec2 q = min(p + ivec2(i & 1, i >> 1), m); c[i] = cocOf(zOf(texelFetch(tDepth, q, 0).r)); s[i] = min(texelFetch(tSrc, q, 0).rgb, vec3(12.0 / uMisc.z)); k = min(k, c[i]); }
    vec3 a = vec3(0); float w = 0.0; for (int i = 0; i < 4; i++) { float e = 1.0 / (1.0 + 4.0 * abs(c[i] - k)); a += s[i] * e; w += e; } oC = vec4(a / w, k);      // 拿最近的當代表，前景的邊才不會破
}
