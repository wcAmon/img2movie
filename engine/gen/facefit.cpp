#include "facefit.h"

#include <stdlib.h>

#include <unordered_map>

#include "../core/image.h"
#include "gltf.h"

namespace i2m {
// ───────────────────────────── 讀臉模 ─────────────────────────────
static bool loadObj(const std::string& path, FaceScan& s, std::string* err) {
    std::string f; if (!readFile(path, f)) { *err = "讀不到 " + path; return false; } std::vector<Vec3> P, C; std::vector<Vec2> T; std::map<std::string, u16> mats; u16 cur = 0; std::map<std::pair<i64, i64>, u32> made; s.tex.push_back({}); const char *q = f.c_str(), *end = q + f.size();
    auto word = [&](const char* a) { const char* e = a; while (*e && *e != '\n' && *e != '\r') e++; while (e > a && isspace((u8)e[-1])) e--; return std::string(a, e); };
    auto library = [&](const std::string& n) { std::string m; if (!readFile(joinPath(dirOf(path), n), m)) { s.notes.push_back("找不到 " + n + "，沒有顏色"); return; } size_t at = 0; u16 k = 0; while (at < m.size()) { const size_t e = mmin(m.find('\n', at), m.size()); std::string l = m.substr(at, e - at); at = e + 1; while (!l.empty() && isspace((u8)l.back())) l.pop_back(); while (!l.empty() && isspace((u8)l[0])) l.erase(0, 1);
            if (l.rfind("newmtl ", 0) == 0) { k = (u16)s.tex.size(); mats[l.substr(7)] = k; s.tex.push_back({}); } else if (l.rfind("Kd ", 0) == 0) { char* z; const char* c = l.c_str() + 3; Vec3 v; for (int i = 0; i < 3; i++) { v[i] = strtof(c, &z); c = z; } s.tex[k].k = v; } else if (l.rfind("map_Kd ", 0) == 0) { std::string im = l.substr(7); if (im[0] == '-') im = im.substr(im.rfind(' ') + 1); Image I; std::string e2; if (loadImage(joinPath(dirOf(path), im), I, &e2)) { auto& t = s.tex[k]; t.w = I.w; t.h = I.h; t.ch = 3; t.px = std::move(I.px); t.k = Vec3(1); t.sc = {1, -1}; t.off = {0, 1}; s.painted = true; } else s.notes.push_back("讀不到貼圖 " + im); } } };
    while (q < end) {
        while (*q == ' ' || *q == '\t') q++; char* z;
        if (q[0] == 'v' && q[1] == ' ') { q += 2; f32 v[6]; int n = 0; while (n < 6 && *q != '\n') { v[n] = strtof(q, &z); if (z == q) break; q = z; n++; while (*q == ' ' || *q == '\t') q++; } if (n < 3) { *err = path + " 的頂點壞了"; return false; } P.push_back({v[0], v[1], v[2]}); if (n >= 6) { C.resize(P.size() - 1, Vec3(1)); C.push_back({srgbToLin(v[3]), srgbToLin(v[4]), srgbToLin(v[5])}); s.painted = true; } }
        else if (q[0] == 'v' && q[1] == 't') { q += 2; const f32 a = strtof(q, &z); q = z; const f32 b = strtof(q, &z); q = z; T.push_back({a, b}); }
        else if (q[0] == 'f' && isspace((u8)q[1])) { q += 1; std::vector<u32> poly; for (;;) { while (*q == ' ' || *q == '\t') q++; i64 v = strtoll(q, &z, 10), t = 0; if (z == q) break; q = z; if (*q == '/') { q++; if (*q != '/') { t = strtoll(q, &z, 10); q = z; } if (*q == '/') { q++; strtoll(q, &z, 10); q = z; } } if (v < 0) v += (i64)P.size() + 1; if (t < 0) t += (i64)T.size() + 1; if (v < 1 || v > (i64)P.size() || t > (i64)T.size()) { *err = path + " 的面指到不存在的頂點"; return false; }
                auto it = made.find({v, t}); if (it == made.end()) { it = made.emplace(std::make_pair(v, t), (u32)s.p.size()).first; s.p.push_back(P[(size_t)v - 1]); s.uv.push_back(t > 0 ? T[(size_t)t - 1] : Vec2()); s.col.push_back((size_t)v <= C.size() ? C[(size_t)v - 1] : Vec3(1)); } poly.push_back(it->second); }
            for (size_t i = 2; i < poly.size(); i++) { s.idx.insert(s.idx.end(), {poly[0], poly[i - 1], poly[i]}); s.mt.push_back(cur); } }
        else if (!strncmp(q, "usemtl ", 7)) { auto it = mats.find(word(q + 7)); cur = it == mats.end() ? 0 : it->second; } else if (!strncmp(q, "mtllib ", 7)) library(word(q + 7));
        while (q < end && *q != '\n') q++; q++;
    }
    return true;
}
bool FaceScan::load(const std::string& path, std::string* err) {
    std::string head; const size_t d = path.rfind('.'); std::string ext = d == std::string::npos ? "" : path.substr(d + 1); for (char& c : ext) c = (char)tolower(c);
    if (ext == "obj") { if (!loadObj(path, *this, err)) return false; }
    else if (ext == "glb") {
        Gltf g; g.keepTex = true; if (!g.load(path, err)) return false; notes = g.notes; std::vector<Mat34> W; g.pose((int)g.anim.size(), 0, W); for (auto& t : g.paint) { Tex o; o.w = t.w; o.h = t.h; o.px = std::move(t.px); o.off = t.off; o.sc = t.sc; tex.push_back(std::move(o)); } for (size_t i = 0; i < tex.size(); i++) { tex[i].k = g.mats[i].base; painted |= tex[i].w > 0; }
        for (int i : g.order) { const auto& N = g.node[(size_t)i]; if (N.mesh < 0 || (size_t)N.mesh >= g.mesh.size()) continue; const Mesh& m = g.mesh[(size_t)N.mesh]; const u32 b = (u32)p.size(); const bool flip = W[(size_t)i].det() < 0;
            for (size_t k = 0; k < m.p.size(); k++) { p.push_back(W[(size_t)i].pt(m.p[k])); uv.push_back(m.uv[k]); col.push_back(unpackRgb(m.c[k])); painted |= (m.c[k] & 0xffffff) != 0xffffff; } for (size_t k = 0; k + 2 < m.idx.size(); k += 3) { u32 a = b + m.idx[k], c = b + m.idx[k + 1], e = b + m.idx[k + 2]; if (flip) std::swap(c, e); idx.insert(idx.end(), {a, c, e}); mt.push_back((u16)(m.aux[m.idx[k]] & 255)); } }
    } else { *err = path + "：只讀 .glb 和 .obj；別的格式先用 Blender 另存（File → Export → glTF Binary）"; return false; }
    if (idx.size() < 3 * 200) { *err = path + strf("：只有 %zu 個三角形，不像一個臉模", idx.size() / 3); return false; }
    Box3 b; for (auto& q : p) { if (!isfinite(q.x + q.y + q.z)) { *err = path + "：頂點座標壞了（不是數字）"; return false; } b.add(q); } const Vec3 z = b.size(); if (!(mmax(z.x, mmax(z.y, z.z)) > 1e-9f)) { *err = path + "：所有的頂點都在同一點"; return false; }
    build(); return true;
}
void FaceScan::build() {
    // 法線：位置相同的頂點（貼圖的接縫）一起算，表面才是平滑的
    std::unordered_map<u64, u32> at; std::vector<u32> w(p.size()); Box3 b; for (auto& q : p) b.add(q); const Vec3 z = b.size(); const f32 k = 1048575.0f / mmax(1e-20f, mmax(z.x, mmax(z.y, z.z))); std::vector<Vec3> s(p.size()); for (size_t i = 0; i < p.size(); i++) { const Vec3 q = (p[i] - b.lo) * k; w[i] = at.emplace((u64)(q.x + 0.5f) << 42 | (u64)(q.y + 0.5f) << 21 | (u64)(q.z + 0.5f), (u32)i).first->second; }
    for (size_t t = 0; t < idx.size(); t += 3) { const Vec3 g = cross(p[idx[t + 1]] - p[idx[t]], p[idx[t + 2]] - p[idx[t]]); for (size_t e = 0; e < 3; e++) s[w[idx[t + e]]] += g; } n.resize(p.size()); for (size_t i = 0; i < p.size(); i++) n[i] = norm(s[w[i]]); bvh.build(p, idx);
}
void FaceScan::turn(const Xf& x) { for (auto& q : p) q = x.pt(q); build(); }
Vec3 FaceScan::color(u32 t, f32 u, f32 v) const {
    const u32* i = &idx[(size_t)t * 3]; const f32 w = 1 - u - v; Vec3 c = col[i[0]] * w + col[i[1]] * u + col[i[2]] * v; const Tex& x = tex[mt[t]]; c = c * x.k; if (!x.w) return c; const Vec2 q = uv[i[0]] * w + uv[i[1]] * u + uv[i[2]] * v; f32 a = q.x * x.sc.x + x.off.x, b = q.y * x.sc.y + x.off.y; a = (a - floorf(a)) * x.w - 0.5f; b = (b - floorf(b)) * x.h - 0.5f;
    const int x0 = (int)floorf(a), y0 = (int)floorf(b); const f32 fx = a - x0, fy = b - y0; Vec3 r; for (int k = 0; k < 4; k++) { const int X = ((x0 + (k & 1)) % x.w + x.w) % x.w, Y = ((y0 + (k >> 1)) % x.h + x.h) % x.h; const u8* z = &x.px[((size_t)Y * (size_t)x.w + (size_t)X) * (size_t)x.ch]; r += Vec3(srgbToLin(z[0] / 255.0f), srgbToLin(z[1] / 255.0f), srgbToLin(z[2] / 255.0f)) * (((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy)); } return c * r;
}

// ───────────────────────────── 正交投影的圖 ─────────────────────────────
void FaceView::draw(const std::vector<Vec3>& P, const std::vector<u32>& I) {
    const size_t N = (size_t)px * (size_t)px; z.assign(N, 1e30f); tri.assign(N, ~0u); uv.assign(N, Vec2()); const Quat c = conj(q); const f32 k = px / (2 * half); std::vector<Vec3> s(P.size()); parallelFor(P.size(), [&](size_t i) { const Vec3 v = rot(c, P[i] - at); s[i] = {0.5f * px + v.x * k, 0.5f * px - v.y * k, -v.z}; }, 4096);
    const int R = 16; parallelFor((size_t)R, [&](size_t r) { const int ya = (int)(r * (size_t)px / R), yb = (int)((r + 1) * (size_t)px / R); for (size_t t = 0; t + 2 < I.size(); t += 3) { const Vec3 a = s[I[t]], b = s[I[t + 1]], d = s[I[t + 2]]; const f32 lo = mmin(a.y, mmin(b.y, d.y)), hi = mmax(a.y, mmax(b.y, d.y)); if (hi < ya || lo > yb) continue; const f32 A = (b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x); if (fabsf(A) < 1e-9f) continue;
            const int y0 = mmax(ya, (int)floorf(lo)), y1 = mmin(yb - 1, (int)ceilf(hi)), x0 = mmax(0, (int)floorf(mmin(a.x, mmin(b.x, d.x)))), x1 = mmin(px - 1, (int)ceilf(mmax(a.x, mmax(b.x, d.x)))); for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { const f32 X = x + 0.5f, Y = y + 0.5f, u = ((X - a.x) * (d.y - a.y) - (Y - a.y) * (d.x - a.x)) / A, v = ((b.x - a.x) * (Y - a.y) - (b.y - a.y) * (X - a.x)) / A; if (u < -1e-4f || v < -1e-4f || u + v > 1.0002f) continue; const f32 e = a.z + (b.z - a.z) * u + (d.z - a.z) * v; const size_t o = (size_t)y * (size_t)px + (size_t)x; if (e < z[o]) { z[o] = e; tri[o] = (u32)(t / 3); uv[o] = {u, v}; } } } }, 1);
}
FaceView faceView(const FaceScan& s, int which, int px, char up, f32 turn) {
    // 檔案的座標 → 直立、臉朝 +Z（glTF 的慣例）
    Quat R; if (up == 'z') R = qx(-90 * DEG); R = qy(-turn * DEG) * R; Box3 b; for (auto& p : s.p) b.add(rot(R, p)); const Vec3 z = b.size(); const f32 h = mmin(z.y, 1.25f * mmax(z.x, z.z)); FaceView v; v.px = px; v.half = 0.54f * h; v.at = rot(conj(R), Vec3((b.lo.x + b.hi.x) * 0.5f, b.hi.y - 0.5f * h, (b.lo.z + b.hi.z) * 0.5f)); v.q = conj(R) * (which == FACE_LEFT ? qy(90 * DEG) : Quat()); return v;
}

namespace {
// ───────────────────────────── 對齊 ─────────────────────────────
Quat topEigen(const f64 S[3][3]) {                                            // Horn 的作法：a → b 的旋轉＝4×4 對稱矩陣最大特徵值的特徵向量（Jacobi）
    f64 N[4][4] = {{S[0][0] + S[1][1] + S[2][2], S[1][2] - S[2][1], S[2][0] - S[0][2], S[0][1] - S[1][0]}, {0, S[0][0] - S[1][1] - S[2][2], S[0][1] + S[1][0], S[2][0] + S[0][2]}, {0, 0, -S[0][0] + S[1][1] - S[2][2], S[1][2] + S[2][1]}, {0, 0, 0, -S[0][0] - S[1][1] + S[2][2]}}, V[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}; for (int i = 0; i < 4; i++) for (int j = 0; j < i; j++) N[i][j] = N[j][i];
    for (int s = 0; s < 12; s++) { f64 off = 0; for (int p = 0; p < 4; p++) for (int q = p + 1; q < 4; q++) { off += fabs(N[p][q]); if (fabs(N[p][q]) < 1e-300) continue; const f64 th = (N[q][q] - N[p][p]) / (2 * N[p][q]), t = (th >= 0 ? 1 : -1) / (fabs(th) + sqrt(th * th + 1)), c = 1 / sqrt(t * t + 1), z = t * c; for (int k = 0; k < 4; k++) { const f64 a = N[k][p], b = N[k][q]; N[k][p] = c * a - z * b; N[k][q] = z * a + c * b; } for (int k = 0; k < 4; k++) { const f64 a = N[p][k], b = N[q][k]; N[p][k] = c * a - z * b; N[q][k] = z * a + c * b; } for (int k = 0; k < 4; k++) { const f64 a = V[k][p], b = V[k][q]; V[k][p] = c * a - z * b; V[k][q] = z * a + c * b; } } if (off < 1e-14 * (fabs(N[0][0]) + fabs(N[1][1]) + fabs(N[2][2]) + fabs(N[3][3]))) break; }
    int m = 0; for (int i = 1; i < 4; i++) if (N[i][i] > N[m][m]) m = i; return norm(Quat((f32)V[1][m], (f32)V[2][m], (f32)V[3][m], (f32)V[0][m]));
}
Xf fitSim(const Vec3* a, const Vec3* b, const f32* w, size_t n, bool scale) {  // 加權的最佳相似變換 a → b
    f64 W = 1e-30, ma[3] = {}, mb[3] = {}; for (size_t i = 0; i < n; i++) { W += w[i]; for (int k = 0; k < 3; k++) { ma[k] += (f64)w[i] * a[i][k]; mb[k] += (f64)w[i] * b[i][k]; } } for (int k = 0; k < 3; k++) { ma[k] /= W; mb[k] /= W; } f64 S[3][3] = {}, aa = 0; for (size_t i = 0; i < n; i++) for (int r = 0; r < 3; r++) { const f64 x = a[i][r] - ma[r]; aa += w[i] * x * x; for (int c = 0; c < 3; c++) S[r][c] += w[i] * x * (b[i][c] - mb[c]); }
    const Quat q = topEigen(S); f64 num = 0; const Vec3 E[3] = {rot(q, Vec3(1, 0, 0)), rot(q, Vec3(0, 1, 0)), rot(q, Vec3(0, 0, 1))}; for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) num += S[r][c] * E[r][c]; const f32 s = scale && aa > 1e-30 ? (f32)mmax(1e-9, num / aa) : 1.0f; const Vec3 A((f32)ma[0], (f32)ma[1], (f32)ma[2]), Bc((f32)mb[0], (f32)mb[1], (f32)mb[2]); return Xf(Bc - rot(q, A * s), q, s);
}
bool gauss(std::vector<f64>& A, std::vector<f64>& b, int n) {                  // 對稱正定的小方程組（Cholesky）
    auto a = [&](int r, int c) -> f64& { return A[(size_t)r * (size_t)n + (size_t)c]; }; for (int j = 0; j < n; j++) { f64 d = a(j, j); for (int k = 0; k < j; k++) d -= a(j, k) * a(j, k); if (d <= 0) return false; d = sqrt(d); a(j, j) = d; for (int i = j + 1; i < n; i++) { f64 s = a(i, j); for (int k = 0; k < j; k++) s -= a(i, k) * a(j, k); a(i, j) = s / d; } }
    for (int i = 0; i < n; i++) { f64 s = b[(size_t)i]; for (int k = 0; k < i; k++) s -= a(i, k) * b[(size_t)k]; b[(size_t)i] = s / a(i, i); } for (int i = n - 1; i >= 0; i--) { f64 s = b[(size_t)i]; for (int k = i + 1; k < n; k++) s -= a(k, i) * b[(size_t)k]; b[(size_t)i] = s / a(i, i); } return true;
}

struct Pull { u32 h[3]; f32 w[3]; Vec3 to, dir; f32 k; bool line; };           // 底模的一點要落在 to；line：只要落在過 to、方向 dir 的那條線上（圖上的點不知道深度）
struct Fitter {
    const BodyBase& B; FaceScan& S; const FaceFitOpt& o; FaceFitResult& r; const size_t H; std::vector<Vec3> v, vn; std::vector<f32> see, skinW;      // v：頭部頂點現在的位置；see：從外面看得到幾成；skinW：這裡的臉模可不可信（頭髮、脖子是 0）
    std::vector<u32> tri; std::vector<std::vector<u32>> ring; std::vector<u32> mir; std::vector<Pull> pull; struct Line2 { std::vector<u32> h; std::vector<Vec3> at; Vec3 dir; f32 k; }; std::vector<Line2> lines;
    Fitter(const BodyBase& b, FaceScan& s, const FaceFitOpt& op, FaceFitResult& rr) : B(b), S(s), o(op), r(rr), H((size_t)b.nh) {
        for (u32 q : B.head) { v.push_back(B.mean[q]); mir.push_back((u32)B.headOf[B.mirror[q]]); std::vector<u32> l; for (u32 e : B.ring[q]) if (B.headOf[e] >= 0) l.push_back((u32)B.headOf[e]); ring.push_back(l); }
        for (size_t f = 0; f < B.quads.size(); f += 4) { const u32* q = &B.quads[f]; int h[4]; bool in = true; for (int k = 0; k < 4; k++) { h[k] = B.headOf[q[k]]; in &= h[k] >= 0; } if (in) for (int k : {0, 1, 2, 0, 2, 3}) tri.push_back((u32)h[k]); } region(); }
    u8 mat(size_t h) const { return B.mat[B.head[h]]; }
    std::vector<Vec3> normals(const std::vector<Vec3>& p) const { std::vector<Vec3> n(H); for (size_t t = 0; t < tri.size(); t += 3) { const Vec3 g = cross(p[tri[t + 1]] - p[tri[t]], p[tri[t + 2]] - p[tri[t]]); for (size_t e = 0; e < 3; e++) n[tri[t + e]] += g; } for (auto& q : n) q = norm(q); return n; }
    Vec3 pt(const std::vector<Vec3>& p, const char* n) const { const auto& q = B.points[(size_t)B.pointId.at(n)]; Vec3 x; for (int k = 0; k < 3; k++) x += p[(size_t)B.headOf[q.v[k]]] * q.w[k]; return x; }
    void region() {
        // 看得到幾成：往外的半球撒 48 條射線，沒有被自己擋住的比例。嘴唇裡面、鼻孔、眼皮內側都很小，那些地方不去對臉模
        vn = normals(v); std::vector<Vec3> P = v; Bvh bv; bv.build(P, tri); see.assign(H, 0); skinW.assign(H, 0); const auto& fade = faceFade(B); const Vec3 e = (B.joint[HB_EYEL] + B.joint[HB_EYER]) * 0.5f; const auto& ears = B.maskOf("ears");
        parallelFor(H, [&](size_t h) { if (mat(h) != BodyBase::SKIN) return; int n = 0; const Vec3 a = perp(vn[h]), b = cross(vn[h], a); for (int i = 0; i < 48; i++) { const f32 u = (i + 0.5f) / 48, t = i * 2.399963f, z = sqrtf(1 - u * 0.9f), q = sqrtf(u * 0.9f); n += !bv.ray(v[h] + vn[h] * 0.0004f, a * (q * cosf(t)) + b * (q * sinf(t)) + vn[h] * z, 0.05f).ok(); } see[h] = n / 48.0f; }, 64);
        // 髮際線：和頭髮的範圍同一條（標準頭的那張表，換成平均臉的大小）
        static const std::vector<Vec2> T = {{0, 0.0690f}, {0.436f, 0.0680f}, {0.785f, 0.0570f}, {1.012f, 0.036f}, {1.152f, 0.019f}, {1.290f, -0.005f}, {1.400f, -0.019f}, {1.470f, -0.017f}, {1.540f, 0.006f}, {1.640f, 0.010f}, {1.790f, 0.004f}, {1.900f, -0.018f}, {2.040f, -0.042f}, {2.300f, -0.057f}, {2.618f, -0.064f}, {PI, -0.067f}}; const f32 k = 0.2159f / 0.2086f, z0 = e.z + 0.0728f * k;
        // 下巴線以下是脖子（粗細由身體決定）、耳朵後面是頭髮，都不跟臉模走
        for (size_t h = 0; h < H; h++) { const Vec3 q(v[h].x, v[h].y - e.y, -(v[h].z - z0)); const f32 az = atan2f(fabsf(q.x), q.z), hl = q.y - lut(T, az) * k; skinW[h] = mat(h) == BodyBase::SKIN ? msmooth(0.12f, 0.35f, see[h]) * msmooth(0.75f, 1.0f, fade[h]) * mmax((1 - msmooth(-0.010f, 0.002f, hl)) * msmooth(1.75f, 1.55f, az), ears[h] > 0.5f ? 0.25f : 0.0f) * mlerp(1.0f, 0.25f, ears[h]) : 0; }
    }

    // ── 1. 對齊：平均臉的正面 → 臉模（檔案的座標） ──
    struct Try { Xf x; f32 score = 1e9f; };
    void icp(const std::vector<Vec3>& a, const std::vector<Vec3>& an, Try& t, int steps, f32 reach) const {      // reach：離多遠以內才算（平均臉的公尺）
        std::vector<Vec3> q(a.size()); std::vector<f32> w(a.size()); const f32 s0 = t.x.s; for (int it = 0; it <= steps; it++) { f32 cost = 0; const f32 far_ = reach * mlerp(1.0f, 0.4f, (f32)it / steps); for (size_t i = 0; i < a.size(); i++) { Vec3 nn; const Vec3 p = t.x.pt(a[i]); const f32 m = far_ * t.x.s, d = S.bvh.closest(p, m, &q[i], &nn); w[i] = 0; if (d < m) { const f32 c = dot(rot(t.x.q, an[i]), nn), e = d / t.x.s / 0.004f; w[i] = mmax(0.0f, c) / (1 + e * e); cost += mmin(1.0f, sq(d / t.x.s / 0.008f)) + 0.35f * (1 - mmax(0.0f, c)); } else cost += 1.35f; }
            t.score = cost / a.size(); if (it == steps) break; f32 W = 0; for (f32 x : w) W += x; if (W < 6) { t.score = 9; return; } Xf n = fitSim(a.data(), q.data(), w.data(), a.size(), true); const f32 sc = mclamp(n.s, s0 * 0.72f, s0 * 1.4f); if (sc != n.s) { Vec3 ma, mq; for (size_t i = 0; i < a.size(); i++) { ma += a[i] * (w[i] / W); mq += q[i] * (w[i] / W); } n.s = sc; n.p = mq - rot(n.q, ma * sc); } t.x = n; }
    }
    bool find(std::string* err) {
        const auto& fm = B.maskOf("face"); std::vector<u32> pool; for (size_t h = 0; h < H; h++) if (fm[h] > 0.5f && skinW[h] > 0.6f && vn[h].z < 0.2f) pool.push_back((u32)h); Rng g(5); for (size_t i = 0; i + 1 < pool.size(); i++) std::swap(pool[i], pool[i + g.next() % (pool.size() - i)]); std::vector<Vec3> a, an, c, cn; for (size_t i = 0; i < pool.size() && i < 1500; i++) { c.push_back(v[pool[i]]); cn.push_back(vn[pool[i]]); if (i < 220) { a.push_back(c.back()); an.push_back(cn.back()); } }
        const Vec3 top = pt(v, "crown"); const f32 hh = top.y - pt(v, "chin").y; std::vector<Try> L; Box3 mid; for (size_t h = 0; h < H; h++) if (mat(h) == BodyBase::SKIN && v[h].y > top.y - 0.8f * hh && v[h].y < top.y - 0.1f * hh) mid.add(v[h]);
        // 起點：頭頂在最上面，頭高佔整個模型的幾成、臉朝哪裡、哪一軸朝上都試
        std::vector<Quat> ups; if (o.up != 'z') ups.push_back(Quat()); if (o.up != 'y') ups.push_back(qx(-90 * DEG)); 
        for (Quat up : ups) { std::vector<Vec3> p; const size_t st = mmax<size_t>(1, S.p.size() / 20000); Box3 all; for (size_t i = 0; i < S.p.size(); i++) { const Vec3 q = rot(up, S.p[i]); all.add(q); if (i % st == 0) p.push_back(q); } const f32 T = all.hi.y - all.lo.y; if (T <= 0) continue;
            for (f32 f : {1.05f, 0.9f, 0.78f, 0.67f, 0.57f, 0.48f, 0.40f, 0.33f, 0.27f, 0.21f, 0.16f, 0.125f}) { const f32 h = f * T; if (h > 2.2f * mmax(all.size().x, all.size().z)) continue; std::vector<f32> X, Z; for (auto& q : p) if (q.y > all.hi.y - 0.8f * h && q.y < all.hi.y - 0.1f * h) { X.push_back(q.x); Z.push_back(q.z); } if (X.size() < 30) continue; auto midOf = [](std::vector<f32>& x) { std::sort(x.begin(), x.end()); return 0.5f * (x[x.size() / 50] + x[x.size() - 1 - x.size() / 50]); }; const f32 mx = midOf(X), mz = midOf(Z);
                for (int y = 0; y < 12; y++) { Try t; t.x.s = h / hh; const Quat yaw = qy(y * 30 * DEG); const Vec3 cm(0, top.y, mid.center().z), at(mx, all.hi.y - 0.02f * h, mz); t.x.q = conj(up) * yaw; t.x.p = rot(conj(up), at - rot(yaw, cm * t.x.s)); L.push_back(t); } } }
        parallelFor(L.size(), [&](size_t i) { icp(a, an, L[i], 14, 0.045f); }, 1); std::sort(L.begin(), L.end(), [](const Try& x, const Try& y) { return x.score < y.score; }); L.resize(mmin(L.size(), (size_t)16)); parallelFor(L.size(), [&](size_t i) { icp(c, cn, L[i], 30, 0.020f); }, 1); std::sort(L.begin(), L.end(), [](const Try& x, const Try& y) { return x.score < y.score; });
        if (L.empty()) { *err = "臉模的形狀看不出是頭"; return false; } VLOG("· 對齊：分數 %.3f，次好 %.3f，一公尺＝檔案的 %.4g", L[0].score, L.size() > 1 ? L[1].score : 9, L[0].x.s); r.x = inverse(L[0].x); return true;
    }
    // 給了特徵點：圖上的像素 → 檔案座標裡的線 → 換到平均臉的座標
    bool useMarks(std::string* err) {
        struct M { std::string n; std::vector<Vec3> at; Vec3 dir; int view; }; std::vector<M> L; for (auto& m : o.marks) { FaceView w = faceView(S, m.view, o.px, o.up, o.turn); M q{m.name, {}, rot(w.q, Vec3(0, 0, -1)), m.view}; for (Vec2 p : m.at) { const Vec3 a = w.ray(p) - q.dir * (4 * w.half); const Hit h = S.bvh.ray(a, q.dir); q.at.push_back(h.ok() ? a + q.dir * h.t : w.ray(p)); if (!h.ok() && B.pointId.count(m.name)) { *err = strf("特徵點 %s（%.0f, %.0f）不在臉上", m.name.c_str(), p.x, p.y); return false; } } L.push_back(q); }
        std::vector<Vec3> a, b; std::vector<f32> w; for (auto& m : L) if (B.pointId.count(m.n)) { a.push_back(m.at[0]); b.push_back(pt(v, m.n.c_str())); w.push_back(1); } if (a.size() >= 3) r.x = fitSim(a.data(), b.data(), w.data(), a.size(), true); else if (!a.empty() && !find(err)) return false;
        for (auto& m : L) { for (auto& p : m.at) p = r.x.pt(p); m.dir = rot(r.x.q, m.dir); if (B.pointId.count(m.n)) { const auto& q = B.points[(size_t)B.pointId.at(m.n)]; Pull u; for (int k = 0; k < 3; k++) { if (B.headOf[q.v[k]] < 0) { *err = "特徵點 " + m.n + " 不在頭上"; return false; } u.h[k] = (u32)B.headOf[q.v[k]]; u.w[k] = q.w[k]; } u.to = m.at[0]; u.dir = m.dir; u.k = 1; u.line = true; pull.push_back(u); } else { Line2 l; for (u32 x : B.lines.at(m.n)) l.h.push_back((u32)B.headOf[x]); l.at = m.at; l.dir = m.dir; l.k = 1; lines.push_back(l); } } return true;
    }
    // 線上每個頂點該去的地方：投影到畫面上之後，折線上最近的一點；兩端對兩端
    void lineTargets(const Line2& l, std::vector<Vec3>& to) const {
        to.resize(l.h.size()); std::vector<f32> s{0}, t{0}; auto flat = [&](Vec3 x) { return x - l.dir * dot(x, l.dir); }; for (size_t i = 1; i < l.at.size(); i++) s.push_back(s.back() + dist(flat(l.at[i]), flat(l.at[i - 1]))); for (size_t i = 1; i < l.h.size(); i++) t.push_back(t.back() + dist(flat(v[l.h[i]]), flat(v[l.h[i - 1]]))); for (size_t i = 0; i < l.h.size(); i++) { const f32 u = t[i] / mmax(1e-9f, t.back()) * s.back(); size_t k = 1; while (k + 1 < s.size() && s[k] < u) k++; to[i] = lerp(l.at[k - 1], l.at[k], msat((u - s[k - 1]) / mmax(1e-9f, s[k] - s[k - 1]))); }
    }

    // 最近的表面。w：可信度；太遠、朝向不合的不算
    void nearest(const std::vector<Vec3>& p, const std::vector<Vec3>& n, f32 far_, std::vector<Vec3>& q, std::vector<Vec3>& qn, std::vector<f32>& w) const {
        q.resize(H); qn.resize(H); w.assign(H, 0); parallelFor(H, [&](size_t h) { if (skinW[h] <= 0) return; u32 t; const f32 d = S.bvh.closest(p[h], far_, &q[h], &qn[h], &t); if (d >= far_) return; const u32* i = &S.idx[(size_t)S.bvh.order[t] * 3]; Vec3 a = S.p[i[0]], b = S.p[i[1]] - a, c = S.p[i[2]] - a, x = q[h] - a; const f32 bb = dot(b, b), bc = dot(b, c), cc = dot(c, c), xb = dot(x, b), xc = dot(x, c), D = bb * cc - bc * bc; if (D > 0) { const f32 u = (cc * xb - bc * xc) / D, y = (bb * xc - bc * xb) / D; const Vec3 sn = norm(S.n[i[0]] * (1 - u - y) + S.n[i[1]] * u + S.n[i[2]] * y); if (dot(sn, qn[h]) > 0.3f) qn[h] = sn; } const f32 c0 = dot(n[h], qn[h]); w[h] = skinW[h] * msmooth(0.25f, 0.7f, c0) / (1 + sq(d / (0.3f * far_))); }, 128);
    }

    // ── 2. 底模的變化方向＋預設臉，解出最像的組合；位置、大小、角度一起微調 ──
    void rough() {
        const FaceLib* lib = FaceLib::get(); std::vector<std::vector<Vec3>> D; for (int k = 0; k < B.nf; k++) D.emplace_back(B.face.begin() + (long)((size_t)k * H), B.face.begin() + (long)((size_t)(k + 1) * H)); std::vector<f32> pr((size_t)B.nf, 1.0f); if (lib) for (auto& f : lib->face) { D.push_back(f.d); pr.push_back(2.0f); }
        const int K = (int)D.size(), N = K + 7; std::vector<f64> z((size_t)K, 0); const std::vector<Vec3> m0 = v; const Vec3 c = B.joint[HB_EYEL] * 0.5f + B.joint[HB_EYER] * 0.5f; std::vector<Vec3> q, qn; std::vector<f32> w; Xf back;
        for (int it = 0; it < 24; it++) {
            vn = normals(v); const f32 far_ = mlerp(0.016f, 0.007f, msat(it / 12.0f)); nearest(v, vn, far_, q, qn, w); const f64 ridge = mlerp(0.0030f, 0.0012f, msat(it / 10.0f)); std::vector<f64> A((size_t)(N * N), 0), b((size_t)N, 0); const int G = 32; std::vector<std::vector<f64>> As((size_t)G), bs((size_t)G); std::vector<u32> rows; for (size_t h = 0; h < H; h++) if (w[h] > 0.01f) rows.push_back((u32)h); f64 sw = 0; for (u32 h : rows) sw += w[h];
            auto add = [&](std::vector<f64>& Aq, std::vector<f64>& bq, const Vec3* col, Vec3 dir, f64 res, f64 wt) { std::vector<f64> J((size_t)N); for (int k = 0; k < N; k++) J[(size_t)k] = dot(col[k], dir); for (int r2 = 0; r2 < N; r2++) { const f64 a = J[(size_t)r2] * wt; bq[(size_t)r2] += a * res; for (int c2 = 0; c2 <= r2; c2++) Aq[(size_t)(r2 * N + c2)] += a * J[(size_t)c2]; } };
            auto cols = [&](const u32* h, const f32* wt, int n, std::vector<Vec3>& C) { C.assign((size_t)N, Vec3()); Vec3 x; for (int e = 0; e < n; e++) { x += (v[h[e]] - c) * wt[e]; for (int k = 0; k < K; k++) C[(size_t)k] += D[(size_t)k][h[e]] * wt[e]; } for (int a = 0; a < 3; a++) { Vec3 u; u[a] = 1; C[(size_t)(K + a)] = u; C[(size_t)(K + 3 + a)] = cross(u, x); } C[(size_t)(K + 6)] = x; };
            parallelFor((size_t)G, [&](size_t g) { As[g].assign((size_t)(N * N), 0); bs[g].assign((size_t)N, 0); std::vector<Vec3> C; const f32 one = 1; for (size_t i = g; i < rows.size(); i += (size_t)G) { const u32 h = rows[i]; cols(&h, &one, 1, C); add(As[g], bs[g], C.data(), qn[h], dot(qn[h], q[h] - v[h]), w[h] / sw); const Vec3 t1 = perp(qn[h]), t2 = cross(qn[h], t1); add(As[g], bs[g], C.data(), t1, dot(t1, q[h] - v[h]), 0.03 * w[h] / sw); add(As[g], bs[g], C.data(), t2, dot(t2, q[h] - v[h]), 0.03 * w[h] / sw); } }, 1);
            for (int g = 0; g < G; g++) { for (size_t i = 0; i < A.size(); i++) A[i] += As[(size_t)g][i]; for (size_t i = 0; i < b.size(); i++) b[i] += bs[(size_t)g][i]; } std::vector<Vec3> C; const f64 pk = pull.empty() ? 0 : 0.6 / (f64)pull.size();
            for (auto& u : pull) { cols(u.h, u.w, 3, C); Vec3 x; for (int e = 0; e < 3; e++) x += v[u.h[e]] * u.w[e]; const Vec3 t1 = perp(u.dir), t2 = cross(u.dir, t1); for (Vec3 t : {t1, t2}) add(A, b, C.data(), t, dot(t, u.to - x), pk); }
            for (auto& l : lines) { std::vector<Vec3> to; lineTargets(l, to); const Vec3 t1 = perp(l.dir), t2 = cross(l.dir, t1); const f32 one = 1; for (size_t i = 0; i < l.h.size(); i++) { cols(&l.h[i], &one, 1, C); for (Vec3 t : {t1, t2}) add(A, b, C.data(), t, dot(t, to[i] - v[l.h[i]]), 0.4 / (f64)(l.h.size() * lines.size())); } }
            for (int r2 = 0; r2 < N; r2++) for (int c2 = r2 + 1; c2 < N; c2++) A[(size_t)(r2 * N + c2)] = A[(size_t)(c2 * N + r2)]; for (int k = 0; k < K; k++) { const f64 e = ridge * ridge * pr[(size_t)k] * (it < 4 ? 30 : 1); A[(size_t)(k * N + k)] += e; b[(size_t)k] -= e * z[(size_t)k]; } for (int k = K; k < N; k++) A[(size_t)(k * N + k)] += 1e-9;
            if (!gauss(A, b, N)) break; for (int k = 0; k < K; k++) z[(size_t)k] += b[(size_t)k]; const Vec3 t((f32)b[(size_t)K], (f32)b[(size_t)K + 1], (f32)b[(size_t)K + 2]), om((f32)b[(size_t)K + 3], (f32)b[(size_t)K + 4], (f32)b[(size_t)K + 5]); const Quat dq = qaxis(norm(om), len(om)); const f32 ds = 1 + (f32)b[(size_t)K + 6];
            back = Xf(c + t - rot(dq, c * ds), dq, ds) * back; parallelFor(H, [&](size_t h) { Vec3 x = m0[h]; for (int k = 0; k < K; k++) x += D[(size_t)k][h] * (f32)z[(size_t)k]; v[h] = back.pt(x); }, 512);
        }
        // 換一個方向看：臉模搬到平均臉的座標（頭頂到下巴一樣高、頭頂同一點），v 是還沒搬動的頭
        for (size_t h = 0; h < H; h++) { Vec3 x = m0[h]; for (int k = 0; k < K; k++) x += D[(size_t)k][h] * (f32)z[(size_t)k]; v[h] = x; } const Vec3 a0 = pt(m0, "crown"), a1 = pt(v, "crown"); const f32 s = (a0.y - pt(m0, "chin").y) / (a1.y - pt(v, "chin").y); const auto& fade = faceFade(B); f32 dz = 0, n = 0; for (size_t h = 0; h < H; h++) { const f32 k = fade[h] * (1 - fade[h]); dz += k * (m0[h].z - s * v[h].z); n += k; } const Xf fix(Vec3(0, a0.y - s * a1.y, dz / mmax(n, 1e-6f)), Quat(), s);
        for (auto& x : v) x = fix.pt(x); move(fix * inverse(back));
    }
    void move(const Xf& x) { S.turn(x); r.x = x * r.x; for (auto& u : pull) { u.to = x.pt(u.to); u.dir = rot(x.q, u.dir); } for (auto& l : lines) { for (auto& p : l.at) p = x.pt(p); l.dir = rot(x.q, l.dir); } }

    // ── 3. 非剛性貼合 ──
    // 最小平方：Σ 列 |Σ a·x − b|² ＋ 每個點自己的 3×3 二次式。共軛梯度，對角線當預條件
    struct Row { u32 at, n; f32 w; Vec3 b; };
    struct Lsq {
        size_t n = 0; std::vector<Row> row; std::vector<u32> col; std::vector<f32> val; std::vector<std::array<f32, 6>> K; std::vector<Vec3> g;      // K：xx yy zz xy xz yz；g：K·目標
        void begin(size_t N) { n = N; row.clear(); col.clear(); val.clear(); K.assign(N, {}); g.assign(N, Vec3()); }
        void put(f32 w, Vec3 b, std::initializer_list<std::pair<u32, f32>> l) { row.push_back({(u32)col.size(), (u32)l.size(), w, b}); for (auto& x : l) { col.push_back(x.first); val.push_back(x.second); } }
        void spot(size_t i, const f32 k[6], Vec3 q) { for (int e = 0; e < 6; e++) K[i][(size_t)e] += k[e]; g[i] += Vec3(k[0] * q.x + k[3] * q.y + k[4] * q.z, k[3] * q.x + k[1] * q.y + k[5] * q.z, k[4] * q.x + k[5] * q.y + k[2] * q.z); }
        void mul(const std::vector<Vec3>& x, std::vector<Vec3>& y) const { for (size_t i = 0; i < n; i++) { const auto& k = K[i]; const Vec3 q = x[i]; y[i] = {k[0] * q.x + k[3] * q.y + k[4] * q.z, k[3] * q.x + k[1] * q.y + k[5] * q.z, k[4] * q.x + k[5] * q.y + k[2] * q.z}; } for (auto& r : row) { Vec3 s; for (u32 e = r.at; e < r.at + r.n; e++) s += x[col[e]] * val[e]; s *= r.w; for (u32 e = r.at; e < r.at + r.n; e++) y[col[e]] += s * val[e]; } }
        int solve(std::vector<Vec3>& x, int most, f32 tol) const {
            std::vector<Vec3> b = g, R(n), P(n), Ap(n), Z(n), D(n); for (size_t i = 0; i < n; i++) D[i] = {K[i][0], K[i][1], K[i][2]}; for (auto& r : row) for (u32 e = r.at; e < r.at + r.n; e++) { b[col[e]] += r.b * (r.w * val[e]); D[col[e]] += Vec3(r.w * val[e] * val[e]); } for (auto& d : D) for (int k = 0; k < 3; k++) d[k] = 1 / mmax(d[k], 1e-20f);
            mul(x, Ap); f64 rz = 0; for (size_t i = 0; i < n; i++) { R[i] = b[i] - Ap[i]; Z[i] = R[i] * D[i]; P[i] = Z[i]; rz += dot(R[i], Z[i]); } const f64 r0 = rz; int it = 0; for (; it < most && rz > tol * tol * r0 && rz > 1e-30; it++) { mul(P, Ap); f64 pa = 0; for (size_t i = 0; i < n; i++) pa += dot(P[i], Ap[i]); if (!(pa > 0)) break; const f32 a = (f32)(rz / pa); f64 nz = 0; for (size_t i = 0; i < n; i++) { x[i] += P[i] * a; R[i] -= Ap[i] * a; Z[i] = R[i] * D[i]; nz += dot(R[i], Z[i]); } const f32 be = (f32)(nz / rz); rz = nz; for (size_t i = 0; i < n; i++) P[i] = Z[i] + P[i] * be; } return it;
        }
    };
    void soft() {
        std::vector<u32> of, id(H, ~0u); for (size_t h = 0; h < H; h++) if (mat(h) <= BodyBase::SOCK) { id[h] = (u32)of.size(); of.push_back((u32)h); } const size_t N = of.size(); const std::vector<Vec3> ref = v; const auto& ears = B.maskOf("ears"); const auto& fade = faceFade(B); std::vector<Vec3> x(N); for (size_t i = 0; i < N; i++) x[i] = v[of[i]];
        std::vector<std::vector<u32>> near(N); for (size_t i = 0; i < N; i++) for (u32 e : ring[of[i]]) if (id[e] != ~0u) near[i].push_back(id[e]);
        // 上下嘴唇、上下排的內壁平常貼在一起，但是網格上不相連：最近的幾對綁起來
        std::vector<std::pair<u32, u32>> tie; { std::vector<u32> up, lo; for (const char* n : {"lipInUp", "lipInLow"}) for (u32 q : B.lines.at(n)) (n[5] == 'U' ? up : lo).push_back(id[(size_t)B.headOf[q]]); for (int s = 0; s < 2; s++) for (u32 a : s ? lo : up) { f32 b = 1e9f; u32 at = 0; for (u32 q : s ? up : lo) { const f32 d = dist(ref[of[a]], ref[of[q]]); if (d < b) { b = d; at = q; } } if (at != a && b < 0.004f) tie.push_back({a, at}); } }
        std::vector<Quat> Q(N); std::vector<f32> sc(N, 1); std::vector<Vec3> q, qn; std::vector<f32> w; Lsq L; const int T = mmax(8, o.steps);
        for (int it = 0; it < T; it++) {
            const f32 u = (f32)it / (T - 1), lam = 300 * powf(0.7f / 300, u), far_ = mlerp(0.012f, 0.004f, msat(u * 1.6f)); for (size_t i = 0; i < N; i++) v[of[i]] = x[i]; vn = normals(v); nearest(v, vn, far_, q, qn, w);
            // 每個點附近比原來轉了多少、放大多少（和鄰居平均三次）
            parallelFor(N, [&](size_t i) { f64 C[3][3] = {}, a = 0, b = 0; for (u32 e : near[i]) { const Vec3 p = ref[of[e]] - ref[of[i]], c = x[e] - x[i]; a += len2(p); b += len2(c); for (int r2 = 0; r2 < 3; r2++) for (int c2 = 0; c2 < 3; c2++) C[r2][c2] += (f64)p[r2] * c[c2]; } Vec3 rn = refN[of[i]], cn = vn[of[i]]; const f64 k = a / mmax<size_t>(1, near[i].size()); for (int r2 = 0; r2 < 3; r2++) for (int c2 = 0; c2 < 3; c2++) C[r2][c2] += k * rn[r2] * cn[c2]; Q[i] = topEigen(C); sc[i] = a > 0 ? mclamp((f32)sqrt(b / a), 0.5f, 2.0f) : 1; }, 64);
            for (int s = 0; s < 3; s++) { auto Q0 = Q; auto s0 = sc; for (size_t i = 0; i < N; i++) { Quat a(0, 0, 0, 0); f32 b = s0[i]; auto add = [&](Quat c) { const f32 g = dot(c, Q0[i]) < 0 ? -1.0f : 1.0f; a = {a.x + c.x * g, a.y + c.y * g, a.z + c.z * g, a.w + c.w * g}; }; add(Q0[i]); for (u32 e : near[i]) { add(Q0[e]); b += s0[e]; } Q[i] = norm(a); sc[i] = b / (near[i].size() + 1); } }
            L.begin(N); for (size_t i = 0; i < N; i++) { if (near[i].empty()) continue; const u32 h = of[i]; Vec3 m; const f32 k = 1.0f / near[i].size(); L.row.push_back({(u32)L.col.size(), (u32)near[i].size() + 1, 0, Vec3()}); L.col.push_back((u32)i); L.val.push_back(1); for (u32 e : near[i]) { m += ref[of[e]] * k; L.col.push_back(e); L.val.push_back(-k); } Row& R = L.row.back(); R.b = rot(Q[i], (ref[h] - m) * sc[i]); R.w = lam * mlerp(1.0f, 12.0f, ears[h]) * (mat(h) == BodyBase::SKIN ? 1.0f : 3.0f); }
            for (auto& t : tie) L.put(lam * 0.2f + 3, rot(Q[t.first], (ref[of[t.first]] - ref[of[t.second]]) * sc[t.first]), {{t.first, 1}, {t.second, -1}});
            for (size_t i = 0; i < N; i++) { const u32 h = of[i]; if (w[h] > 0) { const f32 a = w[h] * 0.92f, b = w[h] * 0.08f; const Vec3 n = qn[h]; const f32 k[6] = {a * n.x * n.x + b, a * n.y * n.y + b, a * n.z * n.z + b, a * n.x * n.y, a * n.x * n.z, a * n.y * n.z}; L.spot(i, k, q[h]); } const f32 hold = mat(h) == BodyBase::SKIN ? 0.02f * (1 - skinW[h]) + 40 * sq(1 - fade[h]) : 0.0005f; const f32 k[6] = {hold, hold, hold, 0, 0, 0}; L.spot(i, k, lerp(B.mean[B.head[h]], ref[h], fade[h])); }
            const f32 pk = 25 * mlerp(1.0f, 0.4f, u); auto across = [&](Vec3 d, f32 k, f32* K) { K[0] = k * (1 - d.x * d.x); K[1] = k * (1 - d.y * d.y); K[2] = k * (1 - d.z * d.z); K[3] = -k * d.x * d.y; K[4] = -k * d.x * d.z; K[5] = -k * d.y * d.z; };
            for (auto& p : pull) { Vec3 c; for (int e = 0; e < 3; e++) c += v[p.h[e]] * p.w[e]; for (int e = 0; e < 3; e++) { f32 K[6]; across(p.dir, pk * p.k * p.w[e], K); L.spot(id[p.h[e]], K, v[p.h[e]] + p.to - c); } } for (auto& l : lines) { std::vector<Vec3> to; lineTargets(l, to); for (size_t i = 0; i < l.h.size(); i++) { f32 K[6]; across(l.dir, pk * 0.4f * l.k, K); L.spot(id[l.h[i]], K, to[i]); } }
            L.solve(x, 160, 1e-4f);
            std::vector<Vec3> y(N); const f32 as = 0.5f * (1 - o.asym); for (size_t i = 0; i < N; i++) { const Vec3 m = x[id[mir[of[i]]]]; y[i] = lerp(x[i], Vec3(-m.x, m.y, m.z), as); } x.swap(y);
        }
        for (size_t i = 0; i < N; i++) v[of[i]] = x[i];
    }
    std::vector<Vec3> refN;

    // ── 4. 眼球、牙齒 ──
    void inside(const std::vector<Vec3>& ref) {
        auto group = [&](auto&& in, const std::vector<u32>& skin) { std::vector<Vec3> a, b; std::vector<f32> w; for (u32 h : skin) { a.push_back(ref[h]); b.push_back(v[h]); w.push_back(1); } (void)in; return fitSim(a.data(), b.data(), w.data(), a.size(), true); };
        std::vector<u32> lip; const auto &lu = B.maskOf("lipUp"), &ll = B.maskOf("lipLow"); for (size_t h = 0; h < H; h++) if (lu[h] + ll[h] > 0.5f) lip.push_back((u32)h); Xf m = group(0, lip); Vec3 c, c1; for (u32 h : lip) { c += ref[h] / (f32)lip.size(); c1 += v[h] / (f32)lip.size(); } const f32 ms = mclamp(m.s, 0.8f, 1.2f); for (size_t h = 0; h < H; h++) if (mat(h) >= BodyBase::TEETH && mat(h) <= BodyBase::TONGUE) v[h] = c1 + (ref[h] - c) * ms;
        for (int s = 0; s < 2; s++) {                                         // 眼球：半徑跟著眼睛的寬度變一點；中心讓眼皮的邊離眼球和原來一樣遠
            const Vec3 e0 = B.joint[s ? HB_EYEL : HB_EYER]; std::vector<u32> lid; for (const char* n : {"lidUp", "lidLow"}) for (u32 q : B.lines.at(std::string(n) + (s ? ".L" : ".R"))) lid.push_back((u32)B.headOf[q]); Vec3 a0, a1; for (u32 h : lid) { a0 += B.mean[B.head[h]] / (f32)lid.size(); a1 += v[h] / (f32)lid.size(); } const char *I = s ? "eye.in.L" : "eye.in.R", *O = s ? "eye.out.L" : "eye.out.R"; std::vector<Vec3> M; for (u32 q : B.head) M.push_back(B.mean[q]); const f32 wide = dist(pt(v, I), pt(v, O)) / dist(pt(M, I), pt(M, O)), R = mclamp(powf(wide, 0.6f), 0.85f, 1.15f); Vec3 e = a1 + (e0 - a0) * R;
            for (int it = 0; it < 30; it++) { f64 A[3][3] = {{3, 0, 0}, {0, 3, 0}, {0, 0, 0.5}}, b[3] = {}; const Vec3 want = a1 + (e0 - a0) * R; for (int k = 0; k < 3; k++) b[k] = A[k][k] * (want[k] - e[k]); for (u32 h : lid) { const Vec3 d = v[h] - e; const f32 l = len(d), res = R * dist(B.mean[B.head[h]], e0) - l; const Vec3 J = d * (-1 / l); for (int r2 = 0; r2 < 3; r2++) { b[r2] += J[r2] * res; for (int c2 = 0; c2 < 3; c2++) A[r2][c2] += J[r2] * J[c2]; } } std::vector<f64> F(9), g(b, b + 3); for (int r2 = 0; r2 < 3; r2++) for (int c2 = 0; c2 < 3; c2++) F[(size_t)(r2 * 3 + c2)] = A[r2][c2]; if (!gauss(F, g, 3)) break; e += Vec3((f32)g[0], (f32)g[1], (f32)g[2]); }
            for (size_t h = 0; h < H; h++) if (mat(h) >= BodyBase::WHITE && (B.mean[B.head[h]].x > 0) == (s == 0)) v[h] = e + (B.mean[B.head[h]] - e0) * R; }
    }
    void score(std::vector<std::pair<std::string, Vec2>>* part, f32* mean, f32* worst) const {      // 細分後的點離臉模多遠。只算看得到、臉模可信的地方
        const HeadFine& F = HeadFine::get(); std::vector<Vec3> full = B.mean; for (size_t h = 0; h < H; h++) full[B.head[h]] = v[h]; std::vector<Vec3> p(F.sd.size()); F.sd.apply(full.data(), p.data()); std::vector<f32> all((size_t)B.nv, 0), w(p.size()), d(p.size(), -1); for (size_t h = 0; h < H; h++) all[B.head[h]] = skinW[h]; F.sd.apply(all.data(), w.data()); parallelFor(p.size(), [&](size_t i) { if (w[i] > 0.2f) d[i] = S.bvh.closest(p[i], 0.03f, nullptr, nullptr); }, 256);
        std::vector<Vec3> m(p.size()); F.sd.apply(B.mean.data(), m.data()); const Vec3 e = (B.joint[HB_EYEL] + B.joint[HB_EYER]) * 0.5f; struct Acc { f64 s = 0, n = 0; std::vector<f32> x; }; std::map<std::string, Acc> A; std::vector<f32> ear((size_t)B.nv, 0), er(p.size()); const auto& em = B.maskOf("ears"); for (size_t h = 0; h < H; h++) ear[B.head[h]] = em[h]; F.sd.apply(ear.data(), er.data());
        for (size_t i = 0; i < p.size(); i++) if (d[i] >= 0) { const Vec3 q = m[i] - e; const f32 a = fabsf(q.x); const char* n = er[i] > 0.4f ? "耳朵" : q.y > 0.022f ? "額頭" : q.y > -0.016f && a > 0.012f && a < 0.055f ? "眼睛" : a < 0.022f && q.y > -0.052f ? "鼻子" : a < 0.034f && q.y > -0.086f && q.y <= -0.052f ? "嘴巴" : q.y <= -0.086f ? "下巴" : "臉頰"; A[n].x.push_back(d[i]); if (er[i] <= 0.4f) A[""].x.push_back(d[i]); }
        for (auto& x : A) { auto& l = x.second.x; std::sort(l.begin(), l.end()); f64 s = 0; for (f32 y : l) s += y; const Vec2 q((f32)(s / l.size()), l[(size_t)((l.size() - 1) * 0.995)]); if (x.first.empty()) { if (mean) *mean = q.x; if (worst) *worst = q.y; } else if (part) part->push_back({x.first, q}); }
    }
};
}  // namespace

bool fitFace(FaceScan& s, const FaceFitOpt& o, FaceFitResult& r, std::string* err) {
    const BodyBase* b = BodyBase::get(err); if (!b) return false; Fitter F(*b, s, o, r); if (o.marks.empty() ? !F.find(err) : !F.useMarks(err)) return false; s.turn(r.x); if (o.marks.empty()) {} F.rough(); F.score(nullptr, &r.rough, nullptr); if (r.rough > 0.004f) { *err = strf("對不起來：平均還差 %.1f 公釐。可能是頭沒有直立、朝向不對，或臉被頭髮擋住", r.rough * 1000); return false; }
    const std::vector<Vec3> ref = F.v; F.refN = F.normals(ref); if (o.shape) F.soft(); F.inside(ref); F.score(&r.part, &r.mean, &r.worst); r.head = F.v; r.face.d.resize(F.H); for (size_t h = 0; h < F.H; h++) r.face.d[h] = F.v[h] - b->mean[b->head[h]]; return true;
}
std::vector<std::pair<std::string, f32>> faceSizes(const std::vector<Vec3>& head, f32 hh) {
    const BodyBase& B = *BodyBase::get(); auto pt = [&](int id) { const auto& q = B.points[(size_t)id]; Vec3 x; for (int k = 0; k < 3; k++) x += head[(size_t)B.headOf[q.v[k]]] * q.w[k]; return x; }; const f32 k = hh / (pt(B.pointId.at("crown")).y - pt(B.pointId.at("chin")).y); std::vector<std::pair<std::string, f32>> r;
    for (auto& m : B.faceSizes) { f32 s = 0; for (auto& p : m.pairs) { const Vec3 d = pt(p.first) - pt(p.second); s += m.axis == 'x' ? fabsf(d.x) : m.axis == 'y' ? d.y : m.axis == 'z' ? d.z : m.axis == 'Z' ? -d.z : len(d); } r.push_back({m.name, s / m.pairs.size() * k}); } return r;
}
std::vector<std::pair<const FaceData*, f32>> nearestFaces(const std::vector<Vec3>& d, int most, f32* left) {
    // 非負、加起來是 1 的最小平方：一次加一張最有幫助的，每次重新分配比例
    const FaceLib* L = FaceLib::get(); std::vector<std::pair<const FaceData*, f32>> r; if (!L || L->face.empty()) return r; const BodyBase& B = *BodyBase::get(); const auto &fade = faceFade(B), &fm = B.maskOf("face"); std::vector<f32> w(d.size()); f64 W = 0; for (size_t h = 0; h < d.size(); h++) { w[h] = B.mat[B.head[h]] == BodyBase::SKIN ? fade[h] * (0.1f + fm[h]) : 0; W += w[h]; }
    const size_t n = L->face.size(); std::vector<f64> G((n + 1) * (n + 1)); auto D = [&](size_t i) -> const std::vector<Vec3>& { return i < n ? L->face[i].d : d; }; parallelFor(n + 1, [&](size_t i) { for (size_t j = 0; j <= i; j++) { f64 s = 0; const auto &a = D(i), &b = D(j); for (size_t h = 0; h < d.size(); h++) s += (f64)w[h] * dot(a[h], b[h]); G[i * (n + 1) + j] = G[j * (n + 1) + i] = s / W; } }, 1); auto g = [&](size_t i, size_t j) { return G[i * (n + 1) + j]; };
    auto solve = [&](const std::vector<size_t>& S, std::vector<f64>& k) { k.assign(S.size(), 1.0 / S.size()); for (int it = 0; it < 4000; it++) { f64 best = 0; size_t a = 0, b = 0; std::vector<f64> q(S.size()); for (size_t i = 0; i < S.size(); i++) { q[i] = -g(S[i], n); for (size_t j = 0; j < S.size(); j++) q[i] += g(S[i], S[j]) * k[j]; } for (size_t i = 0; i < S.size(); i++) for (size_t j = 0; j < S.size(); j++) if (k[j] > 0 && q[j] - q[i] > best) { best = q[j] - q[i]; a = i; b = j; } if (best < 1e-13) break; const f64 c = g(S[a], S[a]) + g(S[b], S[b]) - 2 * g(S[a], S[b]), t = mmin(k[b], best / mmax(c, 1e-18)); k[a] += t; k[b] -= t; } f64 e = g(n, n); for (size_t i = 0; i < S.size(); i++) { e -= 2 * k[i] * g(S[i], n); for (size_t j = 0; j < S.size(); j++) e += k[i] * k[j] * g(S[i], S[j]); } return e; };
    std::vector<size_t> S; std::vector<f64> k; f64 e = 1e9; while ((int)S.size() < most) { size_t at = n; f64 be = e * 0.97; std::vector<f64> bk; for (size_t i = 0; i < n; i++) { if (std::find(S.begin(), S.end(), i) != S.end()) continue; auto T = S; T.push_back(i); std::vector<f64> q; const f64 x = solve(T, q); if (x < be) { be = x; at = i; bk = q; } } if (at == n) break; S.push_back(at); k = bk; e = be; }
    for (size_t i = 0; i < S.size(); i++) if (k[i] > 0.02) r.push_back({&L->face[S[i]], (f32)k[i]}); std::sort(r.begin(), r.end(), [](auto& a, auto& b) { return a.second > b.second; }); if (left) *left = (f32)sqrt(mmax(0.0, e)); return r;
}
}  // namespace i2m
