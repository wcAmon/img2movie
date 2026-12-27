// 不會變形的網格。KIND：哪一種材質（surf.glsl），每個頂點最後四個位元組的意思跟著它走（C 端：pack.cpp 的 codeOf）
#include "frame.glsl"
#include "inst.glsl"
layout(location = 0) in vec3 aP; layout(location = 1) in uint aLimb; layout(location = 2) in vec2 aN; layout(location = 3) in vec4 aC; layout(location = 4) in uvec4 aX;
uniform highp sampler2D tLight;
#ifndef KIND
#define KIND 0
#endif
#ifndef SHADOW
out vec3 vO; out mediump vec3 vN, vX; out mediump vec4 vC, vL; flat out ivec2 vM;
#if KIND == 4 || KIND == 8 || KIND == 9 || KIND == 12 || KIND == 16
#define CODED
out vec2 vU; flat out vec4 vG;                                                // 織紋、葉片、毛的方向；木料長邊的方向、次長邊的角度、這一根的亂數
#endif
#endif
void main() {
    loadItem(); int si = int(iU.z & 65535u); vec4 st = texelFetch(tStyle, ivec2(si & 1023, (si >> 10) * 2), 0); vec3 lo = st.xyz, sz = texelFetch(tStyle, ivec2(si & 1023, (si >> 10) * 2 + 1), 0).xyz, p = lo + sz * aP, P = sway(toWorld(p), aLimb, uCam.w);
#ifdef SHADOW
    gl_Position = shadowPos(P);
#else
    gl_Position = uVP * vec4(P, 1.0); vO = p;
    vec3 a = vec3(iA.x, iB.x, iC.x), b = vec3(iA.y, iB.y, iC.y), c = vec3(iA.z, iB.z, iC.z); mat3 nm = mat3(cross(b, c), cross(c, a), cross(a, b)); nm *= sign(dot(a, nm[0])) / pow(max(1e-12, abs(dot(a, nm[0]))), 2.0 / 3.0);      // 法線矩陣（左右翻過的也對）
    vN = normalize(nm * octDec(aN));
    vC = vec4(toLin(aC.rgb) * iTint, aC.a); vX = vec3(aX.yzw) / 255.0; vM = ivec2(int(iU.w & 65535u) + int(aX.x), int(iU.y));
#ifdef CODED
    vC.a = 0.0; ivec4 q = ivec4(int(aC.a * 255.0 + 0.5), ivec3(aX.yzw)), h = q - ((q & 128) << 1); vec4 s = vec4(h) / 127.0; vX = vec3(0.0); vU = vec2(0.0); vG = vec4(0.0);
#if KIND == 16
    vG = vec4(s.xz, float(q.y) / 255.0, float(q.w) / 255.0);
#elif KIND == 9 || KIND == 12
    vU = vec2(q.x | h.y << 8, q.z | h.w << 8) * st.w;
#elif KIND == 4
    vU = vec2(s.x, float(q.y) / 255.0); vX = vec3(0.0, float(q.z), float(q.w)) / 255.0;
#else
    vU = s.xz; vX = vec3(float(q.y), 0.0, float(q.w)) / 255.0;
#endif
#endif
    vL = vec4(0.0, 0.0, 0.0, iCal); if (iU.x != 0x80000000u) { int li = gl_VertexID + int(iU.x); vL = vec4(texelFetch(tLight, ivec2(li & 2047, li >> 11), 0).rgb, -1.0); }      // 烘好的光：和頂點一一對應
#endif
}
