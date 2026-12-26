// 每根髮絲的每一點在哪裡：三根引導髮照權重混合，加上這一根自己的偏移、波浪、毛躁。算法和電影版的 hair.comp 相同；結果存成貼圖，畫影子和畫頭髮都用它
#include "frame.glsl"
uniform highp usampler2D tStrand; uniform highp sampler2D tGuide, tRoot, tBone;
uniform vec4 uH0, uH1, uH2;                                                   // 每根引導髮幾點、每根髮絲幾段、一列幾根、輸出從第幾列開始；引導髮的點從第幾個開始、根從第幾個開始、髮絲從第幾筆開始、哪根骨頭；聚成束的程度、波長、—、—
out vec4 oP;
vec3 rot3(vec4 a, vec4 b, vec4 c, vec3 v) { return vec3(dot(a.xyz, v), dot(b.xyz, v), dot(c.xyz, v)); }
float ease(float x) { x = clamp(x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }
vec3 nrm(vec3 v) { float l = length(v); return l > 1e-20 ? v / l : v; }
vec3 G(int i) { return texelFetch(tGuide, ivec2(i & 2047, i >> 11), 0).xyz; }
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy); int P = int(uH0.x), K = int(uH0.y), M = int(uH0.z), col = px.x / (K + 1), k = px.x - col * (K + 1); if (col >= M) { oP = vec4(0); return; }
    int s = (px.y - int(uH0.w)) * M + col + int(uH1.z); ivec2 at = ivec2((s & 511) * 4, s >> 9); uvec4 a = texelFetch(tStrand, at, 0), b = texelFetch(tStrand, at + ivec2(1, 0), 0), c = texelFetch(tStrand, at + ivec2(2, 0), 0), d = texelFetch(tStrand, at + ivec2(3, 0), 0);      // g0 g1 g2 w0 | w1 w2 off.xy | off.z len curl wave | fz wp tw rnd
    ivec3 g = ivec3(a.xyz); vec3 w = vec3(uintBitsToFloat(a.w), uintBitsToFloat(b.xy)); vec4 e = uintBitsToFloat(c); vec3 f = uintBitsToFloat(d.xyz); int bi = int(uH1.w); ivec2 bp = ivec2((bi & 255) * 3, bi >> 8); vec4 A = texelFetch(tBone, bp, 0), B = texelFetch(tBone, bp + ivec2(1, 0), 0), C = texelFetch(tBone, bp + ivec2(2, 0), 0);
    vec4 R = texelFetch(tRoot, ivec2((g.x + int(uH1.y)) & 1023, (g.x + int(uH1.y)) >> 10), 0); vec3 off = rot3(A, B, C, vec3(uintBitsToFloat(b.zw), e.x)), nr = nrm(rot3(A, B, C, R.xyz)), sx = nrm(cross(nr, vec3(0.31, 0.9, 0.27))), sy = nr * 0.65; float scl = length(A.xyz), len = R.w * scl;
    float u = float(k) / float(K) * e.y, x = min(u, 1.0) * float(P - 1); int i = min(int(x), P - 2); float t = x - float(i), t2 = t * t, t3 = t2 * t; vec4 cr = vec4(-0.5 * t3 + t2 - 0.5 * t, 1.5 * t3 - 2.5 * t2 + 1.0, -1.5 * t3 + 2.0 * t2 + 0.5 * t, 0.5 * t3 - 0.5 * t2); ivec4 id = ivec4(max(i - 1, 0), i, i + 1, min(i + 2, P - 1)) + int(uH1.x); vec3 q = vec3(0);
    for (int n = 0; n < 3; n++) { if (w[n] <= 0.0) continue; int o = g[n] * P; q += (G(o + id.x) * cr.x + G(o + id.y) * cr.y + G(o + id.z) * cr.z + G(o + id.w) * cr.w) * w[n]; }
    if (u > 1.0) { int o = g.x * P + int(uH1.x); q += (G(o + P - 1) - G(o + P - 2)) * ((u - 1.0) * float(P - 1)); }
    float cl = 1.0 - uH2.x * ease(u * 1.4), wv = 6.28318530718 * len * u / uH2.y, am = e.w * ease((u - 0.10) * 2.4), fr = f.x * u * (0.6 + u);
    q += off * (0.35 + 0.65 * cl) * (1.0 + 0.8 * u) + sx * (am * sin(wv + f.y) + fr * sin(wv * 1.7 + e.z)) + sy * (am * cos(wv + f.y) + fr * cos(wv * 1.3 + e.z * 2.0)); oP = vec4(q, u);
}
