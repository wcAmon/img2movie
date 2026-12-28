// 播放時的景深三：在模糊圈裡撒點，分成「對焦點後面」和「前面」兩層。前面的那層會糊到輪廓外面去，所以另外記它蓋住幾成；它自己佔的那幾格，後面那一層用旁邊看得到的補（很糊的細草是半透明的，看得到後面）；
// 顏色先乘上蓋住幾成才存：放大時會和隔壁混在一起，隔壁什麼都沒有（黑的、0 成）的話，沒先乘就混進黑色，格子的交界會多出兩條深色的細線
#include "frame.glsl"
#include "lens.glsl"
uniform highp sampler2D tC, tTile; layout(location = 0) out vec4 oF; layout(location = 1) out vec4 oN;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy); vec4 c = texelFetch(tC, p, 0); float Rf = max(c.a, 0.0), Rn = texelFetch(tTile, p / 8, 0).r, R = max(Rf, Rn); vec2 e = 1.0 / vec2(textureSize(tC, 0)), uv = gl_FragCoord.xy * e;
    if (R < 0.5) { oF = vec4(c.rgb, 1.0); oN = vec4(0.0); return; }
    int N = int(clamp(R * R * 0.9, 12.0, uLens.w)); float lod = clamp(log2(R * 1.772 / sqrt(float(N))) - 0.4, 0.0, 2.0), a0 = ign(gl_FragCoord.xy) * 6.2831853; bool by = Rn > 1.5, mine = by && c.a < -0.3; int k = (p.x & 1) * 2 + ((p.x ^ p.y) & 1); if (by) a0 = float(k) * 1.5707963; ivec2 m = textureSize(tC, 0) - 1; if (by) for (int i = 0; i < 4; i++) mine = mine || texelFetch(tC, clamp(p + (i & 1) * ivec2(i - 2, 0) + (1 - (i & 1)) * ivec2(0, i - 1), ivec2(0), m), 0).a < -0.3;      // 緊貼著前景的那一格也用補的：抗鋸齒已經把前景的顏色混進去了
    vec4 F = vec4(c.rgb, 1.0) * (mine ? 0.01 : 1.0), S = vec4(0.0);
    for (int i = 0; i < N; i++) {                                              // 旁邊有糊掉的前景（這一張的一格半以上）：一格一格看，不看縮小的，也不和隔壁內插。一根草和它後面的東西一混就變成「有一點糊的深色」，草會變成又粗又不透明的一條。
        // 撒的點每 2×2 格輪四個方向，放大時四個點剛好隔一格，四個方向各佔四分之一，一格亮一格暗的網點會互相抵消
        float r = sqrt((float(i) + (by ? float(k) * 0.25 + 0.125 : 0.5)) / float(N)) * R, a = a0 + float(i) * 2.39996323; vec2 d = vec2(cos(a), sin(a)) * r; vec4 s = by ? texelFetch(tC, clamp(ivec2(gl_FragCoord.xy + d), ivec2(0), m), 0) : textureLod(tC, uv + d * e, lod);
        F += vec4(s.rgb, 1.0) * (mine ? step(-0.3, s.a) : clamp(min(s.a, Rf) - r + 1.0, 0.0, 1.0)); float q = max(-s.a, 0.0); S += vec4(s.rgb, 1.0) * (clamp(q - r + 1.0, 0.0, 1.0) * step(0.3, q) * sq(max(R, 1.0) / max(q, 1.0)));
    }
    oF = vec4(F.rgb / F.a, 1.0); oN = S / max(S.a, float(N));
}
