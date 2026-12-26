#include "frame.glsl"
in vec2 vT; uniform highp sampler2D tSrc; uniform vec2 uTexel; uniform float uFirst; out vec4 oC;
void main() { vec3 c = vec3(0); if (uFirst > 0.0) { for (int i = 0; i < 4; i++) c += min(textureLod(tSrc, vT + uTexel * (vec2(i & 1, i >> 1) - 0.5), 0.0).rgb, vec3(30.0 / uMisc.z)) * 0.25; } else for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) c += textureLod(tSrc, vT + uTexel * vec2(x, y) * 1.4, 0.0).rgb * (x == 0 ? 0.5 : 0.25) * (y == 0 ? 0.5 : 0.25); oC = vec4(c, 1.0); }
