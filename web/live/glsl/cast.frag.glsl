// 人物的表面。光在這裡一次算完（皮膚會繞光、布會透光、短毛有絨毛光），後面的光照那一道直接拿來用
#include "frame.glsl"
#include "gbuf.glsl"
#include "material.glsl"
#include "volume.glsl"
#define CAST
#include "shadow.glsl"
#include "shade.glsl"
in vec3 vO, vP, vN, vA, vB, vE, vF; in vec4 vC, vQ; in vec3 vX; in vec2 vU; flat in ivec2 vM;
uniform highp sampler2D tSky;
#include "castlit.glsl"
void main() {
    Mat m = uMats[vM.x]; vec3 V = normalize(uCam.xyz - vP), gx = dFdx(vP), gy = dFdy(vP), Ng = normalize(cross(gx, gy)); float dist = distance(uCam.xyz, vP); vec3 n = normalize(vN); if (dot(n, Ng) < 0.0) Ng = -Ng;
    Surf s; s.P = vP; s.front = dot(Ng, V) > 0.0 || dot(n, V) > 0.05; s.Ng = dot(Ng, V) > 0.0 ? Ng : -Ng; s.N = s.front ? n : -n; s.T = vec3(0, 1, 0); s.trans = vec3(0); s.sheen = 0.0; s.sheenCol = vec3(1); s.uv = vU; s.kind = uint(m.k.x + 0.5); s.F0 = vec3(0.04) * m.b.y; s.rough = m.base.a; s.diff = m.base.rgb * vC.rgb;
    vec3 A = normalize(vA), B = normalize(vB - A * dot(A, vB)), C = cross(A, B); mat3 nm = transpose(mat3(A, B, C));      // 三列 → 靜止座標轉到世界
    float fp = dist * uMisc.x / max(0.15, abs(dot(s.N, V))); vec4 ax = vec4(vX, 0.0), vc = vec4(vC.rgb, 0.0); uint sd = 0u;
#if KIND == 6
    s.kind = K_SKIN; mSkin(s, m, vO, vc, ax, sd, fp, nm);
#elif KIND == 8
    s.kind = K_COAT; s.T = normalize(nm * octDec(vU)); mCoat(s, m, vO, vc, ax, sd, fp, nm);
#elif KIND == 9
    s.kind = K_CLOTH; vec2 dx = dFdx(vU), dy = dFdy(vU); float det = dx.x * dy.y - dx.y * dy.x; vec3 Tu = vec3(0), Tv = vec3(0); if (abs(det) > 1e-14) { Tu = (gx * dy.y - gy * dx.y) * sign(det); Tv = (gy * dx.x - gx * dy.x) * sign(det); Tu = normalize(Tu - s.N * dot(Tu, s.N) + 1e-12); Tv = normalize(Tv - s.N * dot(Tv, s.N) + 1e-12); }
    mCloth(s, m, vc, ax, sd, fp, Tu, Tv);
#elif KIND == 12
    s.kind = K_EYE; s.uv = vec2(asin(min(length(vU), 1.0)), fract(atan(vU.y, vU.x) / (2.0 * PI))); mEye(s, m, vO, vc, ax);
#else
    int k = int(m.k.x + 0.5); s.kind = uint(k);
    if (k == 10) mLeather(s, m, vO, vc, ax, sd, fp, nm); else if (k == 11) mMetal(s, m, vO, vc, fp, nm); else if (k == 13) mHoof(s, m, vO, vc, fp, nm); else if (k == 7) { s.T = normalize(nm * octDec(vU)); mStrand(s, m, vc, ax); } else { s.kind = K_PLAIN; if (m.b.z > 0.0) mPlain(s, m, vO, vc, sd, fp, nm); if (m.base2.a > 0.0) { s.F0 = mix(s.F0, s.diff, m.base2.a); s.diff *= 1.0 - m.base2.a; } }
#endif
    float nv = dot(s.N, V); if (nv < 0.02) s.N = normalize(s.N + (0.02 - nv) * V); s.diff = min(s.diff, vec3(0.92)); s.trans = min(s.trans, vec3(0.9) - min(s.diff, vec3(0.88)));
    castOut(s, V, s.front ? n : -n, s.front ? vE : vF, s.front ? vF : vE, vQ);
}
