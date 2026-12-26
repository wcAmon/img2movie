// 每八乘八個像素裡最遠的深度：讀回來給挑選用，整個躲在後面的小叢就不必畫。會動的人不算數：他一走開，後面的東西就要在
#include "frame.glsl"
uniform highp sampler2D tDepth, tNr; out vec4 oC;
void main() { ivec2 b = ivec2(gl_FragCoord.xy) * 8, e = ivec2(uRes.xy) - 1; float m = 0.0; for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) { ivec2 q = min(b + ivec2(x, y), e); m = max(m, texelFetch(tNr, q, 0).w > 0.9 ? 1.0 : texelFetch(tDepth, q, 0).r); } uint v = uint(m * 16777215.0); oC = vec4(float(v >> 16 & 255u), float(v >> 8 & 255u), float(v & 255u), 255.0) / 255.0; }
