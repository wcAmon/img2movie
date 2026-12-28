// 霧裡散射進來的光（一格代表四乘四個像素）：沿視線走十幾步，每一步問太陽照不照得到，樹縫裡就會有光柱，人和馬後面的霧會暗下來
#include "frame.glsl"
#include "screen.glsl"
#define CAST
#define ONCE
#include "shadow.glsl"
uniform highp sampler3D tN;
#include "fogod.glsl"
#include "volume.glsl"
#ifdef LAMPS
#include "lamps.glsl"
#endif
out vec4 oF;
float phase(float c, float g) { return (1.0 - g * g) / (4.0 * PI * pow(max(1e-4, 1.0 + g * g - 2.0 * g * c), 1.5)); }
// 一步要讀八格，其中兩格要等前面讀到的才知道讀哪裡（影子的邊多柔、光點離地面多高）。一步一步走，顯示卡每一步都要停下來等兩次；所以四步一起：
// look 讀不必等的，然後 more 讀要等的，最後才 add 起來。讀的地方和加的次序都和一步一步走一樣
struct Go { vec3 p, q; vec2 s; float t, w, n0, n1, d0, d1, c, h; bool in1, in2; };
Go look(float i, vec3 o, vec3 d, float L, float r) {
    Go g; float u = (i + r) / float(FOG_N); g.t = L * u * u; g.w = 2.0 * L * u / float(FOG_N); vec3 p = g.p = o + d * g.t; g.s = vogel(int(i), FOG_N, r * 6.2831853 * 7.0);
    g.n0 = textureLod(tN, (p * uFogC.z + vec3(uFogC.w * 0.05, 0.0, uFogC.w * 0.03)) * 0.125, 0.0).r; g.n1 = textureLod(tN, (p * uFogC.z * 2.7 - vec3(uFogC.w * 0.08, 0.0, 0.0)) * 0.125, 0.0).r;      // 霧的濃淡：和電影版同一張噪聲、同樣兩層
    vec3 q = g.q = (uSunVP * vec4(p, 1.0)).xyz; g.in1 = all(greaterThanEqual(q.xy, vec2(0.002))) && all(lessThanEqual(q.xy, vec2(0.998))); g.d0 = textureLod(tShadowD, shUV(q.xy), 0.0).r; g.d1 = textureLod(tShadowD, shUV(q.xy + g.s.yx * (uSun.w / (uShadow.x * uShadow.y) * 8.0)), 0.0).r;
    q = (uCastVP * vec4(p, 1.0)).xyz; g.in2 = uCast.y > 0.0 && all(greaterThanEqual(q.xy, vec2(0.0))) && all(lessThanEqual(q.xy, vec2(1.0))); g.c = textureLod(tCastS, vec3(q.xy, min(q.z, 1.0) - 0.0005), 0.0);
    g.h = landAt(p, r); return g;
}
vec2 more(Go g, float r) {
    float dz = (g.q.z - min(g.d0, g.d1)) * uShadow.z;
    return vec2(textureLod(tShadow, vec3(shUV(g.q.xy + g.s * (uSun.w / (uShadow.x * uShadow.y) * (dz < 0.05 ? 8.0 : dz))), g.q.z - 0.0005), 0.0), textureLod(tVS, latAt(g.p, r, g.h), 0.0).r);
}
void add(inout vec3 sum, Go g, vec2 m, vec3 o, vec3 d, float ph) {
    float n0 = (g.n0 * 2.0 - 1.0) * NV, n1 = (g.n1 * 2.0 - 1.0) * NV, dens = uFogA.x * exp(-(g.p.y - uFogA.y) / uFogA.z) * max(0.0, 1.0 + uFogC.y * 1.6 * (n0 + 0.5 * n1));
    sum += (uSunE.rgb * (ph * (g.in1 ? m.x : 1.0) * (g.in2 ? g.c : 1.0)) + uSkyAvg.rgb * (m.y * uFogC.x)) * (dens * exp(-fogOD(o, d, g.t)) * g.w);
}
void main() {
    ivec2 px = min(ivec2(gl_FragCoord.xy) * int(FOG_DIV) + fogOff(), ivec2(uRes.xy) - 1); float z = texelFetch(tDepth, px, 0).r; vec2 uv = (vec2(px) + 0.5) * uRes.zw; vec3 P = worldAt(uv, z), o = uCam.xyz, d = P - o; float L = min(length(d), uFogB.w); d = normalize(d);
    float r = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)); vec3 sum = vec3(0); float ph = 0.8 * phase(dot(d, uSun.xyz), uFogA.w) + 0.2 / (4.0 * PI); int i = 0;
    for (; i + 3 < FOG_N; i += 4) {
        float k = float(i); Go a = look(k, o, d, L, r), b = look(k + 1.0, o, d, L, r), c = look(k + 2.0, o, d, L, r), e = look(k + 3.0, o, d, L, r); vec2 ma = more(a, r), mb = more(b, r), mc = more(c, r), me = more(e, r);
        add(sum, a, ma, o, d, ph); add(sum, b, mb, o, d, ph); add(sum, c, mc, o, d, ph); add(sum, e, me, o, d, ph);
    }
    for (; i < FOG_N; i++) { Go a = look(float(i), o, d, L, r); add(sum, a, more(a, r), o, d, ph); }
#ifdef LAMPS
    for (int k = 0; k < int(uLampN.x); k++) {                                // 燈旁邊的霧會亮起來。離燈越近越亮，所以取樣點照「從燈看過去的角度」平均分（每一段貢獻差不多）
        vec3 e = uLamp[k].at.xyz - o; float tc = dot(e, d), h = max(sqrt(max(0.0, dot(e, e) - tc * tc)), uLamp[k].at.w), a0 = atan(-tc / h), a1 = atan((L - tc) / h), pm = max(uLamp[k].power.r, max(uLamp[k].power.g, uLamp[k].power.b)); if (pm * (a1 - a0) / h * uFogA.x < 1e-4) continue; vec3 c = vec3(0.0);
        for (int i = 0; i < 5; i++) { float an = mix(a0, a1, (float(i) + fract(r + float(k) * 0.618)) / 5.0), t = clamp(tc + h * tan(an), 0.0, L), dl; vec3 p = o + d * t, Ld, E = lampE(k, p, Ld, dl); if (E.r + E.g + E.b < 1e-6) continue; float ta = tan(an); c += min(E, vec3(60.0)) * (h * (1.0 + ta * ta)) * (0.8 * phase(dot(d, Ld), uFogA.w) + 0.2 / (4.0 * PI)) * uFogA.x * exp(-(p.y - uFogA.y) / uFogA.z) * exp(-fogOD(o, d, t)) * lampVis1(k, p); }
        sum += c * ((a1 - a0) / 5.0);
    }
#endif
    oF = vec4(sum * uFogB.rgb / max(1e-7, fogA(fogOD(o, d, L))), L);
}
