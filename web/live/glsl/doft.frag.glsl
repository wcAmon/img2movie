// 播放時的景深二：一塊 8×8 裡，前景最糊有多糊（uGrow：再看隔壁幾塊會不會糊到這裡來）
#include "frame.glsl"
uniform highp sampler2D tC; uniform float uGrow; out vec4 oC;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), m = textureSize(tC, 0) - 1; float n = 0.0;
    if (uGrow < 0.5) { for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) n = max(n, -texelFetch(tC, min(p * 8 + ivec2(x, y), m), 0).a); }
    else { int g = int(uGrow); for (int y = -g; y <= g; y++) for (int x = -g; x <= g; x++) { ivec2 q = p + ivec2(x, y); if (any(lessThan(q, ivec2(0))) || any(greaterThan(q, m))) continue; float r = texelFetch(tC, q, 0).r; if (r > float(max(abs(x), abs(y)) - 1) * 8.0) n = max(n, r); } }
    oC = vec4(n, 0.0, 0.0, 1.0);
}
