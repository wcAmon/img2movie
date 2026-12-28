// 播放時的景深四：清楚的原圖 ← 後面那層 ← 前面那層（它的顏色已經乘過蓋住幾成：四點先加起來，再除回來）
#include "frame.glsl"
#include "lens.glsl"
in vec2 vT; uniform highp sampler2D tSrc, tDepth, tF, tNr, tC, tTile; out vec4 oC;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy); float c = cocOf(zOf(texelFetch(tDepth, p, 0).r)), n = c; vec3 o = texelFetch(tSrc, p, 0).rgb; bool by = texelFetch(tTile, p / 16, 0).r > 1.5; vec2 e = (by ? 0.5 : 0.75) / vec2(textureSize(tF, 0)); vec4 F = vec4(0.0), N = vec4(0.0);
    for (int i = 0; i < 4; i++) { vec2 q = vT + e * vec2(i & 1, i >> 1) * 2.0 - e; F += textureLod(tF, q, 0.0) * 0.25; N += textureLod(tNr, q, 0.0) * 0.25; }
    if (by) { ivec2 m = textureSize(tC, 0) - 1; for (int i = 0; i < 4; i++) n = min(n, texelFetch(tC, clamp((p + ivec2(i & 1, i >> 1) * 2 - 1) / 2, ivec2(0), m), 0).a); }      // 緊貼著前景的那一圈，抗鋸齒已經混進前景的顏色，也用後面那一層（不然糊掉的草中間有兩條清楚的深線）
    o = mix(o, F.rgb, smoothstep(0.25, 0.9, max(abs(c), -n))); if (N.a > 1e-3) o = mix(o, N.rgb / N.a, min(N.a, 1.0)); oC = vec4(o, 1.0);
}
