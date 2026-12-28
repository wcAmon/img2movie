#include "frame.glsl"
#include "screen.glsl"
#define CAST
#include "shadow.glsl"
uniform highp sampler2D tAO, tFog, tSkyA;
#include "skyl.glsl"
#include "stars.glsl"
#include "fogod.glsl"
#ifdef LAMPS
#include "lamps.glsl"
#endif
#ifdef GLOSS
#include "envspec.glsl"
#include "mirror.glsl"
#endif
#ifndef DBG
#define DBG 0
#endif
out vec4 oC;
uniform highp sampler2D tUnder; uniform vec4 uUnder;                           // 會動的東西擋住地面多少天空光（under.frag.glsl）；那張圖的正中間在哪、1/半寬、半寬（0：沒有）
float under(vec3 P, vec3 N, float sun) {                                      // 朝上的地面才算；比地面高的（桌上、牆頭）不算。擋住天空的衣服自己也會把光反回地面：這裡晒得到太陽，對著這裡的那一面多半也晒得到，反得多；影子裡只反一成半（《遺跡》裙子底下、兩腳中間的地面，五百多塊和影片比出來的）
    if (uUnder.w <= 0.0) return 1.0; vec2 u = (P.xz - uUnder.xy) * uUnder.z * 0.5 + 0.5, m = min(u, 1.0 - u); float e = min(m.x, m.y); if (e <= 0.0) return 1.0;
    vec2 g = textureLod(tUnder, u, 0.0).rg; return mix(1.0, mix(g.r, 1.0, mix(0.15, 0.5, sun)), smoothstep(0.2, 0.8, N.y) * (1.0 - smoothstep(0.12, 0.5, abs(P.y - g.g))) * smoothstep(0.0, 0.1, e));
}
// 貼近鏡頭的葉子，壓在它上面的那一片的影子。影子圖一格一公分多，又要讓開自己，兩三公分外的葉子擋不到它，該在影子裡的地方也有太陽的反光，看起來發白。
// 從這一點朝太陽在畫面上走八步（九公分），有東西剛好在前面（兩公分以內）就是被擋住。只看得到畫面上有的東西，所以只用在朝著鏡頭、曬得到太陽的那一面
float leafOn(vec3 P, vec3 L, float rnd) {
    for (int i = 0; i < 8; i++) {
        float t = 0.004 + 0.011 * (float(i) + rnd); vec4 q = uVP * vec4(P + L * t, 1.0); vec2 s = q.xy / q.w * 0.5 + 0.5; if (q.w < 0.05 || any(lessThan(s, vec2(0.0))) || any(greaterThanEqual(s, vec2(1.0)))) return 1.0;
        float d = q.w - 1.0 / (uInvVP[2][3] * (texelFetch(tDepth, ivec2(s * uRes.xy), 0).r * 2.0 - 1.0) + uInvVP[3][3]); if (d > 0.002 + 0.1 * t && d < 0.022) return 0.0;
    }
    return 1.0;
}
float ggxD(float nh, float a) { float a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
float smithV(float nl, float nv, float a) { float a2 = a * a; return 0.5 / max(1e-6, nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2)); }
vec3 shine(vec3 F0, float a, vec3 N, vec3 V, vec3 L, float nl, float nv) { vec3 H = normalize(L + V); float nh = sat(dot(N, H)), lh = sat(dot(L, H)); return (F0 + (1.0 - F0) * pow(1.0 - lh, 5.0)) * (min(ggxD(nh, a) * smithV(nl, nv, a), 60.0) * nl); }
vec3 flatN(ivec2 px, float z, vec3 P, vec3 N) {                               // 表面真正的朝向（不含凹凸）：從畫面上的深度算，每一邊挑比較接得起來的那個鄰居
    ivec2 m = ivec2(uRes.xy) - 1; float l = texelFetch(tDepth, max(px - ivec2(1, 0), ivec2(0)), 0).r, r = texelFetch(tDepth, min(px + ivec2(1, 0), m), 0).r, d = texelFetch(tDepth, max(px - ivec2(0, 1), ivec2(0)), 0).r, u = texelFetch(tDepth, min(px + ivec2(0, 1), m), 0).r; vec2 c = vec2(px) + 0.5;
    bool L = abs(l - z) < abs(r - z), D = abs(d - z) < abs(u - z); vec3 x = worldAt((c + vec2(L ? -1.0 : 1.0, 0.0)) * uRes.zw, L ? l : r) - P, y = worldAt((c + vec2(0.0, D ? -1.0 : 1.0)) * uRes.zw, D ? d : u) - P, g = cross(x, y); if (L != D) g = -g;
    float k = dot(g, g); if (k < 1e-24) return N; g /= sqrt(k); if (dot(g, uCam.xyz - P) < 0.0) g = -g; return dot(g, N) < 0.5 ? N : g;
}
// 霧放大回來：四個格子裡挑距離差不多的，不然前景的輪廓外面會糊一圈
vec3 fogAt(ivec2 px, float L) {
    vec2 q = vec2(px - fogOff()) / FOG_DIV, b = floor(q), f = q - b; ivec2 hi = textureSize(tFog, 0) - 1; vec4 s = vec4(0.0);
    for (int i = 0; i < 4; i++) { vec2 e = vec2(i & 1, i >> 1), g = mix(1.0 - f, f, e); vec4 v = texelFetch(tFog, clamp(ivec2(b + e), ivec2(0), hi), 0); float r = (v.a - L) / L; s += vec4(v.rgb, 1.0) * ((g.x * g.y + 0.004) / (r * r + 2e-3)); }
    return s.rgb / s.a;
}
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy); float z = texelFetch(tDepth, px, 0).r; vec2 uv = gl_FragCoord.xy * uRes.zw; vec3 P = worldAt(uv, z), o = uCam.xyz, V = normalize(o - P); float dist = distance(P, o), noisy = 0.0; vec3 c;
    if (z >= 1.0) { c = skyL(-V); float open = uSkyX.x + uSkyX.y > 0.0 ? textureLod(tSkyA, skyUV(-V), 0.0).r : 0.0; if (open > 0.0) { if (uSkyX.x > 0.0) c += starL(-V, uMisc.x) * uSkyX.x * open; if (uSkyX.y > 0.0 && dot(V, uSun.xyz) < 0.0) c += uSunE.rgb * open / (PI * uSun.w * uSun.w) * (1.0 - smoothstep(uSun.w - uMisc.x * 0.5, uSun.w + uMisc.x * 0.5, length(cross(V, uSun.xyz)))); } float m = max(c.r, max(c.g, c.b)), k = 8.0 / uMisc.z; if (m > k) c *= k / m; dist = uFogB.w; }
    else {
        vec4 a = texelFetch(tA, px, 0), n = texelFetch(tNr, px, 0); vec3 diff = a.rgb * a.rgb, N = octDec(n.xy * 2.0 - 1.0), L = uSun.xyz; int cls = int(n.w * 3.0 + 0.5); if (cls == 3) c = texelFetch(tE, px, 0).rgb; else { float rough = n.z, nl = dot(N, L), nv = max(1e-3, dot(N, V)), rnd = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)); vec3 Ng = cls == 1 ? N : flatN(px, z, P, N); vec3 F0 = vec3(a.a / 8.0); if (cls == 1) { float q = floor(n.z * 1023.0 + 0.5); F0 = vec3(floor(q / 64.0) / 300.0); rough = mod(q, 64.0) / 63.0; } bool mine = false;      // mine：人物身上的亮面（鞋子、珠子、牙齒），周圍擋多少已經算在光裡
