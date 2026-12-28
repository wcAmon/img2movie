// 植物：清單裡的一筆 → 幾個三角形。哪一筆、哪個角都從頂點編號算出來，沒有頂點緩衝。紀錄的排法見 engine/live/live.cpp
#include "frame.glsl"
#include "inst.glsl"
#include "leaf.glsl"
#ifdef SHADOW
#define EYE_DIR(P) uSun.xyz
#define ROOM(P) 1.0
#else
// 枝葉離鏡頭不到半公尺就縮小讓路，不會有一片大葉子貼在眼前；繞著誰看的時候，鏡頭和那個人中間的也讓開。影片的鏡頭（w < 0）只讓貼到 -w 公尺內的：和影片一樣（path.glsl 也不畫那麼近的）
// 長在東西上的（爬藤、修剪的球；風吹不動，iKind 是 0）貼到眼前才讓，不然底下撐形狀的那個東西會整個露出來。盆栽不剪：剪了只剩空盆和一個黑洞，擋到頭和肩膀的時候整盆不畫（Renderer::cull）
float ROOM(vec3 P) {
    float l = distance(P, uCam.xyz); if (uRoom.w < 0.0) return smoothstep(-0.8 * uRoom.w, -1.2 * uRoom.w, l); if (iKind == 0) return smoothstep(0.06, 0.2, l); float r = smoothstep(0.2, 0.6, l); if (uRoom.w == 0.0 || iPot) return r;
    vec3 a = uRoom.xyz - uCam.xyz, d = P - uCam.xyz; float t = dot(d, a) / max(1e-4, dot(a, a)); if (t > 0.94) return r; float w = mix(uRoom.w * 0.55, uRoom.w, max(t, 0.0)); return r * smoothstep(w * 0.75, w * 1.1, distance(d, a * max(t, 0.0)));
}
#define EYE_DIR(P) normalize(uCam.xyz - (P))
flat out highp uvec2 vR; out mediump ON vU;                                   // vU：葉子是（橫、縱、在中線哪一邊），遠的葉子（在中線哪一邊、縱），草葉（橫、縱），莖（橫），絨毛（縱）
#endif
uvec4 rec(int i) { return recAt(i + int(iU.x & 0xffffffu)); }
vec3 posOf(uvec4 r) { return iO.xyz + cellOf(r) * STEP; }
#define REF(i, base) vR = packRef((i) + int(iU.x & 0xffffffu), iU.y, base)
float keep(int i) { if (i > int(iU.x >> 24)) return 0.0; float n = float(iU.w >> 16) * (1.0 / 256.0); return clamp((n - float(i)) / max(1.0, 0.1 * n), 0.0, 1.0); }      // 最後一成慢慢縮掉，換精細度的時候不會跳

#if defined(LEAF7)
const vec2 UV0[7] = vec2[7](vec2(0, 0), vec2(-0.86, 0.26), vec2(0.86, 0.26), vec2(-0.72, 0.62), vec2(0.72, 0.62), vec2(0, 0.48), vec2(0, 1));
const vec2 UV2[7] = vec2[7](vec2(0, 0), vec2(-0.9, 0.28), vec2(0.9, 0.28), vec2(-0.7, 0.65), vec2(0.7, 0.65), vec2(0, 0.48), vec2(0, 1));
const vec2 UV3[7] = vec2[7](vec2(0, 0), vec2(-0.95, 0.30), vec2(0.95, 0.30), vec2(-0.80, 0.78), vec2(0.80, 0.78), vec2(0, 0.48), vec2(0, 1));
const vec2 UV4[7] = vec2[7](vec2(0, -0.02), vec2(-1.18, 0.28), vec2(1.18, 0.28), vec2(-0.38, 0.58), vec2(0.38, 0.58), vec2(0, 0.42), vec2(0, 1.2));      // 中距離的常春藤：三裂，面積和五裂的一樣
vec2 corner(int s, int c) { return s == 0 ? UV0[c] : s == 1 ? UV4[c] : s == 2 ? UV2[c] : UV3[c]; }
#elif defined(LEAF13)
const vec2 UV1[13] = vec2[13](vec2(0, 0.38), vec2(0, 0), vec2(0.42, -0.06), vec2(0.92, 0.20), vec2(0.56, 0.36), vec2(0.80, 0.70), vec2(0.30, 0.64), vec2(0, 1), vec2(-0.30, 0.64), vec2(-0.80, 0.70), vec2(-0.56, 0.36), vec2(-0.92, 0.20), vec2(-0.42, -0.06));
vec2 corner(int s, int c) { return UV1[c]; }
#elif defined(LEAF2)
vec2 corner(int s, int c) { return c == 0 ? vec2(0, 0) : c == 2 ? vec2(0, 1) : vec2(c == 1 ? WIDE[s] : -WIDE[s], 0.42); }
#elif defined(LEAF1)
vec2 corner(int s, int c) { return c == 2 ? vec2(0, 1) : vec2(c == 0 ? -WIDE[s] : WIDE[s], 0.2); }
#elif defined(PINNA)
vec2 corner(int s, int c) {                                                   // 羽片：中間一條窄帶，兩側各 8 個往前斜的齒。0–8 左內、9–17 右內、18–25 左齒尖、26–33 右齒尖
    if (c < 18) { float v = float(c % 9) / 8.0; return vec2((c < 9 ? -0.2 : 0.2) * (1.0 - 0.75 * v * v), v); }
    float v = (float((c - 18) % 8) + 0.92) / 8.0; return vec2((c < 26 ? -0.95 : 0.95) * (1.0 - 0.75 * (v - 0.1) * (v - 0.1)), v);
}
#endif

