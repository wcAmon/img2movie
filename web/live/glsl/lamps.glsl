// 燈。影子圖疊成一疊：四面八方的燈六張、聚光燈一張；最照得到人物的三盞另外各有一張，只放會動的東西（C++ 那邊是 engine/web/render.h 的 Lights）
struct LampU { vec4 at, power, dir, map; };                                  // at.w 燈球半徑；power.w、dir.w 聚光燈亮心與外緣的 cos（外緣 -1：四面八方）；map：影子圖從第幾張開始（負的：沒有）、近（負的：有 uLampO）、遠、1/tan(視角的一半)
layout(std140) uniform Lamps { LampU uLamp[16]; mat4 uLampC[3]; vec4 uLampN; vec4 uLampR[3]; uvec4 uLampO[256]; };      // uLampO：貼著燈的東西讓每個方向剩幾成，一盞 16×16 個方向。uLampC、uLampR：人物的那三張，疊在最前面（世界 → 0..1；是哪一盞的（負的：沒有）、近、遠、1/tan）；uLampN：幾盞、影子圖多大
uniform highp sampler2DArray tLampD;
float lampO1(int k, ivec2 p) { if (p.x < 0 || p.x > 15) p = ivec2(p.x < 0 ? 0 : 15, 15 - p.y); if (p.y < 0 || p.y > 15) p = ivec2(15 - p.x, p.y < 0 ? 0 : 15); return float((uLampO[k * 16 + p.y][p.x >> 2] >> (uint(p.x & 3) * 8u)) & 255u) / 255.0; }
float lampOpen(int k, vec3 d) { vec2 q = (octEnc(d) * 0.5 + 0.5) * 16.0 - 0.5, f = fract(q); ivec2 p = ivec2(floor(q)); return mix(mix(lampO1(k, p), lampO1(k, p + ivec2(1, 0)), f.x), mix(lampO1(k, p + ivec2(0, 1)), lampO1(k, p + ivec2(1, 1)), f.x), f.y); }
vec3 lampE(int k, vec3 P, out vec3 L, out float dl) {                         // 沒有東西擋住時照過來多少（同 path.glsl 的 lampPick）
    LampU l = uLamp[k]; vec3 d = l.at.xyz - P; float d2 = max(dot(d, d), 1e-8); dl = sqrt(d2); L = d / dl;
    float o = l.map.y < 0.0 ? mix(1.0, lampOpen(k, -L), smoothstep(-l.map.y, -l.map.y * 1.4, dl)) : 1.0;      // 那張表只記方向：貼著燈的燈罩、燈桿頭、牆，擋住的是後面的東西，不是自己
    return o * l.power.rgb / max(d2, l.at.w * l.at.w) * (l.dir.w <= -1.0 ? 1.0 : smoothstep(l.dir.w, max(l.power.w, l.dir.w + 1e-3), -dot(L, l.dir.xyz)));
}
float lampZ(float z, vec4 m) { return 2.0 * m.y * m.z / (m.z + m.y - (2.0 * z - 1.0) * (m.z - m.y)); }      // 影子圖的深度 → 離燈多遠（沿那一張的正前方）
vec2 ring(int i, int n, float a) { float r = sqrt((float(i) + 0.5) / float(n)), t = float(i) * 2.39996 + a; return r * vec2(cos(t), sin(t)); }
// c：那一張上的位置；w：離燈多遠；r0：燈球半徑。先找擋住的東西離燈多近，越近邊緣越軟；好幾樣東西擋著時偏重最靠近燈的那一樣
float lampTest(vec2 c, float layer, float w, vec4 m, float r0, float rnd, float thin) {
    float a = rnd * 6.2831853, ks = m.w * 0.5, px = 1.0 / uLampN.y, b0 = w - thin - w * 0.004, rb = clamp(r0 * 2.0 / w * ks, px * 1.5, 0.07), sum = 0.0, cnt = 0.0, v = 0.0;
    for (int i = 0; i < 5; i++) { float b = lampZ(textureLod(tLampD, vec3(c + ring(i, 5, a) * rb, layer), 0.0).r, m); if (b < b0) { float q = 1.0 / max(b, 1e-3); sum += q; cnt += q * q; } } if (cnt <= 0.0) return 1.0;
    float b = sum / cnt, r = max(r0 * (w - b) / (w * b) * ks, px * 0.9); b0 -= r / ks * w * 0.3;
    for (int i = 0; i < 8; i++) v += step(b0, lampZ(textureLod(tLampD, vec3(c + ring(i, 8, a + 1.3) * r, layer), 0.0).r, m)); return v / 8.0;
}
// d：從燈到那一點。影子圖的第幾張、上面哪裡（c），離燈多遠（w）；貼著燈的不算
bool lampOn(LampU l, vec3 d, out vec3 c, out float w) {
    if (l.map.x < 0.0) return false; vec2 q; float f = 0.0; vec3 a = abs(d);
    if (l.map.w < 0.0) { if (a.x >= max(a.y, a.z)) { w = a.x; q = d.yz; f = d.x > 0.0 ? 0.0 : 1.0; } else if (a.y >= a.z) { w = a.y; q = d.zx; f = d.y > 0.0 ? 2.0 : 3.0; } else { w = a.z; q = d.xy; f = d.z > 0.0 ? 4.0 : 5.0; } }      // 六張：看哪一個方向最長
    else { vec3 F = l.dir.xyz, R = normalize(cross(F, abs(F.y) < 0.99 ? vec3(0, 1, 0) : vec3(1, 0, 0))); w = dot(d, F); q = vec2(dot(d, R), dot(d, cross(R, F))); }
    c = vec3(q / w * abs(l.map.w) * 0.5 + 0.5, l.map.x + f); return w > abs(l.map.y);
}
bool lampWho(int k, int j, vec3 P, out vec2 c, out float w) { c = vec2(0.0); w = 0.0; if (float(k) != uLampR[j].x) return false; vec4 h = uLampC[j] * vec4(P, 1.0); c = h.xy / h.w; w = h.w; return w > 0.05 && all(greaterThan(c, vec2(0.0))) && all(lessThan(c, vec2(1.0))); }      // 只放人物的那三張。先看是不是這盞燈的，不是就不必算
float lampVis(int k, vec3 P, vec3 N, float dl, float rnd) {                   // N：朝著燈的那一面的法線
    LampU l = uLamp[k]; vec3 c; float w, v = 1.0; if (lampOn(l, P + N * (0.004 + dl * 0.003) - l.at.xyz, c, w)) v = lampTest(c.xy, c.z, w, vec4(l.map.x, abs(l.map.yzw)), l.at.w, rnd, 0.008);
    for (int j = 0; j < 3; j++) if (v > 0.0 && lampWho(k, j, P + N * 0.003, c.xy, w)) v *= lampTest(c.xy, float(j), w, uLampR[j], l.at.w, rnd, 0.004);
    return v;
}
float lampVis1(int k, vec3 P) {                                               // 霧用的：只問一次，邊緣不必柔
    LampU l = uLamp[k]; vec3 c; float w; if (lampOn(l, P - l.at.xyz, c, w) && lampZ(textureLod(tLampD, c, 0.0).r, vec4(l.map.x, abs(l.map.yzw))) < w * 0.996 - 0.008) return 0.0;
    for (int j = 0; j < 3; j++) if (lampWho(k, j, P, c.xy, w) && lampZ(textureLod(tLampD, vec3(c.xy, float(j)), 0.0).r, uLampR[j]) < w * 0.996 - 0.004) return 0.0;
    return 1.0;
}
