#include "people.h"
#include "../live/source.h"
#include "page.h"
#include <algorithm>

namespace i2m {
namespace {
u32 oct16(Vec3 n) { const Vec2 e = octEnc(n); auto q = [](f32 x) { return (u32)(u16)(i16)(mclamp(x, -1.0f, 1.0f) * 32767 + (x < 0 ? -0.5f : 0.5f)); }; return q(e.x) | q(e.y) << 16; }
int rowsOf(int n, int w) { return mmax(1, (n + w - 1) / w); }
const int PW = 2048;
}  // namespace

bool People::take(u32 kind, const void* p, size_t n) {
    if (kind == 0) return timed = C.takeTime(p, n); if (kind == 1) { CastPart q; if (!unpackCastPart(p, n, q)) return false; C.parts.push_back(std::move(q)); return true; } CastHair h; if (!unpackCastHair(p, n, h)) return false; C.hairs.push_back(std::move(h)); return true;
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
    face(mats); f64 gd = 0; for (size_t i = 0; i < C.hairs.size(); i++) { const CastHair& h = C.hairs[i]; Hair q{}; q.mat = h.mat + castMat; q.mat2 = h.mat2 + castMat; q.pts = (int)h.pts; q.segs = (int)h.segs; q.bone = (int)h.bone; q.clump = h.clump; q.wave = h.waveLen; q.width = q.w = h.shown(); q.taper = h.taper; q.guide = gd; q.root = (f64)Rt_.size(); q.count = h.count; q.actor = h.actor; q.lit = gh[i]; for (size_t k = 0; k < h.n.size(); k++) Rt_.push_back(Vec4(h.n[k], h.len[k])); gd += (f64)h.rest.size(); for (f32 l : h.len) q.seg += l; q.seg /= fmax(1, (f64)h.len.size()) * q.segs; hairs.push_back(q); }
}
// 臉上兩個光照不進去、打包時的點又太少的地方：嘴裡（嘴唇正中間的上下兩點，之後每一格看張開多少）、鼻孔（塗成深色的那幾點，記在顏色的第四格：光剩幾成）
void People::face(const std::vector<f32>& mats) {
    lips_.assign(C.actors.size(), Lips()); auto L = [](u32 c) { return luma(Vec3(srgbToLin((c & 255) / 255.0f), srgbToLin((c >> 8 & 255) / 255.0f), srgbToLin((c >> 16 & 255) / 255.0f))); };
    for (size_t i = 0; i < parts.size(); i++) {
        const Part& P = parts[i]; if (P.cloth || (size_t)P.actor >= lips_.size()) continue; const Mesh& M = C.parts[i].mesh; std::vector<u8> skin(M.p.size()); for (size_t v = 0; v < skin.size(); v++) { const f32* m = &mats[(P.mat + (M.aux[v] & 255)) * 24]; skin[v] = castGroup((u32)m[20], m) == 6; }
        const CastFace F = faceOf(M, skin, C.actors[(size_t)P.actor].at); if (F.bone >= 0) { Lips& l = lips_[(size_t)P.actor]; l.bone = F.bone; l.eye = F.eye; if (F.up >= 0) { l.part = (int)i; l.up = (u32)F.up; l.low = (u32)F.low; l.shut = F.shut; } }
        std::vector<u32> nose; std::vector<f32> tone; for (u32 v = 0; v < (u32)M.p.size(); v++) if (skin[v]) { CastVtx& q = Vb_[P.first + v]; q.c |= 0xff000000u; const Vec3 d = q.p - F.eye; if (F.bone < 0 || fabsf(d.x) > 0.05f || d.y > 0 || d.y < -0.12f || d.z > 0.03f) continue; tone.push_back(L(q.c)); if (fabsf(d.x) < 0.022f && d.y > -0.065f && d.y < -0.02f) nose.push_back(P.first + v); }
        if (tone.size() > 20) { std::nth_element(tone.begin(), tone.begin() + (long)tone.size() / 2, tone.end()); const f32 mid = tone[tone.size() / 2]; for (u32 v : nose) { const f32 k = msmooth(0.3f, 0.85f, L(Vb_[v].c) / mmax(1e-4f, mid)); Vb_[v].c = (Vb_[v].c & 0xffffffu) | (u32)(255 * mlerp(0.08f, 1.0f, k) + 0.5f) << 24; } }
    }
}
bool People::step(const std::vector<f32>& mats, u32 castMat, int hairMax) {
    const u32 s = at_++; if (s == 0) { if (!C.linked(mats, castMat)) fail("人物的資料對不起來"); build(mats, castMat); return true; }
    if (s == 1) {
        va_ = gl_createVertexArray(); bindArray(va_); bindBuffer(GL_ARRAY_BUFFER, gl_createBuffer()); gl_bufferData(GL_ARRAY_BUFFER, Vb_.data(), (unsigned)(Vb_.size() * sizeof(CastVtx)), GL_STATIC_DRAW); lead(Ib_.data(), Ib_.size()); gl_bindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl_createBuffer()); gl_bufferData(GL_ELEMENT_ARRAY_BUFFER, Ib_.data(), (unsigned)(Ib_.size() * 4), GL_STATIC_DRAW);
        struct A { int l, n; u32 t; int norm, at, whole; }; for (const A& a : {A{0, 3, GL_FLOAT, 0, 0, 0}, A{1, 2, GL_SHORT, 1, 12, 0}, A{2, 4, GL_UNSIGNED_BYTE, 1, 16, 0}, A{3, 4, GL_UNSIGNED_BYTE, 0, 20, 1}, A{4, 2, GL_FLOAT, 0, 24, 0}, A{5, 4, GL_UNSIGNED_SHORT, 0, 32, 1}, A{6, 4, GL_UNSIGNED_BYTE, 0, 40, 0}}) { const int all = (int)sizeof(CastVtx); gl_enableVertexAttribArray(a.l); if (a.whole) gl_vertexAttribIPointer(a.l, a.n, a.t, all, (unsigned)a.at); else gl_vertexAttribPointer(a.l, a.n, a.t, a.norm, all, (unsigned)a.at); } bindArray(0); std::vector<CastVtx>().swap(Vb_); std::vector<u32>().swap(Ib_);
        const int nm = parts.empty() ? 0 : (int)(parts.back().move + parts.back().moving); int ng = 0; for (auto& h : C.hairs) ng += (int)h.rest.size(); for (int k = 0; k < 3; k++) { bone_[k] = tex(768, rowsOf((int)C.bones.size(), 256), F_RGBA32F); move_[k] = tex(1024, rowsOf(nm, 1024), F_RGBA32UI); guide_[k] = tex(PW, rowsOf(ng, PW), F_RGBA32F); } root_ = list(Rt_.data(), Rt_.size(), F_RGBA32F, 1024);
        glow_ = list(Gw_.data(), Gw_.size() / 4, F_RGBA16I); lit_ = tex(PW, rowsOf(gr_, PW), F_RGBA16F); litF_ = fbo({&lit_}); std::vector<i16>().swap(Gw_); return !hairs.empty();      // 身上的光：係數不變，每一刻只換十幾個顏色，乘出來的結果存在 lit_（一點一格）
    }
    const size_t i = s - 2; if (i < hairs.size()) { Hair& h = hairs[i]; h.max = (int)mmin(h.count, (f64)hairMax); std::vector<CastStrand> v; C.hairs[i].roll((u32)h.max, v); v.resize((size_t)h.max); h.all = h.max; h.wide = h.width * h.count / h.all; lock_.push_back(hairLocks(C.hairs[i], v)); roll_.push_back(std::move(v)); return true; }      // 髮絲先全部擲好（次序是亂的），每一格依遠近只用前面一部分
    lay(); return false;
}
void People::lay() {                                                          // 髮絲搬上去，每一點的位置留一張貼圖來放
    drop(strand_); for (int k = 0; k < 3; k++) { drop(ptsF_[k]); drop(pts_[k]); } sn_ = 0; int row = 0; std::vector<CastStrand> a; for (size_t i = 0; i < hairs.size(); i++) { Hair& h = hairs[i]; h.max = (int)roll_[i].size(); h.per = PW / (h.segs + 1); h.at = (int)sn_; h.row = row; row += rowsOf(h.max, h.per); sn_ += (u32)h.max; h.n = 0; h.locks.clear(); for (HairLock& q : lock_[i]) { Lock l; l.at = (int)q.at; l.max = (int)q.n; l.more = q.more; l.g = q.g; h.locks.push_back(std::move(l)); } a.insert(a.end(), roll_[i].begin(), roll_[i].end()); }
    strand_ = tex(PW, rowsOf((int)sn_, 512), F_RGBA32UI); rows(strand_, a.data(), a.size() * 4); for (int k = 0; k < 3; k++) { pts_[k] = tex(PW, row, F_RGBA32F); ptsF_[k] = fbo({&pts_[k]}); } allAt_ = -1e30;
}
void People::keep(const std::vector<u32>& hit) {
    for (size_t i = 0; i < hairs.size(); i++) if ((size_t)hairs[i].at + roll_[i].size() <= hit.size()) hairKeep(&hit[(size_t)hairs[i].at], 0.9f, lock_[i], roll_[i]);
    lay(); roll_.clear(); lock_.clear(); t_ = -1e30;
}

