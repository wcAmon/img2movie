// 石造的東西。全部是距離場：先寫出完整的形狀，再切成一塊一塊、磨掉稜角、敲掉缺口，最後才取成網格。
#include "ground.h"

namespace i2m {
namespace {

// 風化：大尺度起伏、中尺度顆粒、偶爾一大塊剝落。回傳要「削掉」的厚度（公尺）
inline f32 weather(Vec3 p, u32 seed, f32 amt) {
    f32 a = fbm(p * 2.1f, 3, seed), b = fbm(p * 9.5f, 3, seed + 1), c = gnoise(p * 1.35f + Vec3(31.7f), seed + 2);
    f32 chip = mmax(0.0f, c - 0.22f);
    return amt * (0.006f + 0.008f * a + 0.0026f * b + 0.11f * chip * chip + 0.045f * chip * mmax(0.0f, b));
}
inline f32 smoothstep5(f32 x) { x = 1 - fabsf(2 * x - 1); return x * x * (3 - 2 * x); }
inline f32 rbox2(Vec2 p, Vec2 h, f32 r) { Vec2 q(fabsf(p.x) - h.x + r, fabsf(p.y) - h.y + r); return mmin(mmax(q.x, q.y), 0.0f) + len(Vec2(mmax(q.x, 0.0f), mmax(q.y, 0.0f))) - r; }

struct Slab { f32 y0, y1, o0, o1; int dent = 0; f32 ex0 = -1e9f, ex1 = 1e9f; };        // 一圈線腳：高度範圍、突出量（下緣→上緣）
// 常用的線腳組：高度 h、最大突出 o
void addMolding(std::vector<Slab>& S, const std::string& k, f32 y, f32 h, f32 o, GenCtx& c, const std::string& w) {
    auto s = [&](f32 a, f32 b, f32 p, f32 q, int d = 0) { S.push_back({y + a * h, y + b * h, p * o, q * o, d}); };
    if (k == "plinth") { s(0, 0.62f, 1, 1); s(0.62f, 0.72f, 0.82f, 0.82f); s(0.72f, 0.9f, 0.75f, 0.25f); s(0.9f, 1, 0.3f, 0.3f); }
    else if (k == "band") { s(0, 0.4f, 0.55f, 0.6f); s(0.4f, 1, 1, 1); }
    else if (k == "impost") { s(0, 0.16f, 0.3f, 0.3f); s(0.16f, 0.42f, 0.35f, 0.7f); s(0.42f, 0.78f, 1, 1); s(0.78f, 1, 0.85f, 0.7f); }
    else if (k == "architrave") { s(0, 0.27f, 0.0f, 0.05f); s(0.27f, 0.56f, 0.3f, 0.35f); s(0.56f, 0.84f, 0.6f, 0.65f); s(0.84f, 0.92f, 0.7f, 0.95f); s(0.92f, 1, 1, 1); }
    else if (k == "cornice") { s(0, 0.12f, 0.08f, 0.16f); s(0.12f, 0.36f, 0.30f, 0.30f, 1); s(0.36f, 0.46f, 0.36f, 0.46f); s(0.46f, 0.70f, 0.80f, 0.80f); s(0.70f, 0.78f, 0.84f, 0.84f); s(0.78f, 0.95f, 0.86f, 1.0f); s(0.95f, 1, 1, 1); }
    else if (k == "attic") { s(0, 0.34f, 0.9f, 0.9f); s(0.34f, 0.40f, 0.98f, 1.0f); s(0.40f, 0.52f, 1.0f, 0.95f); s(0.52f, 0.72f, 0.58f, 0.52f); s(0.72f, 0.80f, 0.72f, 0.78f); s(0.80f, 0.90f, 0.78f, 0.7f); s(0.9f, 1, 0.35f, 0.2f); }
    else c.error(w, "不認得的線腳「" + k + "」（plinth、band、impost、architrave、cornice、attic）");
}

struct Masonry {
    struct Seg { Vec2 a, d; f32 L, s0, e0, e1; };
    struct Open { f32 s, w, y0, ys; bool arch; f32 ring, out; int nv; f32 depth; };  // 開口：中心、寬、底、起拱高；depth>0＝只從正面挖進去（壁龕）
    struct Pil { f32 s, w, out; f32 y0, y1; };
    std::vector<Seg> seg; std::vector<Open> op; std::vector<Pil> pil; std::vector<Slab> slab;
    std::vector<f32> row; std::vector<Vec2> top;
    f32 half = 0.4f, H = 3, total = 0, W = 0.8f, joint = 0.012f, ruin = 0.3f, wear = 1; u32 seed = 1; bool both = true; f32 dentW = 0.09f;
    f32 topMin = 0;

    f32 topAt(f32 s) const { f32 h = top.empty() ? H : lut(top, s); return h - ruin * (0.5f + 0.9f * fbm(Vec3(s * 0.55f, 1.3f, 0), 3, seed + 40) + 0.5f * gnoise(Vec3(s * 1.9f, 7.7f, 0), seed + 41)); }
    int rowOf(f32 y) const { int i = (int)(std::upper_bound(row.begin(), row.end(), y) - row.begin()) - 1; return mclamp(i, 0, (int)row.size() - 2); }
    f32 edge(int r, int j) const { return (j + 0.5f * (r & 1) + 0.34f * (hashf(hash3((u32)r, (u32)j, seed)) - 0.5f)) * W; }
    int colOf(int r, f32 s) const { int j = (int)floorf(s / W - 0.5f * (r & 1)); if (s < edge(r, j)) j--; else if (s >= edge(r, j + 1)) j++; return j; }
    bool exists(int r, int j) const { f32 yc = (row[(size_t)r] + row[(size_t)r + 1]) * 0.5f; if (yc < topMin) return true; f32 s = (edge(r, j) + edge(r, j + 1)) * 0.5f; return yc < topAt(s) || (row[(size_t)r + 1] < H && hashf(hash3((u32)r, (u32)j, seed + 9)) > 0.985f && yc < topAt(s) + 0.3f); }

