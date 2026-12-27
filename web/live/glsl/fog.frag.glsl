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
float nx(vec3 p) { return (textureLod(tN, p * 0.125, 0.0).r * 2.0 - 1.0) * NV; }      // 霧的濃淡：和電影版同一張噪聲、同樣兩層
float phase(float c, float g) { return (1.0 - g * g) / (4.0 * PI * pow(max(1e-4, 1.0 + g * g - 2.0 * g * c), 1.5)); }
void main() {
    ivec2 px = min(ivec2(gl_FragCoord.xy) * int(FOG_DIV) + fogOff(), ivec2(uRes.xy) - 1); float z = texelFetch(tDepth, px, 0).r; vec2 uv = (vec2(px) + 0.5) * uRes.zw; vec3 P = worldAt(uv, z), o = uCam.xyz, d = P - o; float L = min(length(d), uFogB.w); d = normalize(d);
    float r = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)); vec3 sum = vec3(0); float ph = 0.8 * phase(dot(d, uSun.xyz), uFogA.w) + 0.2 / (4.0 * PI); const int N = FOG_N;
    for (int i = 0; i < N; i++) {
        float u = (float(i) + r) / float(N), t = L * u * u; vec3 p = o + d * t; float dens = uFogA.x * exp(-(p.y - uFogA.y) / uFogA.z); if (uFogC.y > 0.0) dens *= max(0.0, 1.0 + uFogC.y * 1.6 * (nx(p * uFogC.z + vec3(uFogC.w * 0.05, 0.0, uFogC.w * 0.03)) + 0.5 * nx(p * uFogC.z * 2.7 - vec3(uFogC.w * 0.08, 0.0, 0.0))));
        sum += (uSunE.rgb * (ph * sunVis1(p, vogel(i, N, r * 6.2831853 * 7.0)) * castVis1(p)) + uSkyAvg.rgb * (lopen(p, r) * uFogC.x)) * (dens * exp(-fogOD(o, d, t)) * (2.0 * L * u / float(N)));
    }
#ifdef LAMPS
    for (int k = 0; k < int(uLampN.x); k++) {                                // 燈旁邊的霧會亮起來。離燈越近越亮，所以取樣點照「從燈看過去的角度」平均分（每一段貢獻差不多）
        vec3 e = uLamp[k].at.xyz - o; float tc = dot(e, d), h = max(sqrt(max(0.0, dot(e, e) - tc * tc)), uLamp[k].at.w), a0 = atan(-tc / h), a1 = atan((L - tc) / h), pm = max(uLamp[k].power.r, max(uLamp[k].power.g, uLamp[k].power.b)); if (pm * (a1 - a0) / h * uFogA.x < 1e-4) continue; vec3 c = vec3(0.0);
        for (int i = 0; i < 5; i++) { float an = mix(a0, a1, (float(i) + fract(r + float(k) * 0.618)) / 5.0), t = clamp(tc + h * tan(an), 0.0, L), dl; vec3 p = o + d * t, Ld, E = lampE(k, p, Ld, dl); if (E.r + E.g + E.b < 1e-6) continue; float ta = tan(an); c += min(E, vec3(60.0)) * (h * (1.0 + ta * ta)) * (0.8 * phase(dot(d, Ld), uFogA.w) + 0.2 / (4.0 * PI)) * uFogA.x * exp(-(p.y - uFogA.y) / uFogA.z) * exp(-fogOD(o, d, t)) * (lampVis(k, p, Ld, dl, 0.5)); }
        sum += c * ((a1 - a0) / 5.0);
    }
#endif
    oF = vec4(sum * uFogB.rgb / max(1e-7, fogA(fogOD(o, d, L))), L);
}
