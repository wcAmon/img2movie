// 空間裡的光點：走得到的範圍密、外圍疏；高度從地面算起，越高越疏。每一點記「四面八方平均多亮、偏哪一邊」（C 端：LiveGrid::sample）
uniform highp sampler3D tVR, tVG, tVB, tVS; uniform highp sampler2D tFloor;
struct Lv { vec4 r, g, b; };
vec3 lat(vec3 P, float rnd) {
    vec2 q = (P.xz - uVol[0].xy) * uVol[0].z, m = min(q, uVol[1].xz - 1.0 - q); int k = min(m.x, m.y) * 0.5 > rnd ? 0 : 3; if (k == 3) q = (P.xz - uVol[3].xy) * uVol[3].z;
    vec4 n = uVol[k + 1], u = uVol[k + 2]; vec2 t = clamp(q, vec2(0.0), n.xz - 1.0) + vec2(0.5, 0.5 + uVol[k].w); float h = P.y - textureLod(tFloor, t * uVol[6].xz, 0.0).r;
    return vec3(t.x, 0.5 + clamp(log2(max((h - u.z) * u.x + 1.0, 1e-3)) * u.y, 0.0, n.y - 1.0), t.y) * uVol[6].xyz;
}
float floorAt(vec2 p) {                                                       // 這裡的地面多高
    vec2 q = (p - uVol[0].xy) * uVol[0].z, m = min(q, uVol[1].xz - 1.0 - q); int k = min(m.x, m.y) > 0.0 ? 0 : 3; if (k == 3) q = (p - uVol[3].xy) * uVol[3].z; vec4 n = uVol[k + 1]; return textureLod(tFloor, (clamp(q, vec2(0.0), n.xz - 1.0) + vec2(0.5, 0.5 + uVol[k].w)) * uVol[6].xz, 0.0).r;
}
float lopen(vec3 P, float rnd) { return textureLod(tVS, lat(P, rnd), 0.0).r; }      // 這裡看得到多少天空（霧用的）
float toSky(vec3 P, vec3 N, vec3 R, float rnd) { return smoothstep(0.0, 0.35, R.y - 1.0 + sat((lopen(P, rnd) - 0.06) / (0.22 + 0.22 * N.y))); }      // 從朝 N 的面往 R 看出去，是不是天空：四周的東西擋到多高，從看得到多少天空反推（什麼都沒擋的時候，牆看得到四分之一圈、地面看得到一半）
Lv lvol(vec3 P, float rnd) {
    vec3 uv = lat(P, rnd); Lv l; l.r = textureLod(tVR, uv, 0.0); l.g = textureLod(tVG, uv, 0.0); l.b = textureLod(tVB, uv, 0.0); return l;
}
vec3 lirr(Lv l, vec3 n) { vec4 k = vec4(1.0, n * 0.6667); return max(vec3(dot(l.r, k), dot(l.g, k), dot(l.b, k)), 0.05 * vec3(l.r.x, l.g.x, l.b.x)); }      // 照到朝 n 的面上（已除以 π）
vec3 lrad(Lv l, vec3 d) { vec4 k = vec4(1.0, d * 0.8); return max(vec3(dot(l.r, k), dot(l.g, k), dot(l.b, k)), vec3(0.0)); }      // 從 d 方向來的（粗糙的反光用）
#include "envspec.glsl"
