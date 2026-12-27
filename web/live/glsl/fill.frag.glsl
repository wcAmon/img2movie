// 一格裡常常只有薄薄一層布，最低和最高幾乎一樣，往外看的線會從兩格中間鑽過去：和旁邊的高度接起來（只接有東西的格子，輪廓不會變胖）
uniform highp sampler2D tSlab; out vec4 oY;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy) * 2, n = textureSize(tSlab, 0) - 1; vec2 a = vec2(1e4, -1e4); bool any = false;
    for (int i = 0; i < 36; i++) { ivec2 e = ivec2(i % 6, i / 6) - 2; vec2 s = texelFetch(tSlab, clamp(p + e, ivec2(0), n), 0).ra; if (s.y < s.x) continue; a = vec2(min(a.x, s.x), max(a.y, s.y)); if (min(e.x, e.y) >= 0 && max(e.x, e.y) < 2) any = true; }
    oY = any ? vec4(a.x, 0.0, 0.0, a.y) : vec4(1e4, 0.0, 0.0, -1e4);
}
