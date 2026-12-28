// 一格裡常常只有薄薄一層布，最低和最高幾乎一樣，往外看的線會從兩格中間鑽過去：和旁邊的高度接起來（只接有東西的格子，輪廓不會變胖）
uniform highp sampler2D tSlab; out vec4 oY;
vec2 at(int x, int y) { return texelFetch(tSlab, clamp(ivec2(gl_FragCoord.xy) * 2 + ivec2(x, y), ivec2(0), textureSize(tSlab, 0) - 1), 0).ra; }
vec2 both(vec2 a, vec2 b) { return vec2(min(a.x, b.x), max(a.y, b.y)); }
void main() {
    vec2 a = both(both(at(0, 0), at(1, 0)), both(at(0, 1), at(1, 1))); if (a.y >= a.x) for (int y = -2; y < 4; y++) a = both(a, both(both(both(at(-2, y), at(-1, y)), both(at(0, y), at(1, y))), both(at(2, y), at(3, y))));      // 自己這四格都沒有東西（最高比最低還低）就不必問旁邊：大半張圖都是這樣
    oY = vec4(a.x, 0.0, 0.0, a.y);
}
