// 每八乘八個像素「遮得多密」：最遠的、第 4 遠、第 13 遠、第 32 遠的像素各在多遠。讀回來給挑選用（LiveCull）：整個躲在後面的小叢不必畫，只從幾個小洞露出來的畫粗一點就好。
// 一個數是一階，每階遠百分之二（算出來的一定不比真的近）；255 是天空、一百八十公尺以外（記不下，當成擋不住），還有會動的人的邊上：他一走開，後面的東西就要在（照他動多快，接下來幾格都還在裡面的，才算擋得住）
#include "frame.glsl"
#include "screen.glsl"
out vec4 oC;
bool body(ivec2 q) { return texelFetch(tNr, clamp(q, ivec2(0), ivec2(uRes.xy) - 1), 0).w > 0.9; }
void main() {
    ivec2 b = ivec2(gl_FragCoord.xy) * 8, e = ivec2(uRes.xy) - 1, c = min(b + 4, e); vec4 v[16]; vec2 w = vec2(uInvVP[2][3], uInvVP[3][3]); bool in_ = body(c);
    if (in_) {
        vec2 uv = (vec2(c) + 0.5) * uRes.zw; vec4 p = uPrevVP * vec4(worldAt(uv, texelFetch(tDepth, c, 0).r), 1.0); vec2 mv = (texelFetch(tVel, c, 0).rg - (p.xy / p.w * 0.5 + 0.5 - (uv - uJit.xy * 0.5))) * uRes.xy; float r = length(mv) * 8.0 + 12.0;      // 人自己走了幾個像素（扣掉鏡頭的）
        for (int i = 0; i < 8; i++) { float a = float(i) * 0.7853982; in_ = in_ && body(c + ivec2(vec2(cos(a), sin(a)) * r)); }
    }
    for (int i = 0; i < 64; i++) { ivec2 q = min(b + ivec2(i & 7, i >> 3), e); float z = texelFetch(tDepth, q, 0).r; v[i >> 2][i & 3] = z >= 1.0 || (!in_ && texelFetch(tNr, q, 0).w > 0.9) ? 255.0 : clamp(ceil(log2(1.001 / (w.x * (z * 2.0 - 1.0) + w.y) + 0.01) * 34.0), 0.0, 255.0); }
    vec4 lo = vec4(0.0), n = vec4(0.5, 3.5, 12.5, 31.5); for (float s = 128.0; s > 0.5; s *= 0.5) { vec4 t = lo + s, k = vec4(0.0); for (int i = 0; i < 16; i++) k += vec4(dot(step(t.x, v[i]), vec4(1.0)), dot(step(t.y, v[i]), vec4(1.0)), dot(step(t.z, v[i]), vec4(1.0)), dot(step(t.w, v[i]), vec4(1.0))); lo += s * step(n, k); }      // 二分找：至少有這麼多個像素比它遠的那一階
    oC = lo / 255.0;
}