bool People::pose(f64 t, bool jump) {
    const bool same = t == t_; if (same && !jump) { if (still_) return false; still_ = true; prev_ = cur_; return false; } still_ = same;
    if (!same) {
        t_ = t; cur_ = (cur_ + 1) % 3; C.eval((f32)t, now); const size_t B = now.bone.size(), R = (B + 255) / 256 * 256; Bn_.resize(R * 3); memcpy((void*)Bn_.data(), now.bone.data(), B * sizeof(Mat34)); Mv_.resize(now.p.size() * 4); for (size_t v = 0; v < now.p.size(); v++) { memcpy(&Mv_[v * 4], &now.p[v], 12); Mv_[v * 4 + 3] = oct16(now.n[v]); } Gd_.resize(now.guide.size()); for (size_t v = 0; v < Gd_.size(); v++) Gd_[v] = Vec4(now.guide[v], 0);
        rows(bone_[cur_], Bn_.data(), Bn_.size()); if (!Mv_.empty()) rows(move_[cur_], Mv_.data(), now.p.size()); if (!Gd_.empty()) rows(guide_[cur_], Gd_.data(), Gd_.size());
    }
    prev_ = jump || prev_ < 0 ? cur_ : (cur_ + 2) % 3; heads.clear(); mids_.clear(); necks_.clear(); for (size_t i = 0; i < C.actors.size(); i++) { const CastActor& a = C.actors[i]; const bool f = i < lips_.size() && lips_[i].bone >= 0; const Mat34& b = now.bone[(size_t)(f ? lips_[i].bone : a.bone)]; heads.push_back(D3(now.bone[(size_t)a.bone].pt(a.at))); necks_.push_back(D3(b.dir(Vec3(0, -0.2f, 0.01f)))); mids_.push_back(D3(b.pt((f ? lips_[i].eye : a.at) + Vec3(0, 0.01f, 0.035f)))); }      // 靜止的時候臉朝 -z，eye 在兩眼中間往前四公分
    for (Lips& l : lips_) if (l.part >= 0) { const Part& P = parts[(size_t)l.part]; const Mesh& M = C.parts[(size_t)l.part].mesh; auto at = [&](u32 v) { const Vec3 p = v < P.moving ? now.p[P.move + v] : M.p[v]; Vec3 o; for (int e = 0; e < 4; e++) if (M.skin[v].w[e] > 0) o += now.bone[M.skin[v].j[e]].pt(p) * M.skin[v].w[e]; return o; }; const Vec3 a = at(l.up), b = at(l.low); l.at = D3((a + b) * 0.5f); l.open = msmooth(0.0005f, 0.004f, len(a - b) - l.shut); }
    for (auto& h : hairs) { const Vec3* g = &now.guide[(size_t)h.guide]; for (Lock& l : h.locks) { Box3 b; for (u32 i : l.g) for (int k = 0; k < h.pts; k++) b.add(g[i * (u32)h.pts + (u32)k]); const Vec3 m = b.center(); f32 r = 0; for (u32 i : l.g) for (int k = 0; k < h.pts; k++) r = mmax(r, len2(g[i * (u32)h.pts + (u32)k] - m)); l.c = D3(m); l.r = sqrtf(r) + l.more; } } return true;
}
bool People::turn(int k) { bool ch = false; all_ = k > 0; for (auto& h : hairs) for (Lock& l : h.locks) { const int a = l.n < l.max ? (int)((i64)k * l.n % l.max) : 0; if (a != l.from) { l.from = a; ch = true; } } return ch; }      // 疊起來就等於擲好的全部都畫了（少少幾根加寬的，看起來像稻草）
void People::light(Prog* p) {
    if (litAt_ == t_) return; litAt_ = t_; over(litF_); bind(tGlow, glow_); p->use().set(uGN, gk_, gr_, CAST_GLOW, 0);
    if (gk_) { std::vector<f32> v(C.glows * 3 + 1); C.light((f32)t_, v.data()); Gl_.assign((size_t)gk_, Vec4()); for (u32 k = 0; k < C.glows; k++) Gl_[k] = Vec4(v[k * 3], v[k * 3 + 1], v[k * 3 + 2], 0); if (p->loc[uGlow]) gl_uniform4fv(p->loc[uGlow], &Gl_[0].x, gk_ * 4); } full();
}
void People::hair(Prog* p, const Hair& h) { p->set(uH0, h.pts, h.segs, h.per, h.row).set(uH1, h.guide, h.root, h.at, h.bone); }
void People::points(Prog* p, int most) {
    if (hairs.empty() || (all_ && allAt_ == t_)) return; allAt_ = all_ ? t_ : -1e30; to(ptsF_[cur_]); state(ST_COLOR); bind(tStrand, strand_); bind(tGuide, guide_[cur_]); bind(tRoot, root_); bind(tBone, bone_[cur_]); p->use(); for (auto& h : hairs) {
        hair(p, h); p->set(uH2, h.clump, h.wave, 0, 0); const int few = mmin(h.n, (int)(most * h.max / h.all)); int a = -1, b = -1; auto go = [&] { if (a >= 0) { viewAt(0, h.row + a, h.per * (h.segs + 1), b - a); full(); } a = -1; };
        for (const Lock& l : h.locks) { const int n = all_ ? l.max : l.seen ? l.n : part(h, l, few), x = l.at / h.per, y = (l.at + n - 1) / h.per + 1; if (a >= 0 && x <= b) b = mmax(b, y); else { go(); a = x; b = y; } } go();      // 連在一起的幾束一次算
    }
}
void People::begin() { bindArray(va_); bind(tBone, bone_[cur_]); bind(tMove, move_[cur_]); bind(tBone0, bone_[prev_]); bind(tMove0, move_[prev_]); bind(tLit, lit_); }
void People::run(const Part& p, const Run& r, Prog* q) { const Xf& w = now.root[(size_t)p.actor]; q->use().set(uPart, p.first, p.moving, p.move, p.cloth).set(uMat, p.mat).set(uBack, p.back, w.p.x, w.p.z); if (r.kind == 6) { const D3 &h = mids_[(size_t)p.actor], &n = necks_[(size_t)p.actor]; q->set(uHead, h.x, h.y, h.z).set(uNeck, n.x, n.y, n.z); } if (r.kind == 0 || r.kind == 6) { const Lips& l = lips_[(size_t)p.actor]; q->set(uMouth, l.at.x, l.at.y, l.at.z, &p - parts.data() == l.part ? l.open : 2); }      // 嘴裡沒有光，只管長著嘴的那一塊：眼鏡的下緣離嘴巴也不到六公分，一起算的話會黑一段
    gl_drawElements(GL_TRIANGLES, (int)r.n, GL_UNSIGNED_INT, r.at * 4); gCalls++; }
