// 畫面上一小塊有多遠（對焦用）：每個像素的深度拆成三個位元組寫出來，由網頁讀回去
#include "frame.glsl"
uniform highp sampler2D tDepth; uniform vec4 uAt; out vec4 oC;                // uAt：中心在第幾個像素、往左下挪幾格
void main() { ivec2 q = clamp(ivec2(uAt.xy) + ivec2(gl_FragCoord.xy) - int(uAt.z), ivec2(0), ivec2(uRes.xy) - 1); uint v = uint(texelFetch(tDepth, q, 0).r * 16777215.0); oC = vec4(float(v >> 16 & 255u), float(v >> 8 & 255u), float(v & 255u), 255.0) / 255.0; }
