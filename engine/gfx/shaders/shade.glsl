// 光照到一個表面，往眼睛的方向回來多少。電影版（路徑追蹤）和瀏覽器版用同一份
float ggxD(float nh, float a) { float a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
float smithV(float nl, float nv, float a) { float a2 = a * a; return 0.5 / max(1e-6, nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2)); }
vec3 fres(vec3 f0, float c) { return f0 + (vec3(1.0) - f0) * pow(1.0 - c, 5.0); }
// 頭髮：簡化的 Marschner——R（表面反光，白）、TT（穿過去，背光時的金邊）、TRT（內部反射，帶色）＋漫射。
// R 和 TRT 有多亮照折射率 1.55 的圓柱算：R 正面約 1.2%、越斜越亮（再乘七成：一根一根疊著，有一部分被旁邊的擋住）；TRT 是進出兩次再打折，深色的頭髮幾乎沒有。給多了，黑髮會變灰、棕髮在太陽下會變金髮
float g1(float x, float s) { return exp(-0.5 * x * x / (s * s)) / (s * 2.5066283); }
void hairEval(Surf s, vec3 V, vec3 L, out vec3 spec, out vec3 dif) {
    float sl = dot(s.T, L), sv = dot(s.T, V), cl = sqrt(max(0.0, 1.0 - sl * sl)), cv = sqrt(max(0.0, 1.0 - sv * sv));
    float th = 0.5 * (asin(clamp(sl, -1.0, 1.0)) + asin(clamp(sv, -1.0, 1.0))) + s.F0.y;                       // F0.y：每根頭髮的鱗片傾角不一樣，反光才會碎開
    vec3 Lp = normalize(L - s.T * sl + 1e-5), Vp = normalize(V - s.T * sv + 1e-5);
    float cp = clamp(dot(Lp, Vp), -1.0, 1.0), ch = sqrt(0.5 + 0.5 * cp), e = 1.0 - ch, bR = s.rough * 0.30;
    float R = g1(th + 0.06, bR) * 0.17 * ch * (0.0465 + 0.9535 * e * e * e * e * e);
    vec3 c = max(s.diff, vec3(0.002));
    vec3 tt = pow(c, vec3(0.35)) * g1(th - 0.03, bR * 0.8) * exp(-6.0 * (1.0 + cp)) * 1.25;
    vec3 trt = pow(c, vec3(0.6)) * g1(th - 0.10, bR * 2.0) * exp(7.0 * cp - 7.0) * 0.07;
    spec = (vec3(R) + tt + trt) * cl * s.F0.x;
    dif = s.diff / PI * mix(cl, 0.5 * (1.0 + dot(s.N, L)) * cl, 0.5);
}
// 直接光：漫射與鏡面分開回傳（都已含 cos）
void directEval(Surf s, vec3 V, vec3 L, out vec3 D, out vec3 S) {
    D = vec3(0); S = vec3(0);
    if (s.kind == K_HAIR) { hairEval(s, V, L, S, D); return; }
    float nl = dot(s.N, L), nv = max(1e-3, dot(s.N, V));
    if (s.kind == K_SKIN) {                                          // 光鑽進皮膚再出來，紅光走得最遠：紅色看的是大的形狀（T 放的是沒有細紋的法線），藍色才看得到毛孔；明暗交界偏紅
        vec3 w = vec3(0.16, 0.10, 0.075), n3 = mix(vec3(nl), vec3(dot(s.T, L)), vec3(0.95, 0.80, 0.65)), k = sat((n3 + w) / ((1.0 + w) * (1.0 + w)));
        D = s.diff / PI * k;
    } else D = nl > 0.0 ? s.diff / PI * nl : s.trans / PI * -nl;
    if (nl > 0.0 && dot(s.Ng, L) > 0.0) {
        vec3 H = normalize(L + V);
        float nh = sat(dot(s.N, H)), lh = sat(dot(L, H)), a = max(0.03, s.rough * s.rough);
        float g = min(ggxD(nh, a) * smithV(nl, nv, a), 60.0);
        if (s.kind == K_SKIN) { float a2 = max(0.03, a * 0.5); g = mix(g, min(ggxD(nh, a2) * smithV(nl, nv, a2), 60.0), 0.15); }      // 皮膚的油光有兩層：一層散的、一層薄薄亮亮的
        S = fres(s.F0, lh) * g * nl;
    }
    if (s.sheen > 0.0) { float f = pow(1.0 - nv, 3.0); D += s.sheenCol * s.sheen * f * sat(nl * 0.7 + 0.3) * (dot(s.Ng, L) > 0.0 ? 1.0 : 0.0) * 0.32; }
}
