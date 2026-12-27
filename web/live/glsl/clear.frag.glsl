// 玻璃和水：不透明的東西都算完了才畫。後面的樣子在 tSeen（這一格的），周圍的樣子問 look()
// SOLID：實心的玻璃和水（光會折射、越深越有顏色），一次寫好整個顏色；不是 SOLID：薄玻璃，分兩次疊上去——先把後面乘上玻璃的顏色（TINT），再加上反光
#include "frame.glsl"
#include "mats.glsl"
#include "material.glsl"
#include "shade.glsl"
#if defined(SOLID) || defined(TINT) || defined(BACK)
#include "envspec.glsl"
#else
#define INDOOR
#include "volume.glsl"
#endif
#include "world.glsl"
#include "skyl.glsl"
#include "fogod.glsl"
#define CAST
#include "shadow.glsl"
#ifdef LAMPS
#include "lamps.glsl"
#endif
#define NOW
#include "mirror.glsl"
#ifdef MOVING
#define MIRROR_N RAYS
in vec3 vN; in vec4 vC;
#else
#define MIRROR_N 1
in mediump vec3 vN; in mediump vec4 vC;
#endif
flat in ivec2 vM; uniform highp sampler2D tBack, tFog; out vec4 oC;
vec3 behind(vec2 uv, float w) { vec3 d = worldAt(uv, 1.0) - uCam.xyz; return uCam.xyz + d * (w / ZF); }      // 畫面上這一點、正前方 w 公尺
vec2 onScreen(vec3 X) { vec4 q = uVP * vec4(X, 1.0); return clamp(q.xy / max(q.w, 1e-3) * 0.5 + 0.5, uRes.zw, 1.0 - uRes.zw); }
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy); vec2 uv = gl_FragCoord.xy * uRes.zw; float zb = texelFetch(tDepth, px, 0).r; if (gl_FragCoord.z > zb) discard;
    vec3 P = worldAt(uv, gl_FragCoord.z), V = normalize(uCam.xyz - P), n = normalize(vN); bool front = dot(n, V) > 0.0; Mat m = matOf(vM.x); bool water = uint(m.k.x + 0.5) == K_WATER;
#ifdef BACK
    if (front || water) discard; oC = vec4(octEnc(n), linZ(gl_FragCoord.z), 1.0); return;
#endif
    if (!front) n = -n; vec3 N = n, tint = m.base.rgb * vC.rgb; float dist = distance(P, uCam.xyz), ior = m.b.z > 1.0 ? m.b.z : water ? 1.33 : 1.5, rough = m.base.a, rnd = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)), rn2 = ign(gl_FragCoord.yx + 3.7 + 7.13 * mod(uMisc.y, 64.0));
    if (water) { float fp = dist * uMisc.x / max(0.15, dot(n, V)), t = uFogC.w, l0 = log2(max(fp * m.a.y * 16.0, 1e-6)); vec3 q = vec3(P.x, 0.0, P.z) * m.a.y; vec4 a = nz(q * vec3(1.1, 1, 1.6) + vec3(t * 0.12, t * 0.30, t * 0.05), max(0.0, l0 + 0.5)), b = nz(q * 3.7 + vec3(-t * 0.25, 5.0 + t * 0.55, t * 0.2), max(0.0, l0 + 1.9)), c = nz(q * 13.0 + vec3(t * 0.5, 9.0 + t * 0.9, -t * 0.4), max(0.0, l0 + 3.7)); vec3 g = a.yzw + b.yzw * 0.7 + c.yzw * 0.35; N = bumpN(N, vec3(g.x, 0, g.z), 0.045 * m.a.x); }
    float nv = dot(N, V); if (nv < 0.02) N = normalize(N + (0.02 - nv) * V);
    float c0 = sat(dot(N, V)), eta = 1.0 / ior, c1 = sqrt(max(0.0, 1.0 - eta * eta * (1.0 - c0 * c0))), rs = (eta * c0 - c1) / (eta * c0 + c1), rp = (c0 - eta * c1) / (c0 + eta * c1), f = 0.5 * (rs * rs + rp * rp);
#ifdef TINT
    f = 2.0 * f / (1.0 + f); oC = vec4(tint * (1.0 - f), 1.0); return;
#endif
#ifdef INDOOR
    { vec3 Q = P + n * 0.2, R = reflect(-V, N); envIn = vec4(min(lrad(lvol(Q, rnd), R), lrad(lvol(Q + R * 0.7, rnd), R)), toSky(Q, n, R, rnd)); envOut = sat((lopen(Q, rnd) - 0.06) / max(0.02, 0.22 + 0.22 * n.y)); envJit = 0.25 * sat(2.5 - 2.5 * envOut); }      // 薄玻璃多半是門窗：朝屋裡的那一面照出來的是屋裡。門口那一點混著外面的亮光，所以再看往反射方向進去 70 公分的地方，取比較暗的