void People::ribbon(Prog* p, const Hair& h, const Lock& l, int n, int step) { p->set(uH2, step, l.at, l.from, l.max); gl_drawArraysInstanced(GL_TRIANGLE_STRIP, 0, ((h.segs + step - 1) / step + 1) * 2, n); gCalls++; }
static void bare() { static u32 none = gl_createVertexArray(); bindArray(none); }      // 沒有頂點資料：每一點都從貼圖拿
void People::strands(Prog* p) {
    bare(); bind(tStrand, strand_); bind(tLit, lit_); bind(tPts, pts_[cur_]); p->use(); for (auto& h : hairs) { bool on = gone >> (h.actor & 63) & 1; if (on) continue; for (const Lock& l : h.locks) if (l.seen) { if (!on) { hair(p, h); p->set(uH3, h.w, h.taper, h.mat, h.mat2).set(uLitAt, h.lit); on = true; } bind(tPts0, pts_[l.was ? prev_ : cur_]); ribbon(p, h, l, l.n, h.step); } }      // 剛看得到的：上一格沒有算，當作沒動
}
void People::shade(Prog* p, int most, f64 minW, f64 wide) {
    bare(); bind(tPts, pts_[cur_]); bind(tStrand, strand_); p->use(); for (auto& h : hairs) { if (gone >> (h.actor & 63) & 1) continue; const int n = mmin(h.n, (int)ceil(most * h.max / h.all)); hair(p, h); p->set(uH3, fmax(minW, h.w * h.n / n), h.taper, wide, 0); for (const Lock& l : h.locks) ribbon(p, h, l, part(h, l, n), stepOf(h, 0.04)); }
}
void People::body(Prog* p, int actor) { begin(); for (auto& q : parts) if (!q.cloth && q.actor == actor) for (auto& r : q.runs) run(q, r, p); }
void People::every(Prog* p, const Hair& h) { bare(); bind(tPts, pts_[cur_]); bind(tStrand, strand_); hair(&p->use(), h); p->set(uH3, h.wide, h.taper, h.mat, h.mat2); Lock l; l.at = 0; l.max = h.max; ribbon(p, h, l, h.max, 1); }
void People::span(size_t i, D3 X, D3 Y, f64 o[4]) const { const Vec3 *g = &now.guide[(size_t)hairs[i].guide], x = X.v3(), y = Y.v3(); f32 a = 1e9f, b = -1e9f, c = 1e9f, d = -1e9f; for (size_t k = 0; k < C.hairs[i].rest.size(); k++) { const f32 u = dot(x, g[k]), v = dot(y, g[k]); a = mmin(a, u); b = mmax(b, u); c = mmin(c, v); d = mmax(d, v); } o[0] = a; o[1] = b; o[2] = c; o[3] = d; }
void People::box(const D3 ax[3], f64 o[6]) const {
    const Vec3 A[3] = {ax[0].v3(), ax[1].v3(), ax[2].v3()}; f32 B[6]; for (int k = 0; k < 3; k++) B[k * 2] = 1e9f, B[k * 2 + 1] = -1e9f; auto put = [&](Vec3 p, const f32* r) { for (int k = 0; k < 3; k++) { const f32 d = dot(A[k], p); B[k * 2] = mmin(B[k * 2], d - r[k]); B[k * 2 + 1] = mmax(B[k * 2 + 1], d + r[k]); } };
    for (size_t b = 0; b < Bx_.size(); b++) { if (Bx_[b].lo.x > Bx_[b].hi.x) continue; const Mat34& M = now.bone[b]; const Vec3 c = (Bx_[b].lo + Bx_[b].hi) * 0.5f, h = (Bx_[b].hi - Bx_[b].lo) * 0.5f; f32 r[3]; for (int k = 0; k < 3; k++) r[k] = fabsf(dot(A[k], M.col(0))) * h.x + fabsf(dot(A[k], M.col(1))) * h.y + fabsf(dot(A[k], M.col(2))) * h.z; put(M.pt(c), r); }
    const f32 z[3] = {0.02f, 0.02f, 0.02f}; size_t at = 0; for (auto& p : C.parts) { if (p.cloth) for (u32 v = 0; v < p.moving; v++) put(now.p[at + v], z); at += p.moving; } for (auto& g : now.guide) put(g, z); for (int k = 0; k < 6; k++) o[k] = B[k];
}

}  // namespace i2m
