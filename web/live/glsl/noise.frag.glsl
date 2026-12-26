// 材質用的兩張 3D 噪聲：和電影版 Renderer::makeNoise 同樣的雜湊、同樣的值，由顯示卡一層一層算，不必下載
#include "hash.glsl"
uniform float uZ, uKind; out vec4 oC;
uint H(ivec3 c, uint s) { uvec3 w = uvec3(c & 7); return hash(w.x * 73856093u ^ w.y * 19349663u ^ w.z * 83492791u ^ s * 0x9e3779b9u); }
float hf(uint h) { return float(h >> 8) * (1.0 / 16777216.0); }          // 已經是雜湊過的數，直接換成 0..1
void main() {
    vec3 p = vec3(gl_FragCoord.xy, uZ + 0.5) * 0.0625, fl = floor(p), f = p - fl; ivec3 C = ivec3(fl); float v = 0.0; vec3 g = vec3(0.0);
    if (uKind < 0.5) {
        vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0), du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
        for (int c = 0; c < 8; c++) { ivec3 o = ivec3(c & 1, c >> 1 & 1, c >> 2); vec3 q = vec3(o); uint h = H(C + o, 11u); float z = hf(h) * 2.0 - 1.0, a = hf(hash(h)) * 6.283185307, r = sqrt(max(0.0, 1.0 - z * z)); vec3 G = vec3(r * cos(a), r * sin(a), z), w = mix(1.0 - u, u, q), dw = mix(-du, du, q); float dt = dot(G, f - q), W = w.x * w.y * w.z; v += W * dt; g += G * W + vec3(dw.x * w.y * w.z, w.x * dw.y * w.z, w.x * w.y * dw.z) * dt; }
        oC = vec4(v * 1.6 / 1.25, g * 1.6 / 3.2) * 0.5 + 0.5;
    } else {
        float best = 1e9; for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) { ivec3 o = ivec3(i, j, k); uint h = H(C + o, 29u); vec3 e = f - vec3(o) - vec3(hf(h), hf(hash(h)), hf(hash(h + 5u))); float l = dot(e, e); if (l < best) { best = l; g = e; } }
        v = sqrt(best); g /= max(v, 1e-4); oC = vec4(v / 1.5, g) * 0.5 + 0.5;
    }
}
