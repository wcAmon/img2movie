// 星星：和電影版 path.glsl 的 starL 同一個算法
vec3 hash3(uint s) { uint a = hash(s + 1u), b = hash(a + 7u), c = hash(b + 13u); return vec3(a >> 8, b >> 8, c >> 8) * (1.0 / 16777216.0); }
vec3 starL(vec3 d, float cone) {
    vec3 a = abs(d); int f = a.x > max(a.y, a.z) ? 0 : a.y > a.z ? 1 : 2; vec2 uv = f == 0 ? d.yz / d.x : f == 1 ? d.zx / d.y : d.xy / d.z; const float N = 110.0; vec2 q = (uv * 0.5 + 0.5) * N, id = floor(q); float df = f == 0 ? d.x : f == 1 ? d.y : d.z;
    uint h = hash(uint(id.x) + hash(uint(id.y) + hash(uint(f * 2 + (df < 0.0 ? 1 : 0)) + 77u))); vec3 r = hash3(h); if (r.z > 0.30) return vec3(0);
    float mag = pow(r.z / 0.30, 6.0) + 0.012, sz = max(cone * 0.75, 0.00035); vec2 c = id + 0.2 + 0.6 * r.xy, e = (q - c) * 2.0 / N; float x = length(e) / (sz * (1.0 + dot(uv, uv))), k = max(0.0, 1.0 - x * x);
    return mix(vec3(0.75, 0.85, 1.15), vec3(1.15, 0.92, 0.72), hash3(h + 5u).x) * (mag * k * k * 4e-6 / (sz * sz));
}