#ifdef GLOSS
        float open = 1.0; bool gloss = cls == 2, metal = false, body = false; if (gloss) { mine = a.a > 0.48; metal = a.a > 0.97; body = mine && a.a < 0.99; float q = floor(n.z * 1023.0 + 0.5); open = floor(q / 64.0) / 15.0; rough = sq(mod(q, 64.0) / 63.0); if (metal) { F0 = diff; diff = vec3(0.0); } else F0 = vec3(max(0.0, a.a - (mine ? 0.5 : 0.0)) * 0.25); }
#endif
        vec3 tr = vec3(0); if (cls == 1) { vec3 col = diff / max(0.05, 1.0 - a.a * 0.45); tr = pow(col, vec3(0.82)) * vec3(1.10, 1.08, 0.45) * a.a; }
        vec3 D = nl > 0.0 ? diff * (nl / PI) : tr * (-nl / PI), S = vec3(0); float vis = max(max(D.r, D.g), D.b) > 1e-5 ? cls == 1 ? dist * uMisc.x > 0.0075 ? sunVis(P, nl > 0.0 ? N : -N, rnd, 5, 8) : sunVis(P, nl > 0.0 ? N : -N, rnd, 8, 14) : sunFlat(P, Ng, rnd, 8, 14) : 0.0;      // 葉子遠到只剩幾個像素（一個像素超過七公釐）：影子少問幾次，隔壁的葉子和上一格會平均掉
        float al = max(0.03, rough * rough); if (nl > 0.0) S = shine(F0, al, N, V, L, nl, nv);
