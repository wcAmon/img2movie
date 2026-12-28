// 光在這裡一次算完的表面（人、布、皮毛…）：太陽（兩張影子圖）、燈、空間光點的天空光與反彈光
#include "skyl.glsl"
#include "hairsky.glsl"
#ifdef LAMPS
#include "lamps.glsl"
#endif
#ifndef DBG
#define DBG 0
#endif
void castPut(vec3 D, vec3 S, vec3 diff, vec3 N, float rough, float rnd, vec4 prev) {
    vec3 c = DBG == 1 ? max(diff, vec3(0.012)) : DBG == 4 ? D / max(diff, vec3(0.012)) * 0.18 : DBG == 5 || DBG >= 7 ? S : D + S; if (DBG == 0) c *= 1.0 + (rnd - 0.5) * vec3(0.0156, 0.0156, 0.0312);      // 這張圖的顏色只有 6 位元精度：加一點抖動，時間累積會抹平
    oA = vec4(0.0); oN = vec4(octEnc(N) * 0.5 + 0.5, rough, 1.0); oE = vec4(c, 1.0); oV = prev.xy / prev.w * 0.5 + 0.5 - (gl_FragCoord.xy * uRes.zw - uJit.xy * 0.5);
}
#if defined(VEIL) && KIND == 6
// 反光的方向會不會照到自己：頭到脖子當成一根膠囊。四周的光點不知道這裡站了一個人，不管的話，鼻翼、下巴、嘴唇、眼皮的邊都多一條天空色的亮線（背後真的是天空的臉頰外圍才會亮）
uniform vec3 uHead, uNeck;
float selfHit(vec3 P, vec3 R) {
    vec3 w = P - uHead; float a = dot(uNeck, uNeck), b = dot(R, uNeck), d = dot(w, R), e = dot(w, uNeck), t = max(0.0, clamp((e - b * d) / max(a - b * b, 1e-4), 0.0, 1.0) * b - d), k = clamp((e + t * b) / a, 0.0, 1.0);      // 光線和膠囊的軸最近的地方
    return smoothstep(0.005, 0.03, t) * (1.0 - smoothstep(0.055, 0.075, length(w + R * t - uNeck * k)));
}
#endif
// n：沒有細部凹凸的法線；e0：空間光點說這個方向有多亮；E1、E2：看著的這一面、另一面實際照到的天空光和反彈光
void litOut(Surf s, vec3 V, vec3 n, Lv l, vec3 e0, vec3 E1, vec3 E2, float rnd, vec4 prev) {
    vec3 L = uSun.xyz, D, S; directEval(s, V, L, D, S); float vis = 0.0; bool skin = s.kind == K_SKIN; vec3 off = skin ? n : s.Ng; if (dot(off, L) < 0.0) off = -off;
    if (max(max(D.r, D.g), D.b) + max(max(S.r, S.g), S.b) > 1e-5) {
        vis = castVis(s.P, skin ? n : off, rnd, 5, 8, skin);
#ifdef VEIL
        vis *= veil(s.P);
#endif
        if (vis > 0.004) vis *= sunVis(s.P, off, rnd, 6, 8);
    }
    // 細部凹凸偏向亮的一邊就亮一點：偏多少從空間光點看；反光也要跟著暗（occ）
    float nv = max(0.02, dot(s.N, V)); float a0 = max(1e-4, luma(e0)), occ = clamp(luma(E1) / a0, 0.0, 1.25); E1 *= pow(clamp(luma(lirr(l, s.N)) / a0, 0.3, 2.0), 0.45); vec3 Fr = s.kind == K_HAIR ? vec3(0.03) : fres(s.F0, nv) * (1.0 - 0.6 * s.rough), al = s.diff + (s.sheen > 0.0 ? s.sheenCol * s.sheen * pow(1.0 - nv, 3.0) * 0.6 : vec3(0.0)), Da = al * E1 * (1.0 - Fr), Sa;      // 斜斜看的地方漫射光讓給反光（同 path.glsl），少了這一步，輪廓會有一圈白邊
    if (s.kind == K_HAIR) Da *= hairTint(s.diff);
    if (max(s.trans.r, max(s.trans.g, s.trans.b)) > 0.0) Da += s.trans * E2;
    if (s.kind == K_HAIR) Sa = HAIR_SKY * lrad(l, s.N) * occ;
    else { vec3 R = reflect(-V, s.N), rad = skin ? lrad(l, R) : lwide(l, R, s.N, s.rough); if (s.rough < 0.35) {      // 亮面（眼珠、濕的、金屬）：天空從樹葉和牆的縫裡露出來，露出幾成看空間光點。不可以有一條水平線
        float w = sat(luma(rad) / max(1e-4, luma(uSkyAvg.rgb) * 0.9)), h = nz(R * 2.6 + floor(s.P * 0.5) * 0.37, 0.0).x + nz(R * 7.0, 0.0).x * 0.4, gap = smoothstep(-0.12, 0.12, h + (w - 0.5) * 1.5); rad = mix(mix(rad, mix(rad * 0.5, skyL(vec3(R.x, max(R.y, 0.02), R.z)), gap), smoothstep(-0.05, 0.35, R.y)), rad, smoothstep(0.1, 0.35, s.rough)); } // 光點只知道大概的方向。四周有草和牆的時候，貼著輪廓的反光多半照到旁邊的腿和草，要打折（粗的布散得開，影響小）；空曠的地方照到的是天空，不打折。皮革、木頭、瓷這些硬的東西最多打對折（遺跡和六個範例逐種材質對過）
        float rim = mix(0.25 + 0.95 * nv * nv, 1.15, smoothstep(0.55, 0.85, s.rough)), free = smoothstep(0.25, 0.5, lopen(s.P, rnd)); bool hard = s.kind == K_LEATHER || s.kind == K_WOOD || s.kind == K_PLAIN || s.kind == K_HOOF;
        Sa = envSpec(s.F0, s.rough, nv) * rad * occ * (hard ? max(rim, mix(rim, 1.0, max(free, 0.5))) : mix(rim, 1.0, free));
#if defined(VEIL) && KIND == 6
        Sa = mix(Sa, al * E1 * Fr, selfHit(s.P, R));                          // 皮膚映著皮膚：讓給反光多少就補回多少，和旁邊一樣亮
#endif
    }
    if (DBG == 7) { castPut(vec3(0), vec3(vis), s.diff, s.N, s.rough, rnd, prev); return; } if (DBG == 8) { castPut(vec3(0), vec3(occ), s.diff, s.N, s.rough, rnd, prev); return; } if (DBG == 9) { castPut(vec3(0), E1 * 0.18, s.diff, s.N, s.rough, rnd, prev); return; }
    if (DBG == 10) { castPut(vec3(0), D * uSunE.rgb * vis / max(s.diff + s.trans, vec3(0.012)) * 0.18, s.diff, s.N, s.rough, rnd, prev); return; }
    D = D * uSunE.rgb * vis + Da; S = S * uSunE.rgb * vis + Sa;
#ifdef LAMPS
    for (int k = 0; k < int(uLampN.x); k++) {
        vec3 L2, D2, S2; float dl; vec3 E = lampE(k, s.P, L2, dl); if (max(E.r, max(E.g, E.b)) < 1e-5) continue; Surf q = s; q.rough = s.kind == K_HAIR ? s.rough : pow(sq1(max(0.03, s.rough * s.rough)) + sq1(uLamp[k].at.w * 0.5 / dl), 0.25); directEval(q, V, L2, D2, S2); vec3 e = E * (D2 + S2), c = D + S; if (max(e.r, max(e.g, e.b)) < max(1e-6, 0.004 * max(c.r, max(c.g, c.b)))) continue;
        E *= lampVis(k, s.P, dot(s.Ng, L2) > 0.0 ? s.Ng : -s.Ng, dl, fract(rnd + float(k) * 0.618)); D += E * D2; S += E * S2;
    }
#endif
    castPut(D, S, s.diff + s.trans, s.N, s.rough, rnd, prev);
}
// K1、K2：看著的這一面、另一面露出幾成（打包時真的追過光，自己和同伴擋住的都算了；K2 負的：照正面的幾成）
void castOut(Surf s, vec3 V, vec3 n, vec3 K1, vec3 K2, vec4 prev) {
    float rnd = ign(gl_FragCoord.xy + 5.588 * mod(uMisc.y, 64.0)); Lv l = lvol(s.P, rnd); vec3 e0 = lirr(l, n), E1 = e0 * K1; litOut(s, V, n, l, e0, E1, K2.x < 0.0 ? E1 * -K2.x : lirr(l, -n) * K2, rnd, prev);
}
void glowOut(vec3 c, vec3 N, vec4 prev) { float m = max(c.r, max(c.g, c.b)), k = 12.0 / uMisc.z; if (m > k) c *= k / m; castPut(vec3(0.0), c, vec3(1.0), N, 1.0, 0.5, prev); }      // 自己發光的
