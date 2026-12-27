#include "people.h"
#include "../live/source.h"
#include "page.h"

namespace i2m {
namespace {
u32 oct16(Vec3 n) { const Vec2 e = octEnc(n); auto q = [](f32 x) { return (u32)(u16)(i16)(mclamp(x, -1.0f, 1.0f) * 32767 + (x < 0 ? -0.5f : 0.5f)); }; return q(e.x) | q(e.y) << 16; }
int rowsOf(int n, int w) { return mmax(1, (n + w - 1) / w); }
const int PW = 2048;
}  // namespace

bool People::take(u32 kind, const void* p, size_t n) {
    if (kind == 0) { C = LiveCast(); return timed = unpackCastTime(p, n, C); } if (kind == 1) { CastPart q; if (!unpackCastPart(p, n, q)) return false; C.parts.push_back(std::move(q)); return true; } CastHair h; if (!unpackCastHair(p, n, h)) return false; C.hairs.push_back(std::move(h)); return true;
}
void People::build(const std::vector<f32>& mats, u32 castMat) {               // 全部收齊：排成顯示卡要的樣子
    const u32 G = C.glows, G4 = (G + 3) / 4 * 4; u32 gr = 0; std::vector<f64> gb, gh;      // 身上的光：一列一個點，先是全部頂點的正面，再來布的背面、引導髮
    auto glow = [&](const std::vector<i16>& k, size_t from, size_t n) { for (size_t v = 0; v < n; v++) for (u32 e = 0; e < G4; e++) Gw_.push_back(e < G && (from + v + 1) * G <= k.size() ? k[(from + v) * G + e] : 0); gr += (u32)n; };
    if (G) { for (auto& p : C.parts) glow(p.glow, 0, p.mesh.p.size()); for (auto& p : C.parts) { gb.push_back(gr); if (p.cloth) glow(p.glow, p.mesh.p.size(), p.mesh.p.size()); } for (auto& h : C.hairs) { gh.push_back(gr); glow(h.glow, 0, h.rest.size()); } } else { gb.assign(C.parts.size(), 0); gh.assign(C.hairs.size(), 0); } gk_ = (int)G4; gr_ = (int)gr;
    Bx_.assign(C.bones.size(), Bound()); u32 mv = 0;
    for (size_t i = 0; i < C.parts.size(); i++) {
        const CastPart& p = C.parts[i]; const Mesh& M = p.mesh; const u32 v0 = (u32)Vb_.size(); for (size_t v = 0; v < M.p.size(); v++) { CastVtx q{}; q.p = M.p[v]; const u32 o = oct16(M.n[v]); memcpy(q.n, &o, 4); q.c = M.c[v]; q.aux = M.aux[v]; q.uv = M.uv.empty() ? Vec2() : M.uv[v]; const Skin4& k = M.skin[v]; for (int e = 0; e < 4; e++) { q.j[e] = k.j[e]; q.w[e] = (u8)(k.w[e] * (f32)CAST_WEIGHTS + 0.5f); if (!p.cloth && k.w[e] > 0.2f) { Bound& b = Bx_[k.j[e]]; b.lo = vmin(b.lo, q.p); b.hi = vmax(b.hi, q.p); } } Vb_.push_back(q); }
        Part P{v0, p.moving, mv, p.mat + castMat, p.cloth, p.actor, gb[i], {}}; mv += p.moving; std::vector<u32> by[32]; bool shut[32] = {};      // 三角形照材質分堆：同一種的一起畫
        for (size_t t = 0; t + 2 < M.idx.size(); t += 3) { const u32 m = P.mat + (Vb_[v0 + M.idx[t]].aux & 255), k = castGroup((u32)mats[m * 24 + 20], &mats[m * 24]); for (size_t e = 0; e < 3; e++) by[k].push_back(v0 + M.idx[t + e]); if (!p.cloth && ((i32)mats[m * 24 + 21] & 1)) shut[k] = true; }
        for (u32 k = 0; k < 32; k++) if (!by[k].empty()) { P.runs.push_back({k, (u32)Ib_.size(), (u32)by[k].size(), shut[k]}); Ib_.insert(Ib_.end(), by[k].begin(), by[k].end()); } parts.push_back(std::move(P));
    }
    for (auto& h : C.hairs) if (!h.seed.empty()) {                            // 每個頂點離髮根多近（pad[0]：1.5 公分內是滿的，4 公分外是 0）：先在一公分的格子上算好距離
        Box3 b; for (auto& s : h.seed) b.add(s); const f32 g = 0.01f; const Vec3 o = b.lo - Vec3(0.05f); i32 n[3]; for (int e = 0; e < 3; e++) n[e] = mmin(64, (i32)((b.hi[e] + 0.05f - o[e]) / g) + 2); auto at = [&](i32 x, i32 y, i32 z) { return ((size_t)z * (size_t)n[1] + (size_t)y) * (size_t)n[0] + (size_t)x; }; auto put = [&](Vec3 p, i32* c) { for (int e = 0; e < 3; e++) c[e] = mclamp((i32)((p[e] - o[e]) / g + 0.5f), 0, n[e] - 1); };
        std::vector<u8> has((size_t)n[0] * (size_t)n[1] * (size_t)n[2], 0); std::vector<f32> D(has.size(), 0.05f); for (auto& s : h.seed) { i32 c[3]; put(s, c); has[at(c[0], c[1], c[2])] = 1; }
        for (i32 z = 0; z < n[2]; z++) for (i32 y = 0; y < n[1]; y++) for (i32 x = 0; x < n[0]; x++) if (has[at(x, y, z)]) for (i32 k = mmax(0, z - 4); k <= mmin(n[2] - 1, z + 4); k++) for (i32 j = mmax(0, y - 4); j <= mmin(n[1] - 1, y + 4); j++) for (i32 i = mmax(0, x - 4); i <= mmin(n[0] - 1, x + 4); i++) { f32& d = D[at(i, j, k)]; d = mmin(d, sqrtf((f32)((i - x) * (i - x) + (j - y) * (j - y) + (k - z) * (k - z))) * g); }
        for (size_t a = 0; a < C.parts.size(); a++) { const CastPart& p = C.parts[a]; if (p.actor != h.actor || p.cloth) continue; CastVtx* q = &Vb_[parts[a].first]; for (size_t v = 0; v < p.mesh.p.size(); v++) { const Vec3 u = (q[v].p - o) / g; if (u.x < 0 || u.y < 0 || u.z < 0 || u.x >= (f32)(n[0] - 1) || u.y >= (f32)(n[1] - 1) || u.z >= (f32)(n[2] - 1)) continue; const i32 x = (i32)u.x, y = (i32)u.y, z = (i32)u.z; f32 d = 0; for (int e = 0; e < 8; e++) d += D[at(x + (e & 1), y + (e >> 1 & 1), z + (e >> 2))] * (e & 1 ? u.x - (f32)x : 1 - u.x + (f32)x) * (e & 2 ? u.y - (f32)y : 1 - u.y + (f32)y) * (e & 4 ? u.z - (f32)z : 1 - u.z + (f32)z); q[v].pad[0] = (u8)mmax((f32)q[v].pad[0], 255 * (1 - msmooth(0.015f, 0.04f, d)) + 0.5f); } }
    }
    f64 gd = 0; for (size_t i = 0; i < C.hairs.size(); i++) { const CastHair& h = C.hairs[i]; Hair q{}; q.mat = h.mat + castMat; q.mat2 = h.mat2 + castMat; q.pts = (int)h.pts; q.segs = (int)h.segs; q.bone = (int)h.bone; q.clump = h.clump; q.wave = h.waveLen; q.width = q.w = h.width; q.taper = h.taper; q.guide = gd; q.root = (f64)Rt_.size(); q.count = h.count; q.actor = h.actor; q.lit = gh[i]; for (size_t k = 0; k < h.n.size(); k++) Rt_.push_back(Vec4(h.n[k], h.len[k])); gd += (f64)h.rest.size(); hairs.push_back(q); }
}
bool People::step(const std::vector<f32>& mats, u32 castMat, int hairMax) {
    const u32 s = at_++; if (s == 0) { build(mats, castMat); return true; }
    if (s == 1) {
        va_ = gl_createVertexArray(); bindArray(va_); bindBuffer(GL_ARRAY_BUFFER, gl_createBuffer()); gl_bufferData(GL_ARRAY_BUFFER, Vb_.data(), (unsigned)(Vb_.size() * sizeof(CastVtx)), GL_STATIC_DRAW); gl_bindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl_createBuffer()); gl_bufferData(GL_ELEMENT_ARRAY_BUFFER, Ib_.data(), (unsigned)(Ib_.size() * 4), GL_STATIC_DRAW);
        struct A { int l, n; u32 t; int norm, at, whole; }; for (const A& a : {A{0, 3, GL_FLOAT, 0, 0, 0}, A{1, 2, GL_SHORT, 1, 12, 0}, A{2, 4, GL_UNSIGNED_BYTE, 1, 16, 0}, A{3, 4, GL_UNSIGNED_BYTE, 0, 20, 1}, A{4, 2, GL_FLOAT, 0, 24, 0}, A{5, 4, GL_UNSIGNED_SHORT, 0, 32, 1}, A{6, 4, GL_UNSIGNED_BYTE, 0, 40, 0}, A{7, 1, GL_UNSIGNED_BYTE, 1, 44, 0}}) { gl_enableVertexAttribArray(a.l); if (a.whole) gl_vertexAttribIPointer(a.l, a.n, a.t, 48, (unsigned)a.at); else gl_vertexAttribPointer(a.l, a.n, a.t, a.norm, 48, (unsigned)a.at); } bindArray(0); std::vector<CastVtx>().swap(Vb_); std::vector<u32>().swap(Ib_);
        const int nm = parts.empty() ? 0 : (int)(parts.back().move + parts.back().moving); int ng = 0; for (auto& h : C.hairs) ng += (int)h.rest.size(); for (int k = 0; k < 2; k++) { bone_[k] = tex(768, rowsOf((int)C.bones.size(), 256), F_RGBA32F); move_[k] = tex(1024, rowsOf(nm, 1024), F_RGBA32UI); } guide_ = tex(PW, rowsOf(ng, PW), F_RGBA32F); root_ = list(Rt_.data(), Rt_.size(), F_RGBA32F, 1024);
        glow_ = list(Gw_.data(), Gw_.size() / 4, F_RGBA16I); lit_ = tex(PW, rowsOf(gr_, PW), F_RGBA16F); litF_ = fbo({&lit_}); std::vector<i16>().swap(Gw_); return !hairs.empty();      // 身上的光：係數不變，每一刻只換十幾個顏色，乘出來的結果存在 lit_（一點一格）
    }
    const size_t i = s - 2; if (i < hairs.size()) { Hair& h = hairs[i]; h.max = (int)mmin(h.count, (f64)hairMax); std::vector<CastStrand> v; C.hairs[i].roll((u32)h.max, v); v.resize((size_t)h.max); h.per = PW / (h.segs + 1); h.at = (int)sn_; h.row = i ? hairs[i - 1].row + rowsOf(hairs[i - 1].max, hairs[i - 1].per) : 0; sn_ += (u32)h.max; roll_.push_back(std::move(v)); return true; }      // 髮絲先全部擲好（次序是亂的），每一格依遠近只用前面一部分
    strand_ = tex(PW, rowsOf((int)sn_, 512), F_RGBA32UI); { std::vector<CastStrand> a; a.reserve(sn_); for (auto& v : roll_) a.insert(a.end(), v.begin(), v.end()); rows(strand_, a.data(), a.size() * 4); } roll_.clear(); const Hair& l = hairs.back(); for (int k = 0; k < 2; k++) { pts_[k] = tex(PW, l.row + rowsOf(l.max, l.per), F_RGBA32F); ptsF_[k] = fbo({&pts_[k]}); } return false;
}

