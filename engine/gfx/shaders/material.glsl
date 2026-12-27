// 程式化材質：沒有貼圖檔，顏色與凹凸都從噪聲現算。輸入是「物件空間的位置」，所以東西移動時花紋跟著走。
const uint K_PLAIN = 0, K_STONE = 1, K_GROUND = 2, K_BARK = 3, K_LEAF = 4, K_GRASS = 5, K_SKIN = 6, K_HAIR = 7, K_COAT = 8, K_CLOTH = 9, K_LEATHER = 10, K_METAL = 11, K_EYE = 12, K_HOOF = 13, K_MOSS = 14, K_PETAL = 15, K_WOOD = 16, K_TILE = 17, K_GLASS = 18, K_WATER = 19, K_LIGHT = 20;
const uint MF_TWOSIDED = 1u;

vec3 hashf3(uint s) { uint a = hash(s + 1u), b = hash(a + 7u), c = hash(b + 13u); return vec3(a >> 8, b >> 8, c >> 8) * (1.0 / 16777216.0); }
struct Surf {
    vec3 P, Ng, N, T;                   // 位置、幾何法線（朝向看的人）、著色法線、順毛方向
    vec3 diff, trans;                   // 漫反射、漫透射
    vec3 F0;
    float rough, sheen;
    vec3 sheenCol;
    uint kind;
    bool front;
    uint inst;
    vec2 uv;
};
struct HitI { bool ok; float t; uint inst, prim; vec2 bc; bool front; mat4x3 o2w; };

vec4 nz(vec3 p, float lod) { return textureLod(tN, p * 0.125, lod); }                 // 週期 8 個單位
vec4 wz(vec3 p, float lod) { return textureLod(tW, p * 0.125, lod); }
vec3 bumpN(vec3 n, vec3 g, float k) { return normalize(n - k * (g - dot(g, n) * n)); }

