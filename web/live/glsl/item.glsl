// 一件東西（一棵樹、一叢草、一塊石頭）放在哪裡、什麼顏色、怎麼隨風動：從貼圖查。樣式表也在這裡
uniform highp sampler2D tItem, tStyle;
vec4 iA, iB, iC; vec3 iTint; uint iSeed; float iBend, iCal; int iKind; bool iPot;       // iCal：這一帶、這種東西的光點校正；iPot：盆栽
void loadItem(int i) {
    ivec2 p = ivec2((i & 511) << 2, i >> 9); iA = texelFetch(tItem, p, 0); iB = texelFetch(tItem, p + ivec2(1, 0), 0); iC = texelFetch(tItem, p + ivec2(2, 0), 0); uvec4 u = floatBitsToUint(texelFetch(tItem, p + ivec2(3, 0), 0));
    iTint = vec3(float(u.x & 1023u), float(u.x >> 10 & 1023u), float(u.x >> 20 & 1023u)) * (1.0 / 512.0); iSeed = u.y; iBend = uintBitsToFloat(u.z); iKind = int(u.w & 255u); iCal = float(u.w >> 8 & 255u) * 0.01; iPot = (u.w >> 16 & 1u) > 0u;
}
vec3 toWorld(vec3 p) { vec4 q = vec4(p, 1.0); return vec3(dot(iA, q), dot(iB, q), dot(iC, q)); }
vec3 dirWorld(vec3 d) { return normalize(vec3(dot(iA.xyz, d), dot(iB.xyz, d), dot(iC.xyz, d))); }
