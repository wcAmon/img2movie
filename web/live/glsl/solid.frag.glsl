#include "frame.glsl"
#include "gbuf.glsl"
#include "material.glsl"
#include "volume.glsl"
in vec3 vO; in mediump vec3 vN, vX; in mediump vec4 vC, vL; flat in ivec2 vM; uniform highp sampler2D tItem;
void main() {
    vec4 q4 = uInvVP * vec4(vec3(gl_FragCoord.xy * uRes.zw, gl_FragCoord.z) * 2.0 - 1.0, 1.0); vec3 vW = q4.xyz / q4.w; ivec2 ip = ivec2((vM.y & 511) << 2, vM.y >> 9); vec3 r0 = texelFetch(tItem, ip, 0).xyz, r1 = texelFetch(tItem, ip + ivec2(1, 0), 0).xyz, r2 = texelFetch(tItem, ip + ivec2(2, 0), 0).xyz, ca = vec3(r0.x, r1.x, r2.x), cb = vec3(r0.y, r1.y, r2.y), cc = vec3(r0.z, r1.z, r2.z); uint vS = floatBitsToUint(texelFetch(tItem, ip + ivec2(3, 0), 0).y);
    Mat m = uMats[vM.x]; vec3 V = normalize(uCam.xyz - vW); float dist = distance(uCam.xyz, vW); mat3 nm = mat3(cross(cb, cc), cross(cc, ca), cross(ca, cb)); nm /= pow(max(1e-12, abs(dot(ca, nm[0]))), 2.0 / 3.0);
    Surf s; s.P = vW; s.N = normalize(vN); s.Ng = s.N; s.front = true; s.kind = uint(KIND); s.trans = vec3(0); s.sheen = 0.0; s.sheenCol = vec3(1); s.uv = vec2(0); s.F0 = vec3(0.04) * m.b.y; s.rough = m.base.a; s.diff = m.base.rgb * vC.rgb;
    float fp = dist * uMisc.x / max(0.15, abs(dot(s.N, V))); vec4 ax = vec4(vX, 0.0); vec3 n0 = s.N;
#if KIND == 1
    mStone(s, m, vO, s.N, vC, ax, vS, fp, nm);
#elif KIND == 2
    mGround(s, m, vW, s.N, vC, ax, vS, fp, nm);
#elif KIND == 3
    mBark(s, m, vO, s.N, vC, ax, vS, fp, nm);
#endif
    float nv = dot(s.N, V); if (nv < 0.02) s.N = normalize(s.N + (0.02 - nv) * V);
    bool lit = vL.a < 0.0; Lv l = lvol(vW + (lit ? n0 * 0.2 : vec3(0.0)), ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0))); vec3 e1 = lirr(l, s.N), E = e1 * vL.a; if (lit) E = vL.rgb * clamp(luma(e1) / max(1e-4, luma(lirr(l, n0))), 0.35, 2.0);
    vec3 amb = amb2(min(s.diff, vec3(0.92)) * E, envSpec(s.F0, s.rough, max(0.02, dot(s.N, V))) * lrad(l, reflect(-V, s.N)) * clamp(luma(E) / max(1e-4, luma(e1)), 0.0, 1.5));
    put(s.diff, s.N, s.rough, s.F0.x * 8.0, 0, amb, motion(vW));
}