#ifdef GLOSS
        if (gloss && nl > 0.0) vis = sunFlat(P, Ng, rnd, 8, 14);      // 金屬沒有漫射光，反光也要看影子
#endif
        if (cls == 1 && nl > 0.0 && vis > 0.0 && dist * uMisc.x < 0.003) vis *= mix(leafOn(P + N * 0.002, L, rnd), 1.0, smoothstep(0.002, 0.003, dist * uMisc.x));
        if (vis > 0.0) vis *= castVis(P, nl > 0.0 ? N : -N, rnd, 5, 7, false); float ao = cls == 1 || mine ? 1.0 : min(texture(tAO, uv).r, under(P, N, vis)); /* 植物：葉子之間的遮蔽已經算在光裡 */ c = uSunE.rgb * (DBG == 4 ? D : DBG == 5 ? S : D + S) * vis; vec3 amb = texelFetch(tE, px, 0).rgb;
#ifdef GLOSS
        if (metal) { envIn.rgb = amb; amb = vec3(0.0); }                      // 金屬的這一格放的是四周的東西多亮
#endif
        c += amb * (DBG == 5 && mine ? 0.0 : ao);
#ifdef LAMPS
        for (int k = 0; k < int(uLampN.x); k++) {
            vec3 L2; float dl; vec3 E = lampE(k, P, L2, dl); if (max(E.r, max(E.g, E.b)) < 1e-5) continue; float n2 = dot(N, L2), sg = uLamp[k].at.w / dl, up = sg > abs(n2) ? (n2 + sg) / (2.0 * sg) : step(0.0, n2), n3 = sg > abs(n2) ? (n2 + sg) * 0.5 : n2;      // 燈是一顆球，不是一個點：這一面的地平線上露出幾成（up），露出來的平均多斜（n3）。球面上均勻取點，高度是均勻的，所以都是一次式
            vec3 D2 = (diff * (up * max(n3, 0.0)) + tr * ((1.0 - up) * (sg > abs(n2) ? (sg - n2) * 0.5 : max(-n2, 0.0)))) / PI, S2 = up > 0.0 ? shine(F0, sqrt(al * al + sq(sg * 0.5)), N, V, normalize(L2 + N * (n3 - n2)), n3, nv) * up : vec3(0.0); vec3 e = E * (DBG == 4 ? D2 : DBG == 5 ? S2 : D2 + S2);      // 反光也照它看起來多大散開。比這一點現在的亮度少太多（大太陽下的壁燈）就算了：看不出來，影子圖也不必查
            if (max(e.r, max(e.g, e.b)) > max(1e-5, 0.004 * max(c.r, max(c.g, c.b)))) c += e * lampVis(k, P, up > 0.5 || (cls != 1 && up > 0.0) ? N : -N, dl, fract(rnd + float(k) * 0.618));
        }
