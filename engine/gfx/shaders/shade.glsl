// 光照到一個表面，往眼睛的方向回來多少。電影版（路徑追蹤）和瀏覽器版用同一份
float ggxD(float nh, float a) { float a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
float smithV(float nl, float nv, float a) { float a2 = a * a; return 0.5 / max(1e-6, nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2)); }
vec3 fres(vec3 f0, float c) { return f0 + (vec3(1.0) - f0) * pow(1.0 - c, 5.0); }
// 頭髮：簡化的 Marschner——R（表面反光，白）、TT（穿過去，背光時的金邊）、TRT（內部反射，帶色）＋漫射
float g1(float x, float s) { return exp(-0.5 * x * x / (s * s)) / (s * 2.5066283); }
void hairEval(Surf s, vec3 V, vec3 L, out vec3 spec, out vec3 dif) {
    float sl = dot(s.T, L), sv = dot(s.T, V), cl = sqrt(max(0.0, 1.0 - sl * sl)), cv = sqrt(max(0.0, 1.0 - sv * sv));
    float th = 0.5 * (asin(clamp(sl, -1.0, 1.0)) + asin(clamp(sv, -1.0, 1.0))) + s.F0.y;                       // F0.y：每根頭髮的鱗片傾角不一樣，反光才會碎開
    vec3 Lp = normalize(L - s.T * sl + 1e-5), Vp = normalize(V - s.T * sv + 1e-5);
    float cp = clamp(dot(Lp, Vp), -1.0, 1.0), bR = s.rough * 0.35;
    float R = g1(th + 0.06, bR) * (0.25 + 0.25 * cp + 0.02) * 0.5;
    vec3 c = max(s.diff, vec3(0.002));
    vec3 tt = pow(c, vec3(0.35)) * g1(th - 0.03, bR * 0.7) * exp(-6.0 * (1.0 + cp)) * 1.6;
    vec3 trt = pow(c, vec3(0.75)) * g1(th - 0.10, bR * 1.8) * exp(12.0 * cp - 12.0) * 0.9;
    spec = (vec3(0.055) * R * 1.8 + tt + trt) * cl * s.F0.x;
    dif = s.diff / PI * mix(cl, 0.5 * (1.0 + dot(s.N, L)) * cl, 0.5);
}
// 直接光：漫射與鏡面分開回傳（都已含 cos）
void directEval(Surf s, vec3 V, vec3 L, out vec3 D, out vec3 S) {
    D = vec3(0); S = vec3(0);
    if (s.kind == K_HAIR) { hairEval(s, V, L, S, D); return; }
    float nl = dot(s.N, L), nv = max(1e-3, dot(s.N, V));
    if (s.kind == K_SKIN) {                                          // 次表面散射的便宜近似：紅光繞得比較遠
        vec3 w = vec3(0.17, 0.09, 0.06), k = sat((nl + w) / ((1.0 + w) * (1.0 + w)));
        D = s.diff / PI * k;
    } else D = nl > 0.0 ? s.diff / PI * nl : s.trans / PI * -nl;
    if (nl > 0.0 && dot(s.Ng, L) > 0.0) {
        vec3 H = normalize(L + V);
        float nh = sat(dot(s.N, H)), lh = sat(dot(L, H)), a = max(0.03, s.rough * s.rough);
        S = fres(s.F0, lh) * min(ggxD(nh, a) * smithV(nl, nv, a), 60.0) * nl;
    }
    if (s.sheen > 0.0) { float f = pow(1.0 - nv, 3.0); D += s.sheenCol * s.sheen * f * sat(nl * 0.7 + 0.3) * (dot(s.Ng, L) > 0.0 ? 1.0 : 0.0) * 0.32; }
}
