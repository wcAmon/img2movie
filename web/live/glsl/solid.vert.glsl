// 石頭、地面、樹幹：一般的網格
#include "frame.glsl"
#include "inst.glsl"
layout(location = 0) in vec3 aP; layout(location = 1) in uint aLimb; layout(location = 2) in vec2 aN; layout(location = 3) in vec4 aC; layout(location = 4) in uvec4 aX;
uniform highp sampler2D tLight;
#ifndef SHADOW
out vec3 vO; out mediump vec3 vN, vX; out mediump vec4 vC, vL; flat out ivec2 vM;
#endif
void main() {
    loadItem(); int si = int(iU.z & 65535u); vec3 lo = texelFetch(tStyle, ivec2(si & 1023, (si >> 10) * 2), 0).xyz, sz = texelFetch(tStyle, ivec2(si & 1023, (si >> 10) * 2 + 1), 0).xyz, p = lo + sz * aP, P = sway(toWorld(p), aLimb, uCam.w);
#ifdef SHADOW
    gl_Position = shadowPos(P);
#else
    gl_Position = uVP * vec4(P, 1.0); vO = p;
    vec3 a = vec3(iA.x, iB.x, iC.x), b = vec3(iA.y, iB.y, iC.y), c = vec3(iA.z, iB.z, iC.z); mat3 nm = mat3(cross(b, c), cross(c, a), cross(a, b)); nm /= pow(max(1e-12, abs(dot(a, nm[0]))), 2.0 / 3.0);      // 法線矩陣
    vN = normalize(nm * octDec(aN));
    vC = vec4(toLin(aC.rgb) * iTint, aC.a); vX = vec3(aX.yzw) / 255.0; vM = ivec2(int(iU.w & 65535u) + int(aX.x), int(iU.y));
    vL = vec4(0.0, 0.0, 0.0, iCal); if (iU.x != 0x80000000u) { int li = gl_VertexID + int(iU.x); vL = vec4(texelFetch(tLight, ivec2(li & 2047, li >> 11), 0).rgb, -1.0); }      // 烘好的光：和頂點一一對應
#endif
}
