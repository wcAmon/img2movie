// 一叢（或一塊固定網格）放在哪裡。每一叢只帶 32 位元組：從第幾筆開始、屬於哪一件；那一件的位置、顏色、怎麼隨風動，從貼圖查
layout(location = 8) in uvec4 iU;                                             // 第一筆 | (有幾筆 - 1) << 24（固定網格：烘好的光從第幾個開始）、第幾件、樣式起點 | 枝起點 << 16、材質起點 | 畫幾筆 × 256 << 16
layout(location = 9) in vec4 iO;                                              // 紀錄裡的位置從哪裡算起、放大多少
uniform highp sampler2D tItem, tLimb, tWind, tStyle; uniform vec4 uWind;      // uWind：風的小貼圖的角落 xz、1/(格距·格數)、一格多大
const float STEP = 1.0 / 2048.0;
vec4 iA, iB, iC; vec3 iTint; uint iSeed; float iBend, iCal; int iKind;       // iCal：這一帶、這種東西的光點校正
void loadItem() {
    int i = int(iU.y); ivec2 p = ivec2((i & 511) << 2, i >> 9); iA = texelFetch(tItem, p, 0); iB = texelFetch(tItem, p + ivec2(1, 0), 0); iC = texelFetch(tItem, p + ivec2(2, 0), 0); vec4 d = texelFetch(tItem, p + ivec2(3, 0), 0); uvec4 u = floatBitsToUint(d);
    iTint = vec3(float(u.x & 1023u), float(u.x >> 10 & 1023u), float(u.x >> 20 & 1023u)) * (1.0 / 512.0); iSeed = u.y; iBend = d.z; iKind = int(u.w & 255u); iCal = float(u.w >> 8 & 255u) * 0.01;
}
vec3 toWorld(vec3 p) { vec4 q = vec4(p, 1.0); return vec3(dot(iA, q), dot(iB, q), dot(iC, q)); }
vec3 dirWorld(vec3 d) { return normalize(vec3(dot(iA.xyz, d), dot(iB.xyz, d), dot(iC.xyz, d))); }
float wob(float t, float ph) { return 0.55 * sin(t * 1.9 + ph) + 0.35 * sin(t * 3.3 + ph * 2.7) + 0.25 * sin(t * 0.83 + ph * 5.1); }      // 平滑的來回晃，大約 -1..1
vec3 sway(vec3 P, uint limb, float t) {                                       // 和 Stage::frame 同一個動法：草繞根部錯切、樹枝繞自己的支點轉
    if (iKind == 0 || (iKind == 2 && limb == 0u)) return P;
    vec3 C = vec3(iA.w, iB.w, iC.w); vec4 l = vec4(0.0); if (iKind == 2) { l = texelFetch(tLimb, ivec2(int(iU.z >> 16) + int(limb), 0), 0); C = toWorld(l.xyz); }
    vec2 w = textureLod(tWind, (C.xz - uWind.xy) * uWind.z + 0.5 * uWind.w, 0.0).xy; float ph = hash1(iSeed + uint(iU.y) * 13u + limb * 7u) * 20.0, a = wob(t, ph) * 0.5, b = wob(t * 0.77, ph + 3.0) * 0.5; vec2 k = w * (0.75 + 0.55 * a) + vec2(-w.y, w.x) * (0.45 * b);
    if (iKind == 1) { P.xz += k * iBend * (P.y - C.y); return P; }
    vec3 ax = vec3(k.y, 0.35 * b * length(w), -k.x) * l.w; return P + cross(ax, P - C);
}
vec4 shadowPos(vec3 P) { vec4 q = uSunVP * vec4(P, 1.0); return vec4(q.xyz * 2.0 - q.w, q.w); }      // 太陽是平行的（w = 1）；燈的影子圖有遠近
#define HIDE { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
