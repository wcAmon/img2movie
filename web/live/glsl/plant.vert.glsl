// 植物：清單裡的一筆 → 幾個三角形。哪一筆、哪個角都從頂點編號算出來，沒有頂點緩衝。紀錄的排法見 engine/live/live.cpp
#include "frame.glsl"
#include "inst.glsl"
uniform highp usampler2D tRec;
#ifdef SHADOW
#define EYE_DIR(P) uSun.xyz
#define ROOM(P) 1.0
#else
// 枝葉離鏡頭不到半公尺就縮小讓路，不會有一片大葉子貼在眼前；繞著誰看的時候，鏡頭和那個人中間的也讓開
float ROOM(vec3 P) {
    float r = smoothstep(0.2, 0.6, distance(P, uCam.xyz)); if (uRoom.w <= 0.0) return r;
    vec3 a = uRoom.xyz - uCam.xyz, d = P - uCam.xyz; float t = dot(d, a) / max(1e-4, dot(a, a)); if (t > 0.94) return r; float w = mix(uRoom.w * 0.55, uRoom.w, max(t, 0.0)); return r * smoothstep(w * 0.75, w * 1.1, distance(d, a * max(t, 0.0)));
}
#define EYE_DIR(P) normalize(uCam.xyz - (P))
out mediump vec3 vN; out mediump vec4 vC, vU; flat out mediump ivec2 vM;      // 手機上每個頂點帶多少資料很要緊：位置由深度還原，其他都用半精度
#endif
uvec4 rec(int i) { i += int(iU.x & 0xffffffu); return texelFetch(tRec, ivec2(i & 2047, i >> 11), 0); }
vec3 posOf(uvec4 r) { return iO.xyz + vec3(ivec3(int(r.x << 16) >> 16, int(r.x) >> 16, int(r.y << 16) >> 16)) * STEP; }
void quatAxes(uint q, out vec3 X, out vec3 Y, out vec3 Z) {
    vec3 a = (vec3(float((q >> 2) & 1023u), float((q >> 12) & 1023u), float((q >> 22) & 1023u)) - 512.0) * (0.70710678 / 511.0); float d = sqrt(max(0.0, 1.0 - dot(a, a))); uint k = q & 3u;
    vec4 v = k == 0u ? vec4(d, a) : k == 1u ? vec4(a.x, d, a.yz) : k == 2u ? vec4(a.xy, d, a.z) : vec4(a, d); float x = v.x, y = v.y, z = v.z, w = v.w;
    X = vec3(1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y + w * z), 2.0 * (x * z - w * y)); Y = vec3(2.0 * (x * y - w * z), 1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z + w * x)); Z = vec3(2.0 * (x * z + w * y), 2.0 * (y * z - w * x), 1.0 - 2.0 * (x * x + y * y));
}
float keep(int i) { if (i > int(iU.x >> 24)) return 0.0; float n = float(iU.w >> 16) * (1.0 / 256.0); return clamp((n - float(i)) / max(1.0, 0.2 * n), 0.0, 1.0); }      // 最後兩成慢慢縮掉，換精細度的時候不會跳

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
const float DW[5] = float[5](1.066, 1.064, 1.089, 1.301, 0.903);              // 遠的：一個菱形（兩個三角形），寬度調到面積和原本的葉形一樣
vec2 corner(int s, int c) { return c == 0 ? vec2(0, 0) : c == 2 ? vec2(0, 1) : vec2(c == 1 ? DW[s] : -DW[s], 0.42); }
#elif defined(LEAF1)
const float TW[5] = float[5](1.333, 1.330, 1.361, 1.626, 1.129);              // 更遠：一個三角形，面積、重心都和菱形一樣
vec2 corner(int s, int c) { return c == 2 ? vec2(0, 1) : vec2(c == 0 ? -TW[s] : TW[s], 0.2); }
#elif defined(PINNA)
vec2 corner(int s, int c) {                                                   // 羽片：中間一條窄帶，兩側各 8 個往前斜的齒。0–8 左內、9–17 右內、18–25 左齒尖、26–33 右齒尖
    if (c < 18) { float v = float(c % 9) / 8.0; return vec2((c < 9 ? -0.2 : 0.2) * (1.0 - 0.75 * v * v), v); }
    float v = (float((c - 18) % 8) + 0.92) / 8.0; return vec2((c < 26 ? -0.95 : 0.95) * (1.0 - 0.75 * (v - 0.1) * (v - 0.1)), v);
}
#endif

