// 播放時的景深二：一塊 8×8 裡，前景最糊有多糊（uGrow：再看隔壁幾塊會不會糊到這裡來）
#include "frame.glsl"
uniform highp sampler2D tC; uniform float uGrow; out vec4 oC;
ivec2 p, m;
float a(int x, int y) { return -texelFetch(tC, min(p * 8 + ivec2(x, y), m), 0).a; }
float row(int y) { return max(max(max(a(0, y), a(1, y)), max(a(2, y), a(3, y))), max(max(a(4, y), a(5, y)), max(a(6, y), a(7, y)))); }
float b(int x, int y) { float r = texelFetch(tC, clamp(p + ivec2(x, y), ivec2(0), m), 0).r; return r > float(max(abs(x), abs(y)) - 1) * 8.0 ? r : 0.0; }      // 畫面外的夾回邊上：夾回來的那一格本來就在範圍裡，多看一次不影響最大的是多少
void main() {      // 每一格都先讀好再比，不邊讀邊問：一次讀完，不必讀一格等一格
    p = ivec2(gl_FragCoord.xy); m = textureSize(tC, 0) - 1; float n = 0.0;
    if (uGrow < 0.5) n = max(0.0, max(max(max(row(0), row(1)), max(row(2), row(3))), max(max(row(4), row(5)), max(row(6), row(7)))));
    else { int g = int(uGrow); for (int y = -g; y <= g; y++) n = max(n, max(max(max(max(b(-4, y), b(-3, y)), max(b(-2, y), b(-1, y))), max(max(b(0, y), b(1, y)), max(b(2, y), b(3, y)))), b(4, y))); }      // 左右一律看四塊（最糊 28，不到四塊）：超過 uGrow 的，條件一定不成立
    oC = vec4(n, 0.0, 0.0, 1.0);
}
