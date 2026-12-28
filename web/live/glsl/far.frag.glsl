// 每八乘八個像素「遮得多密」：最遠的、第 4 遠、第 13 遠、第 32 遠的像素各在多遠。讀回來給挑選用（LiveCull）：整個躲在後面的小叢不必畫，只從幾個小洞露出來的畫粗一點就好。
// 一個數是一階，每階遠百分之二（算出來的一定不比真的近）；255 是天空、一百八十公尺以外（記不下，當成擋不住），還有會動的人的邊上：他一走開，後面的東西就要在（照他動多快，接下來幾格都還在裡面的，才算擋得住）
#include "frame.glsl"
#include "screen.glsl"
out vec4 oC;
bool body(ivec2 q) { return texelFetch(tNr, clamp(q, ivec2(0), ivec2(uRes.xy) - 1), 0).w > 0.9; }
// 橫的四格。全部先讀好、沒有 if：讀一格問一次的話，顯示卡要等上一格回來才讀下一格，六十四格排成一隊，一格畫面多 0.3 毫秒。on：人物的邊上（當成擋不住）
vec4 far4(ivec2 q, ivec2 e, vec2 w, float on) {
    ivec2 a = min(q, e), b = min(q + ivec2(1, 0), e), c = min(q + ivec2(2, 0), e), d = min(q + ivec2(3, 0), e); vec4 z = vec4(texelFetch(tDepth, a, 0).r, texelFetch(tDepth, b, 0).r, texelFetch(tDepth, c, 0).r, texelFetch(tDepth, d, 0).r), o = vec4(texelFetch(tNr, a, 0).w, texelFetch(tNr, b, 0).w, texelFetch(tNr, c, 0).w, texelFetch(tNr, d, 0).w);
    return max(clamp(ceil(log2(1.001 / (w.x * (z * 2.0 - 1.0) + w.y) + 0.01) * 34.0), 0.0, 255.0), 255.0 * max(step(vec4(1.0), z), on * step(vec4(0.9), o)));
}
vec4 more(vec4 t, vec4 v) { return vec4(dot(step(t.x, v), vec4(1.0)), dot(step(t.y, v), vec4(1.0)), dot(step(t.z, v), vec4(1.0)), dot(step(t.w, v), vec4(1.0))); }      // 四個門檻各有幾格比它遠
void main() {
    ivec2 b = ivec2(gl_FragCoord.xy) * 8, e = ivec2(uRes.xy) - 1, c = min(b + 4, e); vec2 w = vec2(uInvVP[2][3], uInvVP[3][3]); bool in_ = body(c);
    if (in_) {
        vec2 uv = (vec2(c) + 0.5) * uRes.zw; vec4 p = uPrevVP * vec4(worldAt(uv, texelFetch(tDepth, c, 0).r), 1.0); vec2 mv = (texelFetch(tVel, c, 0).rg - (p.xy / p.w * 0.5 + 0.5 - (uv - uJit.xy * 0.5))) * uRes.xy; float r = length(mv) * 8.0 + 12.0;      // 人自己走了幾個像素（扣掉鏡頭的）
        for (int i = 0; i < 8; i++) { float a = float(i) * 0.7853982; in_ = in_ && body(c + ivec2(vec2(cos(a), sin(a)) * r)); }
    }
    float on = in_ ? 0.0 : 1.0;
#define V(x, y) far4(b + ivec2(x, y), e, w, on)
    vec4 a0 = V(0, 0), a1 = V(0, 1), a2 = V(0, 2), a3 = V(0, 3), a4 = V(0, 4), a5 = V(0, 5), a6 = V(0, 6), a7 = V(0, 7), b0 = V(4, 0), b1 = V(4, 1), b2 = V(4, 2), b3 = V(4, 3), b4 = V(4, 4), b5 = V(4, 5), b6 = V(4, 6), b7 = V(4, 7);      // 一個一個取名字，不用陣列：用算出來的位置去寫陣列，編譯器放不進暫存器
#define N(v) more(t, v)
    vec4 lo = vec4(0.0), n = vec4(0.5, 3.5, 12.5, 31.5); for (float s = 128.0; s > 0.5; s *= 0.5) { vec4 t = lo + s, k = N(a0) + N(a1) + N(a2) + N(a3) + N(a4) + N(a5) + N(a6) + N(a7) + N(b0) + N(b1) + N(b2) + N(b3) + N(b4) + N(b5) + N(b6) + N(b7); lo += s * step(n, k); }      // 二分找：至少有這麼多個像素比它遠的那一階
    oC = lo / 255.0;
}