void main() {
    float tt = uCam.w;
#ifdef LEAF
#if defined(LEAF7)
    int li = gl_VertexID >> 3, c = gl_VertexID & 7;
#elif defined(LEAF13)
    int li = gl_VertexID >> 4, c = gl_VertexID & 15;
#elif defined(LEAF2) || defined(LEAF1)
    int li = gl_VertexID >> 2, c = gl_VertexID & 3;
#else
    int li = gl_VertexID >> 6, c = gl_VertexID & 63;
#endif
    float kp = keep(li); if (kp <= 0.0) HIDE
    loadItem(); uvec4 r = rec(li); vec4 st = style(styleOf(iU.z & 65535u, r), 0);
    float L = 0.002 * exp2(float((r.y >> 16) & 255u) * (1.0 / 28.0)) * iO.w * sqrt(kp) * ROOM(toWorld(posOf(r))), W = L * st.z, curl = curlOf(r), fold = st.w;
    vec3 X, Y, Z; quatAxes(r.z, X, Y, Z); vec2 q = corner(int(st.x), c);
    vec3 P = sway(toWorld(posOf(r) + Y * (q.y * L) + X * (q.x * W * 0.5) + Z * (abs(q.x) * fold * W * 0.5 - curl * L * q.y * q.y * 0.5)), (r.w >> 19) & 63u, tt);
#ifdef SHADOW
    gl_Position = shadowPos(P);
#else
    gl_Position = uVP * vec4(P, 1.0); REF(li, iU.z & 65535u);
#if defined(LEAF2) || defined(LEAF1)
    vU = vec2(sign(q.x), q.y);
#else
    vU = vec3(q, sign(q.x));
#endif
#endif
#elif defined(STEM)
    int si = gl_VertexID >> 2, c = gl_VertexID & 3; float kp = keep(si); if (si >= int(iU.x >> 24) || kp <= 0.0) HIDE
    uvec4 a = rec(si), b = rec(si + 1); if ((a.w >> 17 & 1u) != 0u) HIDE
    loadItem(); uint limb = a.w >> 18 & 63u; float s = length(iA.xyz); vec3 A = sway(toWorld(posOf(a)), limb, tt), B = sway(toWorld(posOf(b)), limb, tt), P = c < 2 ? A : B, T = normalize(B - A), V = EYE_DIR(P), S = normalize(cross(T, V));
    float near = ROOM(A); if (near < 0.02) HIDE
    float R = 0.0002 * exp2(float((c < 2 ? a.y : b.y) >> 16) / 6400.0) * s * near * ((a.w >> 16 & 1u) != 0u ? 0.83 : 1.0), sd = c == 0 || c == 3 ? -1.0 : 1.0;      // 草莖在影片裡是三角柱：看過去平均比圓的窄
#ifdef SHADOW
    P += S * (sd * max(R, uShadow.x * 0.6)); gl_Position = shadowPos(P);
#else
    float px = distance(P, uCam.xyz) * uMisc.x; P += S * (sd * kp * max(R, px * uEye.w)); gl_Position = uVP * vec4(P, 1.0); REF(si, iU.w & 65535u); vU = sd;
#endif
#elif defined(BLADE)
    int bi = gl_VertexID >> 4, c = gl_VertexID & 15; float kp = keep(bi); if (kp <= 0.0) HIDE
    loadItem(); uvec4 r = rec(bi); float h = 0.001 * exp2(float(r.z & 65535u) / 5000.0), w = 0.0001 * exp2(float(r.z >> 16) / 6400.0) * iO.w * kp, e, bd; vec3 o; bladeOf(r, o, e, bd);
    vec3 S = vec3(-o.z, 0.0, o.x), p = posOf(r); int lv = c >> 1; float sd = (c & 1) == 0 ? -1.0 : 1.0, t = float(lv) / 4.0; vec3 d = vec3(0, cos(e), 0) + o * sin(e);
    for (int k = 0; k < lv; k++) { p += d * (h * 0.25); e += bd * (0.4 + float(k) / 4.0) * 0.55; d = vec3(0, cos(e), 0) + o * sin(e); }
    p += S * (sd * w * 0.5 * (lv == 4 ? 0.0 : 1.0 - 0.55 * t)); vec3 P = sway(toWorld(p), 0u, tt);
#ifdef SHADOW
    gl_Position = shadowPos(P);
#else
    gl_Position = uVP * vec4(P, 1.0); REF(bi, iU.w & 65535u); vU = vec2(sd, t);
#endif
#elif defined(FUZZ)
    int fi = gl_VertexID >> 2, c = gl_VertexID & 3; float kp = keep(fi); if (kp <= 0.0) HIDE
    loadItem(); uvec4 r = rec(fi); float h = 0.001 * exp2(float(r.y >> 16 & 255u) / 36.0); vec3 d = octDec(vec2(ivec2(int(r.z << 16) >> 16, int(r.z) >> 16)) / 32767.0), P = toWorld(posOf(r)); P += c == 2 ? d * h : normalize(cross(d, EYE_DIR(P))) * (h * 0.22 * iO.w * kp * (c == 0 ? -1.0 : 1.0));
#ifdef SHADOW
    gl_Position = shadowPos(P);
#else
    gl_Position = uVP * vec4(P, 1.0); REF(fi, iU.w & 65535u); vU = c == 2 ? 1.0 : 0.0;
#endif
#endif
}
