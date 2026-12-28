// 亮的表面照出周圍：先在畫面上沿著反射的方向找（畫面上有的才找得到），找不到就看附近的環境圖
uniform highp sampler2DArray tEnv; uniform highp sampler2D tSeen;            // tSeen：已經算好的畫面。光照那一道拿上一格的；玻璃和水拿這一格不透明的東西（NOW）
const float ZN = 0.06, ZF = 1000.0, EB = 1.25;                                // 近、遠（render.cpp 的 NEAR、FAR）；環境圖往外多畫的一圈（env.frag 也用）
float linZ(float z) { return 2.0 * ZN * ZF / (ZF + ZN - (2.0 * z - 1.0) * (ZF - ZN)); }
vec4 envTap(int k, vec3 d, float lod) { return textureLod(tEnv, vec3(octEnc(d) / EB * 0.5 + 0.5, float(k)), lod); }
#ifdef NOW
vec3 envCol(int k, vec3 d, float lod, float s) { return envTap(k, d, lod).rgb; }      // 毛玻璃（path.glsl）是把法線歪一圈，歪多少有上限（0.8 × 粗糙度²），沒有尾巴：一半的光落在 0.69 × 粗糙度² 以內，所以 clear.frag 把粗糙度乘 0.83。照漆面的樣子糊，亮的天空會混進整片門玻璃
#else
// 斜斜看的時候，反光散開的形狀是扁的：沿著看過去的方向一樣寬，垂直的方向只剩 N·V 倍。當成圓的一團去糊，牆頭上的天空會糊進來，柱子、牆、桌面斜著看就發白。所以照窄的那一邊糊，再沿著長的那一邊取兩點，短的取一點（每一格、每一點錯開，前後幾格平均起來是連續的）
// s：撞到的地方離這個表面多遠、離圖多遠，兩個的比。貼著的東西，反光散開的那一塊在圖上只有這麼一點點
vec3 envAx = vec3(0.0); float envXi = 0.0;                                    // 長的那一邊的方向和一半的長度（弧度）；這一點錯開多少（±1/2）
vec3 envCol(int k, vec3 d, float lod, float s) { vec3 x = envAx * s; lod += log2(s); bool two = dot(x, x) > 4e-3; vec3 c = envTap(k, normalize(d + x * (two ? envXi + 0.5 : 2.0 * envXi)), lod).rgb; if (two) c = 0.5 * (c + envTap(k, normalize(d + x * (envXi - 0.5)), lod).rgb); return lod < 0.5 ? c : mix(c, envTap(k, d, lod + 1.7).rgb, 0.2); }      // 粗糙的反光中間集中、外圍還有一圈很寬的尾巴
#endif
#ifndef ENVN
#define ENVN 12
#endif
// 環境圖是站在別的地方畫的：從 P 沿著 R 走，走到比圖上記的還遠的地方，就是打到了，或是走到某個東西後面去了。深度接得起來才是打到。a：可信幾成
// 圖上記的是「1／距離」：平面在圖上才會是直的，地平線附近也插得準；天空是 0
float envInv(int k, vec3 X) { return envTap(k, X, 0.0).a; }
// 圖就站在旁邊、東西在很遠的地方（far > 1）：樹葉、欄杆一格裡有打到也有穿過去，照原來的格子找，車頂上的樹會碎成一塊一塊。位置差一點方向幾乎一樣，所以拿糊一點的深度找，也不必管是不是剛好在邊上
float envFar(int k, vec3 X, float far) { return envTap(k, X, clamp(log2(far) * 2.0, 0.0, 3.0)).a; }
bool envEdge(int k, vec3 d, float r) {                                        // 剛好在某個東西的邊上：那裡的深度是兩邊混出來的，不是真的表面
    vec2 q = (octEnc(d) / EB * 0.5 + 0.5) * float(textureSize(tEnv, 0).x) - 0.5; ivec2 b = ivec2(floor(q)), m = textureSize(tEnv, 0).xy - 1; vec4 v; for (int i = 0; i < 4; i++) v[i] = texelFetch(tEnv, ivec3(clamp(b + ivec2(i & 1, i >> 1), ivec2(0), m), k), 0).a;
    float lo = min(min(v.x, v.y), min(v.z, v.w)), hi = max(max(v.x, v.y), max(v.z, v.w)); if (hi > lo * 1.5 + 0.03) return true;
#ifdef NOW
    return false;                                                             // 玻璃和水面每次取樣歪一點點，平均起來不會花；樹葉的邊當成撞到反而比較像
#else
    // 遠一點的東西，差五成以內也可能是輪廓（路燈柱、牆角：反射的線只是從後面經過）。四格裡差最多的那一對，沿著同一條線再往兩邊各看一格：斜斜的一面，外面兩邊會照樣變下去；輪廓只跳這一階，外面有一邊是平的。樹葉每一格都不一樣，多半照舊
    if (hi * r < 1.015 + 0.05 / r || hi - lo < 0.05 * hi) return false; vec4 e = vec4(v.y - v.x, v.w - v.z, v.z - v.x, v.w - v.y), z = abs(e); int i = z.x > z.y ? 0 : 1, j = z.z > z.w ? 2 : 3; if (z[j] > z[i]) i = j;
    ivec2 s = i < 2 ? ivec2(1, 0) : ivec2(0, 1), p = b + (i == 1 ? ivec2(0, 1) : i == 3 ? ivec2(1, 0) : ivec2(0)); int o = p.x - b.x + (p.y - b.y) * 2; float n0 = v[o], n1 = v[o + (i < 2 ? 1 : 2)], w = sign(e[i]), d0 = w * (n0 - texelFetch(tEnv, ivec3(clamp(p - s, ivec2(0), m), k), 0).a), d2 = w * (texelFetch(tEnv, ivec3(clamp(p + 2 * s, ivec2(0), m), k), 0).a - n1);
    return min(abs(d0), abs(d2)) < 0.25 * z[i] && max(d0, d2) < 0.3 * z[i];
#endif
}
// 這個地方烘好的光（有接空間光點的那一道先填好；w 是 -1：不知道）。室內的玻璃，每一張環境圖都在外面：反射的線一離開看得到的範圍就不知道撞到什麼了，不能當成一路通到天空
vec4 envIn = vec4(0.0, 0.0, 0.0, -1.0); float envOut = 1.0;                    // rgb：往反射的方向看大概多亮；w：那個方向看得到幾成天空；envOut：這個地方幾成露天
float envLess = 0.0;                                                          // 這個地方圍起來幾成。看不到這裡的環境圖（站在巷子外、屋簷外畫的）多半說那個方向是天空：比自己這裡烘好的光亮一倍以上就不信，改用四周的東西（envIn.rgb，不含天空）。沒有亮那麼多就照圖，不然鉻球上的倒影會糊成一片米色
float envJit = 0.0;                                                           // 查環境圖時，出發點左右晃多寬（公尺）。門開著，門外的環境圖只看得到門廳的一塊，那一塊的邊沿著圖上一格一格的輪廓走，像鋸齒；晃一晃再平均就是柔的。只是平移，遠處的倒影不會糊
vec4 envOne(int k, vec3 P, vec3 R, float lod) {
    vec3 x = P - uEnv[k].xyz, X; float a = 0.0, l0 = length(x), near = 1.0 / (6.0 * l0 + 4.0), out1 = envIn.w < 0.0 ? 1.0 : envOut, q0 = l0 * envInv(k, x / max(l0, 1e-3)), sure = q0 > 1.1 + 0.1 / max(l0, 0.05) ? 0.25 * out1 : 1.0; if (sure < 0.004) return vec4(0.0); bool was = true, beg = sure == 1.0;      // was：在什麼東西後面，或是還沒離開出發的那個表面（beg）
    float e0 = max(q0 - 1.0, 0.0) * l0;                                       // 出發的地方和圖上差多少（公尺）：貼著它走的時候，要比它再深才算撞到東西
    for (int i = 1; i <= ENVN; i++) {
        float u = float(i) / float(ENVN), t = 50.0 * u * u * u, r; X = x + R * t; r = length(X); float q = r * envFar(k, X / r, r * near); bool in1 = q > (was ? 0.97 - 0.03 / r : 1.02 + 0.015 / r), thru = beg && (q - 1.0) * r > e0 + 0.02 * r + 0.015;      // q > 1：比圖上記的遠。thru：還貼著出發的表面就到了別的東西後面（牆角：貼著這面牆照出去，馬上碰到另一面）。中間也撞到了，不然會一路穿過去，照出牆後面的天空
        if (in1 && (thru || !was)) { float g = thru ? e0 : 0.0;      // 斜斜地看過去的牆，位置差一點深度就差很多：折半要夠多次，不然撞到了也會當成接不起來
            float lo = a, hi = t; for (int j = 0; j < 8; j++) { float m = 0.5 * (lo + hi); X = x + R * m; r = length(X); if ((r * envFar(k, X / r, r * near) - 1.0) * r > g + 0.02 * r + 0.015) hi = m; else lo = m; }
            X = x + R * hi; r = length(X); float e = (r * envFar(k, X / r, r * near) - 1.0) * r - g; if (e < 0.04 + 0.05 * r + 2.0 * (hi - lo) && (r > 14.0 && r * near > 1.0 || !envEdge(k, X / r, r))) {      // 要走到比那一面深一截才算撞到，所以這裡已經過頭了（離圖八公尺就多 17 公分，照到的會是旁邊的窗）：往回看一點，照深度變的快慢退回剛碰到的地方
                float h = min(0.06 * r + 0.045, hi), r2 = length(X -= R * h); hi -= clamp(e * h / max(1e-4, e + g - (r2 * envFar(k, X / r2, r2 * near) - 1.0) * r2), 0.0, 2.0 * h); X = x + R * max(hi, 0.0); r = length(X); return vec4(envCol(k, X / r, lod, clamp(hi / r, 0.02, 1.0)), sure);
            } sure *= 0.4 * out1; if (sure < 0.004) return vec4(0.0);
        }
        beg = beg && in1 && !thru; was = in1; a = t;
    }
    return vec4(envCol(k, normalize(x + R * 200.0), lod, 1.0), was ? 0.0 : sure);
}
vec3 envSee(vec3 P, vec3 R, float lod) {
    vec3 sky = skyL(R); int n = int(uSkyX.z), near = 0; if (n < 1) return mix(uSkyAvg.rgb * 0.25, sky, smoothstep(-0.05, 0.05, R.y)); float w[4], s = 0.0; for (int k = 0; k < 4; k++) { vec3 e = P - uEnv[k].xyz; w[k] = k < n ? 1.0 / sq(0.3 + dot(e, e)) : 0.0; s += w[k]; if (w[k] > w[near]) near = k; }
    vec3 f = envIn.w < 0.0 ? mix(envTap(near, R, 4.0).rgb, sky, smoothstep(-0.03, 0.03, R.y)) : mix(envIn.rgb, sky, envIn.w); vec4 c = vec4(f, 1.0) * 0.004; for (int k = 0; k < n; k++) { float x = w[k] / s; if (x < 0.03) continue; vec4 e = envOne(k, P, R, lod); c += vec4(e.rgb, 1.0) * (x * e.a); }
    if (c.a < 0.03) for (int k = 0; k < n; k++) if (w[k] < 0.03 * s) { vec4 e = envOne(k, P, R, lod); c += vec4(e.rgb, 1.0) * (0.3 * e.a); }      // 近的都看不到（圖貼著一根柱子，柱子後面一整片）：問遠一點的，總比當成天空好
    float o = 1.0 - sat(c.a); c.rgb /= c.a; return mix(c.rgb, envIn.rgb, envLess * o * (1.0 - min(1.0, sq1(2.0 * luma(f) / max(1e-5, luma(c.rgb))))));      // 每一張都看不到的地方：往上是天空，往下是那個方向大概的顏色；知道這裡烘好的光（envIn）就用它
}
vec3 march(vec3 P, vec3 D, float rnd) {                                      // 回傳：打到的東西在畫面上哪裡、可信幾成
    vec4 a = uVP * vec4(P, 1.0), b = uVP * vec4(D, 0.0), q; float far = clamp(a.w * 2.5, 2.0, 40.0), t0 = 0.0; if (b.w < 0.0) far = min(far, (a.w - ZN * 1.5) / -b.w); if (far <= 0.0) return vec3(0.0);
    for (int i = 0; i < STEPS; i++) {
        float u = (float(i) + 0.3 + 0.7 * rnd) / float(STEPS), t = far * u * u; q = a + b * t; vec2 s = q.xy / q.w * 0.5 + 0.5; if (any(lessThan(s, vec2(0.0))) || any(greaterThanEqual(s, vec2(1.0)))) break;
        float dz = q.w - linZ(texelFetch(tDepth, ivec2(s * uRes.xy), 0).r); if (dz > 0.0 && dz < 0.03 + 0.015 * q.w + (abs(b.w) + 0.3) * (t - t0)) {
            float t1 = t; for (int j = 0; j < 5; j++) { float m = 0.5 * (t0 + t), d; q = a + b * m; s = q.xy / q.w * 0.5 + 0.5; d = q.w - linZ(texelFetch(tDepth, ivec2(s * uRes.xy), 0).r); if (d > 0.0) { t = m; dz = d; } else t0 = m; }
            if (dz > 0.04 + 0.008 * q.w + 2.0 * abs(b.w) * (t - t0)) { t0 = t1; continue; }      // 往回細找，一進到它的輪廓就已經在它後面一大截：反射的線只是從後面經過，沒有打到（售票亭側面的玻璃上會有一抹白色，是窗口那塊牌子）
            vec2 e = min(s, 1.0 - s); return vec3(s, dot(octDec(texelFetch(tNr, ivec2(s * uRes.xy), 0).xy * 2.0 - 1.0), D) > 0.15 ? 0.0 : smoothstep(0.0, 0.07, min(e.x, e.y))); }      // 打到的那一面背對我們：畫面上看到的不是它
        t0 = t;
    }
    return vec3(0.0);
}
vec4 seenAt(vec3 P, vec3 D, float rnd) {                                     // 從 P 往 D，畫面上找到的東西多亮；a：可信幾成（0：畫面上找不到）
    vec3 h = uSkyX.w > 0.0 ? march(P, D, rnd) : vec3(0.0); if (h.z <= 0.0) return vec4(0.0);
#ifdef NOW
    vec2 p = h.xy;
#else
    vec4 q = uPrevVP * vec4(worldAt(h.xy, texelFetch(tDepth, ivec2(h.xy * uRes.xy), 0).r), 1.0); vec2 p = q.xy / q.w * 0.5 + 0.5; if (any(lessThan(p, vec2(0.0))) || any(greaterThan(p, vec2(1.0)))) return vec4(0.0);
#endif
    return vec4(textureLod(tSeen, p, 0.0).rgb, h.z);
}
// 先在畫面上找，沒有整個蓋住才去查環境圖（查一次要走好幾步，最多四張，很貴）；下面的 mirror 也一樣
vec4 look(vec3 P, vec3 D, vec3 De, float lod, float occ, float rnd) { vec4 h = seenAt(P, D, rnd); return mix(vec4(h.a < 1.0 && occ > 0.0 ? envSee(P, De, lod) * occ : vec3(0.0), 0.0), vec4(h.rgb, 1.0), h.a); }      // 從 P 往 D 看出去有多亮。De：環境圖用的方向（粗糙的表面看整片的中間）
vec3 vndf(vec3 V, float a, vec2 u) {                                          // 看得到的微小面裡挑一個（同 path.glsl）；V 在切空間
    vec3 Vh = normalize(vec3(a * V.xy, V.z)); float l = dot(Vh.xy, Vh.xy); vec3 T1 = l > 0.0 ? vec3(-Vh.y, Vh.x, 0) / sqrt(l) : vec3(1, 0, 0), T2 = cross(Vh, T1); float r = sqrt(u.x), p = 2.0 * PI * u.y, t1 = r * cos(p), t2 = r * sin(p), s = 0.5 * (1.0 + Vh.z);
    t2 = (1.0 - s) * sqrt(max(0.0, 1.0 - t1 * t1)) + s * t2; vec3 Nh = t1 * T1 + t2 * T2 + sqrt(max(0.0, 1.0 - t1 * t1 - t2 * t2)) * Vh; return normalize(vec3(a * Nh.xy, max(1e-6, Nh.z)));
}
float envLod(float a) { return clamp(log2(max(1.0, a * 0.86 * float(textureSize(tEnv, 0).x))), 0.0, 5.0); }      // a：GGX 的寬度。一半的反光落在 2a 弧度以內
#ifdef NOW
const float A0 = 0.004, L0 = 1.0;                                            // 玻璃和水面是真的鏡子，但是環境圖一格約一度：每次取樣歪一點點，累積起來才不會看到一格一格的
#else
const float A0 = 0.03, L0 = 0.0;                                             // 金屬和亮漆最亮也有一點點散（同 path.glsl）
#endif
#ifndef RAYS
#define RAYS 4
#endif
// n：一格取幾條。不動的東西一條就夠（r：這一點、這一格的亂數），前後幾格會平均起來。會動的東西平均不起來（旁邊幾點剛好一樣亮的時候，前幾格的平均就被當成過期的丟掉），會變成一粒一粒的方塊：
// 改成同一格取好幾條，而且相鄰 3×3 點分工，九點合起來是一整套分布均勻的方向，taa.frag 再把這九點平均。mirrorErr：這幾條差得多不多（亮度），差很多的地方才需要平均
float mirrorErr = 0.0;
vec4 mirror(vec3 P, vec3 Ng, vec3 N, vec3 V, float rough, float occ, vec2 r, int n) {
    float a = max(A0, rough * rough); vec3 R = reflect(-V, N), T = normalize(abs(N.y) < 0.99 ? cross(N, vec3(0, 1, 0)) : vec3(1, 0, 0)), B = cross(N, T), v = vec3(dot(V, T), dot(V, B), max(1e-3, dot(V, N))), Rn = dot(R, Ng) <= 0.0 ? normalize(R + Ng * (0.02 - dot(R, Ng))) : R, o = P + Ng * (0.003 + 0.0015 * distance(P, uCam.xyz)); vec4 far = vec4(0.0), s = vec4(0.0); ivec2 cell = ivec2(gl_FragCoord.xy) % 3; float q = 0.0, k0 = float(cell.x + cell.y * 3) + 9.0 * float(n) * mod(uMisc.y, 64.0);
    for (int i = 0; i < n; i++) {
        float k = k0 + 9.0 * float(i); vec2 u = n > 1 ? fract((k + 0.5) * vec2(0.7548777, 0.5698403)) : r; vec3 h = vndf(v, a, u), D = reflect(-V, T * h.x + B * h.y + N * h.z); if (dot(D, Ng) <= 0.0) D = R; vec4 c = seenAt(o, D, n > 1 ? fract(k * 0.6180340) : fract(r.x * 17.0 + r.y * 5.0)); if (i == 0 && occ > 0.0 && (n > 1 || c.a < 1.0)) {
            vec3 E = Rn; float al = a;
#ifdef NOW
            if (rough < 0.1) E = D;
#else
            vec3 up = N - Rn * dot(N, Rn); float nv = max(0.0, v.z), lo = min(2.0 * a, nv); envAx = up * (a + 0.5 * lo); envXi = u.y - 0.5; E = normalize(E + up * (a - 0.5 * lo)); al = a * max(nv, 0.15);      // 低於表面的那一半切掉，所以中間往外偏
            if (n == 1) { vec3 w = D - Rn, e = E + w * min(1.0, 2.0 * min(a, 0.03) / max(length(w), 1e-4)); if (dot(e, Ng) > 0.01) E = normalize(e); }      // 顏色已經照粗糙度糊過，可是撞到、沒撞到只有兩種，柱子、屋頂的輪廓會是硬的、一節一節。方向也照粗糙度歪一點點，前後幾格平均起來邊就是柔的
#endif
            far.rgb = envSee(o + (T * (u.x - 0.5) + B * (u.y - 0.5)) * envJit, normalize(mix(E, N, a * a)), max(L0, envLod(al))) * occ; }
        c = mix(far, vec4(c.rgb, 1.0), c.a); s += c; q += sq1(luma(c.rgb));
    }
    s /= float(n); mirrorErr = n > 1 ? sqrt(max(0.0, q / float(n) - sq1(luma(s.rgb))) / float(n)) : 0.0; return s;
}
