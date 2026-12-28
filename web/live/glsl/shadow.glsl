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
// 同一個螺旋先算好：spin(轉多少, 一共幾個) * SPIRAL[第幾個]，一整圈只要算一次 sin 和 cos
const vec2 SPIRAL[14] = vec2[14](vec2(0.70710678, 0.00000000), vec2(-0.90308608, 0.82730619), vec2(0.13822203, -1.57508561), vec2(1.13829926, 1.48468003), vec2(-2.08889752, -0.36946873), vec2(1.97876124, -1.25877081), vec2(-0.66181600, 2.46211283), vec2(-1.26230082, -2.43034908), vec2(2.73859449, 1.00005012), vec2(-2.84899016, 1.17611865), vec2(1.37332320, -2.93495884), vec2(1.01503592, 3.23569190), vec2(-3.05905227, -1.77262495), vec2(3.58850281, -0.78908023));
mat2 spin(float a, int n) { vec2 c = vec2(cos(a), sin(a)) / sqrt(float(n)); return mat2(c.x, c.y, -c.y, c.x); }
// 找遮擋的那幾個點散在 35 公分裡，幾公分大的東西（貼著牆的藤葉、別片葉子）多半一個都碰不到，影子就整片不見。所以都沒碰到的時候，再問一次正對著的那四格（一次讀取）；有東西就當成貼得很近，照最小的範圍算
float sunVis(vec3 P, vec3 N, float rnd, int nb, int np) {                     // 葉子、頭髮、布：表面不平，往外挪一點再比
    vec3 q = (uSunVP * vec4(P + N * (uShadow.x * 1.6), 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return 1.0;
    float span = uShadow.x * uShadow.y, a = rnd * 6.2831853, rb = 0.35 / span, sum = 0.0, cnt = 0.0; mat2 A = spin(a, nb) * rb;      // 找遮擋的範圍：35 公分（15 公尺外的樹梢）
    for (int i = 0; i < nb; i++) { float d = textureLod(tShadowD, shUV(q.xy + A * SPIRAL[i]), 0.0).r, dz = (q.z - d) * uShadow.z; if (dz > 0.02) { sum += dz; cnt += 1.0; } }
    if (cnt < 0.5) { if (textureLod(tShadow, vec3(shUV(q.xy), q.z - 0.01 / uShadow.z), 0.0) > 0.999) return 1.0; cnt = 1.0; }
    float r = clamp(sum / cnt * uSun.w, uShadow.x * 1.3, 0.6) / span, v = 0.0, bias = (0.01 + r * span * 0.35) / uShadow.z; A = spin(a + 1.3, np) * r;
    for (int i = 0; i < np; i++) v += textureLod(tShadow, vec3(shUV(q.xy + A * SPIRAL[i]), q.z - bias), 0.0);
    return v / float(np);
}
// 實心的東西：N 是表面真正的朝向。拿來比的深度沿著表面的平面走到那一格的正中間，所以斜照的牆不會擋到自己，貼著的影子也不會浮起來
// 近的和遠的分開算：牆上的藤葉離牆幾公分，影子很清楚；十公尺外的樹梢，影子很糊。混在一起取平均，藤葉的影子就被糊掉了
// 後半段（在影子邊緣裡撒十四個點）故意不寫迴圈：寫成「這一種有沒有、讀一格、是不是另一種」的迴圈，顯示卡會讀一格、等一格，整道光照慢三成
#define TAP(o) (t = clamp(ivec2((q.xy + A * (o)) * uShadow.y), ivec2(0), top), (q.z + dot((vec2(t) + 0.5) / uShadow.y - q.xy, slope) - texelFetch(tShadowD, t, 0).r) * uShadow.z)
#define NEAR(d) (d > bias.x && d >= edge ? g.x : step(bias.x, d))
#define AWAY(d) (d > bias.y && d < edge ? g.y : step(bias.y, d))
float sunFlat(vec3 P, vec3 N, float rnd, int nb, int np) {
    vec3 q = (uSunVP * vec4(P + N * 0.002, 1.0)).xyz;
    ivec2 top = ivec2(uShadow.y) - 1; float span = uShadow.x * uShadow.y, a = rnd * 6.2831853; vec3 nl = mat3(uSunVP) * N; float nz = -nl.z * uShadow.z; nz = nz < 0.0 ? min(nz, -0.05) : max(nz, 0.05); vec2 slope = nl.xy * span * span / nz / uShadow.z; if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return sunFar(q, slope);
    float edge = max(0.5, uShadow.x * 1.1 / uSun.w); mat2 A = spin(a, nb); vec2 sum = vec2(0), cnt = vec2(0), has = vec2(0), see = vec2(1e-3);      // edge：多遠以內算近的（公尺）。x 是近的，y 是遠的。has／see：旁邊看得到的格子裡，這一種佔幾成（越近的格子越算數）
    for (int i = 0; i < nb; i++) { vec2 e = A * SPIRAL[i]; e *= length(e) * 0.35; ivec2 t = clamp(ivec2((q.xy + e / span) * uShadow.y), ivec2(0), top); float dz = (q.z + dot((vec2(t) + 0.5) / uShadow.y - q.xy, slope) - texelFetch(tShadowD, t, 0).r) * uShadow.z; vec2 k = dz > 0.014 + 0.11 * length(e) ? dz < edge ? vec2(1, 0) : vec2(0, 1) : vec2(0); sum += dz * k; cnt += k; float w = dot(e, e) + 4e-4; w = 1.0 / (w * w); has += w * k; see += w * (1.0 - k.yx); }      // 越靠中間找得越密：細細的柱子才不會漏掉
    if (cnt.x < 0.5 && textureLod(tShadow, vec3(shUV(q.xy), q.z - 0.008 / uShadow.z - dot(abs(slope), vec2(1.0 / uShadow.y))), 0.0) < 0.999) cnt.x = 1.0; bool both = cnt.x > 0.5 && cnt.y > 0.5;
    if (cnt.x + cnt.y < 0.5) return 1.0; vec2 r = clamp(sum / max(cnt, vec2(1.0)) * uSun.w, uShadow.x * 1.1, 0.6) / span, bias = 0.006 + r * span * 0.25; ivec2 t; A = spin(a + 1.3, both ? 9 : 14);
    vec2 r0 = both ? r : cnt.x > 0.5 ? r.xx : r.yy;                             // 只有一種：十四個點都給它。兩種都有：近的九個、遠的九個（x 是近的、y 是遠的）
    float d0 = TAP(SPIRAL[0] * r0.x), d1 = TAP(SPIRAL[1] * r0.x), d2 = TAP(SPIRAL[2] * r0.x), d3 = TAP(SPIRAL[3] * r0.x), d4 = TAP(SPIRAL[4] * r0.x),
        d5 = TAP(SPIRAL[5] * r0.x), d6 = TAP(SPIRAL[6] * r0.x), d7 = TAP(SPIRAL[7] * r0.x), d8 = TAP(SPIRAL[8] * r0.x),
        d9 = TAP((both ? SPIRAL[0] : SPIRAL[9]) * r0.y), d10 = TAP((both ? SPIRAL[1] : SPIRAL[10]) * r0.y), d11 = TAP((both ? SPIRAL[2] : SPIRAL[11]) * r0.y), d12 = TAP((both ? SPIRAL[3] : SPIRAL[12]) * r0.y), d13 = TAP((both ? SPIRAL[4] : SPIRAL[13]) * r0.y);
    if (!both) { float b = cnt.x > 0.5 ? bias.x : bias.y; return 1.0 - (step(b, d0) + step(b, d1) + step(b, d2) + step(b, d3) + step(b, d4) + step(b, d5) + step(b, d6) + step(b, d7) + step(b, d8) + step(b, d9) + step(b, d10) + step(b, d11) + step(b, d12) + step(b, d13)) / 14.0; }
    float d14 = TAP(SPIRAL[5] * r.y), d15 = TAP(SPIRAL[6] * r.y), d16 = TAP(SPIRAL[7] * r.y), d17 = TAP(SPIRAL[8] * r.y);
    // 影子圖一格只記得最靠近太陽的那一層：被另一種蓋住的，不知道底下有沒有這一種，照旁邊的猜。當成沒有的話，樹影底下燈柱的影子會裂開
    vec2 g = has / see; float hit0 = NEAR(d0) + NEAR(d1) + NEAR(d2) + NEAR(d3) + NEAR(d4) + NEAR(d5) + NEAR(d6) + NEAR(d7) + NEAR(d8),
        hit1 = AWAY(d9) + AWAY(d10) + AWAY(d11) + AWAY(d12) + AWAY(d13) + AWAY(d14) + AWAY(d15) + AWAY(d16) + AWAY(d17);
    return (1.0 - hit0 / 9.0) * (1.0 - hit1 / 9.0);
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
uniform highp sampler2D tCastD;
#ifdef ONCE
uniform highp sampler2DShadow tCastS;
float castVis1(vec3 P) { if (uCast.y <= 0.0) return 1.0; vec3 q = (uCastVP * vec4(P, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.0))) || any(greaterThan(q.xy, vec2(1.0)))) return 1.0; return textureLod(tCastS, vec3(q.xy, min(q.z, 1.0) - 0.0005), 0.0); }      // 霧用的：問一次就好
#endif
#ifdef VEIL
// 頭髮擋掉多少太陽：這條光線上的髮絲加起來蓋住幾層（veil.frag.glsl 疊的）。這時候 tCastD 裡沒有頭髮：一根一根當成不透光的，臉上會是一條一條黑的
uniform highp sampler2D tVeil;
float veil(vec3 P) { return uCast.y <= 0.0 ? 1.0 : exp(-textureLod(tVeil, (uCastVP * vec4(P, 1.0)).xy, 0.0).r); }
#endif
// N：表面真正的法線（不含凹凸）。拿來比的深度沿著表面的平面走，所以只差幾毫米的兩層布也分得開，又不會自己擋到自己
// skin：皮膚的光會從旁邊滲進來，影片的影子光線是離開表面、再沿著光走六公釐才開始找，近的不算擋住。明暗交界那一圈幾乎和光平行，影子圖的格子和一片一片的三角形都會露出來：
// 越靠近交界，起點離表面越遠（一公釐到兩公釐，再加一格）。凸的臉頰、下顎就碰不到自己，讓法線平順地暗下去；凹的地方（鼻翼旁、鼻孔）照樣有影子
float castVis(vec3 P, vec3 N, float rnd, int nb, int np, bool skin) {
    if (uCast.y <= 0.0) return 1.0; vec3 q = (uCastVP * vec4(P + N * (skin ? 0.001 + uCast.x * (1.0 - smoothstep(0.0, 0.3, dot(N, uSun.xyz))) : 0.0006), 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.004))) || any(greaterThan(q.xy, vec2(0.996))) || q.z > 1.0) return 1.0;
    ivec2 top = ivec2(uCast.y) - 1; float span = uCast.x * uCast.y, a = rnd * 6.2831853, sum = 0.0, cnt = 0.0; mat2 A = spin(a, nb); vec3 nl = mat3(uCastVP) * N; float nz = -nl.z * uCast.z; nz = skin ? max(nz, 0.3) : nz < 0.0 ? min(nz, -0.06) : max(nz, 0.06); vec2 slope = nl.xy * span * span / nz / uCast.z;      // 影子圖上挪一點，同一個平面的深度差多少
    for (int i = 0; i < nb; i++) { vec2 e = A * SPIRAL[i]; e *= length(e) * dot(e, e) * 0.034; ivec2 t = clamp(ivec2((q.xy + e / span) * uCast.y), ivec2(0), top); float dz = (q.z + dot((vec2(t) + 0.5) / uCast.y - q.xy, slope) - texelFetch(tCastD, t, 0).r) * uCast.z; if (dz > (skin ? 0.006 : 0.0042) && length(e) < dz * uSun.w * 1.5 + 2.0 * uCast.x) { sum += dz; cnt += 1.0; } }      // 越靠中間找得越密：鼻子、手指這種小東西的影子才不會漏掉。離得太遠、擋不到這一點的不算
    if (cnt < 0.5) return 1.0;
    float r = clamp(sum / cnt * uSun.w, uCast.x * (skin ? 1.4 : 0.9), 0.06) / span, v = 0.0, bias = 0.003 + r * span * 0.12; A = spin(a + 1.3, np) * r;
    for (int i = 0; i < np; i++) { ivec2 t = clamp(ivec2((q.xy + A * SPIRAL[i]) * uCast.y), ivec2(0), top); float dz = (q.z + dot((vec2(t) + 0.5) / uCast.y - q.xy, slope) - texelFetch(tCastD, t, 0).r) * uCast.z; v += skin ? 1.0 - smoothstep(0.0045, 0.0045 + bias, dz) : step(dz, bias); }
    return v / float(np);
}
#ifdef THICK
// 光要穿過多厚的頭髮才到得了這裡：越厚越暗（頭髮不是一片不透光的板子）。tCastD 是頭髮連身體，tBody 只有身體：隔著鼻子、耳朵、下巴就照不到，它們再薄也不透光
uniform highp sampler2D tBody;
float castThick(vec3 P, float rnd, int np, float k) {
    if (uCast.y <= 0.0) return 1.0; vec3 q = (uCastVP * vec4(P, 1.0)).xyz; if (any(lessThan(q.xy, vec2(0.004))) || any(greaterThan(q.xy, vec2(0.996)))) return 1.0;
    float a = rnd * 6.2831853, v = 0.0, t = 0.003 + uCast.x; mat2 A = spin(a, np) * (1.0 / (uCast.x * uCast.y)); for (int i = 0; i < np; i++) { vec2 e = A * SPIRAL[i]; v += exp(-k * max(0.0, (q.z - textureLod(tCastD, q.xy + e * 0.006, 0.0).r) * uCast.z - 0.002)) * (1.0 - smoothstep(t, 2.0 * t, (q.z - textureLod(tBody, q.xy + e * max(0.002, uCast.x), 0.0).r) * uCast.z)); } return v / float(np);
}
#endif
#endif