// 石頭（石灰華、砂岩）：塊與塊的色差、赭色斑、往下流的深色水痕、沿層理拉長的孔洞、裂紋、地衣、苔。
// 細節主要放在顏色（去噪不會糊掉），凹凸只負責讓光影跟著走。
void mStone(inout Surf s, Mat m, vec3 po, vec3 nw, vec4 vc, vec4 aux, uint seed, float fp, mat3 nm) {
    vec3 q = po * m.a.y + vec3(hashf3(seed)) * 37.0;
    float l0 = log2(max(fp * m.a.y * 16.0, 1e-6));
    vec4 n0 = nz(q * 0.55, max(0.0, l0 - 0.9)), n1 = nz(q * 2.3 + 11.0, max(0.0, l0 + 1.2)), n2 = nz(q * 8.7 + 5.0, max(0.0, l0 + 3.1)), n3 = nz(q * 34.0, max(0.0, l0 + 5.1)), n4 = nz(q * 118.0 + 3.0, max(0.0, l0 + 6.9));
    vec3 bed = q * vec3(1.0, 2.4, 1.0) + vec3(0, n1.x * 0.35, 0);                                   // 層理：上下壓扁
    vec4 w0 = wz(bed * 6.0, max(0.0, l0 + 2.6)), w1 = wz(bed * 19.0 + 3.0, max(0.0, l0 + 4.3)), w2 = wz(bed * 52.0 + 7.0, max(0.0, l0 + 5.7));
    float vert = 1.0 - sq(nw.y), up = sat(nw.y);
    // 髒：低頻起伏＋縫（vc.a）＋凹處（aux.y）
    float big = n0.x * 0.75 + n1.x * 0.55 + n2.x * 0.30;
    float grime = smoothstep(-0.30, 0.50, big + (vc.a - 0.5) * 1.0 + aux.y * 0.9);
    vec4 st = nz(vec3(q.x * 4.3, q.y * 0.30, q.z * 4.3) + 7.0, max(0.0, l0 + 2.1)), st2 = nz(vec3(q.x * 15.0, q.y * 0.9, q.z * 15.0) + 2.0, max(0.0, l0 + 3.9));
    float streak = smoothstep(0.02, 0.42, st.x * 0.8 + st2.x * 0.35 + n0.x * 0.55) * vert;
    vec3 col = mix(m.base.rgb, m.base2.rgb, sat(grime * 0.72)) * vc.rgb;
    col = mix(col, col * vec3(1.16, 0.90, 0.60), sat(0.45 + n0.x * 1.3 - n1.x * 1.0) * 0.75);       // 赭色
    col *= 1.0 - 0.62 * streak * (0.55 + 0.45 * sat(0.5 + n1.x));                                    // 水痕
    // 層理的深淺帶、細顆粒
    float band = nz(vec3(q.x * 0.9, q.y * 13.0, q.z * 0.9) + 4.0, max(0.0, l0 + 3.7)).x;
    col *= 1.0 + 0.20 * band + 0.30 * n2.x + 0.34 * n3.x + 0.26 * n4.x;
    // 孔洞與裂紋
    float pm = smoothstep(-0.25, 0.20, n1.x + 0.5 * n0.x);
    float p0 = smoothstep(0.24, 0.10, w0.x + 0.10 * n3.x) * pm, p1 = smoothstep(0.30, 0.10, w1.x + 0.08 * n4.x) * smoothstep(-0.35, 0.15, n2.x + 0.4 * n0.x), p2 = smoothstep(0.30, 0.08, w2.x);
    float cr = smoothstep(0.045, 0.0, abs(n1.x * 0.8 + n2.x * 0.35 + n3.x * 0.06)) * smoothstep(0.02, 0.22, n0.x + 0.3 * n1.x);
    col *= (1.0 - 0.70 * p0) * (1.0 - 0.58 * p1) * (1.0 - 0.35 * p2) * (1.0 - 0.55 * cr);
    // 地衣：淺灰的圓斑
    float lich = smoothstep(0.26, 0.40, n1.x * 0.5 + n2.x * 0.6 + n3.x * 0.12) * smoothstep(-0.15, 0.25, -n0.x + 0.1);
    col = mix(col, vec3(0.46, 0.45, 0.35) * vc.rgb * (0.85 + 0.5 * n4.x), lich * 0.45);
    float ru = 0.35 + 0.65 * smoothstep(-0.05, 0.35, n0.x + 0.5 * n1.x);                             // 有的地方風化得粗、有的還留著磨平的面
    vec3 g = n1.yzw * 0.10 + n2.yzw * 0.20 * ru + n3.yzw * 0.55 * ru + n4.yzw * 0.50 - (w0.yzw * p0 * 2.2 + w1.yzw * p1 * 1.7 + w2.yzw * p2 * 0.8);
    s.N = bumpN(s.N, nm * g, m.a.x * 0.30);
    s.rough = clamp(m.base.a + n2.x * 0.08, 0.35, 1.0);
    // 藻膜：潮濕、背光的面有一層暗綠
    float alg = smoothstep(0.05, 0.55, aux.x * 0.9 + n0.x * 0.6 + n1.x * 0.35 + (vc.a - 0.45) * 0.5);
    col = mix(col, col * vec3(0.66, 0.74, 0.40), alg * 0.75);
    // 苔：喜歡朝上、潮濕（aux.x 由造形端給）的地方；邊緣一叢一叢的
    float mo = m.a.z + aux.x * 1.15 + (nw.y - 0.35) * 0.66 + n0.x * 0.42 + n1.x * 0.40 + n2.x * 0.32 + n3.x * 0.14 - 0.42;
    float mk = smoothstep(0.12, 0.30, mo);
    vec3 mc = mix(m.c3.rgb * vec3(0.75, 0.80, 0.8), m.c3.rgb * vec3(1.9, 1.55, 0.9), sat(0.42 + n1.x * 1.0 + n2.x * 0.5 + n3.x * 0.3)) * (0.55 + 0.75 * sat(0.45 + w1.x));
    vec4 n5 = nz(q * 210.0, max(0.0, l0 + 7.8)); s.N = normalize(mix(s.N, bumpN(s.N, nm * (n2.yzw * 0.5 + n3.yzw * 0.8 + n4.yzw * 1.1 + n5.yzw * 0.5), 0.42), mk)); mc *= 1.0 + 0.5 * n4.x + 0.45 * n5.x;
    s.rough = mix(s.rough, 0.95, mk);
    s.diff = mix(max(col, vec3(0.012)), max(mc, vec3(0.006)), mk); s.sheen = 0.35 * mk; s.sheenCol = mc * 1.6; s.F0 = vec3(0.035) * (1.0 - 0.7 * mk);
}
void mGround(inout Surf s, Mat m, vec3 po, vec3 nw, vec4 vc, vec4 aux, uint seed, float fp, mat3 nm) {
    vec3 q = po * m.a.y;
    float l0 = log2(max(fp * m.a.y * 16.0, 1e-6));
    vec4 n0 = nz(q * 0.8, max(0.0, l0 - 0.3)), n1 = nz(q * 3.7 + 3.0, max(0.0, l0 + 1.9)), n2 = nz(q * 15.0, max(0.0, l0 + 3.9)), n3 = nz(q * 47.0, max(0.0, l0 + 5.5));
    vec4 w0 = wz(q * 19.0, max(0.0, l0 + 4.2));
    float v = n0.x * 0.5 + n1.x * 0.5 + n2.x * 0.3;
    vec3 col = mix(m.base.rgb, m.base2.rgb, smoothstep(-0.4, 0.5, v)) * vc.rgb;
    float peb = smoothstep(0.26, 0.16, w0.x) * smoothstep(0.0, 0.3, n1.x + 0.1);
    col = mix(col, vec3(0.30, 0.26, 0.20), peb * 0.6);
    col *= 1.0 + 0.35 * n3.x + 0.25 * n2.x;
    float mk = smoothstep(0.0, 0.35, vc.a * 1.3 - 0.45 + n0.x * 0.45 + n1.x * 0.35 + m.a.z);
    vec3 mc = m.c3.rgb * mix(vec3(0.75), vec3(1.6, 1.3, 0.7), sat(0.5 + n1.x + n3.x * 0.4));
    col = mix(col, mc, mk);
    s.N = bumpN(s.N, nm * (n1.yzw * 0.3 + n2.yzw * 0.6 + n3.yzw * 0.7 - w0.yzw * peb), m.a.x * 0.33);
    s.diff = col; s.rough = 0.92; s.F0 = vec3(0.03); s.sheen = 0.25 * mk; s.sheenCol = mc;
}
// 樹皮：縱向的長裂溝＋斷開的塊狀皮＋細裂紋；溝裡深、皮面淺，受潮的一側長苔
void mBark(inout Surf s, Mat m, vec3 po, vec3 nw, vec4 vc, vec4 aux, uint seed, float fp, mat3 nm) {
    vec3 q = vec3(po.x, po.y * 0.22, po.z) * m.a.y + vec3(hashf3(seed)) * 17.0;
    float l0 = log2(max(fp * m.a.y * 16.0, 1e-6));
    vec4 n0 = nz(q * 2.0, max(0.0, l0 + 1.0)), n1 = nz(q * 9.0, max(0.0, l0 + 3.2)), n2 = nz(q * 33.0, max(0.0, l0 + 5.0)), n3 = nz(q * 120.0, max(0.0, l0 + 6.9));
    vec3 qw = q + n1.yzw * 0.010;
    vec4 w0 = wz(qw * 9.0, max(0.0, l0 + 3.2)), w1 = wz(qw * 27.0 + 4.0, max(0.0, l0 + 4.8));
    float crack = smoothstep(0.38, 0.72, w0.x + n2.x * 0.16), fine = smoothstep(0.42, 0.75, w1.x + n3.x * 0.15);
    float plate = nz(vec3(q.x * 9.0, q.y * 26.0, q.z * 9.0), max(0.0, l0 + 4.6)).x;                 // 橫向斷開
    vec3 col = mix(m.base.rgb * (1.0 + 0.35 * n0.x), m.base2.rgb, sat(crack * 0.95 + fine * 0.40)) * vc.rgb * (1.0 + 0.40 * n2.x + 0.30 * n3.x + 0.28 * plate);
    col = mix(col, col * vec3(0.80, 0.95, 0.72), smoothstep(0.0, 0.5, n0.x + 0.3 * n1.x) * 0.6);     // 地衣的灰綠
    float mk = smoothstep(0.15, 0.5, m.a.z + aux.x + n0.x * 0.6 + n1.x * 0.35 + n2.x * 0.2 + nw.y * 0.3 - 0.22) * (1.0 - 0.6 * crack);
    vec3 mc = m.c3.rgb * mix(vec3(0.8), vec3(1.6, 1.35, 0.8), sat(0.45 + n1.x + n3.x * 0.4));
    col = mix(col, mc * (0.8 + 0.5 * n3.x), mk);
    vec3 g = vec3(1.0, 0.22, 1.0) * (w0.yzw * 1.6 * smoothstep(0.15, 0.6, w0.x) + w1.yzw * 0.55 + n2.yzw * 0.45 + n3.yzw * 0.35);
    s.N = bumpN(s.N, nm * g, m.a.x * 0.42);
    s.diff = max(col, vec3(0.008)); s.rough = 0.9; s.F0 = vec3(0.03); s.sheen = 0.2 * mk; s.sheenCol = m.c3.rgb;
}
void mLeaf(inout Surf s, Mat m, vec3 po, vec4 vc, vec4 aux, uint seed, float fp, mat3 nm) {
    // aux.y：這片葉子自己的亂數；uv：葉片座標（x 橫向 -1..1、y 從柄到尖 0..1）
    float r = aux.y, d = aux.z;
    vec3 col = mix(m.base.rgb, m.base2.rgb, sat(r * 1.1 - 0.05)) * vc.rgb;
    col = mix(col, m.c3.rgb, smoothstep(0.93, 1.0, r) * 0.8 + d * 0.8);                 // 少數黃葉／枯葉
    float vein = 1.0 - smoothstep(0.0, 0.07, abs(s.uv.x)), side = abs(fract((s.uv.y * 1.3 - abs(s.uv.x) * 0.7) * 6.0) - 0.5);
    float fade = sat(1.0 - fp * 60.0);
    col *= 1.0 + fade * (0.35 * vein + 0.18 * smoothstep(0.38, 0.5, side)) + 0.12 * nz(po * 9.0, 2.0).x;
    float tr = m.a.w;
    s.diff = col * (1.0 - tr * 0.45);
    s.trans = pow(col, vec3(0.82)) * vec3(1.10, 1.08, 0.45) * tr;
    s.rough = m.base.a; s.F0 = vec3(0.04) * m.b.y;
    if (!s.front) { s.rough = min(1.0, s.rough + 0.25); s.diff *= 1.12; s.F0 *= 0.5; }
}
void mCloth(inout Surf s, Mat m, vec4 vc, vec4 aux, uint seed, float fp, vec3 Tu, vec3 Tv) {
    // 亞麻、棉紗：uv 是布面座標（公尺，x 橫、y 直）。順著直紗的細皺（兩種粗細）＋織紋；凹凸沿著布面的切線方向算
    vec2 u = s.uv * m.a.y; float l0 = log2(max(fp * m.a.y * 16.0, 1e-6)), z = float(seed & 7u) * 0.9;
    vec4 c1 = nz(vec3(u.x * 74.0 + u.y * 5.0, u.y * 13.0, 0.5 + z), max(0.0, l0 + 6.2)), c2 = nz(vec3(u.x * 230.0, u.y * 34.0, 3.7 + z), max(0.0, l0 + 7.8));
    vec4 e = nz(vec3(u * 5.0, 8.5 + z), max(0.0, l0 + 2.3)), k = nz(vec3(u * 30.0, 5.5 + z), max(0.0, l0 + 4.9));
    c1 *= 1.0 - m.c3.a; c2 *= 1.0 - m.c3.a; k.yzw *= 1.0 - 0.8 * m.c3.a;      // x3：0 皺紗、1 平整的布（真的皺褶在形狀裡；這裡留太多會像橘子皮）
    vec4 wa = nz(vec3(u.x * 1100.0, u.y * 60.0, 1.7), max(0.0, l0 + 10.1)), wb = nz(vec3(u.x * 60.0, u.y * 1100.0, 5.1), max(0.0, l0 + 10.1));
    vec3 bs = mix(m.base.rgb, m.base2.rgb, sat(0.5 + e.x * 0.45 + k.x * 0.16));
    if (m.b.w > 0.0) {                                       // 條紋：x2 寬度（公尺，沿布面直向），x1＝1 變成格子；顏色是 color3
        vec2 q = s.uv / m.b.w, w2 = vec2(max(0.0015, fp * 0.7) / m.b.w), t = smoothstep(vec2(0.25) - w2, vec2(0.25) + w2, abs(fract(q) - 0.5)); bs = mix(bs, m.c3.rgb, m.b.z > 0.5 ? 0.5 * t.x + 0.5 * t.y : t.y);
    }
    vec3 col = bs * vc.rgb * (1.0 + 0.16 * (wa.x + wb.x) + 0.10 * c1.x + 0.08 * c2.x);
    vec2 g = vec2(c1.y * 0.20 + c2.y * 0.15 + k.y * 0.10 + wa.y * 0.10, c1.z * 0.05 + c2.z * 0.05 + k.z * 0.10 + wb.z * 0.10) * m.a.x;
    s.N = normalize(s.N - (s.front ? 1.0 : -1.0) * (Tu * g.x + Tv * g.y));
    float tr = m.a.w;
    s.diff = col * (1.0 - tr * 0.5);
    s.trans = col * mix(vec3(0.8), sqrt(max(col, vec3(0.02))) * 1.25, 0.6) * tr;
    s.rough = m.base.a; s.F0 = vec3(0.03); s.sheen = m.b.x; s.sheenCol = sqrt(col);
}
// 皮膚。aux：油光、嘴唇、濕的（眼頭、眼皮的邊、嘴巴裡）。細紋只給反光用，漫射看平滑的面（s.T，見 shade.glsl）
void mSkin(inout Surf s, Mat m, vec3 po, vec4 vc, vec4 aux, uint seed, float fp, mat3 nm) {
    float l0 = log2(max(fp * 16.0, 1e-6)), oil = aux.x, lip = aux.y, wet = aux.z;
    vec4 n0 = nz(po * 23.0, max(0.0, l0 + 4.5)), n1 = nz(po * 90.0, max(0.0, l0 + 6.5)), n2 = nz(po * 330.0, max(0.0, l0 + 8.4)), w = wz(po * 700.0, max(0.0, l0 + 9.5)), c = wz(po * 1300.0, max(0.0, l0 + 10.3));
    float dry = (1.0 - lip) * (1.0 - wet), q = smoothstep(0.42, 0.10, w.x), pore = q * dry * mix(0.45, 1.0, oil) * smoothstep(-0.5, 0.3, n1.x + n0.x);      // 毛孔：一點四公釐一個，鼻子、額頭明顯，臉頰外側淡
    vec3 g = w.yzw * (4.0 * q * (1.0 - q) * 0.30 * pore) + c.yzw * (0.17 * dry) + n2.yzw * 0.012;      // 反光裡一粒一粒的小亮點：0.8 公釐一格的細紋
    if (lip > 0.01) { vec4 r = nz(vec3(po.x * 640.0, po.y * 90.0, po.z * 90.0), max(0.0, l0 + 9.3)), r2 = nz(vec3(po.x * 260.0, po.y * 60.0, po.z * 60.0) + 3.0, max(0.0, l0 + 8.0)); g += (vec3(r.y, r.z * 0.14, r.w * 0.14) * 0.13 + vec3(r2.y, r2.z * 0.2, r2.w * 0.2) * 0.11) * lip; vc.rgb *= 1.0 + (r.x * 0.08 + r2.x * 0.08) * lip; }      // 嘴唇的直紋
    vec3 col = vc.rgb * (1.0 + vec3(0.040, 0.065, 0.070) * n0.x + vec3(0.040, 0.070, 0.070) * n1.x + vec3(0.030, 0.045, 0.045) * n2.x) * (1.0 - vec3(0.14, 0.19, 0.20) * pore) * (1.0 + 0.10 * (c.x - 0.52) * dry);
    s.T = s.N; s.N = bumpN(s.N, nm * g, m.a.x);
    float bare = smoothstep(0.03, 0.16, luma(vc.rgb));              // 塗成深色的地方（髮線以內的頭皮、鼻孔、睫毛根）不反光，不然頂上的藍天會映成紫色
    s.diff = col; s.rough = clamp(mix(m.base.a - oil * 0.15 - lip * 0.12 + n1.x * 0.03, 0.16, wet), 0.14, 1.0); s.rough = sqrt(sqrt(s.rough * s.rough * s.rough * s.rough + 0.030 * dry * smoothstep(8.8, 12.6, l0 + 10.3 + 8.0)));      /* 離得遠、細紋小到看不見的時候，反光要跟著散開 */ s.F0 = vec3(0.034 + 0.006 * lip) * m.b.y * mix(0.15, 1.0, max(bare, wet)); s.sheen = 0.10 * bare * dry; s.sheenCol = vec3(1.0, 0.85, 0.75);
}
void mCoat(inout Surf s, Mat m, vec3 po, vec4 vc, vec4 aux, uint seed, float fp, mat3 nm) {
    // 馬的短毛：把細噪聲沿著順毛方向抹開（線積分），得到一絲一絲的紋路；高光也跟著毛向散開
    vec3 T = s.T, B = normalize(cross(s.N, T));
    float l0 = log2(max(fp * 16.0, 1e-6));
    vec3 To = normalize(transpose(nm) * T), Bo = normalize(transpose(nm) * B);
    vec2 f = vec2(0), f2 = vec2(0);
    for (int i = 0; i < 6; i++) { float k = (float(i) - 2.5); vec4 a = nz(po * 380.0 + To * k * 1.5, max(0.0, l0 + 8.6)), b = nz(po * 120.0 + To * k * 1.4 + 9.0, max(0.0, l0 + 6.9)); f += vec2(a.x, dot(a.yzw, Bo)); f2 += vec2(b.x, dot(b.yzw, Bo)); }
    f *= 0.30; f2 *= 0.30;
    vec4 n0 = nz(po * 5.0, max(0.0, l0 + 2.3)), n1 = nz(po * 17.0, max(0.0, l0 + 4.1));
    vec3 col = vc.rgb * max(0.2, 1.0 + 0.38 * f.x + 0.10 * f2.x + 0.16 * n0.x + 0.08 * n1.x);
    s.N = normalize(s.N - B * (f.y * 0.09 + f2.y * 0.025) * m.a.x);
    s.diff = col; s.rough = clamp(m.base.a + 0.08 * n0.x, 0.25, 1.0); s.F0 = mix(vec3(0.045), vc.rgb * 0.35 + 0.02, 0.45) * m.b.y * (1.0 + 0.5 * f.x); s.sheen = m.b.x; s.sheenCol = vc.rgb * 1.8 + 0.03;
}
void mLeather(inout Surf s, Mat m, vec3 po, vec4 vc, vec4 aux, uint seed, float fp, mat3 nm) {
    float l0 = log2(max(fp * m.a.y * 16.0, 1e-6));
    vec3 q = po * m.a.y;
    vec4 w = wz(q * 230.0, max(0.0, l0 + 7.8)), n0 = nz(q * 14.0, max(0.0, l0 + 3.8)), n1 = nz(q * 55.0, max(0.0, l0 + 5.8));
    float wear = sat(aux.x + smoothstep(0.1, 0.6, n0.x + n1.x * 0.4) * 0.5);
    s.diff = mix(m.base.rgb, m.base2.rgb, wear) * vc.rgb * (1.0 + 0.2 * n1.x);
    s.N = bumpN(s.N, nm * (w.yzw * 0.55 + n1.yzw * 0.3), m.a.x * 0.16);
    s.rough = clamp(m.base.a + wear * 0.15 + n0.x * 0.08, 0.15, 1.0); s.F0 = vec3(0.045) * m.b.y;
}
void mEye(inout Surf s, Mat m, vec3 po, vec4 vc, vec4 aux) {
    // uv.x：離瞳孔中心的角度（弧度）；uv.y：繞一圈 0..1（接縫在正上方，0.5 在正下方）。aux.x：眼皮和睫毛在這裡擋掉多少光
    float r = s.uv.x, a = s.uv.y, iris = m.b.z, pup = m.b.w, t = r / iris, down = 0.5 - 0.5 * cos(a * 2.0 * PI);
    float f1 = nz(vec3(a * 56.0, t * 2.2, 0.3), 0.0).x, f2 = nz(vec3(a * 136.0, t * 3.0, 2.3), 0.0).x, f3 = nz(vec3(a * 16.0, t * 1.0, 5.1), 0.0).x, edge = 0.60 + 0.10 * f3 + 0.05 * f1;      // 虹膜：一絲一絲放射狀的纖維；edge：離瞳孔六成的地方那一圈皺褶，裡外顏色不同
    vec3 ic = mix(m.base2.rgb, m.base.rgb, sat(0.50 + 0.55 * f1 + 0.50 * f2 + 0.30 * smoothstep(0.35, 0.85, t))); ic *= 1.0 + 0.40 * exp(-sq1((t - edge) * 9.0)) + 0.30 * f2; ic = mix(ic, ic * vec3(1.25, 0.95, 0.70), smoothstep(edge, edge - 0.12, t) * 0.7);
    ic *= mix(0.60, 1.45, down * smoothstep(0.35, 0.9, t) + 0.35 * (1.0 - smoothstep(0.35, 0.9, t)));                                                    // 光從上面進來，被角膜折到對面：虹膜下半邊比較亮
    ic *= 1.0 - 0.80 * smoothstep(0.74, 1.0, t);                                          // 外圈的深色環
    float vein = smoothstep(0.86, 1.0, 1.0 - abs(nz(po * vec3(230.0, 420.0, 230.0), 0.0).x + 0.35 * nz(po * 700.0, 0.0).x)) * smoothstep(1.35, 2.6, r / iris);      // 眼白的血絲：靠眼角才有
    vec3 white = m.c3.rgb * mix(vec3(1.0), vec3(1.0, 0.62, 0.55), 0.45 * vein), col = mix(white, ic, 1.0 - smoothstep(0.90, 1.09, t));
    col = mix(col, vec3(0.004), 1.0 - smoothstep(pup * 0.90, pup * 1.10, r));
    s.diff = col * vc.rgb * (1.0 - 0.72 * aux.x); s.rough = 0.05; s.F0 = vec3(0.03) * (1.0 - 0.75 * aux.x);
}