    struct Eval { f32 d; u32 id; f32 joint; f32 s, y, n; bool ring; };
    Eval eval(Vec3 p) const {
        // 1) 找最近的牆段：沿牆走的距離 s、離牆中線 n
        f32 D2 = 1e9f, s = 0, n = 0;
        for (auto& g : seg) {
            Vec2 q = Vec2(p.x, p.z) - g.a; f32 u = dot(q, g.d), v = -cross(q, g.d);     // v>0：正面（路線方向的右手邊）
            f32 lo = -g.e0, hi = g.L + g.e1, c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
            f32 d = rbox2({u - c, v}, {h, half}, 0);
            if (d < D2) { D2 = d; s = g.s0 + u; n = v; }
        }
        for (auto& l : pil) if (fabsf(s - l.s) < l.w && p.y > l.y0 - 0.2f && p.y < l.y1 + 0.2f) {
            f32 d = rbox2({s - l.s, n - (both ? 0 : l.out * 0.5f)}, {l.w * 0.5f, half + (both ? l.out : l.out * 0.5f)}, 0);
            if (p.y < l.y1 && p.y > l.y0) D2 = mmin(D2, d); else D2 = mmin(D2, mmax(d, mmax(p.y - l.y1, l.y0 - p.y)));
        }
        f32 y = p.y;
        Eval e{0, 0, 1, s, y, n, false};
        // 2) 開口與拱圈
        f32 Do = -1e9f, dring = 1e9f; const Open* ro = nullptr; f32 rrho = 0, rang = 0;
        for (auto& o : op) {
            if (fabsf(s - o.s) > o.w * 0.5f + o.ring + 0.6f) continue;
            f32 r = o.w * 0.5f, dx = s - o.s, dy = y - o.ys, d;
            if (o.arch && dy > 0) d = r - sqrtf(dx * dx + dy * dy); else { d = r - fabsf(dx); if (!o.arch) d = mmin(d, o.ys - y); }
            d = mmin(d, y - o.y0);
            if (o.depth > 0) d = mmin(d, n - half + o.depth);
            Do = mmax(Do, d);
            if (o.arch && o.ring > 0 && dy > -0.02f) {
                f32 rho = sqrtf(dx * dx + dy * dy);
                if (rho < r + o.ring + 0.01f && rho > r - 0.4f) { ro = &o; rrho = rho; rang = atan2f(dy, dx); }
                f32 t = msat((rho - r) / o.ring), out = o.out * (t < 0.36f ? 0.45f : t < 0.70f ? 0.72f : t < 0.8f ? 0.9f : 1.0f);
                f32 dr = mmax(fabsf(rho - r - o.ring * 0.5f) - o.ring * 0.5f, mmax(fabsf(n) - half - out, -dy));
                if (o.depth > 0) dr = mmax(dr, half - o.depth - n);
                if (!both) dr = mmax(dr, -n - half);
                dring = mmin(dring, dr);
            }
        }
        f32 Dh = mmax(D2, Do);
        // 3) 牆身＋一圈圈線腳
        f32 S = mmax(Dh, mmax(y - H, -y));
        for (auto& b : slab) {
            if (y < b.y0 - 0.25f || y > b.y1 + 0.25f || s < b.ex0 || s > b.ex1) continue;
            f32 t = msat((y - b.y0) / (b.y1 - b.y0)), o = mlerp(b.o0, b.o1, t);
            f32 dh = (!both && n < 0 ? mmax(D2, Do) : Dh) - o;
            if (b.dent) { f32 u = mmod(s, dentW) / dentW - 0.5f; f32 g = (fabsf(u) - 0.31f) * dentW; dh = mmin(mmax(dh, g), Dh - o * 0.25f); }
            S = mmin(S, mmax(dh, mmax(b.y0 - y, y - b.y1)));
        }
        S = mmin(S, dring);
        // 4) 切成石塊
        f32 blk, cell; Vec3 lp = p;
        if (ro && rrho > ro->w * 0.5f - 0.05f && rrho < ro->w * 0.5f + ro->ring) {
            f32 st = PI / ro->nv; int k = mclamp((int)floorf(rang / st), 0, ro->nv - 1);
            f32 a = rang - (k + 0.5f) * st, rm = ro->w * 0.5f + ro->ring * 0.5f;
            blk = rbox2({rrho - rm, a * rrho}, {ro->ring * 0.5f + 0.02f, st * 0.5f * rrho - joint * 0.28f}, 0.008f); cell = -0.05f;
            e.id = hash3((u32)k + 1000, (u32)(ro - &op[0]), seed); e.ring = true;
        } else {
            int r = rowOf(y), j = colOf(r, s);
            auto bx = [&](int R, int J, f32 g, f32 rd) { f32 a = edge(R, J), b = edge(R, J + 1), y0 = row[(size_t)R], y1 = row[(size_t)R + 1]; return rbox2({s - (a + b) * 0.5f, y - (y0 + y1) * 0.5f}, {(b - a) * 0.5f - g, (y1 - y0) * 0.5f - g}, rd); };
            if (exists(r, j)) { blk = bx(r, j, joint * 0.5f, 0.02f); cell = -0.05f; e.id = hash3((u32)r, (u32)j, seed); }
            else {
                blk = 1e9f; cell = 1e9f;
                for (int R = mmax(0, r - 1); R <= mmin((int)row.size() - 2, r + 1); R++) { int J = R == r ? j : colOf(R, s); for (int q = -1; q <= 1; q++) if ((R != r || q) && exists(R, J + q)) { f32 d = bx(R, J + q, joint * 0.5f, 0.02f); if (d < blk) { blk = d; e.id = hash3((u32)R, (u32)(J + q), seed); } cell = mmin(cell, bx(R, J + q, 0, 0)); } }
                if (blk > 1e8f) { blk = cell = mmax(0.2f, y - topAt(s)); }
            }
            if (ro) blk = mmax(blk, ro->w * 0.5f + ro->ring + 0.006f - rrho);
        }
        e.joint = -blk;
        f32 h1 = hashf(e.id), h2 = hashf(hash32(e.id + 3));
        lp = p + Vec3(h1, h2, h1 * h2) * 23.0f;
        f32 er = weather(lp, seed, wear * (e.ring ? 0.55f : 0.75f + 0.6f * h2));
        f32 d = sd::smax(S + er + (h1 - 0.5f) * 0.010f * wear, blk + er * 0.35f, e.ring ? 0.010f : 0.010f + 0.022f * h2 * h2 * wear);
        f32 core = mmax(S + 0.017f + 0.12f * er, cell + 0.01f);
        e.d = mmin(d, core);
        return e;
    }
};

void genWall(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    Masonry M;
    M.seed = (u32)j.i("seed", 1);
    M.half = j.f("thick", 0.8f) * 0.5f; M.H = j.f("height", 3.5f); M.ruin = j.f("ruin", 0.3f); M.wear = j.f("wear", 1); M.W = j.f("block", 0.85f); M.joint = j.f("joint", 0.012f); M.both = j.boolean("both", true); M.dentW = j.f("dentil", 0.09f);
    std::vector<Vec2> path;
    if (j["path"].isArr()) for (auto& q : j["path"].a) path.push_back(q.vec2());
    else { f32 L = j.f("length", 6); path = {{-L / 2, 0}, {L / 2, 0}}; }
    if (path.size() < 2) { c.error(where + ".path", "至少要兩點"); return; }
    f32 s = 0;
    for (size_t i = 0; i + 1 < path.size(); i++) { Masonry::Seg g; g.a = path[i]; Vec2 d = path[i + 1] - path[i]; g.L = len(d); g.d = norm(d); g.s0 = s; g.e0 = i > 0 ? M.half : 0; g.e1 = i + 2 < path.size() ? M.half : 0; s += g.L; M.seg.push_back(g); }
    M.total = s;
    f32 org = path.size() == 2 && !j["path"].isArr() ? -s / 2 : 0;                    // 只給 length：s 以牆中央為 0
    for (auto& g : M.seg) g.s0 += org;
    for (auto& q : j["top"].a) M.top.push_back(q.vec2());
    M.topMin = j.f("solid", 0);
    f32 ch = j.f("course", 0.42f), y = 0; u32 r = 0;
    M.row.push_back(0);
    while (y < M.H - ch * 0.4f) { y += ch * (0.86f + 0.28f * hashf(hash3(r++, 5, M.seed))); M.row.push_back(y); }
    M.row.back() = M.H;
    if (M.row.size() < 2) M.row = {0, M.H};
    const Json& ops = j["openings"];
    for (auto& o : ops.a) {
        Masonry::Open q; q.s = o.f("at", 0); q.w = o.f("width", 1.8f); q.y0 = o.f("base", -0.5f); q.arch = o.boolean("arch", true); q.ring = o.f("ring", 0.32f); q.out = o.f("ringOut", 0.055f);
        q.ys = o.f("spring", 2.1f); q.nv = o.i("stones", mmax(5, (int)(PI * (q.w * 0.5f + q.ring * 0.5f) / 0.27f) | 1));
        q.depth = o.f("depth", 0);
        if (q.arch && q.ys + q.w * 0.5f + q.ring > M.H + 0.01f) c.error(where + ".openings", strf("拱頂 %.2f 超過牆高 %.2f", q.ys + q.w * 0.5f + q.ring, M.H));
        M.op.push_back(q);
        if (o.has("impost")) { size_t n0 = M.slab.size(); f32 h = o["impost"].f(0.22f); addMolding(M.slab, "impost", q.ys - h, h, o.f("impostOut", 0.075f), c, where); f32 k = o.f("impostWidth", 0.5f); for (size_t i = n0; i < M.slab.size(); i++) { M.slab[i].ex0 = q.s - q.w * 0.5f - k; M.slab[i].ex1 = q.s + q.w * 0.5f + k; } }
    }
    for (auto& o : j["piers"].a) { Masonry::Pil q; q.s = o.f("at", 0); q.w = o.f("width", 0.5f); q.out = o.f("out", 0.12f); q.y0 = o.f("base", 0); q.y1 = o.f("height", M.H); M.pil.push_back(q); }
    for (auto& o : j["moldings"].a) { size_t n0 = M.slab.size(); addMolding(M.slab, o.str("kind", "band"), o.f("y", 0), o.f("h", 0.2f), o.f("out", 0.08f), c, where + ".moldings"); if (o.has("from")) for (size_t i = n0; i < M.slab.size(); i++) M.slab[i].ex0 = o.f("from", 0); if (o.has("to")) for (size_t i = n0; i < M.slab.size(); i++) M.slab[i].ex1 = o.f("to", 0); }
    f32 maxOut = 0.05f; for (auto& b : M.slab) maxOut = mmax(maxOut, mmax(b.o0, b.o1)); for (auto& q : M.pil) maxOut = mmax(maxOut, q.out + 0.05f); for (auto& q : M.op) maxOut = mmax(maxOut, q.out);
    Box3 bb; for (auto& q : path) { bb.add(Vec3(q.x - M.half - maxOut, -0.02f, q.y - M.half - maxOut)); bb.add(Vec3(q.x + M.half + maxOut, M.H + 0.05f, q.y + M.half + maxOut)); }
    SdfOpt o; o.h = j.f("detail", 0.024f); o.lip = 1.5f; o.project = 2;
    out.mesh = meshSdf([&](Vec3 p) { return M.eval(p).d; }, bb, o);
    u32 sl = c.slot(out, j.str("material", "stone"), where);
    f32 moss = j.f("moss", 0.3f), dirt = j.f("dirt", 0.3f);
    Mesh& m = out.mesh;
    parallelFor(m.p.size(), [&](size_t i) {
        Vec3 p = m.p[i], n = m.n[i];
        auto e = M.eval(p - n * 0.02f);
        f32 h = hashf(hash32(e.id + 7)), v = 0.86f + 0.28f * h, w = hashf(hash32(e.id + 8)) - 0.5f;
        f32 jt = 1 - msmooth(0.0f, 0.05f, e.joint);                                    // 石縫：髒、暗、長苔
        f32 up = msat(n.y), low = msmooth(0.9f, 0.0f, p.y), hi = msmooth(M.topAt(e.s) - 0.9f, M.topAt(e.s), p.y);
        m.c[i] = packRgba(Vec3(v * (1 + 0.07f * w), v, v * (1 - 0.09f * w)) * 0.82f * (1 - 0.35f * jt), msat(dirt + 0.35f * jt + 0.3f * low + 0.2f * fbm(p * 0.8f, 3, M.seed + 77)));
        m.aux[i] = packAux(sl, msat(moss * (0.35f + 0.9f * up + 0.55f * low + 0.5f * hi + 0.35f * jt)), 0.2f * jt);
        m.uv[i] = {e.s, p.y};
    }, 512);
}
GenReg r1("wall", genWall, "石塊砌的牆：length 或 path（折線）、height、thick、openings（拱與方洞）、piers、moldings、top（殘破的頂端輪廓）、ruin、wear、moss");

// ───────────────────────────── 柱子 ─────────────────────────────
void genColumn(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    f32 H = j.f("height", 2.8f), R = j.f("radius", 0.16f), wear = j.f("wear", 1); u32 seed = (u32)j.i("seed", 1);
    int fl = j.i("flutes", 0); std::string cap = j.str("capital", "corinthian"); f32 brk = j.f("broken", 0);          // broken：斷在這個高度
    f32 bh = j.f("baseHeight", R * 1.15f), ch = cap == "none" ? 0 : j.f("capitalHeight", cap == "corinthian" ? R * 2.5f : R * 1.0f);
    f32 taper = j.f("taper", 0.86f), drum = j.f("drum", 0.75f);
    f32 y0 = bh, y1 = H - ch;
    if (cap != "corinthian" && cap != "tuscan" && cap != "none") c.error(where + ".capital", "只有 corinthian、tuscan、none");
    auto shaftR = [&](f32 y) { f32 t = msat((y - y0) / (y1 - y0)); return R * mlerp(1.0f, taper, t * t * (1.6f - 0.6f * t)) * (1 + 0.10f * expf(-(y - y0) / (0.12f * R * 6))+ 0.05f * expf(-(y1 - y) / (0.1f * R * 5))); };
    auto corinth = [&](Vec3 p) {
        f32 h = ch, y = p.y - y1, r = sqrtf(p.x * p.x + p.z * p.z), a = atan2f(p.z, p.x), rt = R * taper;
        f32 t = msat(y / h);
        f32 bell = rt * (0.94f + 0.05f * t + 0.30f * powf(t, 5));
        f32 d = mmax((r - bell) * 0.8f, mmax(-y, y - h * 0.86f));
        d = mmin(d, sd::torus(p - Vec3(0, y1 + 0.02f * h, 0), rt * 1.04f, 0.035f * h));                       // 柱頸的圓環
        auto leaf = [&](f32 a0, int n, f32 hy, f32 w0, f32 curl, f32 off) {
            f32 st = TAU / n, al = a - a0; al -= st * roundf(al / st);
            f32 v = y / hy; if (v > 1.25f) return 1e9f;
            f32 vv = msat(v);
            f32 rr = bell + off + curl * powf(vv, 5.0f) * 1.0f + 0.012f * h * sinf(vv * PI);
            f32 u = al * mmax(r, rt * 0.8f);
            f32 lob = 0.86f + 0.14f * fabsf(sinf(vv * PI * 4.0f + 0.35f));                                     // 葉緣一瓣一瓣
            f32 w = w0 * lob * (vv < 0.75f ? mlerp(0.92f, 1.0f, vv / 0.75f) : sqrtf(mmax(0.0f, 1 - sq((vv - 0.75f) / 0.30f))));
            f32 th = 0.044f * h * (1 - 0.35f * msat(fabsf(u) / w0)) + 0.014f * h * expf(-sq(u / (0.12f * w0))) - 0.010f * h * (0.5f + 0.5f * cosf(u / w0 * 16.0f)) * msmooth(0.0f, 0.3f, vv);
            f32 dl = mmax(fabsf(r - rr) - th, mmax(fabsf(u) - w, mmax(-y, y - hy * 1.03f))) * 0.62f;
            // 葉尖往外捲下來的一小團
            Vec3 tip = Vec3((r) - (bell + off + curl * 1.05f), y - hy * 0.965f, u);
            return sd::smin(dl, sd::ell(tip, Vec3(curl * 0.42f + 0.012f * h, 0.036f * h, w0 * 0.60f)) * 0.8f, 0.035f * h);
        };
        d = sd::smin(d, leaf(0, 8, 0.38f * h, rt * 0.43f, 0.10f * h, 0.050f * h), 0.012f * h);
        d = sd::smin(d, leaf(TAU / 16, 8, 0.66f * h, rt * 0.40f, 0.11f * h, 0.022f * h), 0.012f * h);
        // 四個角的渦卷
        f32 qa = a - TAU / 8; qa -= TAU / 4 * roundf(qa / (TAU / 4));
        Vec3 q(r * cosf(qa), y - 0.76f * h, r * sinf(qa));
        f32 R1 = rt * 1.50f; Vec2 vq(q.x - R1, q.y); f32 vr = len(vq), va = atan2f(vq.y, vq.x);
        f32 sp = mfract(vr / (0.045f * h) - va / TAU);
        d = mmin(d, mmax(vr - 0.115f * h, fabsf(q.z) - 0.05f * h + 0.012f * h * smoothstep5(sp)) * 0.7f);
        f32 st = sd::cone(q, Vec3(rt * 0.95f, -0.22f * h, 0.10f * h * msign(q.z)), Vec3(R1 - 0.02f * h, 0.085f * h, 0), 0.035f * h, 0.03f * h);
        d = sd::smin(d, st, 0.02f * h);
        // 頂板：四邊往內凹
        f32 ab = rt * 1.42f; Vec2 z(fabsf(p.x), fabsf(p.z)); if (z.x < z.y) std::swap(z.x, z.y);
        f32 cv = z.x - ab + 0.34f * rt * (1 - sq(z.y / ab)), cr = (z.x + z.y) * 0.7071f - ab * 1.26f;
        f32 yy = y - 0.93f * h, st2 = yy > 0.0f ? 0 : 0.02f * h;
        d = mmin(d, mmax(mmax(cv, cr) + st2, fabsf(yy) - 0.07f * h));
        // 每邊正中的小花
        d = sd::smin(d, sd::ell(Vec3(z.x - ab + 0.33f * rt, y - 0.90f * h, z.y), Vec3(0.05f, 0.085f, 0.085f) * h), 0.01f * h);
        return d;
    };
    f32 topY = brk > 0 ? mmin(brk, H) : H;
    auto f = [&](Vec3 p) {
        f32 r = sqrtf(p.x * p.x + p.z * p.z), y = p.y, d = 1e9f;
        if (y < y0 + 0.1f) {                                                         // 阿提卡式柱礎
            f32 pl = sd::box(p - Vec3(0, bh * 0.16f, 0), Vec3(R * 1.38f, bh * 0.16f, R * 1.38f), 0.008f);
            f32 t1 = sd::torus(p - Vec3(0, bh * 0.45f, 0), R * 1.21f, bh * 0.135f), t2 = sd::torus(p - Vec3(0, bh * 0.86f, 0), R * 1.07f, bh * 0.10f);
            f32 mid = mmax(r - R * (1.10f + 0.10f * sq((y - bh * 0.67f) / (bh * 0.15f))), mmax(bh * 0.3f - y, y - bh));
            d = mmin(pl, mmin(mmin(t1, t2), mid));
        }
        if (y > y0 - 0.1f && y < y1 + 0.1f) {
            f32 R0 = shaftR(y), q = r - R0;
            if (fl > 0) { f32 a = atan2f(p.z, p.x) * fl / TAU; f32 u = fabsf(mfract(a) - 0.5f) * 2; q += R0 * (TAU / fl) * 0.30f * sqrtf(mmax(0.0f, 1 - sq(mmin(1.0f, u / 0.86f)))) * msmooth(y0 + 0.02f, y0 + 0.08f, y) * msmooth(y1 - 0.02f, y1 - 0.08f, y); }
            f32 sh = mmax(q, mmax(y0 - y, y - y1));
            // 一節一節的石鼓
            f32 k = (y - y0) / drum + 0.37f * hashf(seed * 31 + 5); f32 e = fabsf(k - roundf(k)) * drum;
            sh += 0.010f * expf(-sq(e / 0.007f)) + 0.006f * expf(-sq(e / 0.03f));
            d = mmin(d, sh);
        }
        if (ch > 0 && y > y1 - 0.12f) {
            if (cap == "corinthian") d = mmin(d, corinth(p));
            else { f32 t = msat((y - y1) / ch); f32 e = mmax(r - R * taper * (1.02f + 0.36f * msmooth(0.25f, 0.62f, t)), mmax(y1 - y, y - y1 - ch * 0.64f)); d = mmin(d, mmin(e, sd::box(p - Vec3(0, y1 + ch * 0.81f, 0), Vec3(R * 1.34f, ch * 0.18f, R * 1.34f), 0.01f))); }
        }
        if (brk > 0) d = sd::smax(d, y - topY + 0.10f * fbm(p * 6, 3, seed + 8) + 0.4f * (p.x * hashf(seed) + p.z * hashf(seed + 1)), 0.02f);
        bool fine = y > y1 - 0.02f && cap == "corinthian";
        return d + weather(p, seed, wear * (fine ? 0.30f : 0.62f));
    };
    f32 rr = R * 1.95f; Box3 bb; bb.add(Vec3(-rr, -0.02f, -rr)); bb.add(Vec3(rr, topY + 0.02f, rr));
    SdfOpt o; o.lip = 1.7f; o.project = 2; o.h = j.f("detail", mmin(0.016f, R * 0.075f));
    if (cap == "corinthian" && brk <= 0) {                                           // 柱頭要細一倍，分開取
        Box3 lo = bb; lo.hi.y = y1 - 0.01f; Box3 hi = bb; hi.lo.y = y1 - 0.05f;
        auto cut = [&](f32 s, f32 yc) { return [&, s, yc](Vec3 p) { return mmax(f(p), s * (p.y - yc)); }; };
        out.mesh = meshSdf(cut(1, y1 - 0.01f), lo, o);
        SdfOpt q = o; q.h = mmin(o.h * 0.5f, ch / 58);
        Mesh k = meshSdf(cut(-1, y1 - 0.05f), hi, q);
        out.mesh.removeTris([&](Vec3 p, Vec3 n) { return p.y > y1 - 0.016f && n.y > 0.8f; }); k.removeTris([&](Vec3 p, Vec3 n) { return p.y < y1 - 0.044f && n.y < -0.8f; });
        out.mesh.append(k);
    } else out.mesh = meshSdf(f, bb, o);
    u32 sl = c.slot(out, j.str("material", "stone"), where); f32 moss = j.f("moss", 0.15f), dirt = j.f("dirt", 0.3f);
    Mesh& m = out.mesh;
    parallelFor(m.p.size(), [&](size_t i) {
        Vec3 p = m.p[i], n = m.n[i]; f32 k = floorf((p.y - y0) / drum + 0.37f * hashf(seed * 31 + 5)), v = 0.80f + 0.12f * hashf(hash2((u32)(i32)k, seed));
        f32 cav = p.y > y1 ? msmooth(0.0f, 0.02f, f(p + n * 0.02f) < 0.012f ? 0.02f : 0.0f) : 0;           // 柱頭的凹處積灰
        m.c[i] = packRgba(Vec3(v, v, v * 0.98f) * (1 - 0.35f * cav), msat(dirt + 0.3f * cav + 0.3f * msmooth(0.6f, 0.0f, p.y) + 0.2f * fbm(p * 1.2f, 3, seed + 77)));
        m.aux[i] = packAux(sl, msat(moss * (0.5f + 0.9f * msat(n.y) + 0.8f * msmooth(0.5f, 0.0f, p.y))), 0.3f * cav);
        m.uv[i] = {atan2f(p.z, p.x), p.y};
    }, 512);
}
GenReg r2("column", genColumn, "柱子：height、radius、capital（corinthian、tuscan、none）、flutes（凹槽數）、broken（斷在幾公尺）");

// ───────────────────────────── 石階、石塊、岩石 ─────────────────────────────
void stoneFinish(GenCtx& c, const Json& j, Model& out, const std::string& where, u32 seed) {
    u32 sl = c.slot(out, j.str("material", "stone"), where); f32 moss = j.f("moss", 0.3f), dirt = j.f("dirt", 0.3f); Mesh& m = out.mesh; Box3 b = m.bounds();
    parallelFor(m.p.size(), [&](size_t i) {
        Vec3 p = m.p[i], n = m.n[i]; f32 v = 0.80f + 0.10f * fbm(p * 1.3f, 2, seed + 70), low = msmooth(0.45f, 0.0f, (p.y - b.lo.y) / mmax(0.05f, b.size().y));
        m.c[i] = packRgba(Vec3(v), msat(dirt + 0.3f * low + 0.25f * fbm(p * 2, 3, seed + 77)));
        m.aux[i] = packAux(sl, msat(moss * (0.3f + 1.0f * msat(n.y) + 0.45f * low)), 0);
        m.uv[i] = {p.x, p.z};
    }, 512);
}
void genStairs(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    int N = mclamp(j.i("steps", 5), 1, 60); f32 W = j.f("width", 2.4f), rise = j.f("rise", 0.15f), run = j.f("run", 0.32f), wear = j.f("wear", 1), B = j.f("block", 0.9f); u32 seed = (u32)j.i("seed", 1);
    // 往 -Z 走上去；第一階的前緣在 z=0
    auto f = [&](Vec3 p) {
        int s = mclamp((int)floorf(-p.z / run), 0, N - 1); f32 d = 1e9f; u32 id = 0;
        for (int k = mmax(0, s - 1); k <= mmin(N - 1, s + 1); k++) {
            f32 sh = 0.5f * (k & 1) * B + B * 0.3f * hashf(hash2((u32)k, seed)); int q = (int)floorf((p.x + sh) / B);
            for (int e = -1; e <= 1; e++) {
                f32 x0 = mmax(-W / 2 - 0.06f * hashf(hash2((u32)k, seed + 5)), (q + e) * B - sh), x1 = mmin(W / 2 + 0.06f * hashf(hash2((u32)k, seed + 6)), (q + e + 1) * B - sh);
                if (x1 - x0 < 0.08f) continue;
                u32 h = hash3((u32)k, (u32)(q + e), seed); f32 tilt = (hashf(h) - 0.5f) * 0.022f * wear, dy = (hashf(hash32(h)) - 0.5f) * 0.016f * wear;
                Vec3 ctr((x0 + x1) / 2, (k + 1) * rise * 0.5f + dy - 0.05f, -(k + 0.5f) * run - 0.11f), hf((x1 - x0) / 2 - 0.006f, (k + 1) * rise * 0.5f + 0.05f, run * 0.5f + 0.13f);
                Vec3 r = p - ctr; r.y -= tilt * r.x / hf.x * 0.5f;
                f32 b = sd::box(r, hf, 0.022f); if (b < d) { d = b; id = h; }
            }
        }
        // 走的人把中間踩凹
        f32 y = p.y, worn = 0.018f * wear * expf(-sq(p.x / (W * 0.22f))) * msmooth(-0.05f, 0.05f, mfract(y / rise + 0.5f) - 0.3f);
        return d + worn * 0.6f + weather(p + Vec3(hashf(id) * 9), seed, wear * 0.75f);
    };
    Box3 bb; bb.add(Vec3(-W / 2 - 0.12f, -0.10f, 0.05f)); bb.add(Vec3(W / 2 + 0.12f, N * rise + 0.05f, -N * run - 0.28f)); SdfOpt o; o.h = j.f("detail", 0.018f); o.lip = 1.3f; o.project = 2;
    out.mesh = meshSdf(f, bb, o);
    stoneFinish(c, j, out, where, seed);
}
GenReg r3("stairs", genStairs, "石階：steps、width、rise、run；第一階前緣在 z=0，往 -Z 走上去");

void genRock(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    Vec3 S = j.vec3("size", Vec3(1, 0.6f, 0.8f)) * 0.5f; u32 seed = (u32)j.i("seed", 1); f32 cut = j.f("cut", 0), wear = j.f("wear", 1);       // cut：0 天然石、1 切過的方石
    Rng r(seed * 977 + 3);
    struct Pl { Vec3 n; f32 d; }; std::vector<Pl> pl;
    for (int i = 0; i < 9; i++) { Vec3 n = norm(Vec3(r.sgn(), r.sgn() * 0.8f, r.sgn())); f32 e = fabsf(n.x) * S.x + fabsf(n.y) * S.y + fabsf(n.z) * S.z; pl.push_back({n, e * r.range(0.60f, 0.86f)}); }
    f32 mn = mmin(S.x, mmin(S.y, S.z));
    auto f = [&](Vec3 p) {
        f32 d;
        if (cut < 0.99f) {
            d = sd::smax(sd::ell(p, S * 1.16f), sd::box(p, S, mn * 0.35f), mn * 0.4f);
            for (auto& q : pl) d = sd::smax(d, dot(p, q.n) - q.d, mn * 0.16f);
            d += mn * (0.16f * fbm(p * (0.9f / mn), 3, seed) + 0.05f * fbm(p * (3.5f / mn), 3, seed + 1)) + 0.006f * fbm(p * 17, 2, seed + 2);
            // 層理：一層一層的薄階
            f32 l = p.y * 11 + 1.5f * fbm(p * 2, 2, seed + 4); d += 0.006f * msmooth(0.55f, 0.95f, mfract(l));
            if (cut > 0) d = mlerp(d, sd::box(p, S, 0.02f), cut);
        } else d = sd::box(p, S, 0.02f);
        if (cut > 0) {
            // 露天放久了：沿層理一條一條被蝕進去、稜角崩掉、表面坑坑窪窪
            f32 lay = fbm(Vec3(p.x * 1.6f, p.y * 13.0f + 1.2f * fbm(p * 1.7f, 2, seed + 31), p.z * 1.6f), 3, seed + 30);
            f32 a1 = fabsf(p.x) - S.x, a2 = fabsf(p.y) - S.y, a3 = fabsf(p.z) - S.z, m1 = mmax(a1, mmax(a2, a3)), m3 = mmin(a1, mmin(a2, a3)), m2 = a1 + a2 + a3 - m1 - m3, edge = msmooth(-0.10f, 0.0f, m2);       // edge：離稜線多近
            d += wear * (0.011f * mmax(0.0f, lay + 0.12f) + edge * edge * (0.020f + 0.045f * mmax(0.0f, fbm(p * 5.5f, 3, seed + 33) + 0.12f)) + 0.0065f * fbm(p * 12.0f, 3, seed + 34) + 0.0035f * fbm(p * 34.0f, 2, seed + 35)); for (int i = 0; i < 3; i++) d = sd::smax(d, dot(p, pl[(size_t)i].n) - pl[(size_t)i].d * 1.22f + 0.02f * fbm(p * 7, 3, seed + (u32)i), 0.02f); d += weather(p, seed, 1.15f * wear); }
        return d;
    };
    Box3 bb; bb.add(S * -1.2f); bb.add(S * 1.2f); SdfOpt o; o.h = j.f("detail", mclamp(mmax(S.x, S.z) * 0.03f, 0.010f, 0.05f)); o.lip = 1.5f; o.project = 2;
    out.mesh = meshSdf(f, bb, o);
    if (j.boolean("sit", true)) { f32 y = out.mesh.bounds().lo.y; for (auto& p : out.mesh.p) p.y -= y + S.y * 0.12f; }                     // 坐在地上、埋進去一點
    stoneFinish(c, j, out, where, seed);
}
GenReg r4("rock", genRock, "石頭：size、cut（0 天然、1 切過的方石）、moss、wear；底部在 y=0、稍微埋進去");

// ───────────────────────────── 石板路 ─────────────────────────────
void genPaving(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    auto it = c.paths.find(j.str("path", ""));
    if (it == c.paths.end() || !c.ground) { c.error(where + ".path", "石板路要寫 path（paths 裡的名字），而且要有 ground"); return; }
    Polyline L; L.build(it->second);
    f32 W = j.f("width", 1.8f), T = j.f("thick", c.ground->pave > 0 ? c.ground->pave : 0.035f), S = j.f("stone", 0.52f), h = j.f("detail", 0.017f), gap = j.f("gap", 0.026f), miss = j.f("missing", 0.06f); u32 seed = (u32)j.i("seed", 1);
    f32 from = j.f("from", 0), to = j.f("to", L.length());
    int ns = mmax(2, (int)((to - from) / h)), nn = mmax(2, (int)((W * 1.35f) / h));
    Mesh& m = out.mesh; size_t N = (size_t)(ns + 1) * (size_t)(nn + 1);
    m.p.resize(N); m.n.resize(N); m.c.resize(N); m.aux.resize(N); m.uv.resize(N);
    u32 sl = c.slot(out, j.str("material", "stone"), where); f32 moss = j.f("moss", 0.25f);
    std::vector<u8> keep(N);
    parallelFor((size_t)ns + 1, [&](size_t i) {
        f32 s = from + (to - from) * i / ns; Vec3 a = L.at(s), d = L.dir(s), e = cross(d, Vec3(0, 1, 0));
        for (int k = 0; k <= nn; k++) {
            f32 n = ((f32)k / nn - 0.5f) * W * 1.35f; Vec3 p = a + e * n;
            // 不規則石板：胞狀分割，邊緣到隔壁石板的距離＝縫
            Vec2 q((s + 0.05f * gnoise(Vec3(s * 3, n * 3, 1), seed)) / S, (n + 0.05f * gnoise(Vec3(s * 3, n * 3, 9), seed)) / (S * 0.82f));
            Worley w = worley2(q, seed, 0.82f); f32 ed = (w.f2 - w.f1) * 0.5f * S; u32 id = w.id;
            f32 lim = W * 0.5f * (0.86f + 0.28f * hashf(hash32(id + 11)));                  // 路緣參差：以整塊石板為單位
            f32 cn = w.c.y * S * 0.82f; bool gone = fabsf(cn) > lim || hashf(hash32(id + 12)) < miss + 0.25f * msmooth(W * 0.3f, W * 0.55f, fabsf(cn));
            // 有些石板裂成兩三塊
            f32 crack = 9; if (hashf(hash32(id + 13)) < 0.42f) { f32 an = hashf(hash32(id + 14)) * TAU; crack = fabsf(dot(Vec2(s - w.c.x * S, n - cn), Vec2(cosf(an), sinf(an))) + 0.03f * fbm(Vec3(s * 9, n * 9, 3), 3, seed) - 0.05f) ; }
            f32 jw = gap * (0.35f + 1.1f * hashf(hash32(id + 15))) + 0.007f * gnoise(Vec3(s * 14, n * 14, 2), seed + 3) + 0.004f * gnoise(Vec3(s * 41, n * 41, 2), seed + 4);
            f32 in = ed - jw;                                                               // 離石板邊多遠（往裡是正的）
            f32 pr = msmooth(0.0f, 0.012f, in) * (1 - 0.8f * (1 - msmooth(0.003f, 0.012f, crack)));
            f32 tx = (hashf(hash32(id + 16)) - 0.5f) * 0.045f, ty = (hashf(hash32(id + 17)) - 0.5f) * 0.045f, lift = (hashf(hash32(id + 18)) - 0.5f) * 0.014f;
            Vec2 lc(s - w.c.x * S, n - cn);
            // 踩了幾百年：中間磨圓、角崩掉、沿層理剝落一層；有些地方被土蓋過去
            f32 lay = gnoise(Vec3(s * 3.1f, n * 3.1f, id % 13), seed + 6), spall = 0.007f * msmooth(0.12f, 0.20f, lay + 0.12f * gnoise(Vec3(s * 17, n * 17, 4), seed + 8));
            f32 bury = 0.022f * msmooth(0.08f, 0.42f, fbm(Vec3(s * 0.75f, n * 0.75f, 2.5f), 3, seed + 10) + 0.22f * msmooth(W * 0.22f, W * 0.52f, fabsf(n)));
            f32 surf = lift + tx * lc.x + ty * lc.y + 0.0050f * fbm(Vec3(s * 7, n * 7, id % 17), 3, seed + 5) + 0.0022f * fbm(Vec3(s * 31, n * 31, id % 17), 2, seed + 7) - 0.011f * sq(msmooth(0.075f, 0.0f, in)) - spall - bury;
            f32 hh = gone ? -0.05f : mlerp(-0.05f, T + surf, pr);
            p.y = c.ground->height(p.x, p.z) + hh;
            size_t v = i * (size_t)(nn + 1) + (size_t)k;
            m.p[v] = p; keep[v] = hh > -0.045f;
            f32 t = 0.74f + 0.30f * hashf(hash32(id + 19)), wm = hashf(hash32(id + 20)) - 0.5f, eg = msmooth(0.06f, 0.0f, in), soil = msmooth(0.010f, -0.002f, T + surf);     // soil：快跟土齊平的地方沾著土
            m.c[v] = packRgba(lerp(Vec3(t * (1 + 0.10f * wm), t, t * (1 - 0.13f * wm)), Vec3(0.70f, 0.58f, 0.42f), 0.65f * soil) * (1 - 0.22f * eg), msat(0.22f + 0.35f * eg + 0.35f * soil + 0.25f * fbm(Vec3(s, n, 5), 3, seed)));
            m.aux[v] = packAux(sl, msat(moss * (0.15f + 1.1f * eg + 0.5f * msmooth(W * 0.25f, W * 0.55f, fabsf(n)) + 0.5f * fbm(Vec3(s * 0.8f, n * 0.8f, 8), 3, seed + 9))), 0.25f * eg);
            m.uv[v] = {s, n};
        }
    }, 4);
    for (size_t i = 0; i < (size_t)ns; i++) for (size_t k = 0; k < (size_t)nn; k++) { u32 a = (u32)(i * (size_t)(nn + 1) + k), b = a + 1, d = a + (u32)nn + 1, e = d + 1; if (keep[a] || keep[b] || keep[d] || keep[e]) m.quad(a, b, e, d); }
    m.smoothNormals();
    if (!m.n.empty() && m.n[N / 2].y < 0) m.flip();
    m.compact();
}
GenReg r5("paving", genPaving, "沿著一條路線鋪不規則石板：path、width、stone（石板大小）、gap、missing", true);

}  // namespace
}  // namespace i2m
