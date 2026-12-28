// 每個像素先只記「看到什麼表面」，光照另外一道統一算
layout(location = 0) out vec4 oA;                                             // 漫反射（開根號）、特別的一個數（葉子：透光；其他：反光強度）
layout(location = 1) out vec4 oN;                                             // 法線（八面體）、粗糙度、哪一類
layout(location = 2) out vec4 oE;                                             // 天空光與反彈光照出來的亮度
layout(location = 3) out vec2 oV;                                             // 上一格在哪裡
#include "mats.glsl"
#ifndef DBG
#define DBG 0
#endif
vec3 amb2(vec3 d, vec3 s) { return DBG == 1 ? vec3(0) : DBG == 4 ? d : DBG == 5 ? s : d + s; }      // 間接光：漫射＋反光（檢查用的畫面只留一項）
float leafR(float rough, vec3 F0) { return (floor(sat(rough) * 63.0 + 0.5) + 64.0 * floor(sat(F0.x * 20.0) * 15.0 + 0.5)) / 1023.0; }      // 植物（第 1 類）的粗糙度那一格：上面 4 位元放反光多強（0～0.05）。背面、常春藤都比一般的葉子弱，光照那一道不能都當成一樣
void put(vec3 diff, vec3 N, float rough, float x, int cls, vec3 amb, vec2 mv) { oA = vec4(sqrt(sat(diff)), x); oN = vec4(octEnc(N) * 0.5 + 0.5, rough, float(cls) / 3.0); oE = vec4(amb, 1.0); oV = mv; }
#ifdef GLOSS
// 照得出周圍的表面（第 2 類）：反光留到光照那一道才算。own：0 是石頭那些，0.5 是人物身上的（光在打包時已經算過周圍擋多少，光照那一道不要再乘一次）。金屬色和漫射色只有一格放得下，隨機挑一個記（放大成原本的份量），時間累積會平均
// occ：石頭那些記「前面幾成露天」（envspec.glsl 的 toSky），人物記「周圍的光照得到幾成」。金屬沒有漫射光，間接光那一格空著，放 near：四周的東西多亮。人物的金屬記 250，和石頭那些的 255 分開
void putGloss(vec3 diff, vec3 F0, vec3 N, float rough, float occ, vec3 amb, vec3 near, vec2 mv, float rnd, float own) {
    float mF = max(F0.r, max(F0.g, F0.b)), mD = max(diff.r, max(diff.g, diff.b)), q = mF < 0.12 ? 0.0 : mF / (mF + mD), r2 = fract(rnd * 7.0 + 0.37), r3 = fract(rnd * 13.0 + 0.71); bool metal = rnd < q;
    oA = metal ? vec4(sqrt(sat(F0 / q)), own > 0.0 ? 0.98 : 1.0) : vec4(sqrt(sat(diff / (1.0 - q))), min(mF * 4.0, 0.45) + own); oE = vec4(metal ? near : amb / (1.0 - q), 1.0); oV = mv;
    oN = vec4(octEnc(N) * 0.5 + 0.5 + (vec2(r2, r3) - 0.5) / 1023.0, (floor(sqrt(sat(rough)) * 63.0 + r3) + 64.0 * floor(sat(occ) * 15.0 + r2 * 0.999)) / 1023.0, 2.0 / 3.0);
}
#endif
vec2 motion(vec3 P) { vec4 q = uPrevVP * vec4(P, 1.0); return (q.xy / q.w) * 0.5 + 0.5 - (gl_FragCoord.xy * uRes.zw - uJit.xy * 0.5); }
