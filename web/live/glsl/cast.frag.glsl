// 人物的表面。光在這裡一次算完（皮膚會繞光、布會透光、短毛有絨毛光），後面的光照那一道直接拿來用
#include "frame.glsl"
#include "gbuf.glsl"
#include "material.glsl"
#include "volume.glsl"
#define CAST
#include "shadow.glsl"
#include "shade.glsl"
in vec3 vO, vP, vN, vA, vB, vE, vF; in vec4 vC, vQ; in vec3 vX; in vec2 vU; in float vH; flat in ivec2 vM;
#define THIN (s.kind == K_SKIN ? vH : 0.0)
#include "castlit.glsl"
#include "surf.glsl"
void main() {
    Mat m = uMats[vM.x]; vec3 V = normalize(uCam.xyz - vP), gx = dFdx(vP), gy = dFdy(vP), Ng = normalize(cross(gx, gy)); float dist = distance(uCam.xyz, vP); vec3 n = normalize(vN); if (dot(n, Ng) < 0.0) Ng = -Ng;
    Surf s; s.P = vP; s.front = dot(Ng, V) > 0.0 || dot(n, V) > 0.05; s.Ng = dot(Ng, V) > 0.0 ? Ng : -Ng; s.N = s.front ? n : -n; s.T = vec3(0, 1, 0); s.trans = vec3(0); s.sheen = 0.0; s.sheenCol = vec3(1); s.uv = vU; s.kind = uint(m.k.x + 0.5); s.F0 = vec3(0.04) * m.b.y; s.rough = m.base.a; s.diff = m.base.rgb * vC.rgb;
#if KIND == 6
    if (!s.front) discard;                                                    // 皮膚沒有背面：衣服底下的身體是截斷的，不擋掉會從切口看進去，看到黑黑的裡面
#elif KIND == 9
    bool inside = !s.front && vF.x < 0.0 && m.k.y > 0.5;                      // 跟著骨頭走的衣服是封閉的殼，背面本來就看不到：減面後內外兩層會互相穿過，穿出來的內層不要畫
#ifdef LINING
    // 底襯：順著手臂往袖子深處看，那裡的內層打包時當作看不到、拿掉了。用外層的背面墊著，暗暗的，才不會直接看穿到背景
    if (!inside) discard; float rnd = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)); castPut(s.diff * lirr(lvol(vP, rnd), n) * vE * 0.1, vec3(0.0), s.diff, s.N, 1.0, rnd, vQ); return;
#endif
    if (inside) discard;
#endif
    vec3 A = normalize(vA), B = normalize(vB - A * dot(A, vB)), C = cross(A, B); mat3 nm = transpose(mat3(A, B, C));      // 三列 → 靜止座標轉到世界
    float fp = dist * uMisc.x / max(0.15, abs(dot(s.N, V))); vec4 ax = vec4(vX, 0.0), vc = vec4(vC.rgb, 0.0); uint sd = 0u;
    if (s.kind == K_LIGHT) { glowOut(m.base.rgb * vC.rgb * (m.b.z > 0.0 ? m.b.z : 1.0), n, vQ); return; } surfKind(s, m, vO, KIND >= 1 && KIND <= 3 ? vC : vc, ax, sd, fp, nm, gx, gy);
    float nv = dot(s.N, V); if (nv < 0.02) s.N = normalize(s.N + (0.02 - nv) * V); s.diff = min(s.diff, vec3(0.92)); s.trans = min(s.trans, vec3(0.9) - min(s.diff, vec3(0.88)));
    vec3 back = vF.x < 0.0 ? vE * -vF.x : vF;
#ifdef GLOSS
    if (glossy(s.kind, m)) { float rnd = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)); vec3 n1 = s.front ? n : -n, K = s.front ? vE : back, e0 = lirr(lvol(s.P, rnd), n1); putGloss(s.diff, s.F0, s.N, s.rough, luma(K), s.diff * e0 * K * (1.0 - fres(s.F0, max(0.02, dot(s.N, V))) * (1.0 - 0.6 * s.rough)), vQ.xy / vQ.w * 0.5 + 0.5 - (gl_FragCoord.xy * uRes.zw - uJit.xy * 0.5), rnd, 0.5); return; }
#endif
    castOut(s, V, s.front ? n : -n, s.front ? vE : back, s.front ? vF : vE, vQ);
}
