// 太陽的影子：先找擋住的東西平均有多遠，越遠邊緣越軟（太陽是一個圓盤，不是一個點）
uniform highp sampler2DShadow tShadow; uniform highp sampler2D tShadowD;
// 貼圖下面五分之四是近的那一張（解析度 × 解析度），上面五分之一是遠的：同一個方向、範圍大四倍，只有實心的東西
vec2 shUV(vec2 c) { return vec2(c.x, min(c.y, 0.9995) * 0.8); }
// 近的那一張蓋不到的地方。q：在近的那一張上的位置；slope：沿著表面走，深度差多少。一格有二、三十公分，只看得出整棟房子擋不擋得住，看不出細節；一格之內的高低差都讓掉，斜照的地面才不會擋到自己
float sunFar(vec3 q, vec2 slope) {
    vec3 f = (q - 0.5) * uShadow.w + 0.5; if (any(lessThan(f, vec3(0.004))) || any(greaterThan(f, vec3(0.996)))) return 1.0;
    vec2 px = vec2(1.0, 4.0) / uShadow.y; float z = f.z - dot(abs(slope), px) - (0.1 + uShadow.x * 4.0) * uShadow.w / uShadow.z, v = 0.0;
    for (int i = 0; i < 4; i++) { vec2 e = (vec2(i & 1, i >> 1) - 0.5) * 1.4 * px, c = f.xy + e; v += textureLod(tShadow, vec3(c.x, 0.8 + clamp(c.y, 0.004, 0.996) * 0.2, z + dot(e, slope)), 0.0); } return v * 0.25;
}
vec2 vogel(int i, int n, float a) { float r = sqrt((float(i) + 0.5) / float(n)), t = float(i) * 2.39996 + a; return r * vec2(cos(t), sin(t)); }
float sunVis(vec3 P, vec3 N, float rnd, int nb, int np) {                     // 葉子、頭髮、布：表面不平，往外挪一點再比
    vec3 q = (uSunVP * vec4(P + N * (uShadow.x * 1.6), 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return 1.0;
    float span = uShadow.x * uShadow.y, a = rnd * 6.2831853, rb = 0.35 / span, sum = 0.0, cnt = 0.0;      // 找遮擋的範圍：35 公分（15 公尺外的樹梢）
    for (int i = 0; i < nb; i++) { float d = textureLod(tShadowD, shUV(q.xy + vogel(i, nb, a) * rb), 0.0).r, dz = (q.z - d) * uShadow.z; if (dz > 0.02) { sum += dz; cnt += 1.0; } }
    if (cnt < 0.5) return 1.0;
    float r = clamp(sum / cnt * uSun.w, uShadow.x * 1.3, 0.6) / span, v = 0.0, bias = (0.01 + r * span * 0.35) / uShadow.z;
    for (int i = 0; i < np; i++) v += textureLod(tShadow, vec3(shUV(q.xy + vogel(i, np, a + 1.3) * r), q.z - bias), 0.0);
    return v / float(np);
}
// 實心的東西：N 是表面真正的朝向。拿來比的深度沿著表面的平面走到那一格的正中間，所以斜照的牆不會擋到自己，貼著的影子也不會浮起來
float sunFlat(vec3 P, vec3 N, float rnd, int nb, int np) {
    vec3 q = (uSunVP * vec4(P + N * 0.002, 1.0)).xyz;
    ivec2 top = ivec2(uShadow.y) - 1; float span = uShadow.x * uShadow.y, a = rnd * 6.2831853, sum = 0.0, cnt = 0.0; vec3 nl = mat3(uSunVP) * N; float nz = -nl.z * uShadow.z; nz = nz < 0.0 ? min(nz, -0.05) : max(nz, 0.05); vec2 slope = nl.xy * span * span / nz / uShadow.z; if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return sunFar(q, slope);
    for (int i = 0; i < nb; i++) { vec2 e = vogel(i, nb, a); e *= length(e) * 0.35; ivec2 t = clamp(ivec2((q.xy + e / span) * uShadow.y), ivec2(0), top); float dz = (q.z + dot((vec2(t) + 0.5) / uShadow.y - q.xy, slope) - texelFetch(tShadowD, t, 0).r) * uShadow.z; if (dz > 0.014 + 0.11 * length(e)) { sum += dz; cnt += 1.0; } }      // 越靠中間找得越密：細細的柱子才不會漏掉
    if (cnt < 0.5) return 1.0;
    float r = clamp(sum / cnt * uSun.w, uShadow.x * 1.1, 0.6) / span, v = 0.0, bias = (0.006 + r * span * 0.25) / uShadow.z;
    for (int i = 0; i < np; i++) { ivec2 t = clamp(ivec2((q.xy + vogel(i, np, a + 1.3) * r) * uShadow.y), ivec2(0), top); v += step(q.z + dot((vec2(t) + 0.5) / uShadow.y - q.xy, slope) - bias, texelFetch(tShadowD, t, 0).r); }
    return v / float(np);
}
float sunVis1(vec3 P) { vec3 q = (uSunVP * vec4(P, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.0))) || any(greaterThan(q.xy, vec2(1.0)))) return 1.0; return textureLod(tShadow, vec3(shUV(q.xy), q.z - 0.0005), 0.0); }
// 霧裡的光柱：太陽是一個圓盤，擋住的東西離得越遠，光柱的邊越柔。s：圓盤裡的一點（每一步換一個，時間累積會抹平）
// 沒探到擋住的東西也要抽一次（當作八公尺外有東西）：如果直接算全亮，稀疏的樹冠會多漏一倍的光
float sunVis1(vec3 P, vec2 s) {
    vec3 q = (uSunVP * vec4(P, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return 1.0; float k = uSun.w / (uShadow.x * uShadow.y);
    float d = min(textureLod(tShadowD, shUV(q.xy), 0.0).r, textureLod(tShadowD, shUV(q.xy + s.yx * (k * 8.0)), 0.0).r), dz = (q.z - d) * uShadow.z; return textureLod(tShadow, vec3(shUV(q.xy + s * (k * (dz < 0.05 ? 8.0 : dz))), q.z - 0.0005), 0.0);
}
#ifdef CAST
// 會動的東西的影子：近、清楚；擋住的東西離得越遠邊緣越軟
uniform highp sampler2DShadow tCastS; uniform highp sampler2D tCastD;
float castVis1(vec3 P) { if (uCast.y <= 0.0) return 1.0; vec3 q = (uCastVP * vec4(P, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.0))) || any(greaterThan(q.xy, vec2(1.0)))) return 1.0; return textureLod(tCastS, vec3(q.xy, min(q.z, 1.0) - 0.0005), 0.0); }      // 霧用的：問一次就好
// N：表面真正的法線（不含凹凸）。拿來比的深度沿著表面的平面走，所以只差幾毫米的兩層布也分得開，又不會自己擋到自己
// thin：這裡靠近髮根（0–1）。影子圖的一格比髮絲寬很多，稀疏的地方會被當成整片不透光，髮際線外面多一圈硬邊；改成照頭髮有多厚漸漸變暗（同 castThick）
float castVis(vec3 P, vec3 N, float rnd, int nb, int np, float thin) {
    if (uCast.y <= 0.0) return 1.0; vec3 q = (uCastVP * vec4(P + N * 0.0006, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.004))) || any(greaterThan(q.xy, vec2(0.996))) || q.z > 1.0) return 1.0;
    ivec2 top = ivec2(uCast.y) - 1; float span = uCast.x * uCast.y, a = rnd * 6.2831853, sum = 0.0, cnt = 0.0; vec3 nl = mat3(uCastVP) * N; float nz = -nl.z * uCast.z; nz = nz < 0.0 ? min(nz, -0.06) : max(nz, 0.06); vec2 slope = nl.xy * span * span / nz / uCast.z;      // 影子圖上挪一點，同一個平面的深度差多少
    for (int i = 0; i < nb; i++) { ivec2 t = clamp(ivec2((q.xy + vogel(i, nb, a) * (0.03 / span)) * uCast.y), ivec2(0), top); float d = texelFetch(tCastD, t, 0).r, dz = (q.z + dot((vec2(t) + 0.5) / uCast.y - q.xy, slope) - d) * uCast.z; if (dz > 0.0042) { sum += dz; cnt += 1.0; } }
    if (cnt < 0.5) return 1.0;
    float r = clamp(sum / cnt * uSun.w, uCast.x * 0.9, 0.06) / span, v = 0.0, bias = (0.003 + r * span * 0.12) / uCast.z;
    for (int i = 0; i < np; i++) { ivec2 t = clamp(ivec2((q.xy + vogel(i, np, a + 1.3) * r) * uCast.y), ivec2(0), top); float z = q.z + dot((vec2(t) + 0.5) / uCast.y - q.xy, slope), d = texelFetch(tCastD, t, 0).r; v += mix(step(z - bias, d), exp(-60.0 * max(0.0, (z - d) * uCast.z - 0.003)), thin); }
    return v / float(np);
}
// 光要穿過多厚的頭髮才到得了這裡：越厚越暗（頭髮不是一片不透光的板子）
float castThick(vec3 P, float rnd, int np, float k) {
    if (uCast.y <= 0.0) return 1.0; vec3 q = (uCastVP * vec4(P, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.004))) || any(greaterThan(q.xy, vec2(0.996)))) return 1.0;
    float a = rnd * 6.2831853, v = 0.0; for (int i = 0; i < np; i++) v += exp(-k * max(0.0, (q.z - textureLod(tCastD, q.xy + vogel(i, np, a) * (0.006 / (uCast.x * uCast.y)), 0.0).r) * uCast.z - 0.002)); return v / float(np);
}
#endif
