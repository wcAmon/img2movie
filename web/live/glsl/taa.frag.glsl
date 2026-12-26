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
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy); vec2 uv = gl_FragCoord.xy * uRes.zw; float zb = 1.0; ivec2 bp = px; vec3 m1 = vec3(0), m2 = vec3(0), cur = vec3(0); float ws = 0.0;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { ivec2 q = clamp(px + ivec2(x, y), ivec2(0), ivec2(uRes.xy) - 1); float z = texelFetch(tDepth, q, 0).r; if (z < zb) { zb = z; bp = q; } vec3 c = yc(tm(texelFetch(tCur, q, 0).rgb)); m1 += c; m2 += c * c; vec2 e = vec2(x, y) - uJit.xy * uRes.xy * 0.5; float w = exp(-2.29 * dot(e, e)); cur += c * w; ws += w; }
    cur /= ws; m1 /= 9.0; vec3 sd = sqrt(max(vec3(0), m2 / 9.0 - m1 * m1)); vec2 mv;
    if (zb >= 1.0) { vec3 d = worldAt(uv, 1.0) - uCam.xyz; vec4 q = uPrevVP * vec4(uEye.xyz + d, 1.0); mv = q.xy / q.w * 0.5 + 0.5 - uv; } else mv = texelFetch(tVel, bp, 0).rg;
    vec2 pv = uv + mv; vec3 h = yc(tm(hist(pv))); float k = uKeep; if (any(lessThan(pv, vec2(0))) || any(greaterThan(pv, vec2(1)))) k = 0.0;
    vec3 lo = m1 - sd * 1.25, hi = m1 + sd * 1.25, ce = 0.5 * (lo + hi), ex = 0.5 * (hi - lo) + 1e-4, u = (h - ce) / ex; float mx = max(abs(u.x), max(abs(u.y), abs(u.z))); if (mx > 1.0) h = ce + (h - ce) / mx;
    oC = vec4(itm(clamp(cy(mix(cur, h, k)), vec3(0), vec3(0.999))), 1.0);
}
