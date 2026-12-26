// 路徑追蹤：從一點往一個方向看，回來的光有多少。算圖（pt.comp）和烘光（bake.comp）用同一份
#ifndef BAKE
#define BAKE false
#endif
HitI trace(vec3 o, vec3 d, float tmax, uint mask) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, tlas, gl_RayFlagsOpaqueEXT, mask, o, 0.0, d, tmax);
    while (rayQueryProceedEXT(q)) {}
    HitI h;
    h.ok = rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionTriangleEXT;
    if (h.ok) {
        h.t = rayQueryGetIntersectionTEXT(q, true);
        h.inst = rayQueryGetIntersectionInstanceCustomIndexEXT(q, true);
        h.prim = rayQueryGetIntersectionPrimitiveIndexEXT(q, true);
        h.bc = rayQueryGetIntersectionBarycentricsEXT(q, true);
        h.front = rayQueryGetIntersectionFrontFaceEXT(q, true);
        h.o2w = rayQueryGetIntersectionObjectToWorldEXT(q, true);
    }
    return h;
}
bool occluded(vec3 o, vec3 d, float tmax) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, tlas, gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsSkipClosestHitShaderEXT, 2, o, 0.0, d, tmax);
    while (rayQueryProceedEXT(q)) {}
    return rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}
vec3 sunSample(vec2 u) { vec3 t, b; basis(F.sunDir.xyz, t, b); vec2 d = disk(u) * F.sunDir.w; return normalize(F.sunDir.xyz + t * d.x + b * d.y); }

// ── 燈 ── 照「大約有多亮」挑一盞，再在燈球上取一點（軟影子）
bool lampPick(vec3 P, out vec3 L, out float dist, out vec3 E) {
    uint n = min(F.nLamps, 16u), k = 0u; float w[16], tot = 0.0;
    for (uint i = 0u; i < n; i++) { Lamp l = F.lamps.v[i]; vec3 d = P - l.p.xyz; float d2 = max(dot(d, d), 1e-8), c = dot(d, l.d.xyz) / sqrt(d2); w[i] = luma(l.e.rgb) / max(d2, l.p.w * l.p.w) * (l.d.w <= -1.0 ? 1.0 : smoothstep(l.d.w, max(l.e.w, l.d.w + 1e-3), c)); tot += w[i]; }
    if (tot <= 1e-7) return false;
    float r = rnd1() * tot; for (; k + 1u < n; k++) { if (r < w[k]) break; r -= w[k]; }
    if (w[k] <= 0.0) return false;
    Lamp l = F.lamps.v[k]; vec3 u = uniSphere(rnd2()); if (dot(u, P - l.p.xyz) < 0.0) u = -u;      // 只取朝向這一點的半球：影子的射線停在燈球表面，燈泡的模型不會擋住自己
    vec3 d = l.p.xyz + u * l.p.w - P; dist = max(length(d), 1e-4); L = d / dist; E = l.e.rgb * (tot / luma(l.e.rgb)); return true;
}
// ── 霧 ──
float fogOD(vec3 o, vec3 d, float t) {                              // 沿視線的光學厚度：密度隨高度指數變薄
    float H = F.fogA.z, k = d.y / H, b = F.fogA.x * exp(-(o.y - F.fogA.y) / H);
    return abs(k * t) < 1e-3 ? b * t : b * (1.0 - exp(-k * t)) / k;
}
float phase(float c, float g) { return (1.0 - g * g) / (4.0 * PI * pow(max(1e-4, 1.0 + g * g - 2.0 * g * c), 1.5)); }
vec3 fogIn(vec3 o, vec3 d, float tmax) {
    if (F.fogA.x <= 0.0) return vec3(0);
    vec2 u = rnd2();
    float od = fogOD(o, d, tmax); if (od < 1e-5) return vec3(0);
    float t = tmax * u.x;
    vec3 p = o + d * t;
    float dens = F.fogA.x * exp(-(p.y - F.fogA.y) / F.fogA.z);
    if (F.fogC.y > 0.0) dens *= max(0.0, 1.0 + F.fogC.y * 1.6 * (nz(p * F.fogC.z + vec3(F.fogC.w * 0.05, 0.0, F.fogC.w * 0.03), 0.0).x + 0.5 * nz(p * F.fogC.z * 2.7 - vec3(F.fogC.w * 0.08, 0, 0), 0.0).x));
    float w = dens * exp(-fogOD(o, d, t)) * tmax;
    vec3 L = sunSample(rnd2()), r = vec3(0);
    if (!occluded(p, L, 1e4)) r += F.sunE.rgb * (0.8 * phase(dot(d, L), F.fogA.w) + 0.2 / (4.0 * PI));
    if ((F.opt.z & OPT_FOG_SKY) != 0u) { vec3 a = uniSphere(rnd2()); if (a.y > -0.1 && !occluded(p, a, 1e4)) r += skyL(a) * F.fogC.x; else r += F.skyAvg.rgb * 0.06 * F.fogC.x; }
    else r += F.skyAvg.rgb * 0.30 * F.fogC.x;
    if (F.nLamps > 0u) { vec3 L2, E2; float dl; if (lampPick(p, L2, dl, E2) && !occluded(p, L2, dl - 0.002)) r += min(E2, vec3(60.0)) * (0.8 * phase(dot(d, L2), F.fogA.w) + 0.2 / (4.0 * PI)); }
    return r * F.fogB.rgb * w;
}