bool People::pose(f64 t, bool jump) {
    const bool same = t == t_; if (same && !jump) { if (still_) return false; still_ = true; prev_ = cur_; return false; } still_ = same;
    if (!same) {
        t_ = t; cur_ ^= 1; C.eval((f32)t, now); const size_t B = now.bone.size(), R = (B + 255) / 256 * 256; Bn_.resize(R * 3); memcpy((void*)Bn_.data(), now.bone.data(), B * sizeof(Mat34)); Mv_.resize(now.p.size() * 4); for (size_t v = 0; v < now.p.size(); v++) { memcpy(&Mv_[v * 4], &now.p[v], 12); Mv_[v * 4 + 3] = oct16(now.n[v]); } Gd_.resize(now.guide.size()); for (size_t v = 0; v < Gd_.size(); v++) Gd_[v] = Vec4(now.guide[v], 0);
        rows(bone_[cur_], Bn_.data(), Bn_.size()); if (!Mv_.empty()) rows(move_[cur_], Mv_.data(), now.p.size()); if (!Gd_.empty()) rows(guide_, Gd_.data(), Gd_.size());
    }
    prev_ = jump || prev_ < 0 ? cur_ : cur_ ^ 1; heads.clear(); for (auto& a : C.actors) heads.push_back(D3(now.bone[(size_t)a.bone].pt(a.at))); return true;
}
bool People::lod(D3 eye, f64 ppm, f64 hairPx, int hairMin) {
    bool ch = false; for (auto& h : hairs) { const f64 d = fmax(0.3, len(heads[(size_t)h.actor] - eye) - 0.3), px = h.width * ppm / d; f64 n = round0(fmin(h.max, fmax(hairMin, h.count * fmin(1, px / hairPx))) / 64) * 64; if (n == 0) n = h.max; if (fabs(n - h.n) > h.n * 0.06 || !h.n) { h.n = (int)fmin(n, h.max); ch = true; } h.w = h.width * h.count / h.n; } return ch;
}
bool People::turn(int k) { bool ch = false; all_ = k > 0; for (auto& h : hairs) { const int a = h.n < h.max ? (int)((i64)k * h.n % h.max) : 0; if (a != h.from) { h.from = a; ch = true; } } return ch; }      // 疊起來就等於擲好的全部都畫了（少少幾根加寬的，看起來像稻草）
void People::light(Prog* p) {
    if (litAt_ == t_) return; litAt_ = t_; to(litF_); state(ST_COLOR); bind(tGlow, glow_); p->use().set(uGN, gk_, gr_, CAST_GLOW, 0);
    if (gk_) { std::vector<f32> v(C.glows * 3 + 1); C.light((f32)t_, v.data()); Gl_.assign((size_t)gk_, Vec4()); for (u32 k = 0; k < C.glows; k++) Gl_[k] = Vec4(v[k * 3], v[k * 3 + 1], v[k * 3 + 2], 0); if (p->loc[uGlow]) gl_uniform4fv(p->loc[uGlow], &Gl_[0].x, gk_ * 4); } full();
}
void People::hair(Prog* p, const Hair& h) { p->set(uH0, h.pts, h.segs, h.per, h.row).set(uH1, h.guide, h.root, h.at, h.bone).set(uH2, h.clump, h.wave, h.from, h.max); }
void People::points(Prog* p) {
    if (hairs.empty() || (all_ && allAt_ == t_)) return; allAt_ = all_ ? t_ : -1e30; to(ptsF_[cur_]); state(ST_COLOR); bind(tStrand, strand_); bind(tGuide, guide_); bind(tRoot, root_); bind(tBone, bone_[cur_]); p->use(); for (auto& h : hairs) { hair(p, h); viewAt(0, h.row, h.per * (h.segs + 1), rowsOf(all_ ? h.max : h.n, h.per)); full(); }
}
void People::begin() { bindArray(va_); bind(tBone, bone_[cur_]); bind(tMove, move_[cur_]); bind(tBone0, bone_[prev_]); bind(tMove0, move_[prev_]); bind(tLit, lit_); }
void People::run(const Part& p, const Run& r, Prog* q) { const Xf& w = now.root[(size_t)p.actor]; q->use().set(uPart, p.first, p.moving, p.move, p.cloth).set(uMat, p.mat).set(uBack, p.back, w.p.x, w.p.z); gl_drawElements(GL_TRIANGLES, (int)r.n, GL_UNSIGNED_INT, r.at * 4); gCalls++; }
void People::strands(Prog* p, int most, f64 minW) {
    static u32 none = gl_createVertexArray(); bindArray(none); bind(tPts, pts_[cur_]); bind(tPts0, pts_[prev_]); bind(tStrand, strand_); bind(tLit, lit_); p->use(); for (auto& h : hairs) { const int n = mmin(h.n, most); hair(p, h); p->set(uH3, fmax(minW, h.w * h.n / n), h.taper, h.mat, h.mat2).set(uLitAt, h.lit); gl_drawArraysInstanced(GL_TRIANGLE_STRIP, 0, (h.segs + 1) * 2, n); gCalls++; }
}
void People::box(const D3 ax[3], f64 o[6]) const {
    const Vec3 A[3] = {ax[0].v3(), ax[1].v3(), ax[2].v3()}; f32 B[6]; for (int k = 0; k < 3; k++) B[k * 2] = 1e9f, B[k * 2 + 1] = -1e9f; auto put = [&](Vec3 p, const f32* r) { for (int k = 0; k < 3; k++) { const f32 d = dot(A[k], p); B[k * 2] = mmin(B[k * 2], d - r[k]); B[k * 2 + 1] = mmax(B[k * 2 + 1], d + r[k]); } };
    for (size_t b = 0; b < Bx_.size(); b++) { if (Bx_[b].lo.x > Bx_[b].hi.x) continue; const Mat34& M = now.bone[b]; const Vec3 c = (Bx_[b].lo + Bx_[b].hi) * 0.5f, h = (Bx_[b].hi - Bx_[b].lo) * 0.5f; f32 r[3]; for (int k = 0; k < 3; k++) r[k] = fabsf(dot(A[k], M.col(0))) * h.x + fabsf(dot(A[k], M.col(1))) * h.y + fabsf(dot(A[k], M.col(2))) * h.z; put(M.pt(c), r); }
    const f32 z[3] = {0.02f, 0.02f, 0.02f}; size_t at = 0; for (auto& p : C.parts) { if (p.cloth) for (u32 v = 0; v < p.moving; v++) put(now.p[at + v], z); at += p.moving; } for (auto& g : now.guide) put(g, z); for (int k = 0; k < 6; k++) o[k] = B[k];
}

}  // namespace i2m
