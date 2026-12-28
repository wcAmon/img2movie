#include "frame.glsl"
#include "gbuf.glsl"
#include "material.glsl"
#include "volume.glsl"
#include "item.glsl"
#include "leaf.glsl"
uniform mediump sampler3D tLeafy;                                             // 全場景的葉子一起算的遮蔽：比周圍一公尺半暗多少，已經算過的份扣掉了（C++ 的 leafField）
flat in highp uvec2 vR; in mediump ON vU;
void main() {
    vec4 q4 = uInvVP * vec4(vec3(gl_FragCoord.xy * uRes.zw, gl_FragCoord.z) * 2.0 - 1.0, 1.0); vec3 vE = q4.xyz / q4.w;
    // 查出這一點是哪一筆的哪裡。C.a：光點的值要乘多少；負的＝這片葉子自己的亮度（正面；背面乘 M.y / -64，顏色都向光點借）。M：材質；0 葉子和草、2 木頭的莖、3 葉子材質的莖。U：葉子上的位置、這一片的亂數、枯黃幾成
    int ri, it; uint base; openRef(vR, ri, it, base); loadItem(it); uvec4 r = recAt(ri); vec3 N; vec4 C, U; ivec2 M; float mine = float(iSeed & 255u) / 255.0;
#ifdef LEAF
    int si = styleOf(base, r); vec4 st = style(si, 0), s2 = style(si, 1); vec3 X, Y, Z; quatAxes(r.z, X, Y, Z); float open = float(r.w >> 25 & 31u);
#if defined(LEAF2) || defined(LEAF1)
    vec2 q = vec2(vU.x * WIDE[int(st.x)], vU.y); float side = vU.x;
#else
    vec2 q = vU.xy; float side = vU.z;
#endif
    N = dirWorld(Z - X * (side * st.w * 0.8) + Y * (curlOf(r) * q.y)); C = vec4(iTint * toLin(vec3(float(r.w & 31u) / 31.0)), s2.y > 0.5 ? -exp2((open - 1.0) / 3.0 - 9.0) : open / 15.5 * iCal); M = ivec2(int(st.y), s2.y > 0.5 ? -int(s2.w * 64.0) : 0);
    U = vec4(s2.x > 0.5 ? vec2(0, 1) : q, float(r.y >> 24) / 255.0, float(r.w >> 5 & 7u) / 7.0); if (s2.z > 0.5) U.z = fract(U.z + mine);      // 草穗：黃不黃看是哪一叢
#elif defined(STEM)
    N = dirWorld(cellOf(recAt(ri + 1)) - cellOf(r)); C = vec4(toLin(vec3(float(r.z & 255u), float(r.z >> 8 & 255u), float(r.z >> 16 & 255u)) / 255.0) * iTint, iCal); M = ivec2(int(base) + int(r.w & 255u), 2 + int(r.w >> 16 & 1u));
    U = vec4(vU, float(r.w >> 8 & 255u) / 255.0, fract(float(r.w >> 24) / 255.0 + ((r.z >> 24 & 1u) != 0u ? mine : 0.0)), float(r.z >> 25) / 127.0);
#elif defined(BLADE)
    vec3 o; float e, bd, L = vU.y * 4.0; bladeOf(r, o, e, bd); e += bd * 0.55 * (0.4 * L + L * (L - 1.0) / 8.0); vec3 S = vec3(-o.z, 0.0, o.x); N = dirWorld(cross(S, vec3(0, cos(e), 0) + o * sin(e)) + S * (vU.x * 0.5));      // 到這個高度彎了多少：頂點程式一節一節加起來的公式
    C = vec4(iTint * toLin(vec3(float(r.w >> 16 & 255u) / 255.0)), iCal * (0.75 + 0.35 * sat((vE.y - iB.w) * 3.3))); M = ivec2(int(base), 0); U = vec4(vU, fract(float(r.y >> 24) / 255.0 + mine), 0.0);
#else
    N = normalize(octDec(vec2(ivec2(int(r.z << 16) >> 16, int(r.z) >> 16)) / 32767.0) + vec3(0, 0.6, 0)); C = vec4(mix(toLin(vec3(float(r.y >> 24) / 255.0)), toLin(vec3(float(r.w & 255u), float(r.w >> 8 & 255u), float(r.w >> 16 & 255u)) / 255.0), vU), iCal); M = ivec2(int(base) + int(r.w >> 24), 0); U = vec4(0.0);
#endif
#if defined(LEAF) || defined(STEM)
    if (C.a > 0.0) { float k = textureLod(tLeafy, (vE - uVol[7].xyz) * uVol[8].xyz, 0.0).r; C.a *= k * k; }
#endif
    Mat m = matOf(M.x); int kind = int(m.k.x); vec3 V = normalize(uCam.xyz - vE); float dist = distance(uCam.xyz, vE), rn = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0));
    Surf s; s.P = vE; s.front = gl_FrontFacing; s.kind = uint(kind); s.trans = vec3(0); s.sheen = 0.0; s.uv = U.xy; s.F0 = vec3(0.04) * m.b.y; s.rough = m.base.a; vec3 n = N;
    if (M.y >= 2) {                                                        // 莖：一條面向鏡頭的帶子，法線照圓柱彎
        vec3 T = n, S = normalize(cross(T, V)); float x = clamp(U.x, -1.0, 1.0); s.N = normalize(S * x + cross(S, T) * sqrt(1.0 - x * x)); s.front = true;
        if (M.y == 2) { vec4 k = nz(vE * vec3(40.0, 12.0, 40.0), 1.0); vec3 c = mix(m.base.rgb, m.base2.rgb, 0.35 + 0.3 * k.x) * C.rgb; c = mix(c, m.c3.rgb, smoothstep(0.1, 0.6, U.y + k.x * 0.3 + s.N.y * 0.2 - 0.1) * 0.7); put(c, s.N, leafR(0.9, vec3(0.03)), 0.0, 1, amb2(c * lirr(lvol(vE, rn), s.N) * (C.a * float(r.z >> 24) / 128.0), vec3(0.0)), motion(vE)); return; }
        s.uv = vec2(0.5, U.y);
    } else s.N = s.front ? n : -n;
    s.Ng = s.N; float fp = dist * uMisc.x / max(0.15, abs(dot(s.N, V))), tr = m.a.w, x = tr; vec4 ax = vec4(0.0, U.z, U.w, 0.0);
    if (kind == int(K_LEAF)) mLeaf(s, m, vE, vec4(C.rgb, 0.0), ax, 0u, fp, mat3(1.0));
    else if (kind == int(K_GRASS)) {
        float t = s.uv.y, r = U.z; vec3 c = mix(m.base2.rgb, m.base.rgb, smoothstep(0.0, 0.7, t)); c = mix(c, m.c3.rgb, smoothstep(0.72, 1.0, r) * 0.75 + 0.25 * smoothstep(0.7, 1.0, t));
        s.diff = c * C.rgb * (0.8 + 0.4 * r) * (1.0 - 0.4 * tr); s.trans = c * C.rgb * vec3(1.25, 1.2, 0.5) * tr; s.rough = 0.5; s.F0 = vec3(0.035);
    } else if (kind == int(K_MOSS)) { s.diff = mix(m.base.rgb, m.base2.rgb, 0.5) * C.rgb; s.rough = 1.0; x = 0.0; }
    else { s.diff = m.base.rgb * C.rgb; s.trans = s.diff * tr; s.diff *= 1.0 - 0.4 * tr; }
    if (M.y == 3) { s.trans = vec3(0.0); x = 1.2 * tr * tr * pow(luma(s.diff) / (1.0 - 0.4 * tr), 1.18); }      // 草莖是圓的：陽光要穿過兩層壁才到這一面，染色染兩次，剩下的不多（但逆光時看得出來）
    Lv l = lvol(vE, rn); float ao = C.a; vec3 e0, e1; if (ao < 0.0) { float k = float(-M.y) / 64.0, f = s.front ? 1.0 : k, b = s.front ? k : 1.0; e0 = lirr(l, s.N); e1 = lirr(l, -s.N); f *= -ao / max(1e-3, luma(e0)); e1 *= -ao * b / max(1e-3, luma(e1)); e0 *= f; ao = min(f, 2.0); } else { e0 = lirr(l, s.N) * ao; e1 = lirr(l, -s.N) * ao; }
    vec3 amb = amb2(s.diff * e0 + s.trans * e1, envSpec(s.F0, s.rough, max(0.02, dot(s.N, V))) * lrad(l, reflect(-V, s.N)) * ao * 0.5);      // 反光打五折：反射出去的光有一半被旁邊的葉子擋住（和影片的反光層量出來的）
#if DBG == 3
    amb = s.front ? vec3(1, 0, 0) : vec3(0, 1, 0); s.diff = vec3(0); x = 0.0;
#endif
    put(s.diff, s.N, kind == int(K_MOSS) ? s.rough : leafR(s.rough, s.F0), x, kind == int(K_MOSS) ? 0 : 1, amb, motion(vE));
}
