// 霧裡散射進來的光（一格代表四乘四個像素）：沿視線走十幾步，每一步問太陽照不照得到，樹縫裡就會有光柱
#include "frame.glsl"
#include "screen.glsl"
#include "shadow.glsl"
uniform highp sampler3D tN;
out vec4 oF;
float fogOD(vec3 o, vec3 d, float t) { float H = uFogA.z, k = d.y / H, b = uFogA.x * exp(-(o.y - uFogA.y) / H); return abs(k * t) < 1e-3 ? b * t : b * (1.0 - exp(-k * t)) / k; }
float phase(float c, float g) { return (1.0 - g * g) / (4.0 * PI * pow(max(1e-4, 1.0 + g * g - 2.0 * g * c), 1.5)); }
void main() {
    ivec2 px = min(ivec2(gl_FragCoord.xy * FOG_DIV), ivec2(uRes.xy) - 1); float z = texelFetch(tDepth, px, 0).r; vec2 uv = (vec2(px) + 0.5) * uRes.zw; vec3 P = worldAt(uv, z), o = uCam.xyz, d = P - o; float L = min(length(d), z >= 1.0 ? uFogB.w : uFogB.w); d = normalize(d);
    float r = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)); vec3 sum = vec3(0); float ph = 0.8 * phase(dot(d, uSun.xyz), uFogA.w) + 0.2 / (4.0 * PI); const int N = FOG_N; float pt = 0.0;
    for (int i = 0; i < N; i++) {
        float u1 = (float(i) + 1.0) / float(N), t1 = L * u1 * u1, u = (float(i) + r) / float(N), t = L * u * u; vec3 p = o + d * t; float dens = uFogA.x * exp(-(p.y - uFogA.y) / uFogA.z); if (uFogC.y > 0.0) dens *= max(0.0, 1.0 + uFogC.y * 1.6 * ((textureLod(tN, (p * uFogC.z + vec3(uFogC.w * 0.05, 0.0, uFogC.w * 0.03)) * 0.125, 0.0).r * 2.0 - 1.0) * NV));
        sum += (uSunE.rgb * (ph * sunVis1(p)) + uSkyAvg.rgb * 0.30 * uFogC.x) * (dens * exp(-fogOD(o, d, t)) * (t1 - pt)); pt = t1;
    }
    oF = vec4(sum * uFogB.rgb, L);
}
