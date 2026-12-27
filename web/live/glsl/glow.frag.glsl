// 身上的光：這一刻每個點（頂點的正面、布的背面、引導髮）露出幾成。係數 × 隨時間變的曲線，記的是開根號，所以最後要平方

uniform highp isampler2D tGlow; uniform vec4 uGlow[60], uGN;                  // uGlow 的大小就是 cast.h 的 CAST_GLOWS；uGN：每個點幾個係數、幾個點、一格多大、—
out vec4 oL;
void main() {
    int n = int(uGN.x) / 4, row = int(gl_FragCoord.y) * 2048 + int(gl_FragCoord.x); vec3 s = vec3(0.0); if (row >= int(uGN.y)) { oL = vec4(0.0); return; }
    for (int i = 0; i < n; i++) { int a = row * n + i; vec4 k = vec4(texelFetch(tGlow, ivec2(a & 2047, a >> 11), 0)); s += k.x * uGlow[i * 4].rgb + k.y * uGlow[i * 4 + 1].rgb + k.z * uGlow[i * 4 + 2].rgb + k.w * uGlow[i * 4 + 3].rgb; }
    s = max(s * uGN.z, 0.0); oL = vec4(s * s, 1.0);
}
