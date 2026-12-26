// 每八乘八個像素裡最遠的深度：讀回來給挑選用，整個躲在後面的小叢就不必畫
#include "frame.glsl"
uniform highp sampler2D tDepth; out vec4 oC;
void main() { ivec2 b = ivec2(gl_FragCoord.xy) * 8, e = ivec2(uRes.xy) - 1; float m = 0.0; for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) m = max(m, texelFetch(tDepth, min(b + ivec2(x, y), e), 0).r); uint v = uint(m * 16777215.0); oC = vec4(float(v >> 16 & 255u), float(v >> 8 & 255u), float(v & 255u), 255.0) / 255.0; }
