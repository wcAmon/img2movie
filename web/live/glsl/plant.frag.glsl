#include "frame.glsl"
#include "gbuf.glsl"
#include "material.glsl"
#include "volume.glsl"
in mediump vec3 vN; in mediump vec4 vC, vU; flat in mediump ivec2 vM;                             // vC.a：光點的值要乘多少；負的＝這片葉子自己的亮度（正面；背面乘 -vM.y / 64，顏色都向光點借）。vM：材質；0 葉子和草、2 木頭的莖、3 葉子材質的莖
void main() {
    vec4 q4 = uInvVP * vec4(vec3(gl_FragCoord.xy * uRes.zw, gl_FragCoord.z) * 2.0 - 1.0, 1.0); vec3 vE = q4.xyz / q4.w;
    Mat m = uMats[vM.x]; int kind = int(m.k.x); vec3 V = normalize(uCam.xyz - vE); float dist = distance(uCam.xyz, vE), rn = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0));
    Surf s; s.P = vE; s.front = gl_FrontFacing; s.kind = uint(kind); s.trans = vec3(0); s.sheen = 0.0; s.uv = vU.xy; s.F0 = vec3(0.04) * m.b.y; s.rough = m.base.a; vec3 n = normalize(vN);
    if (vM.y >= 2) {                                                        // 莖：一條面向鏡頭的帶子，法線照圓柱彎
        vec3 T = n, S = normalize(cross(T, V)); float x = clamp(vU.x, -1.0, 1.0); s.N = normalize(S * x + cross(S, T) * sqrt(1.0 - x * x)); s.front = true;
        if (vM.y == 2) { vec4 k = nz(vE * vec3(40.0, 12.0, 40.0), 1.0); vec3 c = mix(m.base.rgb, m.base2.rgb, 0.35 + 0.3 * k.x) * vC.rgb; c = mix(c, m.c3.rgb, smoothstep(0.1, 0.6, vU.y + k.x * 0.3 + s.N.y * 0.2 - 0.1) * 0.7); put(c, s.N, 0.9, 0.2, 0, amb2(c * lirr(lvol(vE, rn), s.N) * vC.a, vec3(0.0)), motion(vE)); return; }
        s.uv = vec2(0.5, vU.y);
    } else s.N = s.front ? n : -n;
    s.Ng = s.N; float fp = dist * uMisc.x / max(0.15, abs(dot(s.N, V))), tr = m.a.w, x = tr; vec4 ax = vec4(0.0, vU.z, vU.w, 0.0);
    if (kind == int(K_LEAF)) mLeaf(s, m, vE, vec4(vC.rgb, 0.0), ax, 0u, fp, mat3(1.0));
    else if (kind == int(K_GRASS)) {
        float t = s.uv.y, r = vU.z; vec3 c = mix(m.base2.rgb, m.base.rgb, smoothstep(0.0, 0.7, t)); c = mix(c, m.c3.rgb, smoothstep(0.72, 1.0, r) * 0.75 + 0.25 * smoothstep(0.7, 1.0, t));
        s.diff = c * vC.rgb * (0.8 + 0.4 * r) * (1.0 - 0.4 * tr); s.trans = c * vC.rgb * vec3(1.25, 1.2, 0.5) * tr; s.rough = 0.5;
    } else if (kind == int(K_MOSS)) { s.diff = mix(m.base.rgb, m.base2.rgb, 0.5) * vC.rgb; s.rough = 1.0; x = 0.0; }
    else { s.diff = m.base.rgb * vC.rgb; s.trans = s.diff * tr; s.diff *= 1.0 - 0.4 * tr; }
    if (vM.y == 3) { s.trans = vec3(0.0); x = 1.2 * tr * tr * pow(luma(s.diff) / (1.0 - 0.4 * tr), 1.18); }      // 草莖是圓的：陽光要穿過兩層壁才到這一面，染色染兩次，剩下的不多（但逆光時看得出來）
    Lv l = lvol(vE, rn); float ao = vC.a; vec3 e0, e1; if (ao < 0.0) { float k = float(-vM.y) / 64.0, f = s.front ? 1.0 : k, b = s.front ? k : 1.0; e0 = lirr(l, s.N); e1 = lirr(l, -s.N); f *= -ao / max(1e-3, luma(e0)); e1 *= -ao * b / max(1e-3, luma(e1)); e0 *= f; ao = min(f, 2.0); } else { e0 = lirr(l, s.N) * ao; e1 = lirr(l, -s.N) * ao; }
    vec3 amb = amb2(s.diff * e0 + s.trans * e1, envSpec(s.F0, s.rough, max(0.02, dot(s.N, V))) * lrad(l, reflect(-V, s.N)) * ao * 0.5);      // 反光打五折：反射出去的光有一半被旁邊的葉子擋住（和影片的反光層量出來的）
#if DBG == 3
    amb = s.front ? vec3(1, 0, 0) : vec3(0, 1, 0); s.diff = vec3(0); x = 0.0;
#endif
    put(s.diff, s.N, s.rough, x, kind == int(K_MOSS) ? 0 : 1, amb, motion(vE));
}
