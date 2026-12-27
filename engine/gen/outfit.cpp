// 穿在身上、跟著骨頭走的東西：上衣、腰帶、頭髮、眉毛、睫毛。會飄的裙子與披肩在 anim/cloth。
#include "facelib.h"
#include "human.h"

namespace i2m {
namespace {
// 一小撮毛（眉毛、睫毛）：扁扁的彎帶，根部釘在臉上的 at
void lash(Mesh& m, std::vector<Stuck>& st, const Pin& at, bool isLash, Vec3 a, Vec3 dir, Vec3 bend, f32 L, f32 w, u32 mat, f32 rnd) {
    const int K = 4; Vec3 pp[K + 1]; for (int k = 0; k <= K; k++) { f32 t = (f32)k / K; pp[k] = a + dir * (L * t) + bend * (L * t * t); }
    u32 b = (u32)m.p.size(); st.push_back({b, (K + 1) * 2, at, isLash}); for (int k = 0; k <= K; k++) { Vec3 T = norm(pp[mmin(k + 1, K)] - pp[mmax(k - 1, 0)]); f32 an = rnd * TAU; Vec3 X = perp(T), Y = cross(T, X), sd = X * cosf(an) + Y * sinf(an); f32 ww = w * 0.5f * (1 - 0.85f * (f32)k / K); for (int e = 0; e < 2; e++) { m.vert(pp[k] + sd * (e ? ww : -ww), norm(cross(sd, T)), octEnc(T), 0xffffffff, packAux(mat, (f32)k / K, rnd)); Skin4 s; for (int z = 0; z < 4; z++) s.j[z] = HB_HEAD; m.skin.push_back(s); } if (k) { u32 q = b + (u32)k * 2; m.quad(q - 2, q - 1, q + 1, q); } }
}
// 頭的表面當成距離場用（從原點看出去多遠）：頭髮只需要知道自己在頭皮的外面還是裡面、頭皮朝哪邊
SdfFn headField(const FaceShape& F) { return [&F](Vec3 p) { Vec3 q = F.toQ(p); return (len(q) - F.skull(q)) * F.hs; }; }
}  // namespace

// 其他髮型：short（短髮）、bob（齊耳）、ponytail（馬尾）、bun（髮髻）、none；beard（鬍子的長度，公尺）可以和任何髮型一起用。
// 頭座標 q＝(左右, 高, 前)。除了馬尾垂下來的那段和齊耳短髮的髮尾，其餘都跟著頭、不必模擬
// 分線兩邊的頭髮從同一個高度往外倒：越靠近分線越貼頭皮，最高只到分線那裡的切平面（z 比 end 更後面就沒有分線了）。
// 不這樣的話，從側面看，另一邊的髮絲會一根根立在頭頂上；從正面看，分線是一個缺口
static f32 byPart(const FaceShape& F, f32 h, Vec3 x, f32 part, f32 end, f32 up = 0.30f, f32 brow = 0) { h = mmin(h, 0.0014f + brow * msmooth(0.030f, 0.060f, x.z) + sq(x.x - part) / 0.19f + 0.030f * msmooth(end, end - 0.045f, x.z)); return mmin(h, 0.0016f + up * mmax(0.0f, F.inHair(x)) + 0.030f * msmooth(0.050f, 0.030f, x.z)); }      // 額頭的髮際線也一樣：邊上貼著皮膚，越往裡越蓬（up：每往裡一公尺高多少；brow：分線在額頭那一端可以多高，兩邊交錯著長才用）
static f32 thick(f32 dx, f32 z, f32 end, f32 rest = 0.42f) { return rest + (1 - rest) * gaussf(dx, 0.011f) * msmooth(end - 0.03f, end, z); }      // 髮根撒得多密：分線兩邊密一倍以上，不然看得到一根一根的（rest：其他地方是那裡的幾成）
void styledHair(GenCtx& c, const Json& j, HumanBuild& B, const std::string& where, const std::string& style) {
    Model& M = B.m; const FaceShape& F = B.shape.face; const SdfFn all = headField(F); const Dummy& D = Dummy::get(); const BodyShape& me = B.shape.me; HairSet& H = B.hair; H.mat = j.has("hairColor") ? c.slot(M, "hair", j.color("hairColor", Vec3(0.1f)), where) : c.slot(M, j.str("hair", "hair"), where); H.mat2 = j.has("beardColor") ? c.slot(M, "hair", j.color("beardColor", Vec3(0.1f)), where) : H.mat; H.rest.clear(); Rng r(43);
    static const char* OK[] = {"short", "bob", "ponytail", "bun", "none"}; bool known = false; for (auto o : OK) known |= style == o; if (!known) { c.error(where + ".hairStyle", "不認得「" + style + "」；可以用 long、short、bob、ponytail、bun、none"); return; }
    const bool tail = style == "ponytail", bun = style == "bun", bob = style == "bob", crop = style == "short"; auto num = [&](const char* key, f32 d, f32 lo, f32 hi) { return c.num(j, key, d, lo, hi, where); }; const f32 beard = num("beard", 0, 0, 0.5f), LEN = num("hairLength", crop ? 0.056f : bob ? 0.27f : 0.40f, 0, 1.5f), part = num("hairPart", 0.022f, -0.1f, 0.1f), VOL = num("hairVolume", 1, 0, 4), fringe = num("fringe", me.young ? crop ? 0.75f : bob ? 1.0f : 0.0f : 0.0f, 0, 1);      // fringe：瀏海（小孩的短髮、齊耳預設有）
    H.pts = crop ? 9 : style == "none" ? 20 : 22; H.segs = (int)num("hairSegs", crop ? 7 : 20, 2, 39); H.width = 0.00016f * num("hairWidth", 1, 0.1f, 20); H.clump = crop ? 0.60f : 0.65f; H.wave = num("hairWave", crop ? 0.0018f : bob ? 0.004f : 0.003f, 0, 0.1f); H.waveLen = num("hairWaveLength", crop ? 0.03f : 0.10f, 0.003f, 2); H.frizz = num("hairFrizz", crop ? 0.0016f : 0.004f, 0, 0.1f); H.taper = 0.55f;
    auto scalp = [&](Vec3 d) { Vec3 q = norm(d); return q * F.skull(q); }; auto isScalp = [&](Vec3 q) { return F.inHair(q) > -0.003f && !(F.earOut(q) > 0.001f); }; 
    auto dense = [&](Vec3 q) { const Vec3 n = norm(q); return mmin(1.0f, sq(len(q) / 0.085f) / mmax(0.3f, dot(n, norm(F.toQ(F.O + sdfGrad(all, F.toP(q), 0.004f))))) / 2.4f); };      // 從頭中心往四面八方撒點：離得遠、斜斜的地方（頭頂、後頸）會變疏，照面積補回來
    auto inEar = [&](Vec3 x) { const f32 e = F.earOut(x); return e > 0.001f && len(x) - F.skull(x) < e + 0.002f; }; auto bang = [&](Vec3 q) { return fringe > 0 && !crop && q.z > 0.035f && fabsf(q.x - 0.4f * part * msmooth(0.0f, 0.04f, F.inHair(q))) < 0.064f * (1 - F.inHair(q) / (0.054f * fringe)) + 0.004f * gnoise(q * 60.0f, 33); };      // bang：這裡長的是瀏海
    // 短髮的毛流：從頭頂偏後的髮旋往四周長，前面那片往旁邊撥，兩側往下。沒有一條從頭切到尾的分線
    const f32 sweep = part > 0 ? -1.0f : 1.0f; const Vec3 whorl = scalp(Vec3(-0.14f * sweep, 0.80f, -0.58f)); auto topOf = [](Vec3 q) { return msmooth(0.040f, 0.082f, q.y); };
    auto grow = [&](Vec3 x, f32 turn, bool fr) {                              // fr：瀏海直直往前往下，兩邊稍微往外張，蓋到太陽穴
        const Vec3 n = norm(x); auto flat = [&](Vec3 v) { return norm(v - n * dot(v, n) + Vec3(1e-6f, 0, 0)); }; if (fr) return flat(Vec3(x.x * 5 + turn, -1, 0.35f)); const Vec3 R = flat(x - whorl); const f32 rl = dist(x, whorl), front = msmooth(-0.040f, 0.060f, x.z), an = sweep * (0.9f * expf(-sq(rl / 0.028f)) + topOf(x) * mlerp(0.25f, mlerp(1.25f, 0.40f, fringe), front)) + turn;
        const Vec3 dn = flat(Vec3(sinf(turn) * 0.8f, -1, mlerp(-0.10f, -0.45f, msmooth(0.0f, 0.05f, x.z)))); return norm(lerp(dn, R * cosf(an) + cross(n, R) * sinf(an), msmooth(0.022f, 0.064f, x.y))); };
    // 鬍子長在哪裡：在標準頭上決定，再換成這個人臉上的同一點
    std::vector<f32> lipA(D.t.size(), 0); for (auto n : {"lipUp", "lipLow"}) { auto& a = me.b->maskOf(n); for (size_t h = 0; h < a.size(); h++) lipA[me.b->head[h]] += a[h]; }
    const std::string bst = j.str("beardStyle", "full"); const int bs = bst == "mustache" ? 1 : bst == "goatee" ? 2 : 0; if (bst != "full" && !bs) c.error(where + ".beardStyle", "不認得「" + bst + "」；可以用 full（落腮）、mustache（只有嘴唇上面）、goatee（嘴唇上面和下巴）");
    auto beardAt = [&](Vec3 d, Vec3* out, Pin* at = nullptr) { d = norm(d); Vec3 q = d * D.face.skull(d); f32 a = fabsf(q.x); if (q.z < 0.004f || q.y < -0.122f) return false; if (bs == 1 ? q.y < -0.0665f + 0.2f * mmax(0.0f, a - 0.022f) || a > 0.034f : bs == 2 && (q.z < 0.066f || a > mlerp(0.021f * mlerp(0.15f, 1.0f, msmooth(0.066f, 0.092f, q.z)), 0.034f, msmooth(-0.076f, -0.064f, q.y)))) return false; f32 top = lut({{0, -0.0515f}, {0.022f, -0.0525f}, {0.034f, -0.060f}, {0.050f, -0.046f}, {0.058f, -0.022f}, {0.0635f, 0.010f}, {0.08f, 0.030f}}, a);
        if (a > 0.040f) top = mmin(top, lut({{0.004f, 0.030f}, {0.018f, 0.024f}, {0.026f, -0.010f}, {0.040f, -0.030f}, {0.060f, -0.043f}, {0.080f, -0.054f}}, q.z));      // 鬢角約兩公分寬，再斜斜地接到嘴角
        const f32 up = lut({{0, -0.0475f}, {0.016f, -0.0485f}, {0.022f, -0.0520f}, {0.028f, -0.0580f}, {0.034f, -0.0655f}}, a); if (a < 0.034f) top = bs == 1 ? up : mmax(top, up);      // 嘴唇上面：從鼻底開始長，過了嘴角收成一個尖
        if (q.y > top - mlerp(0.003f, 0.009f, msmooth(0.026f, 0.040f, a)) * hashf(hash32((u32)(q.x * 9e5f + 4e5f) ^ (u32)(q.y * 7e5f + 4e5f) * 31u))) return false; const Pin p = D.pin(D.face.toP(q)); if (p.of(lipA) > 0.04f) return false; *out = F.toQ(p.of(me.p)); if (at) *at = p; return true; };      // 邊緣疏一點，不要像貼上去的
    auto lipZone = [&](const Pin& p) { const Vec3 s = D.face.toQ(p.of(D.t)); return s.y > -0.0675f && fabsf(s.x) < 0.034f; };                    // 嘴唇上面那一段（標準臉上的位置）
    struct Gd { Vec3 q; f32 side; bool beard; }; std::vector<Gd> gs; auto push = [&](Vec3 q, std::vector<Vec3>& pts, int fix, f32 L, f32 side, bool bd) { HairRoot g; g.p = F.toP(pts[0]); for (auto& p : pts) H.rest.push_back(F.toP(p)); g.n = norm(sdfGrad(all, g.p, 0.004f)); g.dir = norm(F.toP(pts[1]) - F.toP(pts[0])); g.len = L; g.bone = HB_HEAD; g.stiff = 0.4f; g.group = bd ? 2 : side > 0 ? 1 : 0; g.fix = fix; H.guides.push_back(g); gs.push_back({q, side, bd}); };
    bool hat = false; f32 hatY = 9; for (auto& g : B.wear) if (g.head) { hat = true; hatY = g.bandY - 0.004f; }                                       // 戴了帽子：帽子裡面的頭髮壓平
    const Vec3 ku = norm(Vec3(0, tail ? 0.028f : 0.050f, -0.108f)), knot = ku * (F.skull(ku) + 0.010f);      // 綁起來的地方：貼著這個人的後腦
    const int G0 = (int)num("hairGuides", crop ? 760 : 300, 8, 4000);
    auto spot = [&](int i, int n, Vec3& q) { const f32 y = 1 - 2 * (i + 0.5f) / n, a = i * 2.399963f, rr = sqrtf(mmax(0.0f, 1 - y * y)), z = i * 0.7548777f; q = scalp(Vec3(rr * cosf(a), y, rr * sinf(a))); return isScalp(q) && z - floorf(z) < dense(q); };
    int GN = 0; if (style != "none") { int hit = 0; Vec3 q; for (int i = 0; i < 3000; i++) hit += spot(i, 3000, q); GN = (int)(G0 * 3000.0f / mmax(1, hit)); }      // 先數頭皮佔幾成，才知道要撒多少點
    for (int i = 0; i < GN; i++) {
        Vec3 q; if (!spot(i, GN, q)) continue; f32 side = q.x > part + (bob ? 0.0035f * gnoise(Vec3(q.z * 70, 0.3f, 0.7f), 31) : 0) ? 1.0f : -1.0f; std::vector<Vec3> p((size_t)H.pts); int fix = H.pts; f32 L = LEN * r.range(0.85f, 1.12f), lift = r.range(0.35f, 1.0f), jit = r.sgn();
        const bool fr = bang(q); if (fr) side = 0;
        if (crop || fr) {                                                     // 從根部站起來，再往毛流的方向倒：頭頂蓬、兩側貼
            const f32 top = topOf(q), front = msmooth(0.0f, 0.075f, q.z), turn = (fr ? 0.12f : 0.34f) * jit, down = fr ? 1.0f : fringe * front; if (fr) L = mmax(0.012f, (q.y - mlerp(0.0290f, 0.0080f, sq(msat(fabsf(q.x) / 0.066f)))) * 1.05f + 0.25f * mmax(0.0f, 0.09f - q.z) + 0.003f) * r.range(0.94f, 1.04f); else L *= (1 + 0.30f * down) * lut({{-0.070f, 0.11f}, {-0.030f, 0.14f}, {0.0f, 0.18f}, {0.030f, 0.29f}, {0.055f, 0.56f}, {0.080f, 0.92f}, {0.100f, 1.0f}}, q.y) * mlerp(0.84f, 1.10f, front); const f32 el = mlerp(mlerp(0.35f, 0.95f, top) + 0.28f * front * top, 0.55f, down) + 0.22f * (lift - 0.6f), tall = mlerp(mlerp(0.0040f, 0.0150f + 0.0060f * front, top), 0.0110f, down) * VOL * mlerp(0.75f, 1.25f, lift), soft = mlerp(mlerp(0.007f, 0.020f, top), 0.013f, down);
            const Vec3 n0 = norm(q); Vec3 x = q, d = grow(q, turn, fr) * cosf(el) + n0 * sinf(el); const int M2 = 5;
            const Vec3 d0 = d; for (int again = 0; again < 2; again++) { const f32 st = L / ((H.pts - 1) * M2); f32 cut = -1; x = q; d = d0;      // 碰到耳朵就剪短一點，重走一次
            for (int e = 0; e < H.pts; e++) { p[(size_t)e] = x; for (int z = 0; z < M2; z++) { const Vec3 n = norm(x); f32 h = len(x) - F.skull(n); d = norm(lerp(d, norm(grow(x, turn, fr) + n * mclamp(0.55f - h / tall, -0.9f, 0.55f) + Vec3(0, -0.12f, 0)), msat(st / soft))); x += d * st; const Vec3 u = norm(x); h = len(x) - F.skull(u); const f32 lo = 0.0008f, hi = hat && x.y > hatY ? 0.0045f : 1.0f; if (h < lo || h > hi) x = u * (F.skull(u) + mclamp(h, lo, hi)); if (cut < 0 && inEar(x)) cut = (e * M2 + z) * st; } }
            if (cut < 0) break; L = mmax(0.002f, cut - 0.001f); }
            push(q, p, H.pts, L, side, false); continue;
        }
        if (bob) L = mmax(0.03f, q.y + LEN - 0.155f + 0.045f * msmooth(0.04f, 0.10f, q.y)) * r.range(0.96f, 1.03f);                                      // 齊耳：不管從哪裡長出來，髮尾都在同一個高度
        if (tail || bun) L = dist(q, knot) * 1.18f + (tail ? LEN : 0.30f); f32 seg = L / (H.pts - 1); Vec3 x = q, d; bool fre = false; int turn = 0; f32 ph = r.f() * TAU; Quat wrap = qy(r.range(-0.9f, 0.9f)) * qx(r.range(-0.9f, 0.9f)); (void)turn; int gk = -1;
        for (int e = 0; e < H.pts; e++) {
            p[(size_t)e] = x; for (int s = 0; s < 5; s++) {
                f32 st = seg / 5; Vec3 n = norm(x), T;
                if (fre) { if (bun) { ph += st / 0.026f; Vec3 c0 = knot + Vec3(0, 0.004f, -0.024f), o = rot(wrap, Vec3(cosf(ph) * 0.030f, sinf(ph) * 0.030f, 0.010f * sinf(ph * 0.31f + jit * 3))) * (0.80f + 0.30f * lift); x = lerp(x, c0 + o, 0.55f); } else { d = norm(d + Vec3(0, -0.16f, d.z < -0.2f ? 0.02f : -0.02f)); x += d * st; } continue; }
                if (tail || bun) { T = knot - x + cross(n, knot - x) * (0.16f * jit * msmooth(0.0f, 0.06f, len(knot - x))); if (len(T) < 0.013f) { fre = true; gk = e; d = Vec3(jit * 0.12f, 0.18f, -1); continue; } }
                else { f32 top = msmooth(0.050f, 0.10f, x.y); const f32 out = mlerp(side, mclamp((x.x - part) / 0.05f, -1.0f, 1.0f), msmooth(0.010f, -0.010f, x.z)); T = lerp(Vec3(out * 0.10f, -1, -0.10f + 0.10f * jit), lerp(Vec3((x.x - part) * 8, -0.05f, -1), Vec3(side * 1.0f, -0.05f, -0.15f), msmooth(0.018f, 0.058f, x.z)), top);      /* 分線只到頭頂，後面往後梳，蓋起來 */ if (x.z < -0.04f) T = lerp(T, Vec3(out * 0.10f, -1, -0.05f), msmooth(-0.04f, -0.07f, x.z)); T = lerp(T, Vec3(side, -0.42f, -0.75f), msmooth(-0.005f, 0.030f, x.z) * msmooth(0.075f, 0.060f, fabsf(x.x)) * (1 - 0.85f * fringe)); if ((x.y < mlerp(-0.045f, 0.006f, msmooth(-0.030f, -0.080f, x.z)) && x.z < 0.035f) || (bob && x.y < -0.008f && F.earOut(x, true) > 0.004f)) { fre = true;      /* 後腦從最寬的地方就直直垂下來，不跟著頭骨往內收 */ gk = e; d = Vec3(out * 0.04f, -1, 0.02f * jit); continue; } }
                T = norm(T - n * dot(T, n)); d = T; x += T * st; f32 run = dist(x, q), h = tail || bun ? 0.0010f + (0.0025f + VOL * 0.007f * lift) * msmooth(0, 0.035f, run) : mlerp(0.0030f, 0.0085f, msmooth(0.055f, -0.010f, q.z)) + (0.0020f + VOL * 0.0045f * lift) * msmooth(0, 0.030f, run) + VOL * 0.0065f * lift * msmooth(0.03f, 0.09f, run); Vec3 u = norm(x); if (bob) h *= mlerp(1.0f, 0.55f, msmooth(0.070f, 0.105f, x.y)), h = mmin(mmax(h, F.earOut(u, true) + 0.0030f + 0.003f * lift), 0.0012f + 0.75f * run), h = byPart(F, h, x, part, 0.0f);      /* 從頭皮斜斜地升起來，不要一出來就折一下 */ if (hat && x.y > hatY) h = mmin(h, 0.0045f); x = u * (F.skull(u) + h);
            }
        }
        if (tail && gk >= 0) fix = mmin(H.pts, gk + 3); else if (bob && gk >= 0) fix = mmin(H.pts - 1, gk + 2); push(q, p, mmax(2, fix), L, side, false);
    }
    size_t scalpN = gs.size();
    // 鬍子的引導髮分兩次放：嘴唇上面（zone 0）只有幾平方公分，方向卻從往下轉成往旁邊，要密很多；其他地方（zone 1）疏一點就夠
    if (beard > 0) for (int zone = 0; zone < (bs == 1 ? 1 : 2); zone++) for (int i = 0, k = 0, n = zone ? bs ? 6000 : 1500 : 24000; k < 260 && i < n; i++) {
        const f32 y = 1 - 2 * (i + 0.5f) / n, ga = i * 2.399963f, rr = sqrtf(mmax(0.0f, 1 - y * y)); Vec3 q; Pin at{}; if (!beardAt(Vec3(rr * cosf(ga), y, rr * sinf(ga)), &q, &at) || lipZone(at) != !zone) continue; k++;
        const Vec3 s = D.face.toQ(at.of(D.t)), n0 = norm(q); const f32 a = fabsf(s.x), side = msign(s.x); f32 L = beard * r.range(0.7f, 1.1f); Vec3 d;      // s：標準臉上的同一點，長短和方向照它決定
        if (!zone) { d = Vec3(side * mlerp(0.25f, 1.15f, msmooth(0, 0.014f, a)), -0.8f, 0) + n0 * 0.45f; L *= mlerp(0.62f, 1.0f, msmooth(0.008f, 0.024f, a)) * mlerp(1.0f, 0.55f, msmooth(0.026f, 0.034f, a)); L = mmin(L, mlerp((s.y + 0.065f) / 0.6f, 1.0f, msmooth(0.014f, 0.022f, a))); }      // 往兩側梳；中間不要長到蓋住嘴巴
        else if (bs == 2) { d = Vec3(q.x * -12, -1, 0.15f + 8 * mmax(0.0f, 0.095f - s.z)) + n0 * 0.35f; L *= mlerp(1.15f, 0.45f, sq(msat(a / 0.022f))) * mlerp(0.35f, 1.0f, msmooth(0.072f, 0.094f, s.z)); }                     // 山羊鬍：往中間、往前收成一個尖
        else { d = Vec3(q.x * 2.5f, -1, 0.15f) + n0 * 0.55f; L *= mlerp(1.0f, 0.45f, msmooth(0.03f, 0.065f, a)); }
        L = mmax(0.004f, L); d = norm(d); std::vector<Vec3> p((size_t)H.pts); Vec3 x = q; const f32 seg = L / (H.pts - 1);
        for (int e = 0; e < H.pts; e++) { p[(size_t)e] = x; d = norm(d + Vec3(0, -0.10f, 0)); x += d * seg; f32 dd = len(x) - F.skull(x); if (dd < 0.0012f) x += norm(x) * (0.0014f - dd); }
        B.beard.push_back({(u32)H.guides.size(), at}); push(q, p, H.pts, L, 1, true);
    }
    // 髮絲
    const int NB = scalpN && fringe > 0 && !crop ? (int)(9000 * fringe) : 0; int N0 = scalpN ? (int)num("hairStrands", crop ? 60000 : 34000, 0, 400000) + NB : 0, NL = beard > 0 ? 3400 : 0, N1 = beard <= 0 ? 0 : bs == 1 ? NL : bs == 2 ? 9000 : 26000, G = (int)gs.size(); if (G < 8) { H.guides.clear(); H.rest.clear(); return; } std::vector<HairStrand> st((size_t)(N0 + N1)); std::vector<u8> ok(st.size(), 0);
    parallelFor(st.size(), [&](size_t i) {
        Rng q(9000 + i); const bool bd = i >= (size_t)N0, up = bd && i < (size_t)(N0 + NL); Vec3 d; bool hit = false; for (int t = 0; t < 90 && !hit; t++) { d = norm(up ? Vec3(q.range(-0.4f, 0.4f), q.range(-0.8f, -0.4f), 1) : bd && bs ? Vec3(q.range(-0.5f, 0.5f), q.range(-1.7f, -0.35f), 1) : Vec3(q.gauss(), q.gauss(), q.gauss())); if (bd) { Vec3 e; Pin at; hit = beardAt(d, &e, &at) && lipZone(at) == up; if (hit && !up && !bs && i % 5 < 3 && q.f() > msmooth(0.030f, 0.105f, e.z)) hit = false; d = e; } else { d = scalp(i < (size_t)NB ? Vec3(q.range(-0.6f, 0.6f), q.range(0.4f, 1.6f), 1) : d); hit = isScalp(d) && (i < (size_t)NB ? bang(d) : q.f() < dense(d) * (bob ? thick(d.x - part, d.z, 0.0f) : 1.0f)); } } if (!hit) return; const f32 in = bd ? 1.0f : F.inHair(d), edge = msmooth(-0.003f, crop ? 0.010f : 0.012f, in); if (!bd && q.f() > 0.05f + 0.95f * edge) return;      // 髮際線由疏到密，不是一刀切
        f32 side = d.x > part + (bob ? 0.0035f * gnoise(Vec3(d.z * 70, 0.3f, 0.7f), 31) : 0) ? 1.0f : -1.0f; const bool fr = !bd && bang(d + Vec3(q.sgn() * 0.007f, 0, q.sgn() * 0.007f)); if (fr) side = 0;      // 交界的地方兩種髮絲混在一起
        int id[3] = {-1, -1, -1}; f32 be[3] = {1e9f, 1e9f, 1e9f}; for (int k = 0; k < G; k++) { if (gs[(size_t)k].beard != bd || (!bd && !crop && gs[(size_t)k].side != side && (fr || gs[(size_t)k].side == 0 || (bob && d.y > 0.04f && d.z > 0.004f)))) continue; f32 e = len2(gs[(size_t)k].q - d); for (int z = 0; z < 3; z++) if (e < be[z]) { for (int y = 2; y > z; y--) { be[y] = be[y - 1]; id[y] = id[y - 1]; } be[z] = e; id[z] = k; break; } }
        if (id[0] < 0) return; HairStrand s; f32 w[3], t = 0; for (int z = 0; z < 3; z++) { w[z] = id[z] < 0 ? 0 : hairPull(be[z] * sq(F.hs), crop && !bd); t += w[z]; } if (t <= 0) return; Vec3 base; for (int z = 0; z < 3; z++) { s.g[z] = (u32)mmax(0, id[z]); s.w[z] = w[z] / t; if (id[z] >= 0) base += gs[(size_t)id[z]].q * s.w[z]; }
        Vec3 off = d - base; s.off = Vec3(off.x, off.y, -off.z); s.len = q.f() < 0.15f ? q.range(0.5f, 0.8f) : bob ? q.range(0.95f, 1.02f) : q.range(0.85f, 1.05f); if (!bd) { if (crop || fr) s.len *= mlerp(0.45f, 1.0f, edge); else if (in < 0.008f && q.f() < 0.40f) s.len = q.range(0.05f, 0.14f); }      /* 額頭邊上的細毛很短 */ if (crop && !bd) {                                                    // 這一根會不會長到耳朵上：會的話只留前面那一段
            const auto at = [&](f32 t) { const f32 x = t * (H.pts - 1); const int a = mmin((int)x, H.pts - 2); Vec3 p; for (int z = 0; z < 3; z++) if (s.w[z] > 0) { const Vec3* g = &H.rest[(size_t)s.g[z] * (size_t)H.pts]; p += lerp(g[a], g[a + 1], x - a) * s.w[z]; } return F.toQ(p) + off; }; for (int k = 1; k <= 8; k++) if (inEar(at(s.len * k / 8))) { s.len *= (k - 1) / 8.0f; break; } if (s.len < 0.05f) return; }
        s.rnd = q.f(); s.curl = q.f() * TAU; s.group = side > 0 ? 1 : 0; s.matte = bd; st[i] = s; ok[i] = 1;
    }, 64);
    for (size_t i = 0; i < st.size(); i++) if (ok[i]) H.strands.push_back(st[i]);
}
static void hairdo(GenCtx& c, const Json& j, HumanBuild& B, const std::string& where);
void buildHairdo(GenCtx& c, const Json& j, HumanBuild& B, const std::string& where) {
    if (B.noHead) return; hairdo(c, j, B, where); const f32 h = B.shape.face.hs; if (h == 1) return; HairSet& H = B.hair;      // 頭髮在「大人大小的頭」上梳好；小孩的頭在內部座標裡比較大，長短粗細跟著放大
    H.width *= h; H.wave *= h; H.waveLen *= h; H.frizz *= h; for (auto& g : H.guides) g.len *= h; for (auto& s : H.strands) s.off *= h;
}
static void hairdo(GenCtx& c, const Json& j, HumanBuild& B, const std::string& where) {
    Model& M = B.m; const HumanShape& S = B.shape; const BodyShape& me = S.me; const FaceShape& F = S.face; const Dummy& D = Dummy::get(); const SdfFn all = headField(F); Rng r(41);
    const Vec3 hc = j.color("hairColor", Vec3(0.1f)); const f32 hl = dot(hc, Vec3(0.21f, 0.72f, 0.07f));      // 眉毛比頭髮深一點；金髮、白髮深得多，否則看不見
    const bool own_ = me.mix && me.mix->given; u32 brow = j.has("hairColor") || j.has("browColor") ? c.slot(M, "brow", j.color("browColor", own_ ? lerp(hc * mmin(0.75f, 0.17f / mmax(0.01f, hl)), me.mix->tone(&FaceData::brow, Vec3(0.03f)) * 0.55f, 0.5f) : hc * mmin(0.75f, 0.17f / mmax(0.01f, hl))), where) : own_ ? c.slot(M, "brow", me.mix->tone(&FaceData::brow, Vec3(0.03f)) * 0.5f, where) : c.slot(M, "brow", where), lashM = c.slot(M, "brow", lerp(j.color("browColor", j.color("hairColor", Vec3(0.1f))) * 0.25f, Vec3(0.008f, 0.006f, 0.005f), mlerp(0.8f, 0.6f, me.manly)), where);      // 睫毛比頭髮深；不然金髮、紅髮的人眼睛沒有輪廓
    // 眉毛：標準臉上的一條弧。眉頭的毛往上長、越往外越躺平；下緣的往上、上緣的往下，在中間那條線會合。每一根都釘在臉上，眉毛抬起來會跟著走
    const std::vector<Vec3> nn0 = meshNormals(me.p, D.tri); std::vector<Vec3> fp(me.p.size()); for (size_t v = 0; v < fp.size(); v++) fp[v] = B.fineOf[v] != ~0u ? M.mesh.p[B.fineOf[v]] : me.p[v]; Mesh m; std::vector<Stuck> pins; Brow A; A.build(me); const f32 K = F.k * F.hs;
    for (int s = 0; s < 2; s++) {
        const f32 g = s ? 1.0f : -1.0f; const int n = j.i("browHairs", (int)(A.hairs * 1.7f));
        for (int i = 0; i < n; i++) {
            const f32 t = r.f(), v = 0.60f * (r.sgn() + r.sgn()); if ((t > 0.84f && r.f() < (t - 0.84f) * 5.5f) || (t < 0.20f && r.f() > 0.22f + t * 3.9f)) continue;      // 眉頭、眉尾、上下緣都是由密到疏
            const Vec2 q = sampleCurve(A.mid, t), q1 = t > 0.95f ? q + (q - sampleCurve(A.mid, t - 0.05f)) : sampleCurve(A.mid, mmin(1.0f, t + 0.05f)), Tn = norm(q1 - q); const f32 h = lut(A.th, t), y = q.y + v * h * 0.5f;
            const Vec3 o = D.face.toP(Vec3(g * q.x, y, 0.2f)); const Hit hit = D.skin.bvh.ray(o, Vec3(0, 0, 1), 0.25f); if (!hit.ok()) continue; const Pin at = D.pin(o + Vec3(0, 0, hit.t)); const Vec3 nn = norm(at.of(nn0)), p = at.of(fp) + nn * (0.00012f * F.hs);
            Vec3 d = norm(Vec3(g * Tn.x, Tn.y + mlerp(1.5f, -0.22f, powf(t, 0.45f)) - v * mlerp(0.12f, 0.42f, msmooth(0.05f, 0.4f, t)), 0) + Vec3(r.sgn() * 0.16f, r.sgn() * 0.16f, 0)); d = norm(d - nn * dot(d, nn) + nn * 0.13f);
            const f32 L = r.range(0.0046f, 0.0082f) * mlerp(0.80f, 1.0f, msmooth(0, 0.25f, t)) * mlerp(1.0f, 0.62f, msmooth(0.7f, 1.0f, t)) * (1 - 0.25f * fabsf(v)); lash(m, pins, at, false, p, d, -nn * 0.10f + Vec3(g * 0.30f, -0.14f, 0), L * K, r.range(0.00010f, 0.00015f) * F.hs, brow, r.f());
        }
        // 睫毛：長在眼皮的外緣，三五根靠成一小撮。上睫毛先往前、再往上翹，從正面看是貼著眼皮的一條深線；下睫毛短而疏
        for (int up = 0; up < 2; up++) {
            const std::vector<u32>& L = me.b->lines.at(up ? (s ? "lashUp.R" : "lashUp.L") : (s ? "lashLow.R" : "lashLow.L")); const int k = up ? 190 : 74, C = up ? 34 : 17; const Vec3 e = me.jb[s ? HB_EYER : HB_EYEL]; std::vector<f32> run(L.size(), 0.0f); for (size_t i = 1; i < L.size(); i++) run[i] = run[i - 1] + dist(me.p[L[i]], me.p[L[i - 1]]);      // 沿著眼皮平均分，眼頭才不會擠成一團
            struct Tuft { f32 at, len, x, y; }; std::vector<Tuft> tf((size_t)C); for (int i = 0; i < C; i++) tf[(size_t)i] = {(i + 0.5f + 0.35f * r.sgn()) / C, r.range(0.84f, 1.12f), 0.13f * r.sgn(), 0.10f * r.sgn()};
            for (int i = 0; i < k; i++) {
                const f32 u0 = (i + r.f()) / k; if (r.f() < 0.35f * me.old) continue; const Tuft& c = tf[(size_t)mclamp((int)(u0 * C), 0, C - 1)]; const f32 t = mlerp(up ? 0.07f : 0.20f, 0.985f, u0) * run.back(); u32 z = 0; while (z + 2 < L.size() && run[z + 1] < t) z++; const f32 u = msat((t - run[z]) / mmax(1e-6f, run[z + 1] - run[z])); Pin at{{L[z], L[z + 1], L[z]}, {1 - u, u, 0}}; const Vec3 nn = norm(at.of(nn0)), p = at.of(fp) + nn * (0.0001f * F.hs) + Vec3(0, up ? r.f() * 0.0006f : -r.f() * 0.0005f, 0) * K; const f32 fan = (p.x - e.x) * g / (0.0128f * K), pull = (c.at - u0) * C;      // pull：往自己那一撮的中間靠
                const Vec3 d = up ? norm(Vec3(g * (fan * 0.42f + c.x) + g * pull * 0.10f, -0.10f + c.y, -1)) : norm(Vec3(g * (fan * 0.40f + c.x), -0.50f + c.y, -0.8f)), bend = up ? Vec3(g * (fan * 0.22f + pull * 0.10f), 0.46f - 0.10f * me.manly, 0.10f) : Vec3(g * (fan * 0.12f + pull * 0.10f), -0.10f, -0.08f);
                lash(m, pins, at, true, p, d, bend, (up ? r.range(0.0056f, 0.0078f) * (1 - 0.28f * me.manly) * (1 - 0.30f * me.old) * mlerp(0.62f, 1.0f, msmooth(-0.95f, 0.1f, fan)) * mlerp(1.0f, 0.86f, msmooth(0.6f, 1.1f, fan)) : r.range(0.0024f, 0.0038f)) * c.len * K, (up ? 0.00016f : 0.00010f) * F.hs, lashM, r.f());
            }
        }
    }
    for (auto& q : pins) { q.v0 += (u32)M.mesh.p.size(); B.stuck.push_back(q); } M.mesh.append(m);
    // ── 頭髮 ──
    const std::string style = j.str("hairStyle", me.boy ? "short" : "long"); if (style != "long") { styledHair(c, j, B, where, style); return; }
    auto num = [&](const char* key, f32 d, f32 lo, f32 hi) { return c.num(j, key, d, lo, hi, where); }; HairSet& H = B.hair; H.pts = 20; H.segs = (int)num("hairSegs", 18, 2, 39); H.width = 0.00016f * num("hairWidth", 1, 0.1f, 20); H.mat = j.has("hairColor") ? c.slot(M, "hair", j.color("hairColor", Vec3(0.1f)), where) : c.slot(M, j.str("hair", "hair"), where); H.clump = 1.50f; H.wave = num("hairWave", 0.0120f, 0, 0.1f); H.waveLen = num("hairWaveLength", 0.115f, 0.003f, 2); H.frizz = num("hairFrizz", 0.0045f, 0, 0.1f); H.taper = 0.55f;
    const f32 part = num("hairPart", -0.006f, -0.1f, 0.1f), LEN = num("hairLength", 0.56f * (1 - 0.25f * me.young), 0.03f, 1.5f), FL = num("hairVolume", 1, 0, 4);
    auto scalpAt = [&](Vec3 dir) { Vec3 q = norm(dir); return q * F.skull(q); };
    auto isScalp = [&](Vec3 q) { f32 az = atan2f(fabsf(q.x), q.z); return q.y > F.hairline(az) - 0.002f; };
    // 毛流：從分線往兩邊梳開，貼著頭走到最寬的地方就離開頭皮，直直垂下來（不跟著頭骨往內收，不然耳朵下面會細一圈）。
    // 從哪個方位垂，看髮根的方位（0 正前、π 正後）：前面的到太陽穴和耳朵前緣才垂，蓋住大半個耳朵，後面的就在原來的方位
    static const std::vector<Vec2> HANG = {{0, 1.13f}, {0.50f, 1.20f}, {1.00f, 1.34f}, {1.40f, 1.56f}, {1.80f, 1.86f}, {2.40f, 2.42f}, {PI, 3.06f}}; const f32 EL = 0.26f;      // EL：離開頭皮的地方有多高（弧度，耳朵上緣）
    bool hat = false; f32 hatY = 9; for (auto& g : B.wear) if (g.head) { hat = true; hatY = g.bandY - 0.004f; }      // 戴了帽子：帽子裡面的頭髮壓平
    auto sideOf = [&](Vec3 q, f32 rnd) { return q.x > part + 0.013f * rnd * msmooth(0.030f, 0.055f, q.z) ? 1.0f : -1.0f; };      // rnd（-1 到 1）：分線到了額頭那一端，兩邊的頭髮交錯著長，不是一條筆直的溝
    auto guide = [&](Vec3 q0, f32 side, f32 L, f32 layer, bool wisp, Rng& rr, std::vector<Vec3>& out, HairRoot& g) {      // q：頭座標；layer：疊在第幾層（0 最裡面、1 最外面）；wisp：額頭邊上鬆鬆的一小撮
        const int P = H.pts; const Vec3 d0 = norm(q0); const f32 mid = part * msmooth(0.030f, 0.085f, q0.y) * msmooth(-0.060f, -0.010f, q0.z), a = atan2f(mmax(0.0004f, side * (q0.x - mid)), q0.z);
        const f32 ph = mclamp(lut(HANG, a) + 0.09f * gnoise(d0 * 8.0f, 41) + 0.05f * rr.sgn() - (wisp ? 0.10f : 0.0f), 0.95f, 3.13f), e1 = mmin(EL, asinf(mclamp(d0.y, -1.0f, 1.0f)) - 0.06f); auto dir = [&](f32 e) { return Vec3(side * sinf(ph) * cosf(e), sinf(e), cosf(ph) * cosf(e)); };
        const Vec3 d3 = dir(e1); const f32 far = acosf(mclamp(dot(d0, d3), -1.0f, 1.0f)), jit = rr.sgn(); /* c2：快到了，已經往下走；每一束左右岔開一點，看得出毛流 */ const Vec3 c2 = norm(dir(mmin(1.35f, e1 + 0.42f * far)) + Vec3(side * cosf(ph), 0, -sinf(ph)) * (0.15f * jit)), c1 = norm(d0 + Vec3(side * 0.30f, 0.12f + 0.06f * jit, -0.16f * msmooth(1.6f, 0.4f, a) + 0.11f * jit) * msmooth(0.1f, 0.6f, far));      // 前面的先往上、往後梳一點再倒下來
        const f32 thickn = FL * (0.0030f + 0.0165f * layer), ear = 0.0025f + 0.0060f * layer; std::vector<Vec3> w; std::vector<f32> len_; f32 run = 0; Vec3 q = q0; w.push_back(q); len_.push_back(0); int onHead = 0;
        auto rise = [&](Vec3 u, f32 s) { f32 h = 0.0015f + thickn * msmooth(0.0f, 0.050f, s); h = mmax(h, mmin(F.earOut(u, true) + ear, 0.0012f + 0.8f * s)); h = byPart(F, h, u * F.skull(u), part, -0.035f, 0.60f, 0.011f) * mlerp(1.0f, 0.62f, msmooth(0.045f, 0.085f, F.skull(u) * u.y)); return hat && u.y * F.skull(u) > hatY ? mmin(h, 0.0045f) : h; };
        const int M = 40; for (int i = 1; i <= M && run < L; i++) { const f32 s = (f32)i / M, r1 = 1 - s; const Vec3 u = norm(d0 * (r1 * r1 * r1) + c1 * (3 * s * r1 * r1) + c2 * (3 * s * s * r1) + d3 * (s * s * s)); const Vec3 x = u * (F.skull(u) + rise(u, run)); run += dist(x, q); q = x; w.push_back(q); len_.push_back(run); onHead = (int)w.size(); }
        const Vec3 er(side * sinf(ph), 0, cosf(ph)); const f32 flare = wisp ? 0.10f : mlerp(-0.05f, 0.11f, layer); Vec3 dn = norm(w.back() - w[w.size() - 2]);
        while (run < L + 0.01f) { const f32 st = 0.004f; dn = norm(lerp(dn, norm(er * flare + Vec3(0, -1, a < 0.9f ? 0.05f : 0)), 0.18f)); q += dn * st; if (q.y > -0.13f) { const Vec3 u = norm(q); const f32 R = F.skull(u) + mmax(0.6f * thickn, F.earOut(u, true) + ear); if (len(q) < R) q = u * R; } run += st; w.push_back(q); len_.push_back(run); }
        out.assign((size_t)P, Vec3()); const f32 seg = L / (P - 1); size_t j2 = 0; g.fix = 1; for (int k = 0; k < P; k++) { const f32 s = seg * k; while (j2 + 2 < w.size() && len_[j2 + 1] < s) j2++; out[(size_t)k] = F.toP(lerp(w[j2], w[j2 + 1], msat((s - len_[j2]) / mmax(1e-6f, len_[j2 + 1] - len_[j2])))); if ((int)j2 + 1 < onHead) g.fix = k + 1; }
        g.pad = 0.55f * thickn + 0.30f * H.wave * layer; g.air = 0.55f + 0.85f * layer; g.ahead = ph < 1.52f; const Vec3 o = er * (0.15f + 1.25f * layer * FL) + Vec3(side * cosf(ph), 0, -sinf(ph)) * (0.9f * rr.sgn()) + Vec3(0, 0, g.ahead ? 0.5f : -1.4f * msmooth(2.5f, 1.8f, ph)); g.push = Vec3(o.x, o.y, -o.z);
    };
    int G = (int)num("hairGuides", 260, 8, 4000); std::vector<Vec3> gq; std::vector<f32> gs; H.rest.clear();
    auto add = [&](Vec3 q, f32 side, f32 L, f32 layer, bool wisp) {
        std::vector<Vec3> pts; HairRoot g; guide(q, side, L, layer, wisp, r, pts, g); g.p = pts[0]; g.n = norm(sdfGrad(all, g.p, 0.004f)); g.dir = norm(pts[1] - pts[0]); g.len = L; g.bone = HB_HEAD; g.stiff = 0.2f; g.group = side > 0 ? 1 : 0; g.fix = mclamp(g.fix, 2, H.pts - 4); H.guides.push_back(g); H.rest.insert(H.rest.end(), pts.begin(), pts.end()); gq.push_back(q); gs.push_back(side);
    };
    for (int i = 0, k = 0; k < G && i < G * 40; i++) {                        // 斐波那契球上均勻取樣，只留頭皮
        f32 y = 1 - 2 * (i + 0.5f) / (G * 2.4f); if (y < -1) break; f32 a = i * 2.399963f, rr = sqrtf(mmax(0.0f, 1 - y * y)); Vec3 q = scalpAt(Vec3(rr * cosf(a), y, rr * sinf(a))); if (!isScalp(q)) continue; f32 side = sideOf(q, r.sgn()); if (q.z < -0.05f) side = q.x + r.sgn() * 0.012f > 0 ? 1.0f : -1.0f;
        add(q, side, LEN * r.range(0.74f, 1.06f) * (q.z > 0.055f ? 0.92f : 1), msat(0.08f + 0.60f * msmooth(-0.05f, 0.09f, q.y) + 0.34f * r.f()), false); k++;      // 長在高處的蓋在外面
    }
    const int GW = (int)H.guides.size(); for (int i = 0; i < 12 && G >= 60; i++) {      // 額頭邊上鬆鬆的幾撮，每撮只有幾十根
        const f32 side = i & 1 ? 1.0f : -1.0f, az = mlerp(0.30f, 1.02f, (i / 2 + r.f()) / 6), y = F.hairline(az) + 0.006f; Vec3 q = scalpAt(Vec3(side * sinf(az), y / 0.088f, cosf(az))); add(q, q.x > part ? 1.0f : -1.0f, LEN * r.range(0.30f, 0.62f), r.range(0.75f, 1.0f), true); }
    // 髮絲：在頭皮上撒點，取同一邊最近的三條引導髮
    int N = (int)num("hairStrands", 30000, 0, 400000); G = (int)H.guides.size(); if (G < 8) return;
    std::vector<HairStrand> st((size_t)N); std::vector<u8> ok((size_t)N, 0);
    parallelFor((size_t)N, [&](size_t i) {
        Rng q(1000 + i); Vec3 d; for (int t = 0; t < 60; t++) { d = norm(Vec3(q.gauss(), q.gauss(), q.gauss())); d = scalpAt(d); if (isScalp(d) && (fabsf(d.x - part) > 0.0012f || d.z < -0.02f) && q.f() < thick(d.x - part, d.z, -0.035f, 0.30f)) break; }
        if (!isScalp(d)) return; const f32 in = F.inHair(d); if (q.f() > 0.05f + 0.95f * msmooth(-0.003f, 0.006f, in)) return;      // 髮際線由疏到密，只有幾公釐寬
        const f32 side = sideOf(d, q.sgn()); int id[3] = {-1, -1, -1}; f32 bd[3] = {1e9f, 1e9f, 1e9f}; const bool wisp = in < 0.016f && d.z > 0.025f && q.f() < 0.10f; for (int k = wisp ? GW : 0; k < (wisp ? G : GW); k++) { f32 e = len2(gq[(size_t)k] - d) + (gs[(size_t)k] != side && d.z > -0.05f ? 1.0f : 0.0f); for (int z = 0; z < 3; z++) if (e < bd[z]) { for (int y = 2; y > z; y--) { bd[y] = bd[y - 1]; id[y] = id[y - 1]; } bd[z] = e; id[z] = k; break; } }
        HairStrand s; f32 w[3], t = 0; for (int z = 0; z < 3; z++) { w[z] = id[z] < 0 ? 0 : hairPull(bd[z] * sq(F.hs), true); if (bd[z] > 0.5f) w[z] = 0; t += w[z]; } if (t <= 0) return; for (int z = 0; z < 3; z++) id[z] = mmax(0, id[z]); for (int z = 0; z < 3; z++) { s.g[z] = (u32)id[z]; s.w[z] = w[z] / t; }
        Vec3 base; for (int z = 0; z < 3; z++) base += gq[s.g[z]] * s.w[z]; Vec3 off = d - base; s.off = Vec3(off.x, off.y, -off.z); s.len = 1.0f * (q.f() < 0.12f ? q.range(0.35f, 0.7f) : q.range(0.78f, 1.06f)); if (wisp) s.len = q.range(0.55f, 1.05f); else if (in < 0.008f && q.f() < 0.40f) s.len = q.range(0.04f, 0.10f); s.rnd = q.f(); s.curl = q.f() * TAU; s.loose = q.f() < 0.12f ? q.range(1.4f, 3.2f) : 0.55f; s.group = side > 0 ? 1 : 0; st[i] = s; ok[i] = 1;
    }, 64);
    for (size_t i = 0; i < st.size(); i++) if (ok[i]) H.strands.push_back(st[i]);
    if (j.f("beard", 0) > 0) {                                                 // 長髮配鬍子：鬍子用另一種髮型的做法，做好再併進來（點數一樣多）
        HairSet K = std::move(H); H = HairSet(); styledHair(c, j, B, where, "none"); const u32 g0 = (u32)K.guides.size(); K.mat2 = H.mat2; for (auto& q : B.beard) q.first += g0;
        for (auto s : H.strands) { for (u32& g : s.g) g += g0; K.strands.push_back(s); } K.guides.insert(K.guides.end(), H.guides.begin(), H.guides.end()); K.rest.insert(K.rest.end(), H.rest.begin(), H.rest.end()); H = std::move(K); }
}
// 上衣：內襯的領邊＋左右兩片交疊的布＋纏好幾圈的腰帶。都是「離身體多遠」的殼，布褶是殼的起伏
void buildDress(GenCtx& c, const Json& j, HumanBuild& B, const std::string& where) {
    Model& M = B.m; const HumanShape& S = B.shape; const f32 G = HUMAN_SOLE; const int nb = HB_COUNT;
    u32 dress = c.slot(M, j.str("dressMat", "dress"), where), lining = c.slot(M, j.str("liningMat", "sash"), where), band = c.slot(M, j.str("bandMat", "dress"), where);
    auto T = [&](Vec3 p) { return S.trunk(p); }; const bool shawl = j.boolean("shawl", true);
    const std::vector<Vec2>& wrap = wrapEdge();                                // 交疊的邊：高度 → x
    const std::vector<Vec2> side = {{1.05f, 0.150f}, {1.20f, 0.150f}, {1.33f, 0.158f}, {1.40f, 0.158f}, {1.478f, 0.158f}};
    auto pleat = [&](f32 u, f32 y, f32 n, u32 sd) { f32 w = 1.05f * gnoise(Vec3(u * 2.3f, y * 5, 0.3f), sd) + 0.38f * gnoise(Vec3(u * 7, y * 12, 1.7f), sd); f32 a = 0.5f + 0.5f * sinf(TAU * (u * n + w)), b = 0.5f + 0.5f * sinf(TAU * (u * n * 2.37f + w * 1.7f + 0.3f)); f32 v = 0.55f + 0.45f * gnoise(Vec3(u * 4, y * 6, 5.2f), sd); return (powf(a, 1.2f) * 0.90f + b * 0.10f) * v * 1.15f; };
    // 肩帶藏在披肩下面：貼緊一點，才不會從披肩裡冒出來
    auto strap = [&](Vec3 p) { return msmooth(0.080f, 0.115f, fabsf(p.x)) * msmooth(1.315f, 1.385f, p.y - G); };
    auto shell = [&](const SdfFn& off, const SdfFn& region, f32 th, Box3 b, f32 h, u32 mat, Vec3 col) {
        SdfOpt o; o.h = h; o.lip = 1.7f; Mesh m = meshSdf([&](Vec3 p) { f32 d = T(p); if (d > 0.09f) return d - 0.05f; d -= off(p); f32 rg = region(p), t2 = mlerp(th, 0.016f, msmooth(0.0f, -0.016f, rg)); return sd::smax(mmax(d, -d - t2), rg, 0.0025f); }, b, o);
        for (size_t i = 0; i < m.p.size(); i++) { Vec3 p = m.p[i]; f32 a = atan2f(p.x, -p.z); m.uv[i] = {a * 0.14f, p.y}; m.c[i] = packRgba(col); m.aux[i] = packAux(mat); }
        setWeights(m, nb, [&](Vec3 p, f32* w) { S.weights(p, w); }); smoothWeights(m, 4);
        S.wear(m); M.mesh.append(m);
    };
    auto puff = [&](Vec3 p) { return 0.017f * gaussf(p.y - (1.188f + G), 0.026f) * mlerp(0.25f, 1.0f, msmooth(0.03f, -0.04f, p.z)) * mlerp(1.0f, 0.15f, msmooth(0.085f, 0.125f, fabsf(p.x))); };      // 腰帶上方蓬出來一點；背後和兩側披著披肩，收平
    Box3 bb; bb.add(Vec3(-0.21f, 1.10f, -0.20f)); bb.add(Vec3(0.21f, 1.575f, 0.16f)); f32 h = 0.0031f * j.f("detail", 1);
    // 內襯：只在領口露出來，順著 V 字垂著一道道弧形的褶
    auto neck = [&](Vec3 p) { f32 a = fabsf(p.x); return p.y - (1.338f + G + 0.132f * powf(a / 0.100f, 1.35f)); };
    Box3 lb; lb.add(Vec3(-0.125f, 1.23f, -0.20f)); lb.add(Vec3(0.125f, 1.50f, -0.01f));
    shell([&](Vec3 p) { f32 d = -neck(p); return (0.0032f + 0.0021f * powf(0.5f + 0.5f * sinf(d * TAU / 0.0165f + 1.6f * gnoise(p * 14, 7)), 1.2f)) * (1 - 0.65f * strap(p)); }, [&](Vec3 p) { return mmax(mmax(neck(p), fabsf(p.x) - lut(wrap, p.y - G) - 0.022f), mmax(1.235f + G - p.y, p.z + 0.03f)); }, 0.0060f, lb, h * 0.75f, lining, Vec3(1));
    for (int s = 0; s < 2; s++) {                                             // 0：她的右片（在外面） 1：左片
        f32 g = s ? -1.0f : 1.0f; u32 sd = 31 + (u32)s * 7;
        auto off = [&, g, sd, s](Vec3 p) { f32 x = g * p.x, y = p.y - G, e = lut(wrap, y), w = lut(side, y); bool back = p.z > 0.01f; f32 u = back ? 1.0f + (w - x) * 3.2f : (x - e) / mmax(0.02f, w - e); f32 amp = mlerp(0.0042f, 0.0078f, msmooth(1.45f, 1.25f, y)) * msmooth(0.0f, 0.05f, u); f32 hem = 0.0022f * gaussf((x - e), 0.005f) * (back ? 0 : 1); const f32 o = ((s ? 0.0065f : 0.0105f) + puff(p) + amp * pleat(u, y, back ? 4.0f : 4.6f, sd) + hem) * (1 - 0.68f * strap(p)); return mlerp(mmin(o, s ? 0.0060f : 0.0095f), o, msmooth(1.157f, 1.172f, y)); };
        auto reg = [&, g, s](Vec3 p) { f32 x = g * p.x, y = p.y - G; const f32 ed = lut(wrap, y); f32 fr = p.z < (s ? 0.034f : 0.022f) ? (ed - x) * 0.85f : s ? 0.02f : -1.0f; f32 arm = fabsf(x) - mlerp(0.172f, shawl ? 0.132f : 0.140f, msmooth(1.385f, 1.450f, y)); f32 sc = p.z > 0 ? sd::smin(p.y - (1.440f + G), 0.086f - fabsf(x), 0.020f) : -1.0f; return mmax(fr, mmax(mmax(arm, sc), 1.108f + G - p.y)); };
        shell(off, reg, 0.0062f, bb, h, dress, Vec3(1));
    }
    // 腰帶：布一圈圈纏上去的橫褶
    Box3 sb; sb.add(Vec3(-0.19f, 1.055f, -0.16f)); sb.add(Vec3(0.19f, 1.185f, 0.15f));
    shell([&](Vec3 p) { f32 a = atan2f(p.x, -p.z), y = p.y - G; f32 t = (y - 1.070f) / 0.090f, w = 0.35f * gnoise(Vec3(sinf(a) * 1.7f, cosf(a) * 1.7f, t * 2), 9) + 0.10f * sinf(a * 2 + 0.7f); f32 k = 0.5f + 0.5f * sinf(TAU * (t * 4.6f + w)), k2 = 0.5f + 0.5f * sinf(TAU * (t * 9.7f + w * 2.1f)); return 0.0165f + 0.0062f * powf(k, 1.3f) + 0.0018f * k2 - 0.006f * powf(fabsf(2 * t - 1), 4.0f); },
        [&](Vec3 p) { f32 a = atan2f(p.x, -p.z), y = p.y - G; return mmax(y - (1.160f + 0.003f * sinf(a * 3)), (1.070f + 0.004f * sinf(a * 2 + 1)) - y); }, 0.010f, sb, h * 0.8f, band, j.color("bandTint", Vec3(0.92f, 0.98f, 0.92f)));
}
}  // namespace i2m