// 木頭：年輪拉長成木紋＋順紋的細纖維。x1：紋路方向（0 跟著每根木料的長邊、1 x、2 y、3 z）；x2：拼板的寬度（公尺，0＝整塊）
void mWood(inout Surf s, Mat m, vec3 po, vec4 vc, vec4 aux, uint seed, float fp, mat3 nm) {
    vec3 T, B, C, o = hashf3(seed) * 9.0; float gap = 0.0, tone = 1.0;
    if (m.b.z < 0.5) { T = octDec(s.uv); vec3 b1 = normalize(cross(vec3(0.39, 0.57, 0.723), T) + vec3(1e-6, 0, 0)), b2 = cross(T, b1); float an = (aux.x + aux.y / 255.0) * PI; B = b1 * cos(an) + b2 * sin(an); o += fract(aux.z * vec3(7.13, 17.7, 41.3)) * 5.0; } else { T = vec3(m.b.z < 1.5, m.b.z > 1.5 && m.b.z < 2.5, m.b.z > 2.5); B = T.yzx; }      // uv 存長邊的方向，aux 存次長邊的角度與這根木料的亂數（和 shape.cpp 的 grain 是一對）
    C = cross(T, B); vec3 q = vec3(dot(po, T), dot(po, C), dot(po, B));
    if (m.b.w > 0.0) { float u = q.z / m.b.w, id = floor(u), e = abs(fract(u) - 0.5); vec3 h = hashf3(uint(int(id) + 4096) * 31u + seed); gap = smoothstep(0.5 - max(0.018, 0.7 * fp / m.b.w), 0.5, e); o += h * 7.0; tone = 0.82 + 0.36 * h.x; }
    vec3 g = q * m.a.y + o; float l0 = log2(max(fp * m.a.y * 16.0, 1e-6));
    vec4 n0 = nz(g * vec3(0.7, 3.0, 3.0), max(0.0, l0 + 1.6)), n1 = nz(g * vec3(5.0, 90.0, 90.0), max(0.0, l0 + 6.5)), n2 = nz(g * vec3(1.3, 11.0, 11.0) + 3.0, max(0.0, l0 + 3.5));
    vec2 c = (fract(o.yz * 3.7) - 0.5) * vec2(0.10, 0.10) - vec2(0.05, 0.0);
    float r = length(q.yz * m.a.y - c + n0.xy * 0.030) * 62.0 + n2.x * 1.3, f = fract(r), late = smoothstep(0.20, 0.88, f) * (1.0 - smoothstep(0.92, 1.0, f)) * (1.0 - smoothstep(0.25, 0.9, fp * 62.0 * m.a.y));
    vec3 col = mix(m.base.rgb, m.base2.rgb, sat(0.18 + late * 0.55 + n1.x * 0.45 + n0.x * 0.35)) * vc.rgb * tone, gr = T * (n1.y * 0.1) + C * n1.z + B * n1.w;
    s.diff = col * (1.0 - 0.8 * gap); s.N = bumpN(s.N, nm * gr, 0.05 * m.a.x); s.rough = clamp(m.base.a + n1.x * 0.12 + late * 0.05, 0.05, 1.0); s.F0 = vec3(0.04) * m.b.y;
}
// 磚、磁磚、玻璃帷幕的格子：x1 寬、x2 高（公尺）、x3 每一排錯開多少（磚牆 0.5）、scale 縫寬（公分）；color2 塊與塊的色差、color3 縫
void mTile(inout Surf s, Mat m, vec3 po, vec3 nw, vec4 vc, uint seed, float fp, mat3 nm) {
    vec3 an = abs(transpose(nm) * nw); int ax = an.y > max(an.x, an.z) ? 1 : an.x > an.z ? 0 : 2; vec2 q = ax == 1 ? po.xz : ax == 0 ? po.zy : po.xy, sz = vec2(m.b.z > 0.0 ? m.b.z : 0.3, m.b.w > 0.0 ? m.b.w : 0.3);
    float row = floor(q.y / sz.y); q.x += row * m.c3.a * sz.x; vec2 u = q / sz, id = floor(u), e = (0.5 - abs(fract(u) - 0.5)) * sz; vec3 h = hashf3(uint(int(id.x) + 9973) * 7919u ^ uint(int(id.y) + 9973) * 104729u ^ seed);
    float g = 0.005 * m.a.y, w = max(0.0012, fp * 0.7), joint = 1.0 - smoothstep(g - w, g + w, min(e.x, e.y)), l0 = log2(max(fp * 16.0, 1e-6)); vec4 n0 = nz(po * 9.0, max(0.0, l0 + 3.2)), n1 = nz(po * 70.0, max(0.0, l0 + 6.1));
    vec3 col = mix(m.base.rgb, m.base2.rgb, sat(h.x + n0.x * 0.4)) * (1.0 + 0.10 * n1.x + 0.10 * n0.x); s.diff = mix(col, m.c3.rgb * (1.0 + 0.3 * n1.x), joint) * vc.rgb; s.rough = clamp(mix(m.base.a + n1.x * 0.05, 0.95, joint), 0.03, 1.0); s.F0 = vec3(0.04) * m.b.y * (1.0 - 0.8 * joint);
    float bev = 0.004 + g; vec2 d = (vec2(1.0) - smoothstep(vec2(g), vec2(g + bev), e)) * sign(fract(u) - 0.5); vec3 t = ax == 1 ? vec3(d.x, 0, d.y) : ax == 0 ? vec3(0, d.y, d.x) : vec3(d.x, d.y, 0);
    s.N = normalize(s.N + nm * (t * 0.30 * (1.0 - joint) * (1.0 - smoothstep(0.002, 0.012, fp))) * m.a.x + nm * ((h - 0.5) * 0.02) * m.a.x * (1.0 - joint)); s.N = bumpN(s.N, nm * n1.yzw, 0.02 * m.a.x);
}

