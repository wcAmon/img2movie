// 播放時的景深一：縮成一半大小，每一格記下顏色和模糊圈半徑
#include "frame.glsl"
#include "lens.glsl"
uniform highp sampler2D tSrc, tDepth; out vec4 oC;
float blurAt(int x, int y) { return cocOf(zOf(texelFetch(tDepth, ivec2(x, y), 0).r)); }
vec3 at(int x, int y) { return min(texelFetch(tSrc, ivec2(x, y), 0).rgb, vec3(12.0 / uMisc.z)); }
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy) * 2, q = min(p + 1, ivec2(uRes.xy) - 1); vec4 c = vec4(blurAt(p.x, p.y), blurAt(q.x, p.y), blurAt(p.x, q.y), blurAt(q.x, q.y)); float k = min(min(c.x, c.y), min(c.z, c.w)); vec4 e = 1.0 / (1.0 + 4.0 * abs(c - k));
    oC = vec4((at(p.x, p.y) * e.x + at(q.x, p.y) * e.y + at(p.x, q.y) * e.z + at(q.x, q.y) * e.w) / (e.x + e.y + e.z + e.w), k);      // 拿最近的當代表，前景的邊才不會破
}
