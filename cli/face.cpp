// img2movie face：照著一個臉模（GLB、OBJ）調整人臉。
//   look     臉模的正面、側面圖（有格線），用來讀特徵點
//   fit      整張貼合，存成 .face；film.json 寫 "face": { "from": "faces/阿明.face" } 就用它
//   measure  只量尺寸：印出可以貼進 film.json 的 face（最接近的預設臉＋公分數）
//   list     預設臉
#include "../engine/gen/facefit.h"
#include "cli.h"

namespace i2m {
namespace {
struct Shot { FaceView v; const std::vector<Vec3>*p, *n; const std::vector<u32>* idx; std::function<Vec3(u32, Vec2)> color; };
// 簡單的平光：一盞大燈在左上方、一點天光。只是要看清楚形狀
Image shade(const Shot& s, bool grid = false) {
    const int P = s.v.px; Image im(P, P); const Vec3 L = norm(Vec3(-0.45f, 0.55f, 0.75f)); parallelFor((size_t)P, [&](size_t y) { for (int x = 0; x < P; x++) { const size_t o = y * (size_t)P + (size_t)x; Vec3 c(0.045f); if (s.v.tri[o] != ~0u) { const u32* i = &(*s.idx)[(size_t)s.v.tri[o] * 3]; const Vec2 b = s.v.uv[o]; const Vec3 n = rot(conj(s.v.q), norm((*s.n)[i[0]] * (1 - b.x - b.y) + (*s.n)[i[1]] * b.x + (*s.n)[i[2]] * b.y)); const f32 k = 0.85f * mmax(0.0f, (dot(n, L) + 0.2f) / 1.2f) + 0.22f * (0.6f + 0.4f * n.y) + 0.06f; c = (s.color ? s.color(s.v.tri[o], b) : Vec3(0.52f)) * k; } u8* q = im.at(x, (int)y); for (int e = 0; e < 3; e++) q[e] = (u8)(linToSrgb(msat(c[e])) * 255 + 0.5f); } }, 4);
    if (grid) for (int g = 0; g < P; g += 50) { const bool big = g % 100 == 0; drawLine(im, (f32)g, 0, (f32)g, (f32)P, Vec3(0, 0.25f, 0.9f), big ? 0.55f : 0.22f); drawLine(im, 0, (f32)g, (f32)P, (f32)g, Vec3(0, 0.25f, 0.9f), big ? 0.55f : 0.22f); if (big && g) { drawText(im, g + 3, 3, strf("%d", g), Vec3(1, 0.7f, 0.1f), 1); drawText(im, 3, g + 3, strf("%d", g), Vec3(1, 0.7f, 0.1f), 1); } } return im;
}
Image beside(const std::vector<Image>& L, int cols) { const int w = L[0].w, h = L[0].h, rows = ((int)L.size() + cols - 1) / cols; Image o(cols * w, rows * h); for (size_t i = 0; i < L.size(); i++) blit(o, L[i], (int)i % cols * w, (int)i / cols * h); return o; }
Image scanShot(const FaceScan& s, FaceView v, bool paint, bool grid = false) { v.draw(s.p, s.idx); return shade({v, &s.p, &s.n, &s.idx, paint ? std::function<Vec3(u32, Vec2)>([&](u32 t, Vec2 b) { return s.color(t, b.x, b.y); }) : nullptr}, grid); }

// --marks "eye.in.R=x,y lidUp.R=x,y,x,y,… side:chin=x,y"：front:（可以不寫）正面圖、side: 側面圖上的像素
bool marksOf(const std::string& s, std::vector<FaceFitOpt::Mark>& out) {
    const BodyBase& B = *BodyBase::get(); bool ok = true; for (size_t i = 0; i < s.size();) { const size_t e = mmin(s.find_first_of(" \n\t", i), s.size()); std::string q = s.substr(i, e - i); i = e + 1; if (q.empty()) continue; FaceFitOpt::Mark m; m.view = FACE_FRONT; if (q.rfind("side:", 0) == 0) { m.view = FACE_LEFT; q = q.substr(5); } else if (q.rfind("front:", 0) == 0) q = q.substr(6); const size_t c = q.find('='); auto v = c == std::string::npos ? std::vector<f32>() : nums(q.substr(c + 1)); m.name = q.substr(0, c); const size_t oz = m.name.find("eye.outer"); if (oz == 0) m.name = "eye.out" + m.name.substr(9); if (m.name.rfind("eye.inner", 0) == 0) m.name = "eye.in" + m.name.substr(9);
        const bool pt = B.pointId.count(m.name), ln = B.lines.count(m.name); if (!pt && !ln) { LOG("✗ --marks：沒有「%s」這個點", m.name.c_str()); ok = false; continue; } if (v.size() < (pt ? 2u : 4u) || v.size() % 2) { LOG("✗ --marks：「%s」要寫成 名字=x,y%s", q.c_str(), ln ? ",x,y,…（照順序的一串點）" : ""); ok = false; continue; } for (size_t k = 0; k + 1 < v.size(); k += 2) m.at.push_back({v[k], v[k + 1]}); out.push_back(m); }
    return ok;
}
const char* MARKS = "eye.in.R eye.out.R eye.in.L eye.out.L nose.tip nose.base nostril.R nostril.L mouth.R mouth.L lip.upper lip.lower chin brow.R brow.L";

int look(const Args& a, const FaceScan& s) {
    const int px = (int)a.num("px", 900); const char up = a.str("up", "y")[0]; const bool plain = a.has("plain"); std::vector<Image> L; for (int w : {FACE_FRONT, FACE_LEFT}) L.push_back(scanShot(s, faceView(s, w, px, up, a.num("turn", 0)), s.painted, !plain)); const std::string out = a.str("out", "out/face-look.png"); if (!save(out, beside(L, 2))) return 1;
    LOG("→ %s（左半：正面 %d×%d；右半：他自己的左側，x 要扣掉 %d）", out.c_str(), px, px, px); LOG("讀出下面這些點在圖上的位置，交給 fit 或 measure：--px %d%s --marks \"%s …\"\n  .R 是這個人自己的右邊（正面圖的左邊）。側面圖上的點寫 side:nose.tip=x,y", px, a.has("turn") || a.has("up") ? "（--up、--turn 要一樣）" : "", MARKS); return 0;
}
int fit(const Args& a, FaceScan& s, bool measure) {
    FaceFitOpt o; o.px = (int)a.num("px", 900); o.turn = a.num("turn", 0); if (a.has("up")) o.up = a.str("up", "y")[0]; if (!o.marks.empty()) o.up = o.up ? o.up : 'y'; if (a.has("marks")) { std::string m = a.str("marks"); if (!m.empty() && m[0] == '@') { std::string t; if (!readFile(m.substr(1), t)) { LOG("讀不到 %s", m.c_str() + 1); return 1; } m = t; } if (!marksOf(m, o.marks)) return 2; } if (a.has("hair")) o.hair = a.num("hair", 0.5f) * 0.01f; o.asym = a.num("asym", 0.25f); o.steps = (int)a.num("steps", 36);
    const f64 t0 = nowSec(); FaceFitResult r; std::string err; if (!fitFace(s, o, r, &err)) { LOG("✗ %s", err.c_str()); const std::string g = a.str("out", "out/face") + "-look.png"; FaceScan again; if (again.load(a.pos[1], &err)) { Args b = a; b.opt = {{"out", g}, {"px", strf("%d", o.px)}, {"turn", strf("%g", o.turn)}, {"up", o.up == 'z' ? "z" : "y"}}; look(b, again); } return 1; }
    LOG("貼得多準（公釐）：平均 %.2f、最大 %.2f（只用底模的變化方向時平均 %.2f）　%.1f 秒", r.mean * 1000, r.worst * 1000, r.rough * 1000, nowSec() - t0); { std::string l; for (auto& p : r.part) l += strf("　%s %.2f／%.2f", p.first.c_str(), p.second.x * 1000, p.second.y * 1000); LOG("  每一區 平均／最大：%s", l.c_str()); }
    const BodyBase& B = *BodyBase::get(); const HeadFine& H = HeadFine::get(); std::vector<Vec3> full = B.mean, p(H.sd.size()); for (size_t h = 0; h < r.head.size(); h++) full[B.head[h]] = r.head[h];
    // 並排：臉模、貼合後（正面、側面），最後一格是差多少
    { std::vector<Vec3> q = full; std::vector<u32> I; for (size_t f = 0; f < B.quads.size(); f += 4) { const u32* v = &B.quads[f]; if (B.headOf[v[0]] < 0 || (B.mat[v[0]] >= BodyBase::WHITE && B.mat[v[0]] <= BodyBase::PUPIL)) continue; for (int k : {0, 1, 2, 0, 2, 3}) I.push_back(v[k]); } (void)p; std::vector<Vec3> n(q.size()); for (size_t t = 0; t < I.size(); t += 3) { const Vec3 g = cross(q[I[t + 1]] - q[I[t]], q[I[t + 2]] - q[I[t]]); for (size_t e = 0; e < 3; e++) n[I[t + e]] += g; } for (auto& x : n) x = norm(x);
        const int P = (int)a.num("size", 640); const Vec3 c(0, B.joint[HB_EYEL].y - 0.012f, B.joint[HB_EYEL].z + 0.045f); std::vector<Image> L; auto view = [&](f32 turn) { FaceView v; v.px = P; v.half = 0.135f; v.at = c; v.q = qy((180 + turn) * DEG); return v; }; for (f32 t : {0.0f, 90.0f, 40.0f}) { L.push_back(scanShot(s, view(t), false)); FaceView v = view(t); v.draw(q, I); L.push_back(shade({v, &q, &n, &I, [&](u32 k, Vec2) { return B.mat[I[(size_t)k * 3]] == BodyBase::CORNEA ? Vec3(0.75f) : Vec3(0.52f); }})); }
        if (a.has("lines")) {                                                 // 把貼好的眼皮、嘴唇的線畫在臉模的正面上：看有沒有對到
            FaceView v; v.px = 1400; v.half = 0.052f; v.q = qy(180 * DEG); v.at = c + Vec3(0, -0.026f, 0); Image im = scanShot(s, v, s.painted); auto draw = [&](const char* n, Vec3 col) { const auto& l = B.lines.at(n); for (size_t i = 0; i + 1 < l.size(); i++) { const Vec2 p0 = v.pixel(full[l[i]]), p1 = v.pixel(full[l[i + 1]]); drawLine(im, p0.x, p0.y, p1.x, p1.y, col, 1); } }; for (const char* n : {"lidUp.R", "lidUp.L", "lidLow.R", "lidLow.L"}) draw(n, Vec3(0.1f, 1, 0.1f)); for (const char* n : {"lipOutUp", "lipOutLow"}) draw(n, Vec3(1, 0.9f, 0.1f)); for (const char* n : {"lipInUp", "lipInLow"}) draw(n, Vec3(0.1f, 0.8f, 1)); save(a.str("lines"), im); }
        const std::string f = a.str("sheet", a.str("out", "out/face.face") + ".png"); if (save(f, beside(L, 6))) LOG("→ %s（正面、側面、斜面：左邊臉模、右邊貼合後）", f.c_str()); }
    if (!measure) { const std::string out = a.str("out", "out/face.face"); size_t e = out.rfind('/'); r.face.name = a.str("name", out.substr(e == std::string::npos ? 0 : e + 1, out.rfind('.') - (e == std::string::npos ? 0 : e + 1))); r.face.zh = a.str("zh", ""); r.face.male = a.str("sex", "female") == "male"; r.face.age = a.num("age", 30); if (!makeDirs(dirOf(out)) || !saveFaces(out, {r.face})) { LOG("✗ 寫不了 %s", out.c_str()); return 1; } LOG("→ %s（film.json 寫 \"face\": { \"from\": \"%s\" }）", out.c_str(), out.c_str()); }
    return 0;
}
}  // namespace

int cmdFace(const Args& a) {
    const std::string w = a.pos.empty() ? "" : a.pos[0]; std::string err; if (!BodyBase::get(&err)) { LOG("%s", err.c_str()); return 1; }
    if (w == "list") { const FaceLib* L = FaceLib::get(&err); if (!L) { LOG("%s", err.c_str()); return 1; } for (auto& f : L->face) LOG("  %-12s %s　%s　約 %.0f 歲", f.name.c_str(), f.zh.c_str(), f.male > 0.5f ? "男" : "女", f.age); return 0; }
    if (w == "pack") { std::vector<FaceData> all; for (size_t i = 1; i < a.pos.size(); i++) if (!loadFaces(a.pos[i], all, &err)) { LOG("%s", err.c_str()); return 1; } const std::string out = a.str("out", "assets/human/faces.bin"); if (all.empty() || !saveFaces(out, all)) { LOG("✗ 寫不了 %s", out.c_str()); return 1; } LOG("→ %s（%zu 張）", out.c_str(), all.size()); return 0; }
    if (a.pos.size() < 2 || (w != "look" && w != "fit" && w != "measure")) { LOG("用法：img2movie face fit 臉模.glb --out faces/阿明.face　整張貼合\n      img2movie face measure 臉模.glb　　　　　　　　　 只量尺寸，印出可以貼進 film.json 的 face\n      img2movie face look 臉模.glb　　　　　　　　　　　 有格線的正面、側面圖（對不準的時候用來讀特徵點）\n      img2movie face list　　　　　　　　　　　　　　　 預設臉\n選項：--up z（檔案是 Z 軸朝上）、--turn 度（正面偏了幾度）、--tall 倍（臉模比照片矮的時候先拉高，Tripo 做的大約要 1.04）、--hair 公分（帽子或頭髮有多厚，頭頂才量得準）、--marks \"eye.in.R=x,y …\"、--px（標點那張圖的大小）、--sex、--age、--name"); return 2; }
    FaceScan s; if (!s.load(a.pos[1], &err)) { LOG("✗ %s", err.c_str()); return 1; } if (a.has("tall")) { const f32 k = mclamp(a.num("tall", 1), 0.5f, 2.0f); const bool z = a.str("up", "y")[0] == 'z'; for (auto& q : s.p) (z ? q.z : q.y) *= k; s.build(); } for (auto& n : s.notes) LOG("· %s", n.c_str()); LOG("%s：%zu 個三角形%s", a.pos[1].c_str(), s.idx.size() / 3, s.painted ? "、有顏色" : ""); if (w == "look") return look(a, s); return fit(a, s, w == "measure");
}
}  // namespace i2m
