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
#ifdef CAST
// 會動的東西的影子：近、清楚；擋住的東西離得越遠邊緣越軟
uniform highp sampler2DShadow tCastS; uniform highp sampler2D tCastD;
// N：表面真正的法線（不含凹凸）。拿來比的深度沿著表面的平面走，所以只差幾毫米的兩層布也分得開，又不會自己擋到自己
float castVis(vec3 P, vec3 N, float rnd, int nb, int np) {
    if (uCast.y <= 0.0) return 1.0; vec3 q = (uCastVP * vec4(P + N * 0.0006, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.004))) || any(greaterThan(q.xy, vec2(0.996))) || q.z > 1.0) return 1.0;
    float span = uCast.x * uCast.y, a = rnd * 6.2831853, sum = 0.0, cnt = 0.0; vec3 nl = mat3(uCastVP) * N; float nz = -nl.z * uCast.z; nz = nz < 0.0 ? min(nz, -0.06) : max(nz, 0.06); vec2 slope = nl.xy * span * span / nz / uCast.z;      // 影子圖上挪一點，同一個平面的深度差多少
    for (int i = 0; i < nb; i++) { ivec2 t = ivec2((q.xy + vogel(i, nb, a) * (0.03 / span)) * uCast.y); float d = texelFetch(tCastD, t, 0).r, dz = (q.z + dot((vec2(t) + 0.5) / uCast.y - q.xy, slope) - d) * uCast.z; if (dz > 0.0042) { sum += dz; cnt += 1.0; } }
    if (cnt < 0.5) return 1.0;
    float r = clamp(sum / cnt * uSun.w, uCast.x * 0.9, 0.06) / span, v = 0.0, bias = (0.003 + r * span * 0.12) / uCast.z;
    for (int i = 0; i < np; i++) { ivec2 t = ivec2((q.xy + vogel(i, np, a + 1.3) * r) * uCast.y); v += step(q.z + dot((vec2(t) + 0.5) / uCast.y - q.xy, slope) - bias, texelFetch(tCastD, t, 0).r); }
    return v / float(np);
}
// 光要穿過多厚的頭髮才到得了這裡：越厚越暗（頭髮不是一片不透光的板子）
float castThick(vec3 P, float rnd, int np, float k) {
    if (uCast.y <= 0.0) return 1.0; vec3 q = (uCastVP * vec4(P, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.004))) || any(greaterThan(q.xy, vec2(0.996)))) return 1.0;
    float a = rnd * 6.2831853, v = 0.0; for (int i = 0; i < np; i++) v += exp(-k * max(0.0, (q.z - textureLod(tCastD, q.xy + vogel(i, np, a) * (0.006 / (uCast.x * uCast.y)), 0.0).r) * uCast.z - 0.002)); return v / float(np);
}
#endif
