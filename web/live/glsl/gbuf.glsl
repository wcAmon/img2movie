// 每個像素先只記「看到什麼表面」，光照另外一道統一算
layout(location = 0) out vec4 oA;                                             // 漫反射（開根號）、特別的一個數（葉子：透光；其他：反光強度）
layout(location = 1) out vec4 oN;                                             // 法線（八面體）、粗糙度、哪一類
layout(location = 2) out vec4 oE;                                             // 天空光與反彈光照出來的亮度
layout(location = 3) out vec2 oV;                                             // 上一格在哪裡
struct Mat { vec4 base, base2, a, b, c3; vec4 k; };
layout(std140) uniform Mats { Mat uMats[160]; };
uniform highp sampler3D tN, tW;
#ifndef DBG
#define DBG 0
#endif
vec3 amb2(vec3 d, vec3 s) { return DBG == 1 ? vec3(0) : DBG == 4 ? d : DBG == 5 ? s : d + s; }      // 間接光：漫射＋反光（檢查用的畫面只留一項）
void put(vec3 diff, vec3 N, float rough, float x, int cls, vec3 amb, vec2 mv) { oA = vec4(sqrt(sat(diff)), x); oN = vec4(octEnc(N) * 0.5 + 0.5, rough, float(cls) / 3.0); oE = vec4(amb, 1.0); oV = mv; }
vec2 motion(vec3 P) { vec4 q = uPrevVP * vec4(P, 1.0); return (q.xy / q.w) * 0.5 + 0.5 - (gl_FragCoord.xy * uRes.zw - uJit.xy * 0.5); }
