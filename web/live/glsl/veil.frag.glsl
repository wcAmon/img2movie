// 頭髮擋掉多少太陽：從太陽看過去，每一根照真正的寬度疊上去（render.cpp 的 castMap；混合方式是相加；大小是 tCastD 的一半）。透過去的光 = exp(−疊了幾層)
// 躲在身體後面的不算；離後面那層皮膚不到六公釐的也不算（同 path.glsl：皮膚的影子光線離開六公釐才開始找）
#include "frame.glsl"
uniform highp sampler2D tCastD; in float vA, vS; out vec4 oV;
void main() { oV = vec4(vA * (1.0 - abs(vS)) * smoothstep(0.003, 0.009, (texelFetch(tCastD, ivec2(gl_FragCoord.xy * 2.0), 0).r - gl_FragCoord.z) * uCast.z)); }
