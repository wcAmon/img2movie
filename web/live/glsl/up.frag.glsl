#include "frame.glsl"
in vec2 vT; uniform highp sampler2D tSrc; uniform vec2 uTexel; out vec4 oC;
void main() { vec3 c = vec3(0); for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) c += textureLod(tSrc, vT + uTexel * vec2(x, y), 0.0).rgb * (x == 0 ? 0.5 : 0.25) * (y == 0 ? 0.5 : 0.25); oC = vec4(c, 0.55); }