#endif
    float od = fogOD(uCam.xyz, -V, min(dist, uFogB.w)), clearAir = exp(-od); vec3 refl = mirror(P, n, N, V, rough, 1.0, vec2(rnd, rn2), MIRROR_N).rgb, spec = vec3(0.0);
    Surf s; s.P = P; s.N = N; s.Ng = n; s.T = vec3(0); s.front = true; s.kind = K_PLAIN; s.diff = vec3(0); s.trans = vec3(0); s.sheen = 0.0; s.sheenCol = vec3(1); s.uv = vec2(0); s.F0 = vec3(sq((ior - 1.0) / (ior + 1.0))); s.rough = rough; vec3 D, S; directEval(s, V, uSun.xyz, D, S); if (S.r > 1e-4) spec = S * uSunE.rgb * sunVis(P, n, rnd, 5, 8) * castVis(P, n, rnd, 4, 6, false);
#ifdef LAMPS
    for (int k = 0; k < int(uLampN.x); k++) { vec3 L2; float dl; vec3 E = lampE(k, P, L2, dl); if (max(E.r, max(E.g, E.b)) < 1e-5) continue; Surf q = s; q.rough = pow(sq1(max(0.03, rough * rough)) + sq1(uLamp[k].at.w * 0.5 / dl), 0.25); directEval(q, V, L2, D, S); if (S.r > 1e-5) spec += E * S * lampVis(k, P, n, dl, rnd); }
#endif
#ifndef SOLID
    f = 2.0 * f / (1.0 + f); oC = vec4((refl * f + spec) * clearAir, MIRROR_N > 1 ? 0.25 + 0.75 * sat(mirrorErr * f * 60.0 / max(1e-4, luma(refl) * f + luma(textureLod(tSeen, uv, 0.0).rgb)) - 0.2) : 0.0);      // a：加在不透明那一道的 1 上面，見 taa.frag
#else
    vec3 T1 = refract(-V, N, eta), seen, med = -log(clamp(tint, vec3(0.004), vec3(0.996))) / (m.b.w > 0.0 ? m.b.w : 1.0); if (dot(T1, T1) < 0.5) T1 = -V; float len;
    if (water) {                                                             // 池底折射之後落在畫面上哪裡：假設池底大約和水面平行。那裡被前面的東西擋住時，用直直看過去的顏色、折射後的水深
        vec3 Q = worldAt(uv, zb); len = zb >= 1.0 ? 8.0 : distance(P, Q) * max(0.05, dot(V, n)) / max(0.15, -dot(T1, n)); vec2 q = onScreen(P + T1 * len); float z = texelFetch(tDepth, ivec2(q * uRes.xy), 0).r; bool hid = linZ(z) < linZ(gl_FragCoord.z) + 0.01; seen = textureLod(tSeen, hid ? uv : q, 0.0).rgb; if (!hid) len = z >= 1.0 ? 30.0 : distance(P, worldAt(q, z));
    } else {                                                                 // 玻璃球、玻璃磚：從背面出去的時候再折一次
        vec4 b = texelFetch(tBack, px, 0); float w = linZ(gl_FragCoord.z); len = b.w > 0.0 ? max(0.0, b.z - w) : 0.02; for (int i = 0; i < 3; i++) { vec2 q = onScreen(P + T1 * len); vec4 h = texelFetch(tBack, ivec2(q * uRes.xy), 0); if (h.w <= 0.0) break; b = h; len = max(0.0, dot(behind(q, h.z) - P, T1)); }
        vec3 Nb = b.w > 0.0 ? octDec(b.xy) : n, X = P + T1 * len; if (dot(Nb, T1) < 0.0) Nb = -Nb; vec3 T2 = refract(T1, -Nb, ior); if (dot(T2, T2) < 0.5) T2 = reflect(T1, -Nb); if (rough > 0.02) T2 = normalize(T2 + (vec3(rnd, rn2, fract(rnd * 9.0 + rn2 * 5.0)) - 0.5) * rough * rough * 1.6); seen = look(X + T2 * 0.004, T2, T2, envLod(rough * rough * 0.5), 1.0, rnd).rgb;
    }
    vec3 Tr = exp(-med * len), glow = tint * (uSkyAvg.rgb * 0.30 + uSunE.rgb * max(0.0, uSun.y) * 0.06), hazy = texture(tFog, uv).rgb * (1.0 - clearAir);
    vec3 through = water ? seen * Tr + (1.0 - Tr) * glow * clearAir : (seen * Tr + (1.0 - Tr) * glow) * clearAir + hazy; oC = vec4(max(vec3(0.0), (1.0 - f) * through + f * (refl * clearAir + hazy) + spec * clearAir), 1.0);
#endif
}
