// 太陽的影子：先找擋住的東西平均有多遠，越遠邊緣越軟（太陽是一個圓盤，不是一個點）
uniform highp sampler2DShadow tShadow; uniform highp sampler2D tShadowD;
vec2 vogel(int i, int n, float a) { float r = sqrt((float(i) + 0.5) / float(n)), t = float(i) * 2.39996 + a; return r * vec2(cos(t), sin(t)); }
float sunVis(vec3 P, vec3 N, float rnd, int nb, int np) {
    vec3 q = (uSunVP * vec4(P + N * (uShadow.x * 1.6), 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return 1.0;
    float span = uShadow.x * uShadow.y, a = rnd * 6.2831853, rb = 0.35 / span, sum = 0.0, cnt = 0.0;      // 找遮擋的範圍：35 公分（15 公尺外的樹梢）
    for (int i = 0; i < nb; i++) { float d = textureLod(tShadowD, q.xy + vogel(i, nb, a) * rb, 0.0).r; float dz = (q.z - d) * uShadow.z; if (dz > 0.02) { sum += dz; cnt += 1.0; } }
    if (cnt < 0.5) return 1.0;
    float r = clamp(sum / cnt * uSun.w, uShadow.x * 0.75, 0.6) / span, v = 0.0, bias = (0.01 + r * span * 0.35) / uShadow.z;
    for (int i = 0; i < np; i++) v += textureLod(tShadow, vec3(q.xy + vogel(i, np, a + 1.3) * r, q.z - bias), 0.0);
    return v / float(np);
}
float sunVis1(vec3 P) { vec3 q = (uSunVP * vec4(P, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.0))) || any(greaterThan(q.xy, vec2(1.0)))) return 1.0; return textureLod(tShadow, vec3(q.xy, q.z - 0.0005), 0.0); }