void main() {
    float tt = uCam.w;
#if defined(LEAF7) || defined(LEAF13) || defined(LEAF2) || defined(LEAF1) || defined(PINNA)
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
    loadItem(); uvec4 r = rec(li); int si = int(iU.z & 65535u) + int((r.w >> 13) & 63u); vec4 st = texelFetch(tStyle, ivec2(si & 1023, (si >> 10) * 2), 0), s2 = texelFetch(tStyle, ivec2(si & 1023, (si >> 10) * 2 + 1), 0); int shape = int(st.x);
    float L = 0.002 * exp2(float((r.y >> 16) & 255u) * (1.0 / 28.0)) * iO.w * sqrt(kp) * ROOM(toWorld(posOf(r))), W = L * st.z, curl = float((r.w >> 8) & 31u) * (1.0 / 15.5) - 1.0, fold = st.w;
    vec3 X, Y, Z; quatAxes(r.z, X, Y, Z); vec2 q = corner(shape, c);
    vec3 P = sway(toWorld(posOf(r) + Y * (q.y * L) + X * (q.x * W * 0.5) + Z * (abs(q.x) * fold * W * 0.5 - curl * L * q.y * q.y * 0.5)), (r.w >> 19) & 63u, tt);
#ifdef SHADOW
    gl_Position = shadowPos(P);
#else
    gl_Position = uVP * vec4(P, 1.0); vN = dirWorld(Z - X * (sign(q.x) * fold * 0.8) + Y * (curl * q.y)); float ao = float((r.w >> 25) & 31u); vC = vec4(iTint * toLin(vec3(float(r.w & 31u) / 31.0)), s2.y > 0.5 ? -exp2((ao - 1.0) / 3.0 - 9.0) : ao / 15.5 * iCal); vU = vec4(q, float(r.y >> 24) / 255.0, float((r.w >> 5) & 7u) / 7.0); vM = ivec2(int(st.y), s2.y > 0.5 ? -int(s2.w * 64.0) : 0);
    if (s2.x > 0.5) vU.xy = vec2(0, 1); if (s2.z > 0.5) vU.z = fract(vU.z + float(iSeed & 255u) / 255.0);      // 草穗：黃不黃看是哪一叢
#endif
#elif defined(STEM)
    int si = gl_VertexID >> 2, c = gl_VertexID & 3; if (si >= int(iU.x >> 24)) HIDE
    uvec4 a = rec(si), b = rec(si + 1); if ((a.w >> 17 & 1u) != 0u) HIDE
    loadItem(); uint limb = a.w >> 18 & 63u; float s = length(iA.xyz); vec3 A = sway(toWorld(posOf(a)), limb, tt), B = sway(toWorld(posOf(b)), limb, tt), P = c < 2 ? A : B, T = normalize(B - A), V = EYE_DIR(P), S = normalize(cross(T, V));
    float near = ROOM(A); if (near < 0.02) HIDE
    float R = 0.0002 * exp2(float((c < 2 ? a.y : b.y) >> 16) / 6400.0) * s * near * ((a.w >> 16 & 1u) != 0u ? 0.83 : 1.0), sd = c == 0 || c == 3 ? -1.0 : 1.0;      // 草莖在影片裡是三角柱：看過去平均比圓的窄
#ifdef SHADOW
    P += S * (sd * max(R, uShadow.x * 0.6)); gl_Position = shadowPos(P);
#else
    float px = distance(P, uCam.xyz) * uMisc.x; P += S * (sd * max(R, px * 0.55)); gl_Position = uVP * vec4(P, 1.0); vN = T;
    vC = vec4(toLin(vec3(float(a.z & 255u), float(a.z >> 8 & 255u), float(a.z >> 16 & 255u)) / 255.0) * iTint, iCal); vU = vec4(sd, float(a.w >> 8 & 255u) / 255.0, fract(float(a.w >> 24) / 255.0 + ((a.z >> 24 & 1u) != 0u ? float(iSeed & 255u) / 255.0 : 0.0)), float(a.z >> 25) / 127.0); vM = ivec2(int(iU.w & 65535u) + int(a.w & 255u), 2 + int(a.w >> 16 & 1u));
#endif
#elif defined(BLADE)
    int bi = gl_VertexID >> 4, c = gl_VertexID & 15; float kp = keep(bi); if (kp <= 0.0) HIDE
    loadItem(); uvec4 r = rec(bi); float yaw = (float(r.y >> 16 & 255u) / 255.0 * 2.0 - 1.0) * PI, h = 0.001 * exp2(float(r.z & 65535u) / 5000.0), w = 0.0001 * exp2(float(r.z >> 16) / 6400.0) * iO.w * kp, e = float(r.w & 255u) * (0.5 / 255.0), bd = float(r.w >> 8 & 255u) * (1.5 / 255.0);
    vec3 o = vec3(cos(yaw), 0.0, sin(yaw)), S = vec3(-o.z, 0.0, o.x), p = posOf(r); int lv = c >> 1; float sd = (c & 1) == 0 ? -1.0 : 1.0, t = float(lv) / 4.0; vec3 d = vec3(0, cos(e), 0) + o * sin(e);
    for (int k = 0; k < lv; k++) { p += d * (h * 0.25); e += bd * (0.4 + float(k) / 4.0) * 0.55; d = vec3(0, cos(e), 0) + o * sin(e); }
    p += S * (sd * w * 0.5 * (lv == 4 ? 0.0 : 1.0 - 0.55 * t)); vec3 P = sway(toWorld(p), 0u, tt);
#ifdef SHADOW
    gl_Position = shadowPos(P);
#else
    gl_Position = uVP * vec4(P, 1.0); vN = dirWorld(cross(S, d) + S * (sd * 0.5)); vC = vec4(iTint * toLin(vec3(float(r.w >> 16 & 255u) / 255.0)), iCal * (0.75 + 0.35 * sat((P.y - iB.w) * 3.3))); vU = vec4(sd, t, fract(float(r.y >> 24) / 255.0 + float(iSeed & 255u) / 255.0), 0.0); vM = ivec2(int(iU.w & 65535u), 0);
#endif
#elif defined(FUZZ)
    int fi = gl_VertexID >> 2, c = gl_VertexID & 3; float kp = keep(fi); if (kp <= 0.0) HIDE
    loadItem(); uvec4 r = rec(fi); float h = 0.001 * exp2(float(r.y >> 16 & 255u) / 36.0); vec3 d = octDec(vec2(ivec2(int(r.z << 16) >> 16, int(r.z) >> 16)) / 32767.0), P = toWorld(posOf(r)); P += c == 2 ? d * h : normalize(cross(d, EYE_DIR(P))) * (h * 0.22 * iO.w * kp * (c == 0 ? -1.0 : 1.0));
#ifdef SHADOW
    gl_Position = shadowPos(P);
#else
    gl_Position = uVP * vec4(P, 1.0); vN = normalize(d + vec3(0, 0.6, 0)); vC = vec4(c < 2 ? toLin(vec3(float(r.y >> 24) / 255.0)) : toLin(vec3(float(r.w & 255u), float(r.w >> 8 & 255u), float(r.w >> 16 & 255u)) / 255.0), iCal); vU = vec4(0.0); vM = ivec2(int(iU.w & 65535u) + int(r.w >> 24), 0);
#endif
#endif
}