void mStrand(inout Surf s, Mat m, vec4 vc, vec4 aux) {                        // 髮絲。aux：根→梢、每根的亂數、反光散開（鬍子）
    float r = aux.y, t = aux.x;
    s.diff = mix(m.base.rgb, m.base2.rgb, sat(t * m.b.z + (r - 0.5) * m.b.w)) * vc.rgb * (0.78 + 0.44 * r); s.rough = m.base.a; s.F0 = vec3(m.b.y * (1.0 - 0.86 * aux.z) * (0.35 + 1.5 * sq1(fract(r * 13.7))), (fract(r * 7.31) - 0.5) * 0.20, 0.0);
}
void mMetal(inout Surf s, Mat m, vec3 po, vec4 vc, float fp, mat3 nm) {
    float l0 = log2(max(fp * 16.0, 1e-6)); vec4 n0 = nz(po * 40.0, max(0.0, l0 + 5.3)), n1 = nz(po * 170.0, max(0.0, l0 + 7.4));
    float ox = smoothstep(0.0, 0.5, n0.x + n1.x * 0.4 + m.b.z - 0.3);
    s.F0 = mix(m.base.rgb, m.base2.rgb * 0.4, ox) * vc.rgb; s.diff = m.base2.rgb * ox * 0.5; s.rough = clamp(m.base.a + ox * 0.35 + n1.x * 0.08, 0.08, 1.0); s.N = bumpN(s.N, nm * n1.yzw, 0.05 * m.a.x);
}
void mHoof(inout Surf s, Mat m, vec3 po, vec4 vc, float fp, mat3 nm) {
    float l0 = log2(max(fp * 16.0, 1e-6)); vec4 n0 = nz(vec3(po.x * 60.0, po.y * 160.0, po.z * 60.0), max(0.0, l0 + 7.0)), n1 = nz(po * 25.0, max(0.0, l0 + 4.6));
    s.diff = mix(m.base.rgb, m.base2.rgb, sat(0.5 + n0.x * 0.8 + n1.x * 0.5)) * vc.rgb; s.N = bumpN(s.N, nm * n0.yzw * vec3(0.4, 1, 0.4), 0.10 * m.a.x); s.rough = m.base.a;
}
void mPlain(inout Surf s, Mat m, vec3 po, vec4 vc, uint seed, float fp, mat3 nm) {      // x1：顏色不均勻的程度（灰泥、水泥、柏油、舊漆）
    float l0 = log2(max(fp * m.a.y * 16.0, 1e-6)); vec3 q = po * m.a.y + hashf3(seed) * 17.0; vec4 n0 = nz(q * 1.7, max(0.0, l0 + 0.8)), n1 = nz(q * 12.0, max(0.0, l0 + 3.6)), n2 = nz(q * 150.0, max(0.0, l0 + 7.2));
    float k = m.b.z; s.diff = mix(s.diff, m.base2.rgb * vc.rgb, sat((n0.x + n1.x * 0.6) * k)) * (1.0 + k * (0.35 * n1.x + 0.5 * n2.x)); s.rough = clamp(s.rough + 0.2 * k * n1.x, 0.03, 1.0); s.N = bumpN(s.N, nm * (n2.yzw + n1.yzw * 0.4), 0.10 * k * m.a.x);
}
Surf evalSurf(HitI h, vec3 ro, vec3 rd, float cone) {
    Inst I = F.insts.v[h.inst];
    uint i0 = I.idx.v[h.prim * 3], i1 = I.idx.v[h.prim * 3 + 1], i2 = I.idx.v[h.prim * 3 + 2];
    vec3 p0 = I.pos.v[i0], p1 = I.pos.v[i1], p2 = I.pos.v[i2];
    Attr a0 = I.attr.v[i0], a1 = I.attr.v[i1], a2 = I.attr.v[i2];
    vec3 w = vec3(1.0 - h.bc.x - h.bc.y, h.bc);
    vec3 po = p0 * w.x + p1 * w.y + p2 * w.z;
    mat3 L = mat3(h.o2w[0], h.o2w[1], h.o2w[2]);
    // 法線矩陣＝伴隨矩陣（允許非等比縮放、鏡射）
    mat3 nm = mat3(cross(L[1], L[2]), cross(L[2], L[0]), cross(L[0], L[1]));
    if (dot(L[0], nm[0]) < 0) nm = -nm;
    nm /= max(1e-20, pow(abs(dot(L[0], nm[0])), 2.0 / 3.0));
    Surf s;
    s.P = h.o2w * vec4(po, 1.0);
    vec3 ng = normalize(nm * cross(p1 - p0, p2 - p0));
    vec3 n = octDec(unpackSnorm2x16(a0.n)) * w.x + octDec(unpackSnorm2x16(a1.n)) * w.y + octDec(unpackSnorm2x16(a2.n)) * w.z;
    n = normalize(nm * n);
    if (dot(n, ng) < 0) ng = -ng;
    bool toward = dot(ng, rd) < 0;
    s.front = toward || dot(n, rd) < -0.05;                 // 皮膚彎折時偶爾有翻過去的小三角形：頂點法向朝著看的人就算正面，不然會變成黑色的刻痕
    s.Ng = toward ? ng : -ng;
    s.N = s.front ? n : -n;
    vec2 uv = unpackHalf2x16(a0.uv) * w.x + unpackHalf2x16(a1.uv) * w.y + unpackHalf2x16(a2.uv) * w.z;
    s.uv = uv;
    if ((I.flags & 1u) != 0u) {                             // 會變形的網格：花紋在「靜止時的形狀」上取樣；梯度用三角形的轉動帶到現在的方向
        vec3 r0 = I.rest.v[i0], r1 = I.rest.v[i1], r2 = I.rest.v[i2]; po = r0 * w.x + r1 * w.y + r2 * w.z;
        vec3 c0 = p1 - p0, cn = cross(c0, p2 - p0), b0 = r1 - r0, bn = cross(b0, r2 - r0);
        if (dot(cn, cn) > 1e-30 && dot(bn, bn) > 1e-30) { c0 = normalize(c0); cn = normalize(cn); b0 = normalize(b0); bn = normalize(bn); nm = L * mat3(c0, cn, cross(c0, cn)) * transpose(mat3(b0, bn, cross(b0, bn))); }
    }
    vec4 vc = unpackUnorm4x8(a0.c) * w.x + unpackUnorm4x8(a1.c) * w.y + unpackUnorm4x8(a2.c) * w.z;
    vc.rgb = toLin(vc.rgb) * I.tint.rgb;
    vec3 aux = unpackUnorm4x8(a0.aux).yzw * w.x + unpackUnorm4x8(a1.aux).yzw * w.y + unpackUnorm4x8(a2.aux).yzw * w.z;
    vec4 ax = vec4(aux, 0.0);
    // 材質槽取權重最大的頂點
    uint ms = (w.x >= w.y && w.x >= w.z ? a0.aux : w.y >= w.z ? a1.aux : a2.aux) & 255u;
    Mat m = F.mats.v[I.matBase + ms];
    s.kind = m.k.x; s.inst = h.inst;
    s.trans = vec3(0); s.sheen = 0.0; s.sheenCol = vec3(1); s.T = vec3(0, 1, 0);
    s.F0 = vec3(0.04) * m.b.y; s.rough = m.base.a; s.diff = m.base.rgb * vc.rgb;
    float fp = h.t * cone / max(0.15, abs(dot(s.N, rd)));                                   // 一個像素在表面上多大（公尺）
    switch (m.k.x) {
        case K_STONE: mStone(s, m, po, s.N, vc, ax, I.seed, fp, nm); break;
        case K_GROUND: mGround(s, m, s.P, s.N, vc, ax, I.seed, fp, nm); break;
        case K_BARK: mBark(s, m, po, s.N, vc, ax, I.seed, fp, nm); break;
        case K_LEAF: mLeaf(s, m, po, vc, ax, I.seed, fp, nm); break;
        case K_GRASS: {
            float t = uv.y, r = fract(ax.y + float(I.seed & 255u) / 255.0);
            vec3 c = mix(m.base2.rgb, m.base.rgb, smoothstep(0.0, 0.7, t)); c = mix(c, m.c3.rgb, smoothstep(0.72, 1.0, r) * 0.75 + 0.25 * smoothstep(0.7, 1.0, t));
            s.diff = c * vc.rgb * (0.8 + 0.4 * r) * (1.0 - 0.4 * m.a.w); s.trans = c * vc.rgb * vec3(1.25, 1.2, 0.5) * m.a.w; s.rough = 0.5; s.F0 = vec3(0.035); break; }
        case K_SKIN: mSkin(s, m, po, vc, ax, I.seed, fp, nm); break;
        case K_HAIR: s.T = normalize(L * octDec(uv)); mStrand(s, m, vc, ax); break;
        case K_COAT: s.T = normalize(L * octDec(uv)); mCoat(s, m, po, vc, ax, I.seed, fp, nm); break;
        case K_CLOTH: {
            vec2 q0 = unpackHalf2x16(a0.uv), d1 = unpackHalf2x16(a1.uv) - q0, d2 = unpackHalf2x16(a2.uv) - q0; float det = d1.x * d2.y - d1.y * d2.x; vec3 e1 = L * (p1 - p0), e2 = L * (p2 - p0), Tu = vec3(0), Tv = vec3(0);
            if (abs(det) > 1e-14) { Tu = (e1 * d2.y - e2 * d1.y) * sign(det); Tv = (e2 * d1.x - e1 * d2.x) * sign(det); Tu = normalize(Tu - s.N * dot(Tu, s.N) + 1e-12); Tv = normalize(Tv - s.N * dot(Tv, s.N) + 1e-12); }
            mCloth(s, m, vc, ax, I.seed, fp, Tu, Tv); break; }
        case K_LEATHER: mLeather(s, m, po, vc, ax, I.seed, fp, nm); break;
        case K_METAL: mMetal(s, m, po, vc, fp, nm); break;
        case K_EYE: mEye(s, m, po, vc, ax); break;
        case K_HOOF: mHoof(s, m, po, vc, fp, nm); break;
        case K_MOSS: {
            float l0 = log2(max(fp * 16.0, 1e-6)); vec4 n0 = nz(po * 6.0, max(0.0, l0 + 2.6)), n1 = nz(po * 60.0, max(0.0, l0 + 5.9)), n2 = nz(po * 210.0, max(0.0, l0 + 7.7));
            s.diff = mix(m.base.rgb, m.base2.rgb, sat(0.5 + n0.x + n1.x * 0.5)) * vc.rgb * (1.0 + 0.5 * n2.x); s.N = bumpN(s.N, nm * (n1.yzw + n2.yzw), 0.35 * m.a.x); s.rough = 1.0; s.F0 = vec3(0.02); s.sheen = 0.4; s.sheenCol = m.base2.rgb * 1.5; break; }
        case K_PETAL: s.trans = s.diff * m.a.w; s.diff *= 1.0 - 0.4 * m.a.w; break;
        case K_PLAIN: if (m.b.z > 0.0) mPlain(s, m, po, vc, I.seed, fp, nm); break;
        case K_WOOD: mWood(s, m, po, vc, ax, I.seed, fp, nm); break;
        case K_TILE: mTile(s, m, po, s.N, vc, I.seed, fp, nm); break;
        case K_GLASS: case K_WATER: {                               // T＝(折射率, 是不是薄片, 多深才變色)，sheenCol＝染色；光怎麼走在 pt.comp
            float ior = m.b.z > 1.0 ? m.b.z : m.k.x == K_WATER ? 1.33 : 1.5; s.diff = vec3(0); s.F0 = vec3(sq1((ior - 1.0) / (ior + 1.0))); s.sheenCol = m.base.rgb * vc.rgb; s.T = vec3(ior, m.k.x == K_GLASS && m.b.w <= 0.0 ? 1.0 : 0.0, m.b.w > 0.0 ? m.b.w : 1.0);
            if (m.k.x == K_WATER) { float t = F.fogC.w, l0 = log2(max(fp * m.a.y * 16.0, 1e-6)); vec3 q = vec3(s.P.x, 0.0, s.P.z) * m.a.y; vec4 a = nz(q * vec3(1.1, 1, 1.6) + vec3(t * 0.12, t * 0.30, t * 0.05), max(0.0, l0 + 0.5)), b = nz(q * 3.7 + vec3(-t * 0.25, 5.0 + t * 0.55, t * 0.2), max(0.0, l0 + 1.9)), c = nz(q * 13.0 + vec3(t * 0.5, 9.0 + t * 0.9, -t * 0.4), max(0.0, l0 + 3.7)); vec3 g = a.yzw + b.yzw * 0.7 + c.yzw * 0.35; s.N = bumpN(s.N, vec3(g.x, 0, g.z), 0.045 * m.a.x); }
            break; }
        case K_LIGHT: s.sheenCol = m.base.rgb * vc.rgb * (m.b.z > 0.0 ? m.b.z : 1.0); s.diff = vec3(0); s.F0 = vec3(0); break;      // 自己發光；真正照亮旁邊靠 lights
        default: break;
    }
    if (m.base2.a > 0.0 && m.k.x == K_PLAIN) { s.F0 = mix(s.F0, s.diff, m.base2.a); s.diff *= 1.0 - m.base2.a; }
    // 凹凸後的法線不要翻到背面去
    float nv = dot(s.N, -rd);
    if (nv < 0.02) s.N = normalize(s.N + (0.02 - nv) * -rd);
    s.diff = min(s.diff, vec3(0.92)); s.trans = min(s.trans, vec3(0.9) - min(s.diff, vec3(0.88)));
    return s;
}
