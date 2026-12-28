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
float roomy(float open, vec3 N) { return sat((open - 0.06) / max(0.02, 0.22 + 0.22 * N.y)); }      // 朝 N 的面前面幾成露天（什麼都沒擋的時候，牆看得到四分之一圈、地面看得到一半）
#include "envspec.glsl"
Lv lvol(vec3 P, float rnd) {
    vec3 uv = lat(P, rnd); Lv l; l.r = textureLod(tVR, uv, 0.0); l.g = textureLod(tVG, uv, 0.0); l.b = textureLod(tVB, uv, 0.0); return l;
}
vec3 lirr(Lv l, vec3 n) { vec4 k = vec4(1.0, n * 0.6667); return max(vec3(dot(l.r, k), dot(l.g, k), dot(l.b, k)), 0.05 * vec3(l.r.x, l.g.x, l.b.x)); }      // 照到朝 n 的面上（已除以 π）
vec3 lrad(Lv l, vec3 d) { vec4 k = vec4(1.0, d * 0.8); return max(vec3(dot(l.r, k), dot(l.g, k), dot(l.b, k)), vec3(0.0)); }      // 從 d 方向來的（粗糙的反光用）
// 粗糙的反光平均朝哪裡，長度是多集中。不是朝鏡子的方向 R：低於表面的那一半照不出去，越粗糙就越偏向法線 N。空間光點只記「平均＋往哪邊亮」，代這個方向進去就是整團反光的平均。
// 以前不管多粗都朝 R：地面斜著看照不到天空（太暗），屋簷、牆頂的底下卻混進半個天空（發白）。係數是照影片的取樣法（path.glsl 的 vndf）一條一條加起來擬合的，差 0.05 以內
vec3 lwide(Lv l, vec3 R, vec3 N, float rough) {
    float a = max(0.09, rough * rough), v = abs(dot(R, N)); vec4 k = vec4(1.0, R * (1.025 + a * (0.09 * a - 0.691) + v * (0.297 - 0.235 * v) + a * v * (0.422 * a + 0.636 * v - 1.54)) + N * (0.112 + a * (0.938 - 0.674 * a) + v * (0.597 * v - 0.764) + a * v * (0.427 + 0.64 * a - 0.632 * v))); return max(vec3(dot(l.r, k), dot(l.g, k), dot(l.b, k)), vec3(0.0));
}
// 往 R 看出去，四周的東西多亮（不含天空）。光點只分得出大概哪一邊亮：貼著地平線看出去，會混進一半的天空。反光很散的表面本來就照到一半天空，沒有關係；亮一點的漆面看到的是對面的牆和地，斜斜看就白成一片。天空露出多少、平均多亮都有記，扣得掉（天空在頭上那一圈：平均是 f 份，往上偏 3 f (1 - f) 份，乘 lrad 的 0.8）。只扣平均、不管哪一邊亮的話，對街的窗照不出對面曬著太陽的牆
vec3 lnear(Lv l, float open, vec3 R) { float f = max(0.0, open - 0.06); return max(lrad(l, R) - uSkyAvg.rgb * (f * (1.0 + 2.4 * (1.0 - f) * R.y)), 0.12 * vec3(l.r.x, l.g.x, l.b.x)) / (1.0 - min(0.5, f / 0.94)); }
vec3 seeing(Lv l, float open, vec3 R, vec3 N, float rough, float ny, float sky) { float w = max(wideOf(rough), smoothstep(0.3, 0.8, ny)); vec3 c = lwide(l, R, N, rough); return w < 1.0 ? mix(mix(lnear(l, open, R), uSkyAvg.rgb, sky), c, w) : c; }      // 往 R 看出去多亮。sky：那個方向幾成是天空（toSky）。ny：表面朝上幾成；地面、桌面斜著看，低於表面的那一半反光被切掉，剩下的往上抬，照到的還是天空，用 lwide 就對
