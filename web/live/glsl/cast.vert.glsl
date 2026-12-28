// 人、馬、布：跟著骨頭動的網格。會變形的頂點（表情、布）這一格在哪裡，從貼圖拿
#include "frame.glsl"
layout(location = 0) in vec3 aP; layout(location = 1) in vec2 aN; layout(location = 2) in vec4 aC; layout(location = 3) in uvec4 aX; layout(location = 4) in vec2 aUV; layout(location = 5) in uvec4 aJ; layout(location = 6) in vec4 aW;
uniform highp sampler2D tBone; uniform highp usampler2D tMove; uniform vec4 uPart;      // uPart：頂點從第幾個開始、前幾個會變形、它們的資料從第幾筆開始、是不是布（已經是世界座標）
uniform float uMat;
#ifdef SLAB
uniform vec4 uSlab; out float vY;                                            // 從正上方看（under.frag.glsl 用的）
#endif
#ifndef SHADOW
invariant gl_Position;                                                        // 先畫深度的那一遍（castz.frag.glsl）和上色的那一遍，位置要算得一個位元都不差
uniform highp sampler2D tBone0, tLit; uniform highp usampler2D tMove0; uniform vec3 uBack;      // 上一格；身上的光（一點一格）；布的背面從第幾格開始、這個角色站在哪（x、z）
out vec3 vE, vF;
vec3 lit(int i) { return texelFetch(tLit, ivec2(i & 2047, i >> 11), 0).rgb; }
out vec3 vO, vP, vN, vA, vB; out vec4 vC, vQ; out vec3 vX; out vec2 vU; flat out ivec2 vM;
#endif
// 權重是 32 分之幾（同 engine/live/cast.h 的 CAST_WEIGHTS）：加起來要剛好是 1，差千分之四，離原點幾公尺的人就會歪好幾公分
void skin(sampler2D T, out vec4 a, out vec4 b, out vec4 c) { a = b = c = vec4(0.0); for (int i = 0; i < 4; i++) { float w = aW[i] * (1.0 / 32.0); if (w <= 0.0) continue; int j = int(aJ[i]); ivec2 p = ivec2((j & 255) * 3, j >> 8); a += texelFetch(T, p, 0) * w; b += texelFetch(T, p + ivec2(1, 0), 0) * w; c += texelFetch(T, p + ivec2(2, 0), 0) * w; } }
void main() {
    int k = gl_VertexID - int(uPart.x), q = k + int(uPart.z); bool mv = k < int(uPart.y), cloth = uPart.w > 0.5; vec3 p = aP, n = octDec(aN), P; vec4 a, b, c; skin(tBone, a, b, c); ivec2 at = ivec2(q & 1023, q >> 10);
    if (mv) { uvec4 d = texelFetch(tMove, at, 0); p = uintBitsToFloat(d.xyz); n = octDec(unpackSnorm2x16(d.w)); }
    P = mv && cloth ? p : vec3(dot(a, vec4(p, 1.0)), dot(b, vec4(p, 1.0)), dot(c, vec4(p, 1.0)));
#ifdef SLAB
    vY = P.y; gl_Position = vec4((P.xz - uSlab.xy) * uSlab.z, 0.0, 1.0);
#elif defined(SHADOW)
    vec4 h = uCastVP * vec4(P, 1.0); gl_Position = vec4(h.xyz * 2.0 - h.w, h.w);
#else
    vec3 p0 = aP; vec4 a0, b0, c0; skin(tBone0, a0, b0, c0); if (mv) p0 = uintBitsToFloat(texelFetch(tMove0, at, 0).xyz); vec4 h = vec4(p0, 1.0); vec3 P0 = mv && cloth ? p0 : vec3(dot(a0, h), dot(b0, h), dot(c0, h));
    // 帶子（韁繩）只有三公釐厚，側著看不到一個像素，播放時一格一格地漏，尾巴就斷成幾截：沿著法線長胖一點，從哪邊看都至少一個多像素
    if (mv && cloth && uPart.w < 1.5) { vec3 g = n * clamp(1.3 * (uVP * vec4(P, 1.0)).w / (uRes.y * length(vec3(uVP[0][1], uVP[1][1], uVP[2][1]))) - 0.0015, 0.0, 0.006); P += g; P0 += g; }
    vN = normalize(mv && cloth ? n : vec3(dot(a.xyz, n), dot(b.xyz, n), dot(c.xyz, n))); gl_Position = uVP * vec4(P, 1.0); vQ = uPrevVP * vec4(P0, 1.0); vO = aP; vP = P; float s = 1.0 / max(1e-6, length(a.xyz)); vA = a.xyz * s; vB = b.xyz * s;      // 靜止 → 現在的轉動：花紋的凹凸要跟著轉
    vC = vec4(toLin(aC.rgb), aC.a); vX = vec3(aX.yzw) / 255.0; vU = aUV; vM = ivec2(int(uMat) + int(aX.x), int(aX.x)); vE = lit(gl_VertexID); vF = cloth ? lit(int(uBack.x) + k) : vec3(-0.3);      // 天空光和反彈光露出幾成。不是布的：另一面（耳朵裡）沒有量，照正面的三成
    // 裙子（uPart.w 是 3：圍成一圈）的正面本來朝著身體外側；反過來朝著身體的是翻出來的一摺，露在外面的是它的背面：和外層一樣疊，不必往後退；完全翻過來的地方，背面和旁邊照到一樣的光
    bool skirt = uPart.w > 2.5; float fold = 0.0; if (skirt) { vec2 r = P.xz - uBack.yz; float q = -dot(vN.xz, r) / max(1e-4, length(r)); fold = smoothstep(0.1, 0.5, q); vF = mix(vF, max(vF, vE), smoothstep(0.4, 0.8, q)); }
    // 布有好幾層、自己也會疊起來，壓過的形狀差一兩公分，裡層就會從外層穿出來。畫面上的位置不動，只把深度往後退：
    // 從外面看，外層一定比裡層照得到光：露出不到一半的（皮膚和馬是四分之一：貼在上面的皮帶只高幾公釐），每再暗一半退 1.6 公分，最多 4 公分
    // 看到的是裙子的內側（從開衩往裡看、翻起來的下襬）：一律退 3.2 公分，越亮再多退一點——從裡面看，近的那層反而比較暗。披肩和袖子不退：兩層常常只隔兩三公分，一退就換成後面那層，袖子會破洞
    { vec3 e = P - uCam.xyz; float l = length(e), f = cloth ? smoothstep(-0.25, 0.25, dot(vN, -e / l)) : 1.0, K = max(0.01, dot(mix(vF, vE, f), vec3(0.2126, 0.7152, 0.0722))), d = clamp(log2((cloth ? 0.5 : 0.25) / K), 0.0, 2.5);
        if (skirt) d = mix(2.0 + 0.5 * clamp(log2(K / 0.08), 0.0, 3.0), d, max(f, fold));
#ifdef LINING
        d = 4.0;                                                              // 底襯：退到最暗的正面和裡層後面，前面真的沒有東西的地方才輪到它。只比自己退多一點的話，領子、下襬這種薄的地方，亮的外層的背面會跑到暗的正面前面，沿著邊一條黑線
#endif
        vec4 g = uVP * vec4(P + e / l * 0.016 * d, 1.0); gl_Position.z = g.z / g.w * gl_Position.w; }
#endif
}
