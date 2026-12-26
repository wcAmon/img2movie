// 播放時的景深四：清楚的原圖 ← 後面那層 ← 前面那層
#include "frame.glsl"
#include "lens.glsl"
in vec2 vT; uniform highp sampler2D tSrc, tDepth, tF, tNr; out vec4 oC;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy); float c = cocOf(zOf(texelFetch(tDepth, p, 0).r)); vec3 o = texelFetch(tSrc, p, 0).rgb; vec2 e = 0.75 / vec2(textureSize(tF, 0)); vec4 F = vec4(0.0), N = vec4(0.0);
    for (int i = 0; i < 4; i++) { vec2 q = vT + e * vec2(i & 1, i >> 1) * 2.0 - e; vec4 n = textureLod(tNr, q, 0.0); F += textureLod(tF, q, 0.0) * 0.25; N += vec4(n.rgb * n.a, n.a) * 0.25; }
    o = mix(o, F.rgb, smoothstep(0.25, 0.9, c)); float a = clamp(N.a * 1.8, 0.0, 1.0); a = max(a, smoothstep(0.25, 0.9, -c)); if (N.a > 1e-3) o = mix(o, N.rgb / N.a, a); oC = vec4(o, 1.0);
}
