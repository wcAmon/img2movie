// 停下來細修：每一格換一個光圈上的位置、一個像素裡的位置，全部平均起來。和電影版同一個做法，所以景深和鋸齒是真的
#include "frame.glsl"
uniform highp sampler2D tCur, tHist; uniform float uKeep; out vec4 oC;
void main() { ivec2 p = ivec2(gl_FragCoord.xy); vec3 c = min(texelFetch(tCur, p, 0).rgb, vec3(6.0 / uMisc.z)); if (uKeep > 0.0) c = mix(c, texelFetch(tHist, p, 0).rgb, uKeep); oC = vec4(c, 1.0); }
