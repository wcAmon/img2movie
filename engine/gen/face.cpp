#include "face.h"

namespace i2m {
namespace {
typedef std::vector<std::pair<const char*, f32>> Parts;
struct Mix { const char *name, *zh; Parts p; };
const std::vector<Mix>& mixTable() {
    static const std::vector<Mix> m = {
        {"smile", "微笑", {{"lip_corner_puller", 0.55f}, {"cheek_raiser", 0.45f}, {"lid_tightener", 0.18f}, {"dimpler", 0.10f}}},
        {"laugh", "大笑", {{"lip_corner_puller", 0.80f}, {"cheek_raiser", 0.80f}, {"lid_tightener", 0.35f}, {"jaw_drop", 0.40f}, {"upper_lip_raiser", 0.35f}, {"lower_lip_depressor", 0.25f}}},
        {"surprise", "驚訝", {{"inner_brow_raiser", 0.90f}, {"outer_brow_raiser", 0.90f}, {"upper_lid_raiser", 0.80f}, {"jaw_drop", 0.45f}, {"lip_funneler", 0.08f}}},
        {"angry", "生氣", {{"brow_lowerer", 0.95f}, {"lid_tightener", 0.45f}, {"upper_lid_raiser", 0.30f}, {"lip_tightener", 0.50f}, {"lip_pressor", 0.50f}, {"nose_wrinkler", 0.20f}}},
        {"sad", "難過", {{"inner_brow_raiser", 0.95f}, {"brow_lowerer", 0.35f}, {"lip_corner_depressor", 0.80f}, {"chin_raiser_b", 0.45f}, {"blink", 0.16f}}},
        {"fear", "害怕", {{"inner_brow_raiser", 0.90f}, {"outer_brow_raiser", 0.50f}, {"brow_lowerer", 0.45f}, {"upper_lid_raiser", 0.90f}, {"lip_stretcher", 0.60f}, {"jaw_drop", 0.22f}}},
        {"disgust", "嫌惡", {{"nose_wrinkler", 0.90f}, {"upper_lip_raiser", 0.60f}, {"brow_lowerer", 0.35f}, {"lip_corner_depressor", 0.35f}, {"chin_raiser_b", 0.30f}, {"lid_tightener", 0.30f}}},
        {"doubt", "懷疑", {{"outer_brow_raiser_l", 0.90f}, {"inner_brow_raiser_l", 0.60f}, {"brow_lowerer_r", 0.55f}, {"lid_tightener_r", 0.30f}, {"lip_corner_depressor", 0.25f}, {"lip_pressor", 0.30f}}},
        {"kiss", "嘟嘴", {{"lip_pucker", 1.00f}, {"lip_pressor", 0.35f}}},
        {"mouth_a", "口型 啊", {{"jaw_drop", 0.50f}, {"lower_lip_depressor", 0.20f}, {"upper_lip_raiser", 0.10f}}},
        {"mouth_i", "口型 一", {{"lip_stretcher", 0.45f}, {"jaw_drop", 0.10f}, {"lower_lip_depressor", 0.30f}, {"upper_lip_raiser", 0.12f}}},
        {"mouth_u", "口型 烏", {{"lip_pucker", 0.75f}, {"lip_funneler", 0.25f}, {"jaw_drop", 0.12f}}},
        {"mouth_e", "口型 欸", {{"jaw_drop", 0.28f}, {"lip_stretcher", 0.30f}, {"lower_lip_depressor", 0.25f}, {"upper_lip_raiser", 0.10f}}},
        {"mouth_o", "口型 喔", {{"jaw_drop", 0.35f}, {"lip_funneler", 0.45f}, {"lip_pucker", 0.35f}}},
        {"mouth_m", "口型 閉嘴", {{"lip_pressor", 0.50f}, {"lip_tightener", 0.15f}}},
        {"mouth_f", "口型 咬唇", {{"lip_suck_lb", 0.50f}, {"lip_suck_rb", 0.50f}, {"upper_lip_raiser", 0.25f}, {"jaw_drop", 0.06f}}},
    };
    return m;
}
const char MOUTH[] = "aiueomf";                                               // 口型的代號；第 k 個是 mouth_ 加上這個字

struct Raw { std::string name, stem; int side, expr; bool flip; };            // side：0 右、1 左、-1 不分
const std::vector<Raw>& raws() {
    static const std::vector<Raw> all = [] {
        std::vector<Raw> r; auto put = [&](const std::string& n, int e, bool flip) {
            Raw q{n, n, -1, e, flip}; const size_t u = n.rfind('_'); const std::string t = u == std::string::npos ? "" : n.substr(u + 1);
            if (t == "l" || t == "lb" || t == "lt") q.side = 1; else if (t == "r" || t == "rb" || t == "rt") q.side = 0;
            if (q.side >= 0 || t == "b" || t == "t") q.stem = n.substr(0, u); r.push_back(q); };
        if (auto* b = BodyBase::get()) for (size_t i = 0; i < b->expr.size(); i++) { put(b->expr[i].name, (int)i, false); if (!b->expr[i].mirror.empty()) put(b->expr[i].mirror, (int)i, true); }
        return r; }();
    return all;
}
int rawId(const char* n) { auto& r = raws(); for (size_t i = 0; i < r.size(); i++) if (r[i].name == n) return (int)i; return -1; }
f32 smooth01(f32 x) { x = msat(x); return x * x * (3 - 2 * x); }
}  // namespace

// ───────────────────────────── 名字 → 強度 ─────────────────────────────
FaceState::FaceState() : w(raws().size(), 0.0f) {}
static bool addRaw(FaceState& s, const std::string& n, f32 k, int side) {
    auto lid = [&](int e) { if (side < 0 || side == e) s.shut[e] = 1 - (1 - s.shut[e]) * (1 - msat(k)); };
    if (n == "blink" || n == "eyes_closed") { lid(0); lid(1); return true; } if (n == "eyes_closed_r") { lid(0); return true; } if (n == "eyes_closed_l") { lid(1); return true; }
    if (n.rfind("eyes_look_", 0) == 0) {                                       // 眼球由視線帶動，眼皮再跟著眼球：所以這幾個改成轉眼睛
        const std::string d = n.substr(10); if (d.rfind("left", 0) == 0) s.gx += 0.45f * k; else if (d.rfind("right", 0) == 0) s.gx -= 0.45f * k; else if (d.rfind("up", 0) == 0) s.gy += 0.30f * k; else if (d.rfind("down", 0) == 0) s.gy -= 0.35f * k; else return false; return true; }
    bool hit = false; auto& r = raws(); for (size_t i = 0; i < r.size(); i++) if (r[i].name == n || r[i].stem == n) { hit = true; if (side >= 0 && r[i].side >= 0 && r[i].side != side) continue; s.w[i] += side >= 0 && r[i].side < 0 ? k * 0.5f : k; }
    return hit;
}
bool FaceState::add(const std::string& name, f32 k) {
    std::string n = name; int side = -1; if (n.size() > 2 && n[n.size() - 2] == '.') { if (n.back() != 'L' && n.back() != 'R') return false; side = n.back() == 'L'; n.resize(n.size() - 2); }
    for (auto& m : mixTable()) if (n == m.name) { for (auto& q : m.p) addRaw(*this, q.first, k * q.second, side); return true; }
    return addRaw(*this, n, k, side);
}
std::vector<std::pair<std::string, std::string>> FaceState::mixes() { std::vector<std::pair<std::string, std::string>> r; for (auto& m : mixTable()) r.push_back({m.name, m.zh}); r.push_back({"blink", "閉眼"}); return r; }
const std::vector<std::string>& FaceState::basic() { static const std::vector<std::string> r = [] { std::vector<std::string> v; for (auto& q : raws()) v.push_back(q.name); return v; }(); return r; }
std::string FaceState::known() {
    std::string a, b; std::vector<std::string> had; for (auto& m : mixTable()) a += std::string(a.empty() ? "" : "、") + m.name; for (auto& r : raws()) if (std::find(had.begin(), had.end(), r.stem) == had.end()) { b += std::string(b.empty() ? "" : "、") + r.stem; had.push_back(r.stem); }
    return "組合：" + a + "、blink、talk；基本：" + b + "（名字後面加 .L 或 .R 只動一邊）";
}

// ───────────────────────────── 強度 → 網格 ─────────────────────────────
f32 FaceRig::ball(const Eye& e, f32 a) const { const f32 x = mclamp(a / PI, 0.0f, 1.0f) * (e.prof.size() - 1); const size_t i = mmin((size_t)x, e.prof.size() - 2); return mlerp(e.prof[i], e.prof[i + 1], x - i); }
Vec2 FaceRig::edge(const HumanBuild& B, const std::vector<u32>& L, f32 x) const {
    auto& q = B.shape.me.p; auto at = [&](size_t i) { return q[L[i]] + d[L[i]]; }; const f32 g = at(L.size() - 1).x > at(0).x ? 1.0f : -1.0f;      // 從內眼角排到外眼角
    for (size_t i = 0; i + 1 < L.size(); i++) { const Vec3 a = at(i), b = at(i + 1); if (x * g > b.x * g && i + 2 < L.size()) continue; const f32 t = msat((x - a.x) / (fabsf(b.x - a.x) > 1e-7f ? b.x - a.x : 1e-7f)); return {mlerp(a.y, b.y, t), mlerp(a.z, b.z, t)}; }
    return {};
}
void FaceRig::init(const HumanBuild& B) {
    const BodyShape& me = B.shape.me; const BodyBase& b = *me.b; const Mesh& m = B.m.mesh; const Subdiv& sd = B.fine; p = m.p; n = m.n; uv = m.uv; d.assign(me.p.size(), Vec3()); std::vector<u8> mv(me.p.size(), 0);
    for (auto& e : b.expr) for (size_t i = 0; i < e.v.size(); i++) if (len2(e.d[i]) > 1e-12f) { mv[e.v[i]] = 1; if (!e.mirror.empty()) mv[b.mirror[e.v[i]]] = 1; }
    for (int s = 0; s < 2; s++) {
        Eye& e = eye[s]; e.c = me.jb[s ? HB_EYEL : HB_EYER]; e.up = &b.lines.at(s ? "lidUp.L" : "lidUp.R"); e.lo = &b.lines.at(s ? "lidLow.L" : "lidLow.R"); e.x0 = me.p[e.up->front()].x; e.x1 = me.p[e.up->back()].x;
        // 眼球的輪廓：離視線幾度的地方有多凸（角膜在正中央鼓起來）
        const int K = 61; std::vector<f32> r((size_t)K, 0); for (u32 v : b.head) if (b.mat[v] == BodyBase::CORNEA && (me.p[v].x > 0) == (s == 0)) { const Vec3 q = me.p[v] - e.c; const f32 l = len(q); auto& z = r[(size_t)mclamp((int)(acosf(mclamp(-q.z / l, -1.0f, 1.0f)) / PI * (K - 1) + 0.5f), 0, K - 1)]; z = mmax(z, l); }
        for (int k = 0, last = -1; k < K; k++) if (r[(size_t)k] > 0) { for (int z = last + 1; z < k; z++) r[(size_t)z] = last < 0 ? r[(size_t)k] : mlerp(r[(size_t)last], r[(size_t)k], (f32)(z - last) / (k - last)); last = k; } for (int k = 1; k < K; k++) if (r[(size_t)k] <= 0) r[(size_t)k] = r[(size_t)k - 1]; e.prof = r; e.r = r[(size_t)K / 2];
        const f32 far_ = 0.72f * e.r; auto near = [&](const std::vector<u32>& L, Vec3 q) { f32 z = 1e9f; for (size_t i = 0; i + 1 < L.size(); i++) { const Vec3 a = me.p[L[i]], u = me.p[L[i + 1]] - a; const f32 t = msat(dot(q - a, u) / mmax(dot(u, u), 1e-12f)); z = mmin(z, dist(q, a + u * t)); } return z; };
        e.e.clear(); for (u32 v : b.head) { if (b.mat[v] != BodyBase::SKIN && b.mat[v] != BodyBase::SOCKET) continue; const Vec3 q = me.p[v] - e.c; if (len(q) > 2.4f * e.r) continue; const f32 u = near(*e.up, me.p[v]), l = near(*e.lo, me.p[v]), z = mmin(u, l); if (z > far_ || q.z > 0.4f * e.r) continue; mv[v] = 1; const f32 q1 = len(q); e.e.push_back({v, 1 - smooth01(z / far_), q1 - ball(e, acosf(mclamp(-q.z / q1, -1.0f, 1.0f))), u < l}); }
    }
    cv.clear(); for (u32 v = 0; v < mv.size(); v++) if (mv[v]) cv.push_back(v);
    // 會動的細分頂點，和法線要重算的範圍（多一圈鄰居）。眼睛附近的另外記下來：底模的點都在眼球外面，兩點中間的皮膚還是可能切進去
    const size_t N = sd.size(); std::vector<u8> f(N, 0), g(N, 0); fv.clear(); nv.clear(); nq.clear(); for (size_t i = 0; i < N; i++) for (u32 k = sd.off[i]; k < sd.off[i + 1]; k++) if (mv[sd.id[k]]) { f[i] = 1; fv.push_back((u32)i); break; }
    for (auto& e : eye) { e.near.clear(); for (u32 i : fv) { const Vec3 q = m.p[i] - e.c; const f32 l = len(q); if (l > 1.6f * e.r || q.z > 0.4f * e.r || B.m.mats[m.aux[i] & 255].kind != K_SKIN) continue; const f32 g = l - ball(e, acosf(mclamp(-q.z / l, -1.0f, 1.0f))); if (g > -0.25f * e.r) e.near.push_back({i, mmin(g, 0.02f * e.r)}); } }
    for (size_t k = 0; k + 3 < sd.quads.size(); k += 4) { const u32* q = &sd.quads[k]; if (f[q[0]] || f[q[1]] || f[q[2]] || f[q[3]]) for (int c = 0; c < 4; c++) g[q[c]] = 1; }
    std::vector<u32> cnt(N + 1, 0); for (size_t k = 0; k + 3 < sd.quads.size(); k += 4) { const u32* q = &sd.quads[k]; if (!(g[q[0]] || g[q[1]] || g[q[2]] || g[q[3]])) continue; nq.insert(nq.end(), q, q + 4); for (int c = 0; c < 4; c++) if (g[q[c]]) cnt[q[c] + 1]++; }
    std::vector<u32> pos(N, ~0u); no.assign(1, 0); for (size_t i = 0; i < N; i++) if (g[i]) { pos[i] = (u32)nv.size(); nv.push_back((u32)i); no.push_back(no.back() + cnt[i + 1]); } ni.resize(no.back()); std::vector<u32> w(no.begin(), no.end() - 1); for (size_t k = 0; k < nq.size(); k++) if (g[nq[k]]) ni[w[pos[nq[k]]]++] = (u32)(k / 4); qn.resize(nq.size() / 4);
}
void FaceRig::pose(const HumanBuild& B, const FaceState& s) {
    const BodyShape& me = B.shape.me; const BodyBase& b = *me.b; const Subdiv& sd = B.fine; for (u32 v : cv) d[v] = Vec3();
    auto sum = [&](int r, f32 k) { if (r < 0 || fabsf(k) < 1e-4f) return; const Raw& q = raws()[(size_t)r]; const BodyBase::Expr& e = b.expr[(size_t)q.expr]; for (size_t i = 0; i < e.v.size(); i++) { const u32 v = q.flip ? b.mirror[e.v[i]] : e.v[i]; Vec3 x = e.d[i]; if (q.flip) x.x = -x.x; d[v] += x * (k * me.local[(size_t)b.headOf[v]]); } };
    for (size_t i = 0; i < s.w.size(); i++) sum((int)i, mclamp(s.w[i], -0.4f, 1.5f));
    static const int LOOK[2][4] = {{rawId("eyes_look_up_r"), rawId("eyes_look_down_r"), rawId("eyes_look_left_r"), rawId("eyes_look_right_r")}, {rawId("eyes_look_up_l"), rawId("eyes_look_down_l"), rawId("eyes_look_left_l"), rawId("eyes_look_right_l")}}, SHUT[2] = {rawId("eyes_closed_r"), rawId("eyes_closed_l")};
    const Vec3 see = rot(qy(s.gx) * qx(s.gy), Vec3(0, 0, -1)); const int K = 24; const f32 away = msat(acosf(mclamp(-see.z, -1.0f, 1.0f)) / 0.15f), slack = 0.016f * away;
    // 眼球轉開，凸起來的角膜會滑到眼皮底下。原本在眼球外面多遠（g）就至少還是那麼遠，再多留一點（slack）；眼皮邊緣收進眼球裡的那一圈也跟著推出來，不然皮膚和眼球的交界會往上退。看正前方什麼都不動
    auto keep = [&](const Eye& e, f32 g) { const f32 in = 0.03f * e.r; return g <= -in ? g - (g + in) * 0.92f * away * msat(g / (0.1f * e.r) + 2) : mmax(g, mlerp(-in, slack * e.r, msat((g + in) / in))); };
    for (int z = 0; z < 2; z++) {
        const Eye& e = eye[z]; const f32 shut = msat(s.shut[z]); sum(LOOK[z][0], msat(s.gy / 0.35f)); sum(LOOK[z][1], mclamp(-s.gy / 0.30f, 0.0f, 1.4f)); sum(LOOK[z][2], msat(s.gx / 0.5f)); sum(LOOK[z][3], msat(-s.gx / 0.5f));
        // 拉鍊：一欄一欄量上下眼皮的距離，閉眼的時候修正到剛好是「張開時的距離 ×（1 − 閉多少）」；別的表情讓它們疊過頭也在這裡拉開
        Vec2 open[K], fix[K]; auto X = [&](int i) { return mlerp(e.x0, e.x1, (i + 0.5f) / K); }; auto gapAt = [&](int i) { return edge(B, *e.up, X(i)) - edge(B, *e.lo, X(i)); };
        for (int i = 0; i < K; i++) open[i] = gapAt(i); sum(SHUT[z], shut);
        for (int pass = 0; pass < 6; pass++) {                                  // 頂開眼球之後邊緣會再錯開一點，所以多對幾次
        for (int i = 0; i < K; i++) { const Vec2 now = gapAt(i); fix[i] = Vec2(mmax(0.0f, open[i].x), open[i].y) * (1 - shut) - now; if (shut <= 0) fix[i].y = 0; }
        for (auto& q : e.e) {
            const f32 u = mclamp((me.p[q.v].x + d[q.v].x - e.x0) / (e.x1 - e.x0), 0.0f, 1.0f) * K - 0.5f; const int i = mclamp((int)floorf(u), 0, K - 2); const f32 t = msat(u - i); const Vec2 c = lerp(fix[i], fix[i + 1], t) * ((q.up ? 0.85f : -0.15f) * q.f); d[q.v] += Vec3(0, c.x, c.y);
            // 眼球把眼皮頂出來：原本離眼球表面多遠，移動之後至少還是那麼遠
            if (q.m < -0.25f * e.r) continue; const Vec3 x = me.p[q.v] + d[q.v] - e.c; const f32 l = len(x), need = ball(e, acosf(mclamp(dot(x, see) / l, -1.0f, 1.0f))) + keep(e, mmin(q.m, 0.14f * e.r)); if (l < need) d[q.v] += x * (need / l - 1);
        } }
    }
    const Mesh& m = B.m.mesh; parallelFor(fv.size(), [&](size_t k) { const u32 i = fv[k]; Vec3 x; for (u32 c = sd.off[i]; c < sd.off[i + 1]; c++) x += d[sd.id[c]] * sd.w[c]; p[i] = m.p[i] + x; }, 2048);
    for (auto& e : eye) for (auto& q : e.near) { const Vec3 x = p[q.first] - e.c; const f32 l = len(x), need = ball(e, acosf(mclamp(dot(x, see) / l, -1.0f, 1.0f))) + keep(e, q.second); if (l < need) p[q.first] = e.c + x * (need / l); }
    parallelFor(qn.size(), [&](size_t k) { const u32* q = &nq[k * 4]; qn[k] = cross(p[q[2]] - p[q[0]], p[q[3]] - p[q[1]]); }, 4096); parallelFor(nv.size(), [&](size_t k) { Vec3 x; for (u32 c = no[k]; c < no[k + 1]; c++) x += qn[ni[c]]; n[nv[k]] = norm(x); }, 4096);
    // 眉毛跟著皮膚走；睫毛還要跟著眼皮繞著眼球轉。眼皮蓋下來的時候邊緣自己也往下翻，所以多轉六成：閉上眼睛，睫毛是朝下的
    parallelFor((B.stuck.size() + 31) / 32, [&](size_t bl) { for (size_t k = bl * 32; k < mmin(B.stuck.size(), bl * 32 + 32); k++) {
        const Stuck& q = B.stuck[k]; Vec3 a, c; for (int z = 0; z < 3; z++) { const u32 i = B.fineOf[q.at.v[z]]; if (i == ~0u) { a += me.p[q.at.v[z]] * q.at.w[z]; c += (me.p[q.at.v[z]] + d[q.at.v[z]]) * q.at.w[z]; } else { a += m.p[i] * q.at.w[z]; c += p[i] * q.at.w[z]; } }
        Quat r; if (q.lash) { const Vec3 o = eye[a.x < 0].c, u = norm(a - o), v = norm(c - o), ax = cross(u, v); if (const f32 sn = len(ax); sn > 1e-5f) r = qaxis(ax / sn, 1.6f * atan2f(sn, dot(u, v))); } for (u32 i = q.v0; i < q.v0 + q.n; i++) { p[i] = c + rot(r, m.p[i] - a); if (q.lash) { n[i] = rot(r, m.n[i]); uv[i] = octEnc(rot(r, octDec(m.uv[i]))); } } } });
}
Vec3 FaceRig::moved(const HumanBuild& B, const Pin& at) const { Vec3 x; (void)B; for (int z = 0; z < 3; z++) x += d[at.v[z]] * at.w[z]; return x; }

// ───────────────────────────── 時間軸 ─────────────────────────────
bool FaceTrack::load(GenCtx& c, const Json& j, const std::string& where) {
    seed = j["seed"].isNum() ? (u32)j["seed"].i() : hashStr(j.str("id", "")); lively = j.boolean("blink", true); const Json& x = j["expression"]; if (x.isNull()) { FaceState s; if (s.add("smile", 1)) tracks.push_back({"smile", {{0, 0.12f, 0}}}); return true; } bool ok = true;      // 沒寫表情：一點點笑意。完全沒表情的臉看起來像在生氣；真的不要就寫 "expression": {}
    auto one = [&](const Json& k, f32 t, bool first, const std::string& at) {
        const f32 over = mmax(0.01f, k.f("over", 0.35f)); for (size_t i = 0; i < k.k.size(); i++) {
            const std::string& n = k.k[i]; if (n == "t" || n == "over" || n == "step" || n == "note" || n.rfind("//", 0) == 0) continue; k.a[i].used = true;
            if (n == "mouth") { const f32 st = mclamp(k.f("step", 0.15f), 0.04f, 2.0f); f32 u = t; const std::string say_ = k.a[i].str(); for (size_t b = 0; b < say_.size(); b++) { const char q = say_[b]; if (q == ' ' || q == ',') continue; const char* z = strchr(MOUTH, q); if (q != '-' && (!z || !q)) { size_t e = b + 1; while (e < say_.size() && ((u8)say_[e] & 0xC0) == 0x80) e++; c.error(at + ".mouth", "不認得口型「" + say_.substr(b, e - b) + "」；寫嘴巴的形狀，不是要說的話：a i u e o m f，和 -（放鬆）"); ok = false; break; } say.push_back({u + st * 0.5f, q == '-' ? -1 : (int)(z - MOUTH), st}); u += st; } say.push_back({u + st * 0.5f, -1, st}); continue; }
            if (!k.a[i].isNum()) { c.error(at + "." + n, "表情的強度要寫數字（0–1）"); ok = false; continue; } FaceState test; if (n != "talk" && !test.add(n, 1)) { c.error(at + "." + n, "不認得這個表情。" + FaceState::known()); ok = false; continue; }
            Track* r = nullptr; for (auto& q : tracks) if (q.name == n) r = &q; if (!r) { tracks.push_back({n, {}}); r = &tracks.back(); } const f32 v = k.a[i].f(); if (v > 1.5f || v < -0.5f) c.note(at + "." + n, strf("%g 太大；強度是 0–1，自然的大約 0.2–0.6", v)); r->k.push_back({t, v, first && t <= 0 ? 0.0f : over});
        } };
    if (x.isStr()) { FaceState s; if (!s.add(x.str(), 1)) { c.error(where + ".expression", "不認得這個表情。" + FaceState::known()); return false; } tracks.push_back({x.str(), {{0, 1, 0}}}); return true; }
    if (x.isObj()) { one(x, 0, true, where + ".expression"); return ok; }
    f32 last = -1e9f; for (size_t i = 0; i < x.size(); i++) { const Json& k = x[i]; const std::string at = strf("%s.expression[%zu]", where.c_str(), i); const f32 t = k.f("t", 0); if (t < last) { c.error(at + ".t", "時間要由小到大"); ok = false; } last = t; one(k, t, true, at); }
    std::stable_sort(say.begin(), say.end(), [](const Say& a, const Say& b) { return a.t < b.t; }); return ok;
}
void FaceTrack::at(f32 t, FaceState& s, bool alive) const {
    f32 talk = 0; for (auto& r : tracks) { f32 v = 0; for (auto& k : r.k) { if (k.over <= 0) { v = k.v; continue; } v = mlerp(v, k.v, smooth01((t - (k.t - k.over)) / k.over)); } if (r.name == "talk") talk += v; else if (fabsf(v) > 1e-4f) s.add(r.name, v); }
    auto mouth = [&](int shape, f32 k) { if (shape >= 0 && k > 1e-3f) s.add(std::string("mouth_") + MOUTH[shape], k); };
    // 口型一個接一個，前後兩個互相淡入淡出
    for (size_t i = 0; i < say.size(); i++) { const Say& a = say[i]; const f32 x = t - a.t; if (x < -a.step || x > a.step * 1.5f) continue; f32 l = a.step, r = i + 1 < say.size() ? mclamp(say[i + 1].t - a.t, 0.02f, a.step) : a.step; mouth(a.shape, x < 0 ? smooth01(1 + x / l) : 1 - smooth01(x / r)); }
    if (talk > 0.01f) {                                                       // 自動的說話：十二拍一句，後面幾拍停下來換氣
        const f32 st = 0.155f, u = t / st + hashf(seed + 5) * 40; const int k0 = (int)floorf(u); auto shape = [&](int k, f32* amp) { const int ph = (int)floorf(k / 12.0f), q = k - ph * 12, n = 7 + (int)(hash2(seed, (u32)ph) % 5); if (q >= n) return -1; const u32 h = hash2(seed + 77, (u32)k); *amp = 0.45f + 0.55f * hashf(h + 3); return (int)("0001122333344455566"[h % 19] - '0'); };
        for (int k = k0; k <= k0 + 1; k++) { f32 amp = 0; const int z = shape(k, &amp); mouth(z, talk * amp * (k == k0 ? 1 - smooth01(u - k0) : smooth01(u - k0))); } }
    if (!alive || !lively) return;
    const f32 o = hashf(seed + 11) * 97; auto wob = [&](int ch, f32 f) { return mmax(0.0f, noise1((t + o) * f, 300 + ch)); };      // 細微的動作：眉毛、嘴角偶爾動一下
    s.add("inner_brow_raiser", 0.10f * wob(0, 0.31f)); s.add("outer_brow_raiser", 0.09f * wob(1, 0.27f)); s.add("lip_corner_puller", 0.06f * wob(2, 0.23f)); s.add("lip_pressor", 0.10f * wob(3, 0.35f));
    auto wink = [&](f32 c) { const f32 x = t - c; return x < -0.08f || x > 0.20f ? 0.0f : x < 0 ? smooth01(1 + x / 0.08f) : x < 0.03f ? 1.0f : 1 - smooth01((x - 0.03f) / 0.17f); };
    f32 bl = 0; const f32 T = 3.7f; const int k0 = (int)floorf((t + o) / T); for (int k = k0 - 1; k <= k0 + 1; k++) { const u32 h = hash2(seed + 9, (u32)(k + 100)); const f32 c = (k + 0.12f + 0.76f * hashf(h)) * T - o; bl = mmax(bl, wink(c)); if (hashf(h + 1) < 0.15f) bl = mmax(bl, wink(c + 0.34f)); } for (f32 c : extra) bl = mmax(bl, wink(c));
    s.add("blink", mmax(bl, 0.07f));                                          // 平常的眼睛也不是張到最大
}
}  // namespace i2m
