// 時間累積：每一格挪不到一個像素，和前面的平均起來；鋸齒、影子和光柱的雜點都會消掉
#include "frame.glsl"
#include "screen.glsl"
uniform highp sampler2D tCur, tHist; uniform float uKeep;
out vec4 oC;
vec3 yc(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 cy(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
vec3 tm(vec3 c) { c *= uMisc.z; return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 itm(vec3 c) { return c / max(1e-3, 1.0 - max(c.r, max(c.g, c.b))) / uMisc.z; }
vec3 hist(vec2 uv) {
    vec2 sz = uRes.xy, p = uv * sz - 0.5, f = fract(p), b = floor(p) + 0.5; vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2, o12 = w2 / w12, t0 = (b - 1.0) / sz, t3 = (b + 2.0) / sz, t12 = (b + o12) / sz; vec3 r = vec3(0);
    r += textureLod(tHist, vec2(t12.x, t0.y), 0.0).rgb * w12.x * w0.y; r += textureLod(tHist, vec2(t0.x, t12.y), 0.0).rgb * w0.x * w12.y; r += textureLod(tHist, t12, 0.0).rgb * w12.x * w12.y; r += textureLod(tHist, vec2(t3.x, t12.y), 0.0).rgb * w3.x * w12.y; r += textureLod(tHist, vec2(t12.x, t3.y), 0.0).rgb * w12.x * w3.y;
    return max(r / (w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y), vec3(0));
}
// 相鄰九點裡的一點。寫成九個呼叫、沒有 if：寫成迴圈的話，顯示卡一點一點排隊讀（慢兩成）
float zb = 1.0, ws = 0.0, g = 0.0; ivec2 bp; vec3 m1 = vec3(0), m2 = vec3(0), cur = vec3(0); vec4 own = vec4(0);
void tap(ivec2 px, int x, int y) {
    ivec2 q = clamp(px + ivec2(x, y), ivec2(0), ivec2(uRes.xy) - 1); float z = texelFetch(tDepth, q, 0).r; vec4 t = texelFetch(tCur, q, 0); bool n = z < zb; zb = n ? z : zb; bp = n ? q : bp;
    vec3 c = yc(tm(t.rgb)); float s = t.a > 1.1 ? 1.0 : 0.0; g = max(g, t.a * s); own += vec4(c, 1.0) * s; m1 += c; m2 += c * c; vec2 e = vec2(x, y) - uJit.xy * uRes.xy * 0.5; float w = exp(-2.29 * dot(e, e)); cur += c * w; ws += w;
}
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy); vec2 uv = gl_FragCoord.xy * uRes.zw; bp = px; tap(px, -1, -1); tap(px, 0, -1); tap(px, 1, -1); tap(px, -1, 0); tap(px, 0, 0); tap(px, 1, 0); tap(px, -1, 1); tap(px, 0, 1); tap(px, 1, 1);
    cur /= ws; m1 /= 9.0; vec3 sd = sqrt(max(vec3(0), m2 / 9.0 - m1 * m1)); vec2 mv;
    if (zb >= 1.0) { vec3 d = worldAt(uv, 1.0) - uCam.xyz; vec4 q = uPrevVP * vec4(uEye.xyz + d, 1.0); mv = q.xy / q.w * 0.5 + 0.5 - uv; } else mv = texelFetch(tVel, bp, 0).rg;
    // 會動的亮面（a > 1.1，light.frag、clear.frag 寫的）：相鄰九點各取了不同方向的倒影，合起來才是完整的一份，所以把九點裡是亮面的平均（mirror.glsl）。g：差得夠多才平均。
    // 前一格也改用不會變銳利的取樣去讀：東西在動，每一格都要重新取樣，用 hist() 會把小小的差別一格一格磨得更利
    g = texelFetch(tCur, px, 0).a > 1.1 ? sat((g - 1.25) / 0.75) : 0.0; if (g > 0.0) cur = mix(cur, own.rgb / own.w, g); vec2 pv = uv + mv; vec3 h = yc(tm(g > 0.0 ? mix(hist(pv), textureLod(tHist, pv, 0.0).rgb, g) : hist(pv))); float k = uKeep; if (any(lessThan(pv, vec2(0))) || any(greaterThan(pv, vec2(1)))) k = 0.0;
    vec3 lo = m1 - sd * 1.25, hi = m1 + sd * 1.25, ce = 0.5 * (lo + hi), ex = 0.5 * (hi - lo) + 1e-4, u = (h - ce) / ex; float mx = max(abs(u.x), max(abs(u.y), abs(u.z))); if (mx > 1.0) h = ce + (h - ce) / mx;
    oC = vec4(itm(clamp(cy(mix(cur, h, k)), vec3(0), vec3(0.999))), 1.0);
}
