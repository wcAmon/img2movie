// 不會變形的網格。多半只記表面、光照留到後面算；布、皮毛、皮膚、眼睛、發光體在這裡一次算完（AHEAD）
#include "frame.glsl"
#include "gbuf.glsl"
#include "material.glsl"
#include "volume.glsl"
#if KIND == 6 || KIND == 8 || KIND == 9 || KIND == 11 || KIND == 12
#define AHEAD
#define CAST
#include "shadow.glsl"
#include "shade.glsl"
#include "castlit.glsl"
#endif
#include "surf.glsl"
in vec3 vO; in mediump vec3 vN, vX; in mediump vec4 vC, vL; flat in ivec2 vM; uniform highp sampler2D tItem;
#if KIND == 4 || KIND == 8 || KIND == 9 || KIND == 12 || KIND == 16
#define CODED
in vec2 vU; flat in vec4 vG;
#endif
void main() {
    vec4 q4 = uInvVP * vec4(vec3(gl_FragCoord.xy * uRes.zw, gl_FragCoord.z) * 2.0 - 1.0, 1.0); vec3 vW = q4.xyz / q4.w; ivec2 ip = ivec2((vM.y & 511) << 2, vM.y >> 9); vec3 r0 = texelFetch(tItem, ip, 0).xyz, r1 = texelFetch(tItem, ip + ivec2(1, 0), 0).xyz, r2 = texelFetch(tItem, ip + ivec2(2, 0), 0).xyz, ca = vec3(r0.x, r1.x, r2.x), cb = vec3(r0.y, r1.y, r2.y), cc = vec3(r0.z, r1.z, r2.z); uint vS = floatBitsToUint(texelFetch(tItem, ip + ivec2(3, 0), 0).y);
    Mat m = matOf(vM.x); vec3 V = normalize(uCam.xyz - vW); float dist = distance(uCam.xyz, vW), det = dot(ca, cross(cb, cc)); mat3 nm = mat3(cross(cb, cc), cross(cc, ca), cross(ca, cb)); nm *= sign(det) / pow(max(1e-12, abs(det)), 2.0 / 3.0);
    vec3 n0 = normalize(vN), Ng = n0, gx = vec3(0.0), gy = vec3(0.0); bool front = true;
#if KIND == 0 || KIND > 3
    { mat3 M = mat3(ca, cb, cc); gx = M * dFdx(vO); gy = M * dFdy(vO); Ng = normalize(cross(gx, gy) + 1e-20); if (dot(n0, Ng) < 0.0) Ng = -Ng; bool to = dot(Ng, V) > 0.0; front = to || dot(n0, V) > 0.05; if (!to) Ng = -Ng; if (!front) n0 = -n0; }      // 薄的東西（布、帆、花瓣）兩面都看得到
#endif
    Surf s; s.P = vW; s.N = n0; s.Ng = Ng; s.front = front; s.kind = uint(m.k.x + 0.5); s.T = vec3(0, 1, 0); s.trans = vec3(0); s.sheen = 0.0; s.sheenCol = vec3(1); s.uv = vec2(0); s.F0 = vec3(0.04) * m.b.y; s.rough = m.base.a; s.diff = m.base.rgb * vC.rgb;
    float fp = dist * uMisc.x / max(0.15, abs(dot(s.N, V))); vec4 ax = vec4(vX, 0.0);
#ifdef CODED
    s.uv = vU; if (KIND == 16) { s.uv = vG.xy; ax = vec4(vG.z, 0.0, vG.w, 0.0); }
#endif
    surfKind(s, m, vO, vC, ax, vS, fp, nm, gx, gy);
    float nv = dot(s.N, V); if (nv < 0.02) s.N = normalize(s.N + (0.02 - nv) * V); float rnd = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0));
#ifdef AHEAD
    if (s.kind == K_LIGHT) { glowOut(s.sheenCol, n0, uPrevVP * vec4(vW, 1.0)); return; } s.diff = min(s.diff, vec3(0.92)); s.trans = min(s.trans, vec3(0.9) - min(s.diff, vec3(0.88)));
