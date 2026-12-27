// img2movie person：做人的工作台。給一個角色（影片檔裡的，或直接寫一段 JSON），輸出幾張對照表，讓人或 agent 看圖調整。
//   body   前、斜、側、背四個角度，旁邊有公分尺；同時印出每個尺寸現在是幾公分
//   face   臉的近照：前、斜、側、仰角、眼睛、嘴
//   mood   常用的表情和口型各一格
//   basic  68 個基本表情各一格
//   faces  16 張預設臉（face.from）排在一起
// 有參考圖的話（--ref、--box）把圖裡的那個人並排在旁邊；--marks 寫出參考圖上眼角、嘴角…的像素位置，會換算成公分，直接給出該寫的尺寸。
#include <set>

#include "../engine/gen/face.h"
#include "../engine/gen/facelib.h"
#include "cli.h"

namespace i2m {
namespace {
struct Cell { std::string label; f32 t; Camera cam; int rule = 0; };          // rule：1 全身的公分尺、2 臉上的尺寸
Camera camAt(Vec3 at, f32 turn, f32 pitch, f32 half) { Camera c; c.fovy = 12; const f32 a = turn * DEG, e = pitch * DEG; const Vec3 d(sinf(a) * cosf(e), sinf(e), cosf(a) * cosf(e)); c.pos = at + d * (half / tanf(6 * DEG)); c.q = qlook(-d); return c; }      // 長鏡頭，少一點透視變形，量起來才準
Vec2 project(const Camera& c, Vec3 p, int px) { const Vec3 v = rot(conj(c.q), p - c.pos); const f32 k = 0.5f * px / (tanf(c.fovy * 0.5f * DEG) * -v.z); return {0.5f * px + v.x * k, 0.5f * px - v.y * k}; }

struct Studio {                                                               // 一個人站在素色的攝影棚裡
    Film F; Renderer R; Stage S; std::string id; bool up = false;
    bool open(const Json& actor, const Json& doc, const std::string& path, f32 seconds, const Json& mood, bool bare, std::string* err) {
        Json a = Json::obj(); static const char* SKIP[] = {"path", "start", "side", "speed", "motion", "strideScale", "on", "at", "turn", "ground", "hands", "gaze", "expression", "pose", "blink"}; for (size_t i = 0; i < actor.k.size(); i++) { bool s = false; for (auto q : SKIP) s |= actor.k[i] == q; if (!s) a.set(actor.k[i], actor.a[i]); }
        id = actor.str("id", "person"); if (!actor.has("id") && !actor.has("seed")) a.set("seed", Json(0)); a.set("id", Json(id)); a.set("make", Json("human")); Json o = Json::arr(); o.push(Json(0)); o.push(Json(0)); a.set("at", o); a.set("turn", Json(180)); a.set("pose", Json("stand")); a.set("blink", Json(false)); if (!mood.isNull()) a.set("expression", mood);
        if (bare) { auto drop = [&](const char* key, auto&& on) { if (!actor[key].isArr()) return; Json o = Json::arr(); for (auto& x : actor[key].a) if (!on(x)) o.push(x); a.set(key, o); }; drop("wear", [](const Json& x) { const std::string k = x.isStr() ? x.str() : x.str("kind", ""); return k == "hat" || k == "cap" || k == "beanie"; }); drop("parts", [](const Json& x) { const std::string k = x.str("on", "head"); return k == "head" || k == "Head" || k == "face"; }); }
        Json d = Json::parse(R"({"title":"person","fps":24,"sky":{"azimuth":138,"elevation":38,"skyPower":2.6,"zenith":"#aab4c2","horizon":"#a4a9b0","ground":"#55575a"},"grade":{"exposure":0.42,"vignette":0,"grain":0},"models":{"floor":{"make":"shape","material":"concrete","parts":[{"box":[14,0.1,14],"at":[0,-0.05,0],"round":0}]}},"place":[{"model":"floor","at":[0,0,0]}]})");
        d.set("duration", Json(seconds)); d.set("materials", doc["materials"]); if (actor.has("parts")) { Json M = d["models"]; const Json& m = doc["models"]; for (size_t i = 0; i < m.k.size(); i++) M.set(m.k[i], m.a[i]); d.set("models", M); } Json L = Json::arr(); L.push(a); d.set("actors", L); F.world.useCache = false; if (!F.open(d, path)) { report(F); *err = "這個人做不出來"; return false; }
        if (!R.init(err) || !S.attach(R, F, err)) return false; up = true; return true;
    }
    f32 top(f32 t) {                                                          // 連帽子、零件算進去，最高的地方離地多高
        F.evalActors(t); f32 y = 0; for (auto& a : F.actors) { auto ps = a->parts(); for (size_t k = 0; k < ps.size(); k++) { if (!ps[k].rest || ps[k].hair) continue; std::vector<Vec3> P(ps[k].rest->p.size()); std::vector<Renderer::DynMap::A> A(P.size()); a->write((int)k, {P.data(), A.data()}); for (auto& p : P) y = mmax(y, p.y); } auto rs = a->rigids(); for (size_t k = 0; k < rs.size(); k++) for (auto& p : rs[k].model->mesh.p) y = mmax(y, a->rigid((int)k).pt(p).y); } return y; }
    Vec3 mark(const std::string& n, f32 t) { Vec3 p; F.point(Json(id + "." + n), t, &p); return p; }
};
void frameText(Image& im, const std::string& s, int px) { const int k = (int)s.size() * 12 + 10 > px ? 1 : 2; fillRect(im, 0, 0, px, 20, Vec3(0.02f), 0.55f); drawText(im, k == 1 ? 3 : 6, k == 1 ? 7 : 3, s, Vec3(1), k); }      // 小格子放不下長的名字就用小字，不要切掉
// 框可以超出圖片（例如腳在畫面外）：外面補灰色，比例才不會跑掉
Image crop(const Image& a, const std::vector<f32>& b) { const int x0 = (int)b[0], y0 = (int)b[1], w = mclamp((int)b[2], 1, 8192), h = mclamp((int)b[3], 1, 8192), l = mclamp(-x0, 0, w), n = mclamp(a.w - x0, 0, w) - l; Image r(w, h); memset(r.at(0, 0), 96, (size_t)w * (size_t)h * 3); if (n > 0) for (int y = mmax(0, -y0); y < h && y0 + y < a.h; y++) memcpy(r.at(l, y), a.at(x0 + l, y0 + y), (size_t)n * 3); return r; }

const Json* findActor(const Json& doc, const std::string& id) { const Json& A = doc["actors"]; for (auto& a : A.a) if (a.str("make", "") == "human" && (id.empty() || a.str("id", "") == id)) return &a; return nullptr; }
// 一圈（腰、大腿…）從鏡頭那邊看過去有多寬。照片上只看得到寬度，要寫的是圍度：兩者的倍數照這個人現在的體型算
f32 seenWidth(const BodyShape& me, const BodyBase::Measure& m, f32 turn) {
    const BodyBase& b = *me.b; Vec3 ax(0, 1, 0); if (m.bones.size() >= 2) ax = norm(me.rawJ[(size_t)m.bones[1]] - me.rawJ[(size_t)m.bones[0]]); const Vec3 side = norm(cross(ax, Vec3(sinf(turn * DEG), 0, cosf(turn * DEG)))); f32 lo = 1e9f, hi = -1e9f;
    for (u32 i = m.a; i < m.b; i++) { const f32 x = dot(lerp(me.raw[b.loopV[i * 2]], me.raw[b.loopV[i * 2 + 1]], b.loopT[i]), side); lo = mmin(lo, x); hi = mmax(hi, x); } return hi - lo;
}
// 參考圖上標的點 → 每個尺寸該是幾公分。照片沒有比例尺，所以臉用「眉心到下巴」、身體用「頭頂到腳底」（只拍到上半身就用「頭頂到下巴」）當基準
void fromMarks(const std::string& marks, const BodyShape& me, f32 turn) {
    const BodyBase& b = *me.b; std::map<std::string, Vec2> P; std::vector<std::pair<const BodyBase::Measure*, f32>> R; for (size_t i = 0; i < marks.size();) { size_t e = mmin(marks.find(' ', i), marks.size()); const std::string q = marks.substr(i, e - i); i = e + 1; const size_t s = q.find('='); auto v = s == std::string::npos ? std::vector<f32>() : nums(q.substr(s + 1)); if (v.size() < 2) { if (!q.empty()) LOG("✗ --marks 裡的「%s」看不懂；要寫成 名字=x,y", q.c_str()); continue; } const std::string n = q.substr(0, s); if (int g = b.find(b.sizes, n); g >= 0 && b.sizes[(size_t)g].kind == BodyBase::AROUND) { if (v.size() < 4) LOG("✗ %s 要標左右兩邊：%s=x1,y1,x2,y2", n.c_str(), n.c_str()); else R.push_back({&b.sizes[(size_t)g], len(Vec2(v[0] - v[2], v[1] - v[3]))}); continue; } if (!b.pointId.count(n)) { LOG("✗ 沒有「%s」這個點", n.c_str()); continue; } P[n] = {v[0], v[1]}; }
    auto px = [&](const BodyBase::Measure& m, f32* out) { f32 s = 0; int n = 0; for (auto& q : m.pairs) { if (q.first < 0 || q.second < 0) return false; auto A = P.find(b.points[(size_t)q.first].name), B = P.find(b.points[(size_t)q.second].name); if (A == P.end() || B == P.end()) continue; const Vec2 d = A->second - B->second; s += m.axis == 'x' ? fabsf(d.x) / mmax(0.3f, cosf(turn * DEG)) : m.axis == 'y' ? fabsf(d.y) : len(d); n++; } if (!n) return false; *out = s / n; return true; };
    auto table = [&](const char* what, const std::vector<BodyBase::Measure>& M, f32 k) { Json j = Json::obj(); auto put = [&](const std::string& n, f32 now, f32 want, const std::string& how) { const bool odd = want < 0.5f * now || want > 2 * now; LOG("  %-11s 現在 %6.1f　參考圖 %6.1f 公分%s%s%s", n.c_str(), now, want, fabsf(want - now) > mmax(0.15f, 0.04f * now) ? strf("　（差 %+.1f）", want - now).c_str() : "", how.c_str(), odd ? "　⚠ 差太多，沒有採用：先檢查點有沒有標錯" : ""); if (!odd) j.set(n, Json(roundf(want * 10) / 10)); };
        if (&M == &b.sizes) { for (auto& r : R) { const f32 u = me.size(*r.first) / seenWidth(me, *r.first, turn); put(r.first->name, me.size(*r.first) * 100, r.second * k * u * 100, strf("　＝看到的寬 %.1f × %.2f", r.second * k * 100, u)); } if (P.count("crotch") && P.count("sole")) put("legs", me.size(b.sizes[(size_t)b.find(b.sizes, "legs")]) * 100, (P["sole"].y - P["crotch"].y) * k * 100, ""); }
        for (auto& m : M) { f32 v; if (m.axis == 'z' || m.axis == 'Z' || !px(m, &v)) continue; put(m.name, me.size(m) * 100, v * k * 100, ""); } if (!j.a.empty()) LOG("  → \"%s\": %s", what, j.dump().c_str()); };
    for (auto q : {std::pair<const char*, const char*>{"crown", "sole"}, {"crown", "chin"}, {"chin", "crotch"}, {"crotch", "sole"}, {"eye.in.R", "chin"}, {"eye.in.R", "mouth.R"}}) if (P.count(q.first) && P.count(q.second) && P[q.first].y >= P[q.second].y) { LOG("✗ --marks：%s 標在 %s 下面了。像素座標從左上角算起，y 越大越下面", q.first, q.second); return; }
    f32 v; const int L = b.find(b.faceSizes, "length"), W = b.find(b.faceSizes, "width"); int f = px(b.faceSizes[(size_t)L], &v) ? L : px(b.faceSizes[(size_t)W], &v) ? W : -1; if (f >= 0) { LOG("臉（以 %s ＝ %.1f 公分當比例尺）", b.faceSizes[(size_t)f].name.c_str(), me.size(b.faceSizes[(size_t)f]) * 100); table("face", b.faceSizes, me.size(b.faceSizes[(size_t)f]) / v); }
    const f32 head = me.size(b.sizes[(size_t)b.find(b.sizes, "head")]); const bool all = P.count("crown") && P.count("sole"), top = P.count("crown") && P.count("chin");
    if (all) { LOG("身體（以身高 %.0f 公分當比例尺）", me.height * 100); table("body", b.sizes, me.height / mmax(1.0f, P["sole"].y - P["crown"].y)); } else if (top) { LOG("身體（只有上半身：以頭高 %.1f 公分當比例尺，頭頂要標在頭皮、不含頭髮的厚度）", head * 100); table("body", b.sizes, head / mmax(1.0f, P["chin"].y - P["crown"].y)); }
    else if (f < 0 || !R.empty()) LOG("✗ 沒有比例尺：臉要標 nose.bridge 和 chin（或 temple.R、temple.L），身體要標 crown 和 sole（半身照標 crown 和 chin）");
}
}  // namespace

int cmdPerson(const Args& a) {
    if (a.pos.empty()) { std::string pts; if (auto* b = BodyBase::get()) for (auto& p : b->points) pts += p.name + " "; LOG("用法：img2movie person 影片.json [角色] 或 '{\"make\":\"human\",…}' [--show body,face,mood,basic] [--expression 名字] [--ref 圖 --box x,y,寬,高 --turn 度] [--marks \"crown=x,y sole=x,y waist=x1,y1,x2,y2 eye.in.R=x,y …\"] [--bare（先拿掉帽子）] [--px 420] [--spp 48] [--out out/person.png]\n可以標的點（.R 是這個人自己的右邊＝正面看在畫面左邊）：%s\n可以標左右兩邊的寬度（自動換成圍度）：waist、hips、chest、ribs、neck、thigh、calf、ankle、upperArm、foreArm、wrist", pts.c_str()); return 2; }
    Json doc, lone; std::string err, path = a.pos[0]; const Json* who = nullptr;
    if (path[0] == '{') { lone = Json::parse(path, &err); if (!err.empty()) { LOG("%s", err.c_str()); return 1; } who = &lone; path = "person.json"; } else { if (!Json::load(path, doc, &err)) { LOG("%s", err.c_str()); return 1; } who = findActor(doc, a.pos.size() > 1 ? a.pos[1] : ""); if (!who) { LOG("%s 裡沒有%s%s", path.c_str(), a.pos.size() > 1 ? "這個人：" : "人（make: human）", a.pos.size() > 1 ? a.pos[1].c_str() : ""); return 1; } }
    // 尺寸表
    GenCtx gc; gc.materials = stdMaterials(); HumanShape hs; hs.build(gc, *who, who->str("id", "person")); for (auto& e : gc.errors) LOG("✗ %s", e.c_str()); for (auto& e : gc.notes) LOG("· %s", e.c_str()); if (!gc.errors.empty()) return 1; const BodyShape& me = hs.me; const BodyBase& base = *me.b;
    auto list = [&](const char* t, const std::vector<BodyBase::Measure>& M, const Json& want) { std::string s; int n = 0; for (auto& m : M) { const f32 v = me.size(m) * 100; const Json& w = want.k.empty() ? Json() : want[m.name]; s += strf("%s%s %.1f%s", n++ % 6 ? "　" : "\n  ", m.name.c_str(), v, w.isNum() && fabsf(w.f() - v) > 0.15f ? strf("（要 %.1f）", w.f()).c_str() : ""); } LOG("%s（公分）%s", t, s.c_str()); };
    list("身體", base.sizes, (*who)["body"]); list("臉", base.faceSizes, (*who)["face"]); if (a.has("marks")) fromMarks(a.str("marks"), me, a.num("turn", 0));
    { static const char* K = ",body,face,mood,basic,faces,ref,none,"; std::string s = a.str("show"); if (s.empty() && a.has("show")) s = "?"; for (size_t i = 0; i < s.size();) { const size_t e = mmin(s.find(',', i), s.size()); const std::string q = s.substr(i, e - i); i = e + 1; if (!strstr(K, ("," + q + ",").c_str())) { LOG("✗ --show 沒有「%s」；可以寫 body、face、mood、basic、faces（16 張預設臉）、ref、none，用逗號分開", q.c_str()); return 2; } } }
    const std::string show = "," + a.str("show", a.has("ref") ? "ref" : "body,face,mood") + (a.has("ref") ? ",ref," : ","), out = a.str("out", "out/person.png"); bool bad = false; const int px = ((int)a.num("px", 420) + 7) & ~7, spp = (int)a.num("spp", 48); auto on = [&](const char* n) { return show.find(std::string(",") + n + ",") != std::string::npos; };
    auto sheet = [&](Studio& st, const std::string& name, std::vector<Cell>& C, int cols, int p) {
        const int rows = ((int)C.size() + cols - 1) / cols; Image sh(cols * p, rows * p), im; RenderJob j; j.w = j.h = p; j.spp = spp;
        for (size_t i = 0; i < C.size(); i++) {
            Cell& c = C[i]; renderFrame(st.S, c.t, j, im, &c.cam); const f32 G = 0;
            if (c.rule == 1) { for (int h = 0; h <= (int)(me.height * 10 + 1.5f); h++) { const Vec2 q = project(c.cam, Vec3(0, G + h * 0.1f, 0), p); const bool big = h % 5 == 0; drawLine(im, 0, q.y, big ? p * 0.10f : p * 0.045f, q.y, Vec3(0.02f), 0.8f); if (big) { drawLine(im, 0, q.y, (f32)p, q.y, Vec3(0.02f), 0.10f); drawText(im, (int)(p * 0.11f), (int)q.y - 7, strf("%d", h * 10), Vec3(0.02f), 2); } } }
            if (c.rule == 2) { const Vec3 hd = st.mark("Head", c.t); const f32 k = me.sc; auto P = [&](const std::string& n) { const Vec3 q = (me.point(n) - me.jb[HB_HEAD]) * k; return project(c.cam, hd + Vec3(-q.x, q.y, -q.z), p); };      // 這個人面向 +Z（鏡頭那邊）
                int row = 0; for (auto& m : base.faceSizes) { if (m.axis == 'z' || m.axis == 'Z') continue; const auto& q = m.pairs[0]; const Vec2 A = P(base.points[(size_t)q.first].name), B = P(base.points[(size_t)q.second].name); const Vec3 col = m.axis == 'x' ? Vec3(0.9f, 0.08f, 0.02f) : Vec3(0.0f, 0.12f, 0.85f); if (m.axis == 'x') { const f32 y = 0.5f * (A.y + B.y); drawLine(im, A.x, y, B.x, y, col, 0.9f); } else { const f32 x = m.name == "length" ? p * 0.96f : m.name == "noseLength" ? p * 0.92f : 0.5f * (A.x + B.x); drawLine(im, x, A.y, x, B.y, col, 0.9f); } drawText(im, 6, 26 + 17 * row++, strf("%s %.1f", m.name.c_str(), me.size(m) * 100), col, 2); } }
            frameText(im, c.label, p); blit(sh, im, (int)(i % (size_t)cols) * p, (int)(i / (size_t)cols) * p);
        }
        const size_t d = out.rfind('.'); const std::string o = d == std::string::npos ? out + "-" + name + ".png" : out.substr(0, d) + "-" + name + out.substr(d); if (save(o, sh)) LOG("→ %s（%d×%d）", o.c_str(), sh.w, sh.h); else bad = true;
    };
    const f32 H = me.height, hk = me.size(base.sizes[(size_t)base.find(base.sizes, "head")]) / 0.21f; Json mood; if (a.has("expression")) { mood = Json::parse(a.str("expression"), &err); if (!err.empty()) { mood = Json(a.str("expression")); err.clear(); } }
    if (on("body") || on("face") || on("ref")) {
        Studio st; if (!st.open(*who, doc, path, 1.2f, mood, a.has("bare"), &err)) { LOG("%s", err.c_str()); return 1; } const f32 t = 1.0f; const Vec3 eye = (st.mark("eye.R", t) + st.mark("eye.L", t)) * 0.5f, face = eye + Vec3(0, -0.018f * hk, -0.03f);
        if (on("body")) { std::vector<Cell> C; const f32 hi = mmax(H * 1.03f, st.top(t)) + H * 0.05f, lo = -H * 0.06f; const Vec3 m(0, (hi + lo) * 0.5f, 0); const char* N[] = {"front", "oblique", "side", "back"}; const f32 T[] = {0, -40, -90, 180}; for (int i = 0; i < 4; i++) C.push_back({N[i], t, camAt(m, T[i], 0, (hi - lo) * 0.5f), 1}); sheet(st, "body", C, 4, (int)(px * 1.5f + 7) & ~7); }
        if (on("face")) { const f32 h = 0.150f * hk; Vec3 mo; st.F.point(Json(st.id + ".face"), t, &mo); std::vector<Cell> C = {{"front", t, camAt(face, 0, 0, h), 0}, {"sizes cm", t, camAt(face + Vec3(-0.055f * hk, 0, 0), 0, 0, h), 2}, {"oblique", t, camAt(face, -38, 0, h), 0}, {"side", t, camAt(face + Vec3(0, 0, -0.03f), -90, 0, h), 0}, {"oblique R", t, camAt(face, 38, 0, h), 0}, {"from below", t, camAt(face, 0, -28, h), 0}, {"eyes", t, camAt(eye, 0, 0, 0.060f * hk), 0}, {"back", t, camAt(face + Vec3(0, 0, -0.06f), 180, 0, h), 0}}; sheet(st, "face", C, 4, px); }
        if (on("ref")) {                                                      // 參考圖裡的那一塊和同一個角度的算圖並排，高度一樣，畫線對照
            Image ref; if (!loadImage(a.str("ref"), ref, &err)) { LOG("%s", err.c_str()); return 1; } auto b = nums(a.str("box")); if (b.size() >= 4) ref = crop(ref, b); const f32 turn = a.num("turn", 0); const bool whole = a.str("part", "body") != "face"; const int h = (int)(px * 1.8f) & ~7; Image r = resize(ref, mmax(8, ref.w * h / ref.h), h), im; RenderJob j; j.w = j.h = h; j.spp = spp * 2;
            const Vec3 top(0, H, 0); Camera c = whole ? camAt(Vec3(0, H * 0.5f, 0), turn, a.num("pitch", 0), H * 0.5f) : camAt(face, turn, a.num("pitch", 0), 0.140f * hk); renderFrame(st.S, t, j, im, &c); Image sh(r.w + h, h); blit(sh, r, 0, 0); blit(sh, im, r.w, 0); for (int k = 1; k < 10; k++) drawLine(sh, 0, h * k / 10.0f, (f32)sh.w, h * k / 10.0f, Vec3(1, 0.1f, 0.02f), 0.35f);
            const size_t d = out.rfind('.'); const std::string o = out.substr(0, d) + "-ref" + (d == std::string::npos ? ".png" : out.substr(d)); if (save(o, sh)) LOG("→ %s（左：參考圖、右：現在）", o.c_str()); else bad = true;
        }
    }
    auto moods = [&](const std::string& file, const std::vector<std::pair<std::string, f32>>& N, int cols, int p) {        // 一個接一個排在時間軸上，每 0.5 秒換一種
        Json k = Json::arr(); std::vector<Cell> C; for (size_t i = 0; i < N.size(); i++) { if (N[i].first.empty()) continue; Json s = Json::obj(); s.set("t", Json(0.5f * i + 0.2f)); s.set("over", Json(0.1f)); s.set(N[i].first, Json(N[i].second)); if (i && !N[i - 1].first.empty()) s.set(N[i - 1].first, Json(0)); k.push(s); }
        Studio st; if (!st.open(*who, doc, path, 0.5f * N.size() + 0.5f, k, a.has("bare"), &err)) { LOG("%s", err.c_str()); return false; } for (size_t i = 0; i < N.size(); i++) { const f32 t = 0.5f * i + 0.35f; const Vec3 e = (st.mark("eye.R", t) + st.mark("eye.L", t)) * 0.5f + Vec3(0, -0.028f * hk, -0.02f); C.push_back({N[i].first.empty() ? "neutral" : N[i].first, t, camAt(e, -12, 0, 0.122f * hk), 0}); } sheet(st, file, C, cols, p); return true; };
    if (on("mood")) { std::vector<std::pair<std::string, f32>> N = {{"", 0}}; for (auto& m : FaceState::mixes()) N.push_back({m.first, 1}); N.push_back({"eyes_look_left", 1}); N.push_back({"eyes_look_down", 1}); if (!moods("mood", N, 5, px)) return 1; }
    if (on("basic")) { std::vector<std::pair<std::string, f32>> N = {{"", 0}}; for (auto& n : FaceState::basic()) N.push_back({n, 1}); if (!moods("basic", N, 10, (px * 2 / 3 + 7) & ~7)) return 1; }
    if (on("faces")) {                                                        // 16 張預設臉排在一起，每張正面和斜面：挑臉用。其他欄位（衣服、髮型…）照這個角色寫的
        const FaceLib* L = FaceLib::get(&err); if (!L) { LOG("✗ %s", err.c_str()); return 1; } const int p = (px * 2 / 3 + 7) & ~7, cols = 8; Image sh(cols * p, ((int)L->face.size() * 2 + cols - 1) / cols * p), im; RenderJob j; j.w = j.h = p; j.spp = spp; int n = 0;
        for (auto& f : L->face) {
            Json q = Json::obj(), from = Json::obj(); for (size_t k = 0; k < who->k.size(); k++) { static const std::set<std::string> SKIP = {"face", "body", "height", "edit", "seed", "skinTone", "lips", "eyeColor", "browColor"}; if (!SKIP.count(who->k[k])) q.set(who->k[k], who->a[k]); } from.set("from", Json(f.name)); q.set("face", from); if (!who->has("hairStyle")) q.set("hairStyle", Json(f.male > 0.5f ? "short" : f.age < 13 ? "bob" : "bun")); if (!who->has("hairColor")) q.set("hairColor", Json(f.age > 60 ? "#b9b5ae" : "#241a14"));      // 髮色不在預設臉裡：沒寫就用深色，老人用灰的
            Studio st; if (!st.open(q, doc, path, 1.2f, mood, a.has("bare"), &err)) { LOG("%s", err.c_str()); return 1; } const Vec3 e = (st.mark("eye.R", 1) + st.mark("eye.L", 1)) * 0.5f; const f32 h = dist(st.mark("eye.R", 1), st.mark("eye.L", 1)) / 0.0625f;
            for (int k = 0; k < 2; k++, n++) { const Camera cam = camAt(e + Vec3(0, -0.012f * h, -0.03f), k ? -38 : 0, 0, 0.150f * h); renderFrame(st.S, 1.0f, j, im, &cam); frameText(im, k ? "" : f.name, p); blit(sh, im, n % cols * p, n / cols * p); } }
        const size_t d = out.rfind('.'); const std::string o = out.substr(0, d) + "-faces" + (d == std::string::npos ? ".png" : out.substr(d)); if (save(o, sh)) LOG("→ %s（%d×%d）", o.c_str(), sh.w, sh.h); else bad = true;
    }
    return bad;
}
}  // namespace i2m