#endif
#ifdef GLOSS
        if (gloss && DBG != 4) {                                              // 畫面上找到的那幾成，要把先加進去的烘好的光拿掉：金屬整格都是它；別的照「漫射和反光收到的光一樣亮」拆
            float near = mine ? 1.0 : envNear(P); vec3 sp = body ? envSpec(F0, rough, nv) : envSum(F0, rough, nv);
            if (!body) {                                                      // 人物身上的不知道前面幾成露天，照舊
                if (!metal) {                                                 // 這一面收到的光扣掉天空那一份，剩下的是四周的東西多亮
                    vec3 E = ao * amb / max(diff * (1.0 - (F0 + (1.0 - F0) * pow(1.0 - nv, 5.0)) * (1.0 - 0.6 * rough)) + sp * (1.0 - near), vec3(1e-3)); float f = min(open * (0.5 + 0.5 * N.y), 0.6 * luma(E) / max(1e-4, luma(uSkyAvg.rgb)));
                    envIn.rgb = max(E - uSkyAvg.rgb * f, E * 0.12) / (1.0 - min(f, 0.9));
                }
                envIn.w = toSky(open, reflect(-V, N)) * (1.0 - wideOf(rough)); envOut = open; envLess = 0.25 * sq(1.0 - open);
            }
            vec4 m = mirror(P, N, N, V, rough, body ? open : near, vec2(rnd, ign(gl_FragCoord.yx + 3.7 + 7.13 * mod(uMisc.y, 64.0))), mine ? RAYS : 1); c += m.rgb * sp; if (mine) noisy = 0.25 + 0.75 * sat(mirrorErr * luma(sp) * 60.0 / max(1e-4, luma(c)) - 0.2); sp *= 1.0 - near; c -= amb * ao * sp / max(diff + sp, vec3(1e-4)) * m.a;
        }
#endif
#if DBG == 7
        c = vec3(vis);                                                        // 只看照不照得到太陽
#endif
    }
    }
#if DBG == 6
    c = vec3(0.0);                                                            // 只看霧
#elif DBG
    if (z >= 1.0) { oC = vec4(DBG == 1 ? vec3(0.012) : DBG == 4 ? vec3(0) : c, 1.0); return; }
    if (int(texelFetch(tNr, px, 0).w * 3.0 + 0.5) == 3) { oC = vec4(DBG == 2 ? octDec(texelFetch(tNr, px, 0).xy * 2.0 - 1.0) * 0.5 + 0.5 : c, 1.0); return; }
    { vec4 a = texelFetch(tA, px, 0); vec3 A = a.rgb * a.rgb; if (int(texelFetch(tNr, px, 0).w * 3.0 + 0.5) == 2 && a.a > 0.97) A = vec3(1.0); if (int(texelFetch(tNr, px, 0).w * 3.0 + 0.5) == 1) { vec3 col = A / max(0.05, 1.0 - a.a * 0.45); A += pow(col, vec3(0.82)) * vec3(1.10, 1.08, 0.45) * a.a; } A = max(A, vec3(0.012)); oC = vec4(DBG == 1 ? A : DBG == 4 ? c / A * 0.18 : DBG == 2 ? octDec(texelFetch(tNr, px, 0).xy * 2.0 - 1.0) * 0.5 + 0.5 : c, 1.0); return; }
#endif
    { float L = max(1e-3, min(dist, uFogB.w)), a = fogA(fogOD(o, -V, L)); c = c * (1.0 - a) + fogAt(px, L) * a; }
    oC = vec4(max(c, vec3(0.0)), 1.0 + noisy);                                // a：1；會動的亮面是 1.25 到 2，越大表示倒影的那幾條差越多（taa.frag 看）
}