#endif
    bool lit = vL.a < 0.0 && front; Lv l = lvol(vW + (vL.a < 0.0 ? n0 * 0.2 : vec3(0.0)), rnd); vec3 e1 = lirr(l, s.N), E = e1 * abs(vL.a), e0 = e1; if (lit) { e0 = lirr(l, n0); E = vL.rgb * clamp(luma(e1) / max(1e-4, luma(e0)), 0.35, 2.0); }      // 自己有烘好的光：凹凸偏向亮的一邊亮一點；沒有的（擺很多次的、背面）問空間光點
    vec3 Fr = (s.F0 + (1.0 - s.F0) * pow(1.0 - max(0.02, dot(s.N, V)), 5.0)) * (1.0 - 0.6 * s.rough);      // 斜斜看的時候反光拿走幾成，漫射光就少幾成（同 path.glsl）；少了這一步，柱子、牆的邊會發白
#if KIND > 0 && KIND < 4
    if (dot(n0, V) < -0.1 && gl_FrontFacing != det > 0.0) { s.diff = s.F0 = E = vec3(0.0); s.N = -n0; }      // 石頭、地面、樹皮是實心的：從洞口看到背面，就是看到裡面，那裡沒有光。這三種不可以用 dFdx：三角形比一格還小，用了每一個都要陪算四格，《遺跡》一格多 1.3 毫秒
#endif
#ifdef GLOSS
    { vec3 a = dFdx(s.N), b = dFdy(s.N); s.rough = sqrt(sqrt(min(1.0, sq1(s.rough * s.rough) + min(0.18, 0.5 * (dot(a, a) + dot(b, b)))))); }      // 這一格裡法線轉了多少，反光就多散開多少（Tokuyoshi、Kaplanyan 2019）：細柱子、比一格還細的凹凸只看一個方向，會變成一串小亮點
    if (glossy(s.kind, m)) { float occ = min(1.0, luma(E) / max(1e-4, luma(e1))), open = lopen(vW + n0 * 0.2, rnd), room = roomCap(roomy(open, n0), E, n0.y); vec3 R = reflect(-V, s.N), far = envSum(s.F0, s.rough, max(0.02, dot(s.N, V))) * seeing(l, open, R, s.N, s.rough, n0.y, toSky(room, R)) * (occ * (1.0 - envNear(vW))); putGloss(s.diff, s.F0, s.N, s.rough, room, amb2(min(s.diff, vec3(0.92)) * E * (1.0 - Fr), far), seeing(l, open, R, s.N, s.rough, 0.0, 0.0) * occ, motion(vW), rnd, 0.0); return; }
#endif
#ifdef AHEAD
    { vec3 b0 = lirr(l, n0); litOut(s, V, n0, l, b0, lit ? vL.rgb : b0 * abs(vL.a), lirr(l, -n0) * abs(vL.a), rnd, uPrevVP * vec4(vW, 1.0)); return; }
#endif
    vec3 back = vec3(0.0);
#if KIND == 4
    back = s.trans * lirr(l, -s.N) * abs(vL.a);
#endif
    vec3 R = reflect(-V, s.N), rad; if (wideOf(s.rough) < 1.0) { float open = lopen(vW + n0 * 0.2, rnd); rad = seeing(l, open, R, s.N, s.rough, n0.y, toSky(roomCap(roomy(open, n0), E, n0.y), R)); } else rad = lwide(l, R, s.N, s.rough);
    vec3 amb = amb2(min(s.diff, vec3(0.92)) * E * (1.0 - Fr) + back, envSum(s.F0, s.rough, max(0.02, dot(s.N, V))) * rad * clamp(luma(E) / max(1e-4, luma(e1)), 0.0, 1.5));
    put(s.diff, s.N, KIND == 4 ? leafR(s.rough, s.F0) : s.rough, KIND == 4 ? m.a.w : s.F0.x * 8.0, KIND == 4 ? 1 : 0, amb, motion(vW));
}
