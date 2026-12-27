// 底片：和電影版的 post.comp 同一套曝光、AgX 曲線、調色、暗角、顆粒
#include "frame.glsl"
in vec2 vT; uniform highp sampler2D tHdr, tBloom; uniform vec4 uP0, uP1, uLift, uGain; uniform vec2 uOut; out vec4 oC;
vec3 agxCurve(vec3 x) { vec3 x2 = x * x, x4 = x2 * x2; return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232; }
vec3 agx(vec3 c) {
    const mat3 M = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051, 0.0784335999999992, 0.878468636469772, 0.0784336, 0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 I = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438, -0.0980208811401368, 1.15190312990417, -0.0980434501171241, -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    c = M * max(c, vec3(1e-10)); c = clamp((log2(c) + 12.47393) / (4.026069 + 12.47393), 0.0, 1.0); c = agxCurve(c);
    c = pow(max(c * uGain.rgb + uLift.rgb, vec3(0)), vec3(uP1.x)); float l = luma(c); c = l + (c - l) * uP1.y; return pow(max(I * c, vec3(0)), vec3(2.2));
}
void main() {
    vec3 c = textureLod(tHdr, vT, 0.0).rgb;
    if (uGain.w > 0.0) { vec3 s = vec3(0); vec2 e = uRes.zw; for (int i = 0; i < 4; i++) s += textureLod(tHdr, vT + e * vec2(i < 2 ? -1 : 1, (i & 1) == 0 ? -1 : 1) * 0.75, 0.0).rgb; c = max(c + (c - s * 0.25) * uGain.w, c * 0.5); }      // 動的時候，時間累積會糊掉一點，補回來；停下來細修的畫面是精確的，不補
    #ifdef DBG
    oC = vec4(mix(sat(c) * 12.92, 1.055 * pow(sat(c), vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), sat(c))), 1.0); return;
#endif
    c = mix(c, textureLod(tBloom, vT, 0.0).rgb, uP0.y); c *= uP0.x; vec2 q = (vT - 0.5) * vec2(1.0, uOut.y / uOut.x) * 2.0; c *= 1.0 / sq(1.0 + uP0.z * dot(q, q) * 0.55); c *= vec3(1.0 + 0.12 * uP1.z, 1.0 + 0.06 * uP1.w, 1.0 - 0.14 * uP1.z); c = agx(c);
    uvec2 p = uvec2(gl_FragCoord.xy); uint h = hash(p.x + hash(p.y + uint(uMisc.y) * 1973u)); float g = (float(h >> 16) + float(hash(h) >> 16)) / 65536.0 - 1.0, l = luma(c); c += c * g * uP0.w * (1.0 - 0.6 * sqrt(l)) + g * uP0.w * 0.02; c = sat(c);
    c = mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c)); h = hash(p.x * 7u + hash(p.y + uint(uMisc.y))); c += (vec3(float(h & 1023u), float(h >> 10 & 1023u), float(h >> 20 & 1023u)) / 1023.0 - 0.5) / 255.0; oC = vec4(c, 1.0 - uLift.w);      // uLift.w：停下來時，疊好的那張蓋在播放時的那張上面，還有多透明
}