// ── 表面 ──
float ggxD(float nh, float a) { float a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
float smithV(float nl, float nv, float a) { float a2 = a * a; return 0.5 / max(1e-6, nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2)); }
vec3 fres(vec3 f0, float c) { return f0 + (vec3(1.0) - f0) * pow(1.0 - c, 5.0); }
vec3 vndf(vec3 V, float a, vec2 u) {                                // 可見法線取樣（Heitz 2018），V 在切空間
    vec3 Vh = normalize(vec3(a * V.x, a * V.y, V.z));
    float l = Vh.x * Vh.x + Vh.y * Vh.y;
    vec3 T1 = l > 0.0 ? vec3(-Vh.y, Vh.x, 0) / sqrt(l) : vec3(1, 0, 0), T2 = cross(Vh, T1);
    float r = sqrt(u.x), p = 2.0 * PI * u.y, t1 = r * cos(p), t2 = r * sin(p), s = 0.5 * (1.0 + Vh.z);
    t2 = (1.0 - s) * sqrt(max(0.0, 1.0 - t1 * t1)) + s * t2;
    vec3 Nh = t1 * T1 + t2 * T2 + sqrt(max(0.0, 1.0 - t1 * t1 - t2 * t2)) * Vh;
    return normalize(vec3(a * Nh.x, a * Nh.y, max(1e-6, Nh.z)));
}
// 頭髮：簡化的 Marschner——R（表面反光，白）、TT（穿過去，背光時的金邊）、TRT（內部反射，帶色）＋漫射
float g1(float x, float s) { return exp(-0.5 * x * x / (s * s)) / (s * 2.5066283); }
void hairEval(Surf s, vec3 V, vec3 L, out vec3 spec, out vec3 dif) {
    float sl = dot(s.T, L), sv = dot(s.T, V), cl = sqrt(max(0.0, 1.0 - sl * sl)), cv = sqrt(max(0.0, 1.0 - sv * sv));
    float th = 0.5 * (asin(clamp(sl, -1, 1)) + asin(clamp(sv, -1, 1))) + s.F0.y;                       // F0.y：每根頭髮的鱗片傾角不一樣，反光才會碎開
    vec3 Lp = normalize(L - s.T * sl + 1e-5), Vp = normalize(V - s.T * sv + 1e-5);
    float cp = clamp(dot(Lp, Vp), -1, 1), bR = s.rough * 0.35;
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

// 星星：天球切成小格，部分格子裡有一顆；大小跟著像素走，總亮度不變
vec3 starL(vec3 d, float cone) {
    vec3 a = abs(d); int f = a.x > max(a.y, a.z) ? 0 : a.y > a.z ? 1 : 2; vec2 uv = f == 0 ? d.yz / d.x : f == 1 ? d.zx / d.y : d.xy / d.z; const float N = 110.0; vec2 q = (uv * 0.5 + 0.5) * N, id = floor(q);
    uint h = hash(uint(id.x) + hash(uint(id.y) + hash(uint(f * 2 + (d[f] < 0.0 ? 1 : 0)) + 77u))); vec3 r = hashf3(h); if (r.z > 0.30) return vec3(0);
    float mag = pow(r.z / 0.30, 6.0) + 0.012, sz = max(cone * 0.75, 0.00035); vec2 c = id + 0.2 + 0.6 * r.xy; vec2 e = (q - c) * 2.0 / N; float x = length(e) / (sz * (1.0 + dot(uv, uv)) ), k = max(0.0, 1.0 - x * x);
    return mix(vec3(0.75, 0.85, 1.15), vec3(1.15, 0.92, 0.72), hashf3(h + 5u).x) * (mag * k * k * 4e-6 / (sz * sz));
}

struct Out { vec3 C, S, Fo, A, N; float z; vec3 P; uint inst, prim; vec2 bc; bool hit, back; };      // back：第一個打到的是實心東西的背面（起點在裡面）

Out path(vec3 ro, vec3 rd, float cone) {
    Out o; o.C = o.S = o.Fo = vec3(0); o.A = vec3(1); o.N = vec3(0); o.z = 1e4; o.hit = o.back = false; o.P = ro + rd * 1e4;
    vec3 thr = vec3(1);
    bool toC = false;                                                // 這條路徑之後的光記到 C 還是 S
    uint mask = BAKE ? 4u : 1u, through = 0u;                                    // through：穿過幾層玻璃／水面了（不算反彈次數）
    vec3 med = vec3(0), medCol = vec3(0);                            // 正在水或實心玻璃裡：每公尺吸收多少
    uint maxB = F.opt.x;
    for (uint b = 0u; b <= maxB; b++) {
        HitI h = trace(ro, rd, 1e4, mask);
        mask = 4u;
        float seg = h.ok ? h.t : F.fogB.w;
        if (F.fogA.x > 0.0) {
            float sg = min(seg, F.fogB.w), Tr = exp(-fogOD(ro, rd, sg));
            if (b == 0u && !BAKE) o.Fo += fogIn(ro, rd, sg);
            else { vec3 e = thr * (1.0 - Tr) * F.skyAvg.rgb * 0.30 * F.fogB.rgb; if (toC) o.C += e; else o.S += e; }
            thr *= Tr;
        }
        if (med != vec3(0)) { vec3 Tr = exp(-med * seg), e = thr * (1.0 - Tr) * medCol * (F.skyAvg.rgb * 0.30 + F.sunE.rgb * max(0.0, F.sunDir.y) * 0.06); if (toC) o.C += e; else o.S += e; thr *= Tr; }
        if (!h.ok) {
            vec4 sk = skyLA(rd); vec3 e = thr * sk.rgb;
            if (b == 0u && !BAKE && sk.a > 0.0 && (F.sky2.x > 0.0 || F.sky2.y > 0.0)) {
                if (F.sky2.x > 0.0) e += thr * starL(rd, cone) * F.sky2.x * sk.a;
                float cs = dot(rd, F.sunDir.xyz); if (F.sky2.y > 0.0 && cs > cos(F.sunDir.w)) e += thr * F.sunE.rgb * sk.a / (PI * F.sunDir.w * F.sunDir.w);
            }
            if (b > 0u || BAKE) e = min(e, vec3(F.misc.y));
            else { float m = max(e.r, max(e.g, e.b)), k = (F.camPos.w > 0.0 ? 3.0 : 8.0) / F.post0.x; if (m > k) e *= k / m; }      // 樹縫裡的亮天空：已經全白的部分不必更亮，失焦時才不會變成閃爍的白點
            if (toC) o.C += e; else o.S += e;
            break;
        }
        Surf s = evalSurf(h, ro, rd, b == 0u ? cone : max(cone, 0.12));
        if (BAKE && b == 0u && !h.front && (s.kind == K_STONE || s.kind == K_GROUND || s.kind == K_BARK || s.kind == K_PLAIN || s.kind == K_WOOD || s.kind == K_TILE)) { o.back = true; o.z = h.t; o.P = ro + rd * h.t; return o; }
        vec3 V = -rd;
        if (b == 0u) { o.hit = true; o.A = max(s.diff + s.trans, vec3(0.012)); if (s.kind == K_METAL) o.A = vec3(1); o.N = s.N; o.z = h.t; o.P = s.P; o.inst = h.inst; o.prim = h.prim; o.bc = h.bc; }
        if (s.kind == K_LIGHT) {
            vec3 e = thr * s.sheenCol; float m = max(e.r, max(e.g, e.b)), k = b == 0u && !BAKE ? 12.0 / F.post0.x : F.misc.y; if (m > k) e *= k / m;
            if (toC) o.C += e; else o.S += e;
            if (b == 0u) o.A = vec3(1);
            break;
        }
        // 太陽
        vec3 L = sunSample(rnd2());
        vec3 D, Sp; directEval(s, V, L, D, Sp);
        vec3 onlyDir = D + Sp;
        if (max(onlyDir.r, max(onlyDir.g, onlyDir.b)) > 1e-5) {
            float side = dot(s.Ng, L) >= 0.0 ? 1.0 : -1.0;
            vec3 so = offsetRay(s.P, s.Ng * side);
            if (s.kind == K_SKIN) so += s.Ng * 0.001 + L * 0.006;
            else if (s.kind == K_HAIR) so += L * 0.004;
            else if (s.kind == K_COAT) so += L * 0.002;
            if (!occluded(so, L, 1e4)) {
                vec3 E = thr * F.sunE.rgb;
                if (b == 0u && !BAKE) { o.C += E * D; o.S += E * Sp; }
                else { vec3 e = min(E * (D + Sp), vec3(F.misc.y)); if (toC) o.C += e; else o.S += e; }
            }
        }
        // 燈
        if (F.nLamps > 0u) {
            vec3 L2, E2, D2, S2; float dl;
            if (lampPick(s.P, L2, dl, E2)) {
                directEval(s, V, L2, D2, S2); vec3 e = D2 + S2;
                if (max(e.r, max(e.g, e.b)) > 1e-6) {
                    vec3 so = offsetRay(s.P, s.Ng * (dot(s.Ng, L2) >= 0.0 ? 1.0 : -1.0)); if (s.kind == K_SKIN) so += s.Ng * 0.001 + L2 * 0.004; else if (s.kind == K_HAIR || s.kind == K_COAT) so += L2 * 0.003;
                    if (!occluded(so, L2, dl - 0.002)) { E2 *= thr; if (b == 0u && !BAKE) { o.C += E2 * D2; o.S += E2 * S2; } else { vec3 q = min(E2 * e, vec3(F.misc.y)); if (toC) o.C += q; else o.S += q; } }
                }
            }
        }
        if (s.kind == K_GLASS || s.kind == K_WATER) {                // 反射或穿過去，各挑一條
            float ior = s.T.x, c0 = clamp(dot(s.N, V), 0.0, 1.0), eta = s.front ? 1.0 / ior : ior, k = 1.0 - eta * eta * (1.0 - c0 * c0), f = 1.0; bool thin = s.T.y > 0.5;
            if (thin) { eta = 1.0 / ior; k = 1.0 - eta * eta * (1.0 - c0 * c0); }
            if (k > 0.0) { float c1 = sqrt(k), rs = (eta * c0 - c1) / (eta * c0 + c1), rp = (c0 - eta * c1) / (c0 + eta * c1); f = 0.5 * (rs * rs + rp * rp); if (thin) f = 2.0 * f / (1.0 + f); }
            float pr = k <= 0.0 ? 1.0 : b == 0u && through == 0u ? clamp(f, 0.15, 0.85) : f; vec3 n = s.N; if (s.rough > 0.02) n = normalize(n + uniSphere(rnd2()) * s.rough * s.rough * 0.8);
            if (rnd1() < pr) { if (b == maxB) break; vec3 nd = reflect(rd, n); if (dot(nd, s.Ng) <= 0.0) nd = reflect(rd, s.Ng); thr *= f / pr; rd = nd; ro = offsetRay(s.P, s.Ng); if (b == 0u) toC = false; }
            else {
                thr *= (1.0 - f) / (1.0 - pr); ro = offsetRay(s.P, -s.Ng);
                if (thin) thr *= s.sheenCol; else { vec3 nd = refract(rd, n, eta); if (dot(nd, nd) < 0.5) nd = rd; rd = nd; if (s.front) { med = -log(clamp(s.sheenCol, vec3(0.004), vec3(0.996))) / s.T.z; medCol = s.sheenCol; } else med = vec3(0); }
                if (++through > 8u) break;
                if (b == 0u && !BAKE) mask = 1u;
                b--;                                                 // 穿過去不算一次反彈；第一層後面的東西才是「這個像素看到的表面」
            }
            continue;
        }
        if (b == maxB) break;
        // 挑一種反射方式繼續走
        float nv = max(1e-3, dot(s.N, V));
        vec3 Fr = s.kind == K_HAIR ? vec3(0.04) : fres(s.F0, nv) * (1.0 - 0.6 * s.rough);
        float pS = luma(Fr), pD = luma(s.diff), pT = luma(s.trans), sum = pS + pD + pT;
        if (sum < 1e-4) break;
        if (b > 0u && s.rough > 0.6) { pS *= 0.0; sum = pD + pT; if (sum < 1e-4) break; }
        pS /= sum; pD /= sum; pT /= sum;
        if (b == 0u && !BAKE && pS > 0.0 && pS < 0.08) { float k = 0.08; float r = (1.0 - k) / (1.0 - pS); pD *= r; pT *= r; pS = k; }
        vec2 u = rnd2(); float pick = rnd1();
        vec3 nd;
        if (pick < pS) {
            if (s.kind == K_HAIR) { nd = cosHemi(s.N, u); thr *= 0.04 / pS; }
            else {
                vec3 t, bt; basis(s.N, t, bt);
                float a = max(0.03, s.rough * s.rough);
                vec3 Vl = vec3(dot(V, t), dot(V, bt), nv), Hl = vndf(Vl, a, u), H = t * Hl.x + bt * Hl.y + s.N * Hl.z;
                nd = reflect(rd, H);
                float nl = dot(s.N, nd);
                if (nl <= 0.0 || dot(nd, s.Ng) <= 0.0) break;
                float a2 = a * a, Gv = 2.0 * nv / (nv + sqrt(a2 + (1.0 - a2) * nv * nv)), Gl = 2.0 * nl / (nl + sqrt(a2 + (1.0 - a2) * nl * nl));
                float G2 = 1.0 / (1.0 / Gv + 1.0 / Gl - 1.0);
                thr *= fres(s.F0, sat(dot(nd, H))) * (G2 / Gv) / pS;
            }
            if (b == 0u) toC = false;
            ro = offsetRay(s.P, s.Ng);
        } else if (pick < pS + pD) {
            nd = cosHemi(s.N, u);
            if (s.kind == K_HAIR) nd = u.x + u.y > 1.0 ? cosHemi(-s.N, u) : nd;
            if (dot(nd, s.Ng) <= 0.0 && s.kind != K_HAIR) nd = normalize(nd + s.Ng * (0.02 - dot(nd, s.Ng)));
            vec3 al = s.diff;
            if (s.sheen > 0.0) al += s.sheenCol * s.sheen * pow(1.0 - nv, 3.0) * 0.6;
            thr *= al / pD * (1.0 - Fr);
            if (b == 0u) toC = true;
            ro = offsetRay(s.P, s.kind == K_HAIR ? nd : s.Ng);
        } else {
            nd = cosHemi(-s.N, u);
            if (dot(nd, s.Ng) >= 0.0) nd = normalize(nd - s.Ng * (0.02 + dot(nd, s.Ng)));
            thr *= s.trans / pT;
            if (b == 0u) toC = true;
            ro = offsetRay(s.P, -s.Ng);
        }
        rd = nd;
        if (b >= 1u) { float q = clamp(max(thr.r, max(thr.g, thr.b)), 0.05, 1.0); if (rnd1() > q) break; thr /= q; }
    }
    return o;
}

