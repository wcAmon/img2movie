// 環境遮蔽（半解析度）：四周的深度擋住多少天空。烘好的光照不到的小縫靠它。FINE：小場景的光切得夠細，擋住多少已經在光裡了，只剩六公分以內的小縫和會動的東西（第 3 類）要靠它
#include "frame.glsl"
#include "screen.glsl"
out float oAO;
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy) * 2; float z = texelFetch(tDepth, px, 0).r; if (z >= 1.0) { oAO = 1.0; return; }
    vec2 uv = (vec2(px) + 0.5) * uRes.zw; vec3 P = worldAt(uv, z), N = octDec(texelFetch(tNr, px, 0).xy * 2.0 - 1.0); float d = distance(P, uCam.xyz), R = min(0.5, d * 0.25), pr = clamp(R * uMisc.w / d, 3.0, 90.0), a = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)) * 6.2831853, occ = 0.0;
    const int NS = 8;
    for (int i = 0; i < NS; i++) { float r = (float(i) + 0.5) / float(NS), t = a + float(i) * 2.39996; vec2 q = uv + vec2(cos(t), sin(t)) * r * pr * uRes.zw; ivec2 iq = ivec2(q * uRes.xy), ip = clamp(iq, ivec2(0), ivec2(uRes.xy) - 1); vec3 e = worldAt(q, texelFetch(tDepth, ip, 0).r) - P; float l2 = dot(e, e), Q = R, on = iq == ip ? 1.0 : 0.0;      // on：超出畫面的不算。乘 0，不跳過：八點可以一起讀
#ifdef FINE
        if (int(texelFetch(tNr, ip, 0).w * 3.0 + 0.5) != 3) Q = min(R, 0.06);
#endif
        occ += max(0.0, dot(e, N) - 0.01 * d * 0.2) / (l2 + 0.0004) * sat(1.0 - l2 / (Q * Q)) * Q * 0.5 * on; }
    oAO = sat(1.0 - occ * 2.0 / float(NS));
}
