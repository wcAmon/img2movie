// 環境圖：站在一個地方把六面都畫過，攤平成一張八面體的圖。往外多畫一圈，縮小之後邊上才接得起來。a：1／距離（天空是 0）
#include "frame.glsl"
#include "world.glsl"
uniform highp sampler2D tHdr; uniform vec4 uR, uUp, uF; uniform float uSize; out vec4 oC;
void main() {
    vec2 e = (gl_FragCoord.xy / uSize * 2.0 - 1.0) * 1.25; if (abs(e.x) > 1.0) e = vec2(sign(e.x) * 2.0 - e.x, -e.y); if (abs(e.y) > 1.0) e = vec2(-e.x, sign(e.y) * 2.0 - e.y); vec3 d = octDec(e);
    float f = dot(d, uF.xyz); vec2 q = vec2(dot(d, uR.xyz), dot(d, uUp.xyz)); if (f < max(abs(q.x), abs(q.y)) - 1e-4) discard; q = clamp(q / f * 0.5 + 0.5, 0.0, 1.0);
    float z = textureLod(tDepth, q, 0.0).r; oC = vec4(textureLod(tHdr, q, 0.0).rgb, z >= 1.0 ? 0.0 : 1.0 / max(0.02, distance(worldAt(q, z), uCam.xyz)));
}
