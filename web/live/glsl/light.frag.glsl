#include "frame.glsl"
#include "screen.glsl"
#define CAST
#include "shadow.glsl"
uniform highp sampler2D tAO, tFog, tSky;
#ifndef DBG
#define DBG 0
#endif
out vec4 oC;
vec3 skyL(vec3 d) { return textureLod(tSky, vec2(atan(d.x, -d.z) / (2.0 * PI) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / PI), 0.0).rgb; }
float ggxD(float nh, float a) { float a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
float smithV(float nl, float nv, float a) { float a2 = a * a; return 0.5 / max(1e-6, nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2)); }
float fogOD(vec3 o, vec3 d, float t) { float H = uFogA.z, k = d.y / H, b = uFogA.x * exp(-(o.y - uFogA.y) / H); return abs(k * t) < 1e-3 ? b * t : b * (1.0 - exp(-k * t)) / k; }
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy); float z = texelFetch(tDepth, px, 0).r; vec2 uv = gl_FragCoord.xy * uRes.zw; vec3 P = worldAt(uv, z), o = uCam.xyz, V = normalize(o - P); float dist = distance(P, o); vec3 c;
    if (z >= 1.0) { c = skyL(-V); float m = max(c.r, max(c.g, c.b)), k = 8.0 / uMisc.z; if (m > k) c *= k / m; dist = uFogB.w; }
    else {
        vec4 a = texelFetch(tA, px, 0), n = texelFetch(tNr, px, 0); vec3 diff = a.rgb * a.rgb, N = octDec(n.xy * 2.0 - 1.0), L = uSun.xyz; int cls = int(n.w * 3.0 + 0.5); if (cls == 3) c = texelFetch(tE, px, 0).rgb; else { float rough = n.z, nl = dot(N, L), nv = max(1e-3, dot(N, V)), rnd = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0));
        vec3 tr = vec3(0); if (cls == 1) { vec3 col = diff / max(0.05, 1.0 - a.a * 0.45); tr = pow(col, vec3(0.82)) * vec3(1.10, 1.08, 0.45) * a.a; }
        vec3 D = nl > 0.0 ? diff * (nl / PI) : tr * (-nl / PI), S = vec3(0); float vis = max(max(D.r, D.g), D.b) > 1e-5 ? sunVis(P, nl > 0.0 ? N : -N, rnd, 8, 14) : 0.0;
        if (nl > 0.0) { vec3 H = normalize(L + V); float nh = sat(dot(N, H)), lh = sat(dot(L, H)), al = max(0.03, rough * rough), f0 = cls == 1 ? 0.035 : a.a / 8.0; S = vec3((f0 + (1.0 - f0) * pow(1.0 - lh, 5.0)) * min(ggxD(nh, al) * smithV(nl, nv, al), 60.0) * nl); }
        if (vis > 0.0) vis *= castVis(P, nl > 0.0 ? N : -N, rnd, 5, 7); float ao = cls == 1 ? 1.0 : texture(tAO, uv).r; /* 植物：葉子之間的遮蔽已經算在光裡 */ c = uSunE.rgb * (DBG == 4 ? D : DBG == 5 ? S : D + S) * vis + texelFetch(tE, px, 0).rgb * ao; }
    }
#if DBG
    if (z >= 1.0) { oC = vec4(DBG == 1 ? vec3(0.012) : DBG == 4 ? vec3(0) : c, 1.0); return; }
    if (int(texelFetch(tNr, px, 0).w * 3.0 + 0.5) == 3) { oC = vec4(DBG == 2 ? octDec(texelFetch(tNr, px, 0).xy * 2.0 - 1.0) * 0.5 + 0.5 : c, 1.0); return; }
    { vec4 a = texelFetch(tA, px, 0); vec3 A = a.rgb * a.rgb; if (int(texelFetch(tNr, px, 0).w * 3.0 + 0.5) == 1) { vec3 col = A / max(0.05, 1.0 - a.a * 0.45); A += pow(col, vec3(0.82)) * vec3(1.10, 1.08, 0.45) * a.a; } A = max(A, vec3(0.012)); oC = vec4(DBG == 1 ? A : DBG == 4 ? c / A * 0.18 : DBG == 2 ? octDec(texelFetch(tNr, px, 0).xy * 2.0 - 1.0) * 0.5 + 0.5 : c, 1.0); return; }
#endif
    c *= exp(-fogOD(o, -V, min(dist, uFogB.w))); c += texture(tFog, uv).rgb;
    oC = vec4(max(c, vec3(0.0)), 1.0);
}
