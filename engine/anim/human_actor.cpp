// 走路的人：動作片段（kimodo）彎到路線上、腳踩在地上、手牽著東西、眼睛會看、衣服和頭髮會飄。
#include "clip.h"
#include "cloth.h"
#include "take.h"
#include "../gen/face.h"
#include "../gen/facelib.h"

namespace i2m {
namespace {

struct HumanActor : Actor {
    HumanBuild B; WalkClip clip; const World* W = nullptr; GenCtx* C = nullptr; Follow path; Rig rig; Pose cur; Cloth cl; PointCache hc; Mesh hm, bandM; HairDesc hd; std::vector<Vec3> hg, cp; std::string key; f32 evT = -1e9f; f32 gx = 0, gy = 0; SurfaceWrap fit; std::vector<Mat34> bm; FaceRig face; FaceTrack mood;
    struct Look { f32 t = 0; Vec3 at{0, 1.6f, -4}; bool world = false; std::string who, mark; const Actor* a = nullptr; f32 over = 1.1f; }; std::vector<Look> gaze; std::vector<Vec2> eyes, eyes2; static constexpr f32 EFPS = 30, ET0 = -4;      // eyes：看的方向（相對身體的偏航、俯仰），從 ET0 秒開始每 1/EFPS 秒一格；eyes2 是算到一半的
    struct Reach { Vec3 at, dir; std::vector<Vec3> tab; }; struct Hand : Reach { std::string near, mark; const Actor* a = nullptr; Vec3 at0, off; f32 follow = 0.5f; bool use = false, fixed = false; std::vector<Vec2> weight; Reach next; } hand[2]; f32 tabFps = 12; int rope0 = -1, ropeN = 0, pOver = -1, pUnder = -1, pShawl = -1; std::vector<int> pieceIdx; bool haveCloth = false; std::vector<int> shId; int shU = 0, shV = 0; static constexpr int SKX = 60, SKY = 66; static constexpr f32 SKH = 0.020f, SKX0 = -0.60f, SKY0 = -1.05f; mutable std::vector<f32> skZ; mutable f32 skT = -1e9f;      // shId：披肩的格子（頭髮要披在它外面）
    // 不走路線的時候（free）：照時間播放 Take，站在 at0、面向 turn0，或跟著 carrier（坐在車上）。SC：身高 / 預設身高；內部一律用預設身高的座標，輸出時才乘上去
    bool free = false, onFloor = false; Take take; Vec3 at0; f32 turn0 = 0, SC = 1; std::string on; const Actor* carrier = nullptr; Polyline pathS;
    int order() const override { return 1; }
    f32 bare = 0; f32 flr(f32 x, f32 z, f32 y) const { return W->floor(x * SC, z * SC, y * SC) / SC - bare; }      // bare：骨架站在鞋底上；沒穿鞋的人要低一個鞋底，腳掌才碰得到地
    // 腳底下這一小段（p 往後 a、往前 b）最高的地面。只看一個點的話，那一點落在石縫裡，腳就會陷下去再彈回來
    f32 under(Vec3 p, Vec3 f, f32 a, f32 b, f32 y) const { f = xz(f); f = len2(f) > 1e-6f ? norm(f) : Vec3(0, 0, -1); const int n = (int)ceilf((a + b) / 0.03f); f32 h = -1e9f; for (int i = 0; i <= n; i++) { const Vec3 q = p + f * mlerp(-a, b, (f32)i / n); h = mmax(h, flr(q.x, q.z, y)); } return h; }
    Xf spot(f32 t) const { Xf b(at0, qy(turn0)); if (!carrier) return b; Xf r = carrier->root(t); return Xf(r.p * (1 / SC) + rot(r.q, at0), norm(r.q * b.q)); }
    f32 rise(Vec3 p, f32 y) const { if (!onFloor) return 0; f32 h = 0; for (int k = 0; k < 5; k++) h += flr(p.x + (k == 1 ? 0.18f : k == 2 ? -0.18f : 0), p.z + (k == 3 ? 0.18f : k == 4 ? -0.18f : 0), y + 0.6f) / 5; return h - y; }
    Xf baseT(f32 t) const { if (!free) return base(path.dist(t)); Take::Frame f; take.at(t, f); Xf s = spot(t); Vec3 p = s.pt(f.mid); p.y += rise(p, s.p.y); return Xf(p, norm(s.q * qy(f.yaw))); }
    Vec3 at(int b) const { return B.m.skel.b[(size_t)b].at; }

    bool init(GenCtx& c, const Json& j, World& w, const std::string& where) override {
        W = &w; C = &c; if (!buildHuman(c, j, B, where)) return false; if (B.wear.empty()) buildDress(c, j, B, where); buildHairdo(c, j, B, where); rig.init(B.m.skel); key = shapeKey(j) + faceFiles(j, c.dir);
        SC = B.shape.me.sc; if (B.shape.me.young) cl.gravity /= SC; bare = B.shod || j.has("on") ? 0 : HUMAN_SOLE; path.sc = cl.sc = SC; free = !j.has("path"); if (free) lapMap(); envelope();
        if (free) {
            if (!take.load(c, j, w, B.m.skel, where, B.shape.me.young ? SC : 1)) return false; on = j.str("on", ""); const Json& a = j["at"]; if (!on.empty()) { Vec3 v = a.vec3(Vec3()); at0 = Vec3(v.x, v.y, -v.z); } else if (a.isArr() && a.size() == 2) { at0 = Vec3(a[0].f(), 0, a[1].f()); at0.y = w.ground ? w.floor(at0.x, at0.z, w.ground->height(at0.x, at0.z) + 0.3f) : 0; onFloor = true; } else { at0 = a.vec3(Vec3()); onFloor = j.boolean("ground", false); } at0 = at0 * (1 / SC); at0.y -= onFloor ? 0 : bare; turn0 = j.f("turn", 0) * DEG;
        } else {
        auto it = w.paths.find(j.str("path", "")); if (it == w.paths.end()) { c.error(where + ".path", "要寫走哪條路線（paths 裡的名字）"); return false; } path.line = &it->second; if (SC != 1) { std::vector<Vec3> q = it->second.p; for (auto& v : q) v = v * (1 / SC); pathS.build(q); path.line = &pathS; } path.start = j.f("start", 0) / SC; path.side = j.f("side", 0) / SC; if (j.has("speed")) path.speed = j["speed"].isNum() ? std::vector<Vec2>{{0, j.f("speed", 1.1f)}} : j["speed"].curve(); if (SC != 1) for (auto& v : path.speed) v.y /= SC;
        std::string err, md = j.str("motion", ""); if (md.empty()) { c.error(where + ".motion", "要寫動作片段的資料夾（kimodo 的輸出）"); return false; } if (!clip.load(motionDir(w.dir, md), B.m.skel, j.f("strideScale", 0.92f * (1 - 0.16f * B.shape.me.old)), &err)) { c.error(where + ".motion", err); return false; } survey();
        }
        if (j.has("gaze")) { const Json& Z = j["gaze"]; auto one = [&](const Json& k) { Look l; l.t = k.isObj() ? k.f("t", 0) : 0; const Json& a = k.isObj() ? k["at"] : k; if (k.isObj() && k.has("world")) { l.at = k["world"].vec3() * (1 / SC); l.world = true; } else if (a.isStr()) l.who = a.str(); else if (a.isArr()) { Vec3 v = a.vec3(); l.at = Vec3(v.x, v.y, -v.z) * (1 / SC); } if (k.isObj()) l.over = mmax(0.05f, k.f("over", l.over)); gaze.push_back(l); }; if (Z.isArr() && Z.size() && !Z[0].isNum()) for (auto& k : Z.a) one(k); else if (!Z.isArr() || Z.size()) one(Z); for (size_t i = 1; i < gaze.size(); i++) if (gaze[i].t < gaze[i - 1].t) { c.error(where + strf(".gaze[%zu].t", i), "時間要由小到大"); return false; } }
        const Json& H = j["hands"]; for (int s = 0; s < 2; s++) { const Json& h = H[s ? "right" : "left"]; Vec3 d = s ? Vec3(0.40f, 1.02f, 0.02f) : Vec3(-0.27f, 0.84f, 0.16f); hand[s].fixed = h.has("at"); if (h.has("at")) d = h["at"].vec3(); hand[s].at = Vec3(d.x, d.y, -d.z); hand[s].near = h.str("near", ""); if (h.has("offset")) { Vec3 v = h["offset"].vec3(); hand[s].off = Vec3(v.x, v.y, -v.z); } hand[s].follow = h.f("follow", 0.5f); hand[s].use = h.has("at") || h.has("near"); if (h.has("weight")) hand[s].weight = h["weight"].curve(); if (SC != 1) { hand[s].at = hand[s].at * (1 / SC); hand[s].off = hand[s].off * (1 / SC); } hand[s].at0 = hand[s].at; }
        if (B.wear.empty() && j.boolean("skirt", true)) { garments(c, j, where); haveCloth = true; }
        if (!extras(c, j, where) || !mood.load(c, j, where)) return false; face.init(B); for (size_t i = 1; i < gaze.size(); i++) if (hashf(hashStr(id) + (u32)i * 31u) < 0.7f) mood.blinkAt(gaze[i].t - 0.68f * gaze[i].over);
        mats = B.m.mats; hm = hairMesh(B.hair); hd = hairDesc(B.hair); return true;
    }
    // 模擬的快取認得的是形狀。動作另外記（motionKey）；顏色和表情不影響布和頭髮，不列進去，改了不必重算
    static std::string shapeKey(const Json& j) {
        static const char* SKIP[] = {"expression", "blink", "gaze", "hands", "motion", "pose", "path", "start", "side", "speed", "strideScale", "at", "turn", "on", "ground", "seat", "parts", "note", "skinTone", "lips", "blush"}; auto drop = [](const std::string& n) { if (n.size() >= 5 && (n.compare(n.size() - 5, 5, "Color") == 0 || n.compare(0, 5, "color") == 0)) return true; for (auto s : SKIP) if (n == s) return true; return false; };
        Json o = Json::obj(); for (size_t i = 0; i < j.k.size(); i++) if (!drop(j.k[i])) o.set(j.k[i], j.a[i]); if (o["wear"].isArr()) { Json w = Json::arr(); for (auto& g : j["wear"].a) { if (!g.isObj()) { w.push(g); continue; } Json q = Json::obj(); for (size_t i = 0; i < g.k.size(); i++) if (!drop(g.k[i])) q.set(g.k[i], g.a[i]); w.push(q); } o.set("wear", w); } return o.dump();
    }
    // 換零件：parts [{ model, on, at, turn, scale, mirror, sway }]，用 models 裡做好的一塊裝到身上，跟著那根骨頭動（角、尾巴、機械手、動物的頭）。
    // at 是從 on 那個點算起的 [右, 上, 前]（公尺），方向以 T 字站姿為準；mirror 在另一邊再裝一個左右相反的；sway 左右搖幾度（尾巴）
    struct Extra { const Model* m; int bone; Vec3 p; Mat34 xf, now; f32 sway, period; Vec3 tint; u32 seed; }; std::vector<Extra> ex;
    bool extras(GenCtx& c, const Json& j, const std::string& where) {
        const Json& E = j["parts"]; for (size_t i = 0; i < E.size(); i++) {
            const Json& q = E[i]; const std::string w = where + strf(".parts[%zu]", i); Extra e; e.m = c.model ? c.model(q["model"], w + ".model") : nullptr; if (!e.m) return false; e.tint = q.color("tint", Vec3(1)); e.seed = (u32)q.i("seed", (int)i + 1); e.sway = q.f("sway", 0) * DEG; e.period = mmax(0.2f, q.f("swayPeriod", 2.2f)); q.str("note", "");
            const Vec3 a = q["at"].vec3(Vec3()), t = q["turn"].isNum() ? Vec3(0, q["turn"].f(), 0) : q["turn"].vec3(Vec3()), sc = q["scale"].isNum() ? Vec3(q["scale"].f(1)) : q["scale"].vec3(Vec3(1)); std::string on = q.str("on", "head");
            for (int k = 0; k < (q.boolean("mirror", false) ? 2 : 1); k++) {
                const f32 g = k ? -1.0f : 1.0f; if (k) { const size_t z = on.size(); if (z > 2 && on[z - 2] == '.') on[z - 1] = on[z - 1] == 'R' ? 'L' : 'R'; else if (on.compare(0, 4, "Left") == 0) on = "Right" + on.substr(4); else if (on.compare(0, 5, "Right") == 0) on = "Left" + on.substr(5); }
                auto it = B.m.marks.find(on); e.bone = it != B.m.marks.end() ? it->second.bone : B.m.skel.find(on); if (e.bone < 0) { std::string all; for (auto& z : B.m.marks) all += (all.empty() ? "" : "、") + z.first; c.error(w + ".on", "身上沒有「" + on + "」；可以寫 " + all + "，或骨頭的名字（Head、LeftForeArm…）"); return false; }
                e.p = it != B.m.marks.end() ? it->second.p : at(e.bone); e.xf = mtrs(Vec3(g * a.x, a.y, -a.z), qy(g * t.y * DEG) * qx(t.x * DEG) * qz(g * t.z * DEG), Vec3(g * sc.x, sc.y, sc.z)); ex.push_back(e); }
        } return true;
    }
    std::vector<Rigid> rigids() const override { std::vector<Rigid> r; for (auto& e : ex) r.push_back({e.m, e.seed, e.tint, 7}); return r; }
    Mat34 rigid(int i) const override { return ex[(size_t)i].now; }
    // 軀幹到肩頭為止（T 字姿勢的手臂不能算，手放下之後那裡是空的）。bust：這個人自己的；bust0：標準身體的（裁衣服用）
    static f32 cutArms(f32 d, Vec3 p, f32 w) { return sd::smax(d, fabsf(p.x) - w, 0.025f); }
    f32 bust(Vec3 p) const { return cutArms(B.shape.own()(p), p, 0.150f * at(HB_ARMR).x / 0.1655f); }
    // 布用的：肩線也拿掉（手放下來，肩膀比 T 字低好幾公分），那一段換成綁在鎖骨上的膠囊
    // 大腿也拿掉：靜止時腿是直的，走路時腿往前往後，留著的話裙子會被兩截看不見的大腿根頂出一道台階（大腿有自己的膠囊）
    f32 bustCloth(Vec3 p) const { const Vec3 n = norm(Vec3(0.80f, 1, 0)); return sd::smax(sd::smax(bust(p), dot(Vec3(fabsf(p.x), p.y, 0) - Vec3(0.055f, at(HB_NECK1).y + 0.010f, 0), n), 0.020f), at(HB_LEGL).y - 0.045f - p.y, 0.040f); }
    // 把一個質點釘在皮膚上（p：這個人的 T 字座標）
    void pinSkin(u32 i, Vec3 p) {
        const Dummy& D = Dummy::get(); const BodyShape& me = B.shape.me; u32 t; Vec3 b; B.shape.own().exact(p, 1e9f, &t, &b); std::map<int, std::pair<f32, Vec3>> m; Vec3 on;
        for (int k = 0; k < 3; k++) { u32 v = D.cut[t * 3 + (size_t)k]; if (v >= D.part.size()) v = D.ring[mmin((size_t)v - D.part.size(), D.ring.size() - 1)]; const Skin4& s = me.b->skin[v]; for (int z = 0; z < 4; z++) { const f32 w = s.w[z] * b[k]; if (w <= 0) continue; const int j = s.j[z]; const Vec3 q = me.jt[j] + rot(me.c[j], me.p[v] - me.jb[j]); auto& e = m[j]; e.first += w; e.second += q * w; on += q * w; } }
        std::vector<std::pair<f32, int>> o; for (auto& e : m) o.push_back({e.second.first, e.first}); std::sort(o.rbegin(), o.rend()); Cloth::SkinPin s{}; s.i = i; s.n = mmin(8, (int)o.size()); f32 sum = 0; for (int k = 0; k < s.n; k++) sum += o[(size_t)k].first;
        for (int k = 0; k < s.n; k++) { const auto& e = m[o[(size_t)k].second]; s.bone[k] = o[(size_t)k].second; s.w[k] = e.first / sum; s.at[k] = e.second / e.first + (p - on); } cl.skinPins.push_back(s);
    }
    f32 bust0(Vec3 p) const { return cutArms(B.shape.trunk(p), p, 0.150f); }
    Vec3 mine(Vec3 p) const { return fit.pt(p, 255u & ~(u32)BP_HEAD); }         // 標準身體旁邊的一點（T 字）→ 這個人身體旁邊的同一點
    // ── 衣服的裁片 ──
    Vec3 ring(f32 th, f32 y, f32 off) const { const f32 yy = mmax(y, 0.905f + HUMAN_SOLE), zc = -0.010f - 0.024f * msmooth(0.95f, 1.08f, yy); f32 lo = 0.03f, hi = 0.45f; for (int k = 0; k < 20; k++) { f32 m = (lo + hi) * 0.5f; (bust0(Vec3(m * sinf(th), yy, zc - m * cosf(th))) < off ? lo : hi) = m; } return Vec3(lo * sinf(th), y, zc - lo * cosf(th)); }      // 離標準身體 off 的一圈；th：0 正前、+90° 她的右邊
    // 外裙剛裁好的時候是一個筒：每一排、每個方向上，筒壁離中間多遠。蓋在它外面的東西一開始就要擺在筒外——
    // 模擬只守得住裡外的次序，一開始就擺錯的（披肩的下半截原本插在裙子裡面）它翻不回來
    struct Wall { static constexpr int A = 72; std::vector<f32> y, r; f32 x0 = 0, z0 = 0;
        void build(const Vec3* p, int nu, int nv) { y.assign((size_t)nv, 0); r.assign((size_t)(nv * A), 0); x0 = z0 = 0; for (int i = 0; i < nu * nv; i++) { x0 += p[i].x / (f32)(nu * nv); z0 += p[i].z / (f32)(nu * nv); } for (int k = 0; k < nv; k++) for (int i = 0; i < nu; i++) { const Vec3 e = p[k * nu + i]; y[(size_t)k] += e.y / (f32)nu; const f32 a = (atan2f(e.x - x0, z0 - e.z) / TAU + 1) * A; for (int d = -1; d <= 2; d++) { f32& m = r[(size_t)(k * A + ((int)a + d) % A)]; m = mmax(m, len(Vec3(e.x - x0, 0, e.z - z0))); } } }
        f32 at(Vec3 p) const { if (y.empty() || p.y > y[0]) return 0; size_t k = 0; while (k + 2 < y.size() && y[k + 1] > p.y) k++; const f32 u = msat((y[k] - p.y) / mmax(1e-5f, y[k] - y[k + 1])), a = (atan2f(p.x - x0, z0 - p.z) / TAU + 1) * A; const size_t i = (size_t)a % A, i2 = (i + 1) % A; const f32 v = a - floorf(a); return mlerp(mlerp(r[k * A + i], r[k * A + i2], v), mlerp(r[(k + 1) * A + i], r[(k + 1) * A + i2], v), u); }
        Vec3 out(Vec3 p, f32 g) const { const f32 R = at(p); const Vec3 d(p.x - x0, 0, p.z - z0); const f32 l = len(d); return R > 0 && l < R + g && l > 1e-4f ? p + d * ((R + g) / l - 1) : p; }                 // 往外推
        Vec3 slide(Vec3 p, f32 g) const { const f32 s = p.z < z0 ? -1.0f : 1.0f; for (int e = 0; e < 4; e++) { const f32 R = at(p) + g, d = R > g ? R * R - sq(p.x - x0) : 0; if (d > 0) p.z = z0 + s * mmax(fabsf(p.z - z0), sqrtf(d)); } return p; }      // 只往前後推（披肩左右的寬度不變）
    } wall;
    void garments(GenCtx& c, const Json& j, const std::string& where) {
        Model& M = B.m; const f32 G = HUMAN_SOLE, K = c.num(j, "clothDetail", 1, 0.3f, 3, where); const Dummy& D = Dummy::get(); const BodyShape& me = B.shape.me; fit.build(D.t, me.tpose(), D.tri, D.part);
        auto rt = [&](const char* n) { const auto& z = me.b->sizes[(size_t)me.b->find(me.b->sizes, n)]; return me.size(z) * me.k / D.b.size(z); }; const f32 FW = rt("hips"), FL = (at(HB_HIPS).y - G) / (D.b.jt[HB_HIPS].y - G);      // 臀圍、腿長是標準身體的幾倍：裙子的布跟著放大
        // 上身的洋裝有褶子、腰帶，有的地方鼓得比披肩的間隙還高：每個方向、每個高度多出來多少，從碰撞的表面加上去（腰線以下是裙子，不加）
        { std::vector<f32> h(72 * 40, 0); const f32 LIM = 0.0215f; for (size_t v = 0; v < M.mesh.p.size(); v++) { const Vec3 q = M.mesh.p[v]; const int k = M.mats[M.mesh.aux[v] & 255].kind; if (k == K_SKIN || k == K_EYE || k == K_HAIR || fabsf(q.x) > 0.17f || q.y < 1.10f + G || q.y > 1.495f + G) continue; const f32 d = bustCloth(q) - LIM; if (d <= 0 || d > 0.03f) continue; const int a = (int)((atan2f(q.x, -q.z) / TAU + 1) * 72) % 72, y = (int)((q.y - 1.10f - G) * 100); if (y >= 0 && y < 40) h[(size_t)(y * 72 + a)] = mmax(h[(size_t)(y * 72 + a)], d); }
          const auto o = h; for (int y = 0; y < 40; y++) for (int a = 0; a < 72; a++) for (int e = -1; e <= 1; e++) for (int f = -2; f <= 2; f++) if (y + e >= 0 && y + e < 40) h[(size_t)(y * 72 + a)] = mmax(h[(size_t)(y * 72 + a)], o[(size_t)((y + e) * 72 + (a + f + 72) % 72)]);
          cl.torso = [this, h, G](Vec3 p) { f32 d = bustCloth(p); const f32 y = (p.y - 1.10f - G) * 100 - 0.5f; if (y <= -1 || y >= 39 || d > 0.12f) return d; const f32 a = (atan2f(p.x, -p.z) / TAU + 1) * 72 - 0.5f; const int a0 = (int)a, y0 = (int)floorf(y); auto H = [&](int i, int k) { return k < 0 || k > 39 ? 0.0f : h[(size_t)(k * 72 + i % 72)]; }; return d - mlerp(mlerp(H(a0, y0), H(a0 + 1, y0), a - a0), mlerp(H(a0, y0 + 1), H(a0 + 1, y0 + 1), a - a0), y - y0); }; }
        cl.hipBone = HB_HIPS;
        { Cloth::Spine& S = cl.spine; const int SB[4] = {HB_HIPS, HB_SPINE1, HB_SPINE2, HB_CHEST}, NL = 84; for (int k = 0; k < 4; k++) S.bone[k] = SB[k]; S.y0 = 0.76f; S.w.assign((size_t)NL * 4, 0); const std::vector<Vec3> tp = me.tpose();
          for (size_t v = 0; v < tp.size(); v++) if (D.part[v] != BP_HEAD && fabsf(tp[v].x) < 0.15f) { const int y = (int)((tp[v].y - S.y0) / S.h + 0.5f); if (y < 0 || y >= NL) continue; for (int n = 0; n < 4; n++) { const int b = me.b->skin[v].j[n]; int k = 3; for (int e = 0; e < 3; e++) if (b == SB[e]) k = e; for (int q = b; q >= 0 && k == 3; q = B.m.skel.b[(size_t)q].parent) { if (q == HB_CHEST) break; if (q == HB_LEGL || q == HB_LEGR) k = 0; } S.w[(size_t)(y * 4 + k)] += me.b->skin[v].w[n]; } }      // 腿算在骨盆，脖子和手臂算在胸口
          for (int y = 0; y < NL; y++) { f32* w = &S.w[(size_t)y * 4]; const f32 t = w[0] + w[1] + w[2] + w[3]; if (t > 1e-3f) for (int k = 0; k < 4; k++) w[k] /= t; else if (y) memcpy(w, w - 4, 16); else w[0] = 1; }
          for (int e = 0; e < 3; e++) { const auto o = S.w; for (int y = 1; y + 1 < NL; y++) for (int k = 0; k < 4; k++) S.w[(size_t)(y * 4 + k)] = 0.25f * o[(size_t)(y * 4 + k - 4)] + 0.5f * o[(size_t)(y * 4 + k)] + 0.25f * o[(size_t)(y * 4 + k + 4)]; } }
        u32 under = c.slot(M, j.str("underMat", "petticoat"), where), over = c.slot(M, j.str("dressMat", "dress"), where), sash = c.slot(M, j.str("sashMat", "sash"), where), gz = c.slot(M, j.str("shawlMat", "gauze"), where);
        const f32 yw = 1.100f + G; auto pin = [&](int i, int bone, Vec3 a) { cl.pins.push_back({(u32)i, bone, a, 1}); };
        // 裙子：一圈平均放寬（像很多片拼起來的），所以原長用「圓錐面上的距離」算，不是平面裁片。th：0 正前、+90° 她的右邊
        const f32 slit = j.f("slitFrom", 0.34f);
        auto skirt = [&](const char* name, u32 mat, int pleats, int nv, f32 L, f32 w0, f32 w1, f32 off0, f32 off1, f32 flare, bool closed, f32 a0, f32 span, f32 cut, f32 drag, f32 off) {
            const int nu = pleats * 4 + 1; auto V = [=](int k) { return (f32)k / (nv - 1); };
            auto edge = [=](f32 v) { return cut * powf(msat((v - 0.12f) / 0.88f), 2.3f); };                                                        // 前片的邊往左收的角度（只擠前面那一段的格線）
            auto th = [=](int i, int k) { f32 u = (f32)i / (nu - 1), e = closed ? 0.0f : edge(V(k)); return a0 - (span * u + e * powf(1 - msat(u / 0.55f), 1.25f)); };
            auto rad = [=](f32 v) { return FW * mlerp(w0, w1, powf(v, 0.9f)) / span; };
            auto rest = [=](int i, int k, int i2, int k2) { f32 v = (V(k) + V(k2)) * 0.5f; return sqrtf(sq((th(i, k) - th(i2, k2)) * rad(v)) + sq((V(k) - V(k2)) * L * FL)); };
            auto pat = [=](int i, int k) { return Vec2((a0 - th(i, k)) * rad(0.6f), V(k) * L); };
            // 布比身體寬，多出來的一開始就摺成褶子，剛好用完。擺成平的一圈的話，被壓扁的布第一格就炸開，變成一團亂皺
            std::vector<Vec3> flat((size_t)(nu * nv)); parallelFor((size_t)nv, [&](size_t k) { const f32 v = V((int)k); for (int i = 0; i < nu; i++) flat[k * (size_t)nu + (size_t)i] = ring(th(i, (int)k), yw - v * L * 0.985f, (off0 + off1) * 0.5f + 0.010f * mmin(1.0f, (f32)k / 5.0f) + flare * powf(v, 0.85f)); });
            // 換到這個人身上。兩腿中間的點有的跟左腿、有的跟右腿，位移差一截，中線會裂開；所以把位移沿著一圈、上下抹平
            std::vector<Vec3> to(flat.size()), t2; parallelFor(flat.size(), [&](size_t i) { to[i] = mine(flat[i]) - flat[i]; }, 64);
            for (int it = 0; it < 6; it++) { t2 = to; const int R = nu - 1, h = mmax(1, R / 36); parallelFor((size_t)nv, [&](size_t kk) { const int k = (int)kk; for (int i = 0; i < nu; i++) { Vec3 m; for (int e = -h; e <= h; e++) m += t2[(size_t)(k * nu + (i % R + e + R) % R)]; const Vec3 a = m / (f32)(2 * h + 1), up = t2[(size_t)(mmax(k - 1, 0) * nu + i)], dn = t2[(size_t)(mmin(k + 1, nv - 1) * nu + i)]; to[kk * (size_t)nu + (size_t)i] = a * 0.6f + (up + dn) * 0.2f; } }); }
            auto pos = [&](int i, int k) {
                const f32 v = V(k); const int a = mmax(i - 1, 0), b = mmin(i + 1, nu - 1); auto f = [&](int e) { return flat[(size_t)(k * nu + e)]; }; const Vec3 p = f(i); const f32 full = fabsf(th(b, k) - th(a, k)) * rad(v) / (f32)(b - a), has = len(f(b) - f(a)) * FW / (f32)(b - a);
                static const f32 Z[4] = {0, 1, 0, -1}; const f32 fold = mlerp((off1 - off0) * 0.5f, mmin(0.013f, sqrtf(mmax(0.0f, sq(full) - sq(has)))), msmooth(0.0f, 0.08f, v)); return p + to[(size_t)(k * nu + i)] + norm(Vec3(p.x, 0, p.z + 0.010f)) * (Z[i & 3] * fold); };
            auto id = cl.grid(name, mat, nu, nv, false, pos, pat, nullptr, drag, 4.0e-6f, 1.6e-4f, off, 1, rest); if (!closed) for (int k = 0; k < (int)(nv * slit); k++) cl.sew(id[(size_t)(k * nu)], id[(size_t)(k * nu + nu - 1)]);      // 開衩從 slit 開始，上面縫起來
            if (closed) { for (int k = 0; k < nv; k++) cl.sew(id[(size_t)(k * nu)], id[(size_t)(k * nu + nu - 1)]); }
            for (int k = 0; k < 4; k++) for (int i = 0; i < nu; i++) { int q = id[(size_t)(k * nu + i)]; if (k < 2) pin(q, HB_SPINE1, cl.x[(size_t)q]); cl.nocol[(size_t)q] = 1; }
            // 橫的方向，隔幾欄的兩點直線距離不能短於布長的幾成。一般的褶子碰不到；沒有它，走久了褶子會越捲越緊，兩層一起捲成一捲蛋捲，再也打不開
            for (auto& e : {std::pair<int, f32>{5, 0.40f}, {10, 0.32f}, {20, 0.26f}}) for (int k = nv / 7; k < nv; k++) for (int i = 0; i < (closed ? nu - 1 : nu - e.first); i++) { const int b = i + e.first; cl.struts.push_back({(u32)id[(size_t)(k * nu + i)], (u32)id[(size_t)(k * nu + (b < nu ? b : b - nu + 1))], (b < nu ? rest(i, k, b, k) : span * rad(V(k)) * e.first / (nu - 1)) * e.second}); }
            cl.pieces.back().self = 0.0120f; return (int)cl.pieces.size() - 1;
        };
        pUnder = skirt("襯裙", under, (int)(42 * K), (int)(66 * K), j.f("underLength", 0.985f), 1.15f, 2.75f, 0.002f, 0.007f, 0.105f, true, PI, TAU, 0, 2.8f, 0.004f);      // 接縫在背後
        pOver = skirt("外裙", over, (int)(54 * K), (int)(68 * K), j.f("skirtLength", 0.915f), 1.55f, 2.95f, 0.0095f, 0.0195f, 0.150f, false, j.f("slitAt", 92) * DEG, 360 * DEG, j.f("skirtCut", 74) * DEG, 3.0f, 0.016f); cl.order.push_back({pUnder, pOver}); wall.build(&cl.x[cl.pieces[(size_t)pOver].v0], cl.pieces[(size_t)pOver].nu, cl.pieces[(size_t)pOver].nv);
        { cl.hold.resize(cl.x.size(), 0); const ClothPiece &o = cl.pieces[(size_t)pOver], &u = cl.pieces[(size_t)pUnder]; f32 kf = j.f("skirtCalm", 16.0f); for (size_t i = 0; i < o.vn; i++) { f32 a = (f32)(i % (size_t)o.nu) / (o.nu - 1), b = (f32)(i / (size_t)o.nu) / (o.nv - 1); cl.hold[o.v0 + i] = kf * msmooth(0.0f, 0.10f, a) * msmooth(0.66f, 0.48f, a) * msmooth(0.10f, 0.35f, b); } for (size_t i = 0; i < u.vn; i++) cl.hold[u.v0 + i] = kf * 0.35f; }      // 外裙的前片與襯裙；背後那一片留給風
        if (f32 st = j.f("skirtStiff", 1.0f); st > 0) { auto fr = [](f32 a) { return msmooth(0.72f, 0.50f, a); }; cl.stiffen(pOver, (int)(8 * K), [=](f32 a) { return st * mlerp(0.70f, 0.90f, fr(a)); }); cl.stiffen(pOver, (int)(20 * K), [=](f32 a) { return st * mlerp(0.40f, 0.80f, fr(a)); }); cl.stiffen(pUnder, (int)(8 * K), [=](f32) { return st * 0.88f; }); cl.stiffen(pUnder, (int)(20 * K), [=](f32) { return st * 0.78f; }); }
        if (j.boolean("shawl", true)) shawl(gz, K, G);
        if (j.boolean("sash", true)) {
            const f32 ka = -40 * DEG; Vec3 kn = mine(ring(ka, 1.092f + G, 0.036f));                                                                               // 結在她的左前方
            { int nu = 9, nv = (int)(40 * K); f32 L = 0.56f; auto id = cl.grid("腰巾垂尾", sash, nu, nv, false, [&](int i, int k) { f32 z = (i % 2 ? 0.006f : -0.004f) * (k < 6 ? 1 : 0.4f); Vec3 o = norm(xz(kn)), sd = cross(Vec3(0, 1, 0), o); return wall.out(kn + sd * ((i - 4) * (0.0055f + 0.006f * mmin(1.0f, k / 14.0f))) + o * (z + 0.012f + 0.02f * mmin(1.0f, k / 10.0f)) + Vec3(0, -L * k / (nv - 1), 0), 0.036f * msmooth(0, 6, (f32)k)); }, [&](int i, int k) { return Vec2(i * 0.0140f, L * k / (nv - 1)); }, nullptr, 2.6f, 2e-7f, 4e-6f, 0.030f, 2); { const int me = (int)cl.pieces.size() - 1; cl.order.push_back({pOver, me, false}); if (pShawl >= 0) cl.order.push_back({pShawl, me, false, 1u << 2}); } for (int k = 0; k < 3; k++) for (int i = 0; i < nu; i++) { int q = id[(size_t)(k * nu + i)]; if (k < 2) pin(q, HB_SPINE1, cl.x[(size_t)q]); cl.nocol[(size_t)q] = 1; } }
            // 斜垂到右邊的那一束：一串粗質點，算圖時掃成有褶的帶子
            ropeN = 46; std::vector<Vec3> ctl = {kn, ring(-14 * DEG, 1.050f + G, 0.040f), ring(18 * DEG, 0.985f + G, 0.038f), ring(55 * DEG, 0.915f + G, 0.036f), ring(95 * DEG, 0.890f + G, 0.036f), ring(138 * DEG, 0.955f + G, 0.038f), ring(180 * DEG, 1.050f + G, 0.036f), ring(205 * DEG, 1.100f + G, 0.022f)}; for (size_t i = 1; i < ctl.size(); i++) ctl[i] = mine(ctl[i]); std::vector<Vec3> pp; f32 len0 = 0; for (int i = 0; i < ropeN; i++) { const f32 u = (f32)i / (ropeN - 1); const Vec3 a = sampleCurve(ctl, u); if (i) len0 += dist(a, sampleCurve(ctl, (f32)(i - 1) / (ropeN - 1))); pp.push_back(wall.out(a, mlerp(0.030f, 0.016f, msmooth(0.50f, 0.65f, u)))); }
            rope0 = (int)cl.x.size(); auto id = cl.grid("腰巾", sash, 1, ropeN, false, [&](int, int k) { return pp[(size_t)k]; }, [&](int, int k) { return Vec2(0, len0 * k / (ropeN - 1)); }, nullptr, 0.6f, 0, 1e-6f, 0.026f, 0); { const int me = (int)cl.pieces.size() - 1; cl.order.push_back({pOver, me, false}); cl.belt.rope = me; cl.belt.hip = HB_HIPS; if (pShawl >= 0) { cl.order.push_back({pShawl, me, false, 3u << 2}); } cl.belt.side.assign(cl.x.size(), 0); for (size_t i = 0; i < cl.x.size(); i++) cl.belt.side[i] = cl.piece[i] == pShawl ? cl.zone[i] == 1 ? 1 : cl.zone[i] ? -1 : 0 : cl.piece[i] == pOver || cl.piece[i] == pUnder ? -1 : 0; }      /* 裙子和披肩的前片束在腰巾底下，披肩的後片披在外面 */ for (int i = 0; i < ropeN; i++) cl.thick[(size_t)(rope0 + i)] = 0.020f; for (int k : {0, 1, ropeN - 2, ropeN - 1}) { pin(id[(size_t)k], HB_SPINE1, pp[(size_t)k]); cl.nocol[(size_t)id[(size_t)k]] = 1; }
            for (int k = 8; k <= ropeN - 10; k += 4) cl.pins.push_back({(u32)id[(size_t)k], HB_HIPS, pp[(size_t)k], 0.020f});
            bandM = bandTopo(sash); knot(sash, kn);
        }
        // 身體的碰撞膠囊。手腳照這個人自己的皮膚量：軸線走在截面的正中間（小腿肚往後凸），兩端的半徑剛好包住
        const std::vector<Vec3> tp = me.tpose(); auto limb = [&](int bone, int k, Vec3 a, Vec3 b, f32 from) {
            std::vector<std::pair<f32, Vec3>> q; const Vec3 u = b - a; for (size_t v = 0; v < tp.size(); v++) { const Skin4& w = me.b->skin[v]; int z = 0; for (int n = 1; n < 4; n++) if (w.w[n] > w.w[z]) z = n; const int j2 = w.j[z]; if (j2 != bone && (j2 < HB_TWIST || (j2 - HB_TWIST) / 3 != k)) continue; const f32 t = dot(tp[v] - a, u) / dot(u, u); if (t >= from && t <= 1) q.push_back({t, tp[v] - a - u * t}); }
            Box3 e0, e1; for (auto& x : q) { if (x.first < mmax(0.45f, from + 0.25f)) e0.add(x.second); if (x.first > 0.75f) e1.add(x.second); } const Vec3 c0 = e0.center(), c1 = e1.center(); f32 r1 = 0.015f; for (auto& x : q) if (x.first > 0.85f) r1 = mmax(r1, len(x.second - lerp(c0, c1, x.first))); f32 r0 = r1; for (auto& x : q) if (x.first < 0.85f) r0 = mmax(r0, (len(x.second - lerp(c0, c1, x.first)) - r1 * x.first) / (1 - x.first)); cl.caps.push_back({bone, a + c0, b + c1, r0 + 0.002f, r1 + 0.002f}); };
        for (int s = 0; s < 2; s++) { f32 g = s ? 1.0f : -1.0f; int sh = s ? HB_SHOULDERR : HB_SHOULDERL, lg = s ? HB_LEGR : HB_LEGL; Vec3 A = at(sh + 1), E = at(sh + 2), H = at(sh + 3), P = at(lg), N = at(lg + 1), F = at(lg + 2), T = at(lg + 3); auto V = [&](f32 x, f32 y, f32 f) { return mine(Vec3(g * x, y + G, -f)); };
            cl.caps.push_back({sh, V(0.025f, 1.505f, -0.022f), V(0.150f, 1.452f, -0.016f), 0.046f, 0.040f}); limb(sh + 1, s ? 2 : 0, A, E, 0.22f); limb(sh + 2, s ? 3 : 1, E, H, 0); { const int f = s ? HB_FINGERR : HB_FINGERL; const Vec3 kn = at(f + 6), tp = at(f + 8); cl.caps.push_back({sh + 3, H, kn, 0.026f, 0.022f}); cl.caps.push_back({sh + 3, kn, tp + (tp - kn) * 0.4f, 0.020f, 0.011f}); }
            for (int k = 0; k < 3; k++) { /* 大腿、小腿、腳掌：兩腳交錯的時候，襯裙的下襬不會被夾在中間 */ if (s) cl.webs[(size_t)k].b = (int)cl.caps.size() + k; else cl.webs.push_back({(int)cl.caps.size() + k, 0, 0.8f}); }
            limb(lg, s ? 6 : 4, P, N, 0.16f); limb(lg + 1, s ? 7 : 5, N, F, 0); limb(lg + 2, -1, F, T, 0); for (f32* r : {&cl.caps.back().ra, &cl.caps.back().rb}) *r += 0.004f; { Box3 e; for (size_t v = 0; v < tp.size(); v++) { const Skin4& w = me.b->skin[v]; int z = 0; for (int n = 1; n < 4; n++) if (w.w[n] > w.w[z]) z = n; if (w.j[z] == lg + 2 && tp[v].z > F.z) e.add(tp[v]); } const Vec3 c = e.center(); cl.caps.push_back({lg + 2, Vec3(c.x, F.y + 0.010f, F.z + 0.006f), Vec3(c.x, e.lo.y + 0.034f, e.hi.z - 0.030f), 0.046f, 0.036f}); }      /* 腳跟：往後凸，抬腳時襯裙的下襬從這裡刮過去 */  cl.caps.push_back({lg + 3, T, T + Vec3(0, 0, -0.05f), 0.036f, 0.026f}); }
        cl.caps.push_back({HB_NECK1, at(HB_NECK1), at(HB_HEAD), 0.056f, 0.052f}); cl.finish();
    }
    void shawl(u32 mat, f32 K, f32 G) {
        const f32 sp = 0.0165f / K, X1 = 0.565f, UP = 0.055f, Vf = 0.84f, Vb = 1.04f, XC = X1 - 0.040f; int nu = 2 * (int)(X1 / sp) + 1, jf = (int)(Vf / sp), jb = (int)(Vb / sp), nv = jf + jb + 1, mid = nu / 2; auto X = [=](int i) { return (i - mid) * sp; }; auto Vv = [=](int k) { return (k - jf) * sp; };
        auto r = [](f32 x) { return mlerp(0.285f, 0.150f, msat((x - 0.285f) / 0.29f)); };
        auto lo = [=](f32 x) { const f32 a = fabsf(x); return a > 0.285f ? -r(a) : x < 0 ? -jf * sp : mmax(-jf * sp, -0.50f - 0.55f * mmax(0.0f, 0.20f - a)); }; auto hi = [=](f32 x) { const f32 a = fabsf(x); return a <= 0.46f ? mmin(jb * sp, Vb - 0.10f * sq(a / 0.46f)) : r(a); };      // 前後的下襬（袖子那一段是要縫起來的邊）
        auto keep = [=](int i, int k) { const f32 a = fabsf(X(i)), v = Vv(k); if (a < 0.080f && v < 0.045f) return false; return v >= lo(X(i)) - sp * 0.5f && v <= hi(X(i)) + sp * 0.5f; };
        // 最靠近邊線的那一排剛好放在線上，附近四排跟著分攤；不然下襬和袖子的縫線會照格子一階一階的
        auto Vw = [=](int i, int k) { const f32 x = X(i), v = Vv(k); f32 d = 0; auto near = [&](f32 e) { const f32 q = roundf(e / sp) * sp; d += (e - q) * mmax(0.0f, 1 - fabsf(v - q) / (sp * 5)); }; near(lo(x)); near(hi(x)); if (const f32 a = fabsf(x); a > 0.285f && a <= 0.46f) near(r(a)); return v + d; };
        const std::vector<Vec2> top = {{0, 1.500f}, {0.08f, 1.522f}, {0.13f, 1.506f}, {0.18f, 1.505f}, {0.30f, 1.497f}, {0.46f, 1.487f}, {0.66f, 1.489f}}, th = {{0, 0.085f}, {0.08f, 0.080f}, {0.15f, 0.070f}, {0.22f, 0.062f}, {0.66f, 0.048f}};
        auto pos = [=](int i, int k) { f32 x = X(i), a = fabsf(x), v = Vw(i, k), z0 = lut(th, a), y0 = lut(top, a) + G, ar = z0 * PI * 0.5f, s = msign(v), av = fabsf(v); if (a > XC) { f32 ph = v / r(a) * PI; return Vec3(x, 1.4390f + G + 0.052f * cosf(ph), 0.013f + 0.052f * sinf(ph)); } f32 z, y; if (av < ar) { z = z0 * sinf(av / z0); y = y0 - z0 * (1 - cosf(av / z0)); } else { z = z0; y = y0 - z0 - (av - ar); } f32 wide = a < 0.24f ? 0.142f : a < 0.30f ? mlerp(0.142f, z0, (a - 0.24f) / 0.06f) : z0; z = mlerp(z, mmax(z, wide), msmooth(0.03f, 0.22f, av)); if (a > 0.285f && av < r(a) + 0.03f) z *= 1 - 0.85f * msmooth(r(a) * 0.55f, r(a), av); return Vec3(x, y, s * z + 0.012f); };
        auto id = cl.grid("披肩", mat, nu, nv, false, [&](int i, int k) { const Vec3 p = mine(pos(i, k)); return fabsf(X(i)) > 0.285f && fabsf(Vv(k)) < r(fabsf(X(i))) + 0.03f ? p : wall.slide(p, Vv(k) >= 0 ? 0.036f : 0.012f); }, [=](int i, int k) { return Vec2(X(i), Vw(i, k)); }, keep, 6.5f, 3.0e-6f, 1.2e-4f, 0.0275f, 1); auto I = [&](int i, int k) { return id[(size_t)(k * nu + i)]; }; pShawl = (int)cl.pieces.size() - 1; cl.pieces.back().self = 0.0120f; cl.order.push_back({pOver, pShawl}); cl.order.push_back({pUnder, pShawl});
        for (int k = 0; k < nv; k++) for (int i = 0; i < nu; i++) if (const int q = I(i, k); q >= 0) { const f32 a = fabsf(X(i)), v = Vv(k); cl.zone[(size_t)q] = a > 0.285f && fabsf(v) <= r(a) + 0.02f ? 0 : v >= 0 ? 1 : X(i) < 0 ? 2 : 3; }      // 分區：0 袖子、1 後片、2 左前片、3 右前片
        for (int i = 0; i < nu; i++) { f32 a = fabsf(X(i)); if (a <= 0.285f) continue; int kf = 0; while (kf < jf && I(i, kf) < 0) kf++; int kb = mmin(nv - 1, jf + (jf - kf)); while (kb > jf && I(i, kb) < 0) kb--; cl.sew(I(i, kf), I(i, kb)); }
        SdfFn tr = [&](Vec3 p) { return B.shape.own()(p); };
        for (int k = 0; k < nv; k++) for (int i = 0; i < nu; i++) { int q = I(i, k); if (q < 0) continue; f32 x = X(i), a = fabsf(x), v = Vv(k); if (a > XC) cl.pins.push_back({(u32)q, x > 0 ? HB_FOREARMR : HB_FOREARML, cl.x[(size_t)q] - Vec3(x > 0 ? UP : -UP, 0, 0), 1}); else if (a < 0.150f && a > 0.080f && v > -0.074f && v < 0.046f) { Vec3 p = toSurface(tr, cl.x[(size_t)q], 0.0270f); pinSkin((u32)q, p); cl.x[(size_t)q] = p; } else if (a <= 0.080f && v < 0.062f) { Vec3 p = toSurface(tr, cl.x[(size_t)q], 0.0225f); pinSkin((u32)q, p); cl.x[(size_t)q] = p; } }
        for (int k = 0; k < nv; k++) for (int i = 0; i < nu; i++) { int q = I(i, k); f32 x = X(i), a = fabsf(x), v = Vv(k); if (q < 0 || a < 0.150f || a > XC || fabsf(v) > 0.026f) continue; int sh = x > 0 ? HB_SHOULDERR : HB_SHOULDERL; Vec3 p = cl.x[(size_t)q]; if (a < 0.250f) continue; p.x -= x > 0 ? UP : -UP; cl.pins.push_back({(u32)q, a - UP < 0.43f ? sh + 1 : sh + 2, p, 0.030f}); }
        for (size_t i = 0; i < cl.x.size(); i++) if (cl.pieces[(size_t)cl.piece[i]].name == "披肩" && cl.pat[i].x > 0 && cl.pat[i].x < 0.285f && cl.pat[i].y < 0) cl.drag[i] *= 0.35f;      // 右前片重一點，不要被風掀到手上
        shId = id; shU = nu; shV = nv;
        // 捲起來的袖口
        for (int s = 0; s < 2; s++) { f32 g = s ? 1.0f : -1.0f; Mesh m; const int A = 56, C = 14; Vec3 o(g * (X1 - 0.005f - UP), 1.4390f + G, 0.013f); for (int i = 0; i < A; i++) for (int k = 0; k < C; k++) { f32 a = TAU * i / A, b = TAU * k / C, wv = 0.35f * sinf(a * 3 + 1 + s) + 0.25f * sinf(a * 5 + 2), rr = 0.0125f * (1 + 0.22f * sinf(b * 3 + a * 2.0f + wv * 3) + 0.12f * sinf(b * 5 - a * 3)); Vec3 d(0, cosf(a), sinf(a)); m.vert(o + d * (0.0505f + 0.0045f * sinf(a * 2 + s) + rr * cosf(b)) + Vec3(g * (rr * 1.65f * sinf(b) + 0.004f * sinf(a * 3 + 0.5f)), 0, 0), Vec3(0, 1, 0), Vec2(a * 0.05f, b * 0.014f), 0x00ffffff, packAux(mat)); } for (int i = 0; i < A; i++) for (int k = 0; k < C; k++) { u32 a = (u32)(i * C + k), b = (u32)(i * C + (k + 1) % C), c2 = (u32)(((i + 1) % A) * C + (k + 1) % C), d = (u32)(((i + 1) % A) * C + k); if (s) m.quad(a, b, c2, d); else m.quad(a, d, c2, b); } for (auto& p : m.p) p = mine(p); m.smoothNormals(); m.setColor(Vec3(1)); const int fb = s ? HB_FOREARMR : HB_FOREARML; for (size_t i = 0; i < m.p.size(); i++) { m.p[i] = B.shape.toBindRigid(fb, m.p[i]); m.n[i] = rot(conj(B.shape.me.c[fb]), m.n[i]); } Skin4 k4; k4.j[0] = k4.j[1] = k4.j[2] = k4.j[3] = (u16)fb; m.skin.assign(m.p.size(), k4); B.m.mesh.append(m); }
    }
    void knot(u32 mat, Vec3 k) {                                              // 腰巾的結：兩股互相繞的布
        Vec3 o = norm(xz(k)), sd = cross(Vec3(0, 1, 0), o); Vec3 c = k + o * 0.010f + Vec3(0, -0.004f, 0); auto f = [&](Vec3 p) { Vec3 q(dot(p - c, sd), p.y - c.y, dot(p - c, o)); f32 a = sd::ell(q, Vec3(0.034f, 0.030f, 0.022f)), an = atan2f(q.y, q.x); a -= 0.0032f * sinf(an * 5 + q.z * 60); Vec3 r = rot(qz(0.6f), q); f32 b = sd::torus(rot(qx(0.25f), Vec3(r.x, r.z - 0.004f, r.y)) * Vec3(1.0f, 1, 1.35f), 0.027f, 0.0125f); b -= 0.0022f * sinf(atan2f(r.y, r.x) * 2 + len(q) * 420); return sd::smin(a, b, 0.006f); };
        Box3 b; b.add(c); b = b.grow(0.055f); SdfOpt so; so.h = 0.0026f; so.lip = 1.8f; Mesh m = meshSdf(f, b, so); for (size_t i = 0; i < m.p.size(); i++) { m.uv[i] = {dot(m.p[i], sd), m.p[i].y}; m.c[i] = packRgba(Vec3(1)); m.aux[i] = packAux(mat); } Skin4 s; s.j[0] = s.j[1] = s.j[2] = s.j[3] = HB_SPINE1; m.skin.assign(m.p.size(), s); B.m.mesh.append(m);
    }
    static constexpr int BS = 40, BK = 4;                                     // 帶子：一圈幾點、每段細分幾次
    Mesh bandTopo(u32 mat) const { Mesh m; int R = (ropeN - 1) * BK + 1; for (int i = 0; i < R; i++) for (int k = 0; k <= BS; k++) m.vert(Vec3(k * 0.01f, i * 0.01f, 0), Vec3(0, 1, 0), Vec2(k * 0.005f, i * 0.007f), 0x00ffffff, packAux(mat)); for (int i = 0; i + 1 < R; i++) for (int k = 0; k < BS; k++) { u32 a = (u32)(i * (BS + 1) + k); m.quad(a, a + 1, a + BS + 2, a + BS + 1); } return m; }
    void writeBand(SkinOut o) const {
        int R = (ropeN - 1) * BK + 1; std::vector<Vec3> p((size_t)R), P((size_t)R * (BS + 1)); std::vector<Vec3> r(cp.begin() + rope0, cp.begin() + rope0 + ropeN); for (int it = 0; it < 5; it++) { std::vector<Vec3> e = r; for (int i = 1; i + 1 < ropeN; i++) r[(size_t)i] = (e[(size_t)i - 1] + e[(size_t)i] * 2.0f + e[(size_t)i + 1]) * 0.25f; } for (int i = 0; i < R; i++) { int k = mmin(i / BK, ropeN - 2); f32 t = (f32)(i - k * BK) / BK; p[(size_t)i] = catmull(r[(size_t)mmax(k - 1, 0)], r[(size_t)k], r[(size_t)k + 1], r[(size_t)mmin(k + 2, ropeN - 1)], t); }
        for (int it = 0; it < 3; it++) {                                      // 陷進裙褶裡的地方推出來，再順一順
            for (int i = 0; i < R; i++) { Vec3 on, n; f32 e = msmooth(0, 0.08f, (f32)i / (R - 1)) * msmooth(1, 0.92f, (f32)i / (R - 1)); if (contact(p[(size_t)i], 0.05f, &on, &n)) { f32 d = dot(p[(size_t)i] - on, n); if (d < 0.013f && d > -0.09f) p[(size_t)i] += n * ((0.013f - d) * e); } }
            if (it < 2) { std::vector<Vec3> e = p; for (int i = 2; i + 2 < R; i++) p[(size_t)i] = (e[(size_t)i - 2] + e[(size_t)i - 1] * 2.0f + e[(size_t)i] * 3.0f + e[(size_t)i + 1] * 2.0f + e[(size_t)i + 2]) * (1 / 9.0f); }
        }
        Vec3 hc0 = cur.w[HB_HIPS].p, up = cur.w[HB_HIPS].dir(Vec3(0, 1, 0));
        for (int i = 0; i < R; i++) { Vec3 T = norm(p[(size_t)mmin(i + 1, R - 1)] - p[(size_t)mmax(i - 1, 0)]), O = p[(size_t)i] - hc0; O = O - up * dot(O, up); O = norm(O - T * dot(O, T)); Vec3 S = cross(T, O); f32 u = (f32)i / (R - 1), e = msmooth(0, 0.10f, u) * msmooth(1, 0.90f, u), hh = mlerp(0.020f, 0.036f, e) * (1 + 0.08f * sinf(u * 11)), tt = 0.0095f; for (int k = 0; k <= BS; k++) { f32 a = TAU * k / BS, ph = 2.3f * sinf(u * 5.0f) + u * 6, pl = 1 + 0.34f * sinf(a * 6 + ph) + 0.20f * sinf(a * 11 - ph * 1.7f + 1); f32 cs = cosf(a), sn = sinf(a); P[(size_t)(i * (BS + 1) + k)] = p[(size_t)i] + S * (msign(cs) * powf(fabsf(cs), 0.85f) * hh * (0.90f + 0.10f * pl)) + O * (msign(sn) * powf(fabsf(sn), 0.7f) * tt * pl + 0.004f); } }
        for (int i = 0; i < R; i++) for (int k = 0; k <= BS; k++) { size_t v = (size_t)(i * (BS + 1) + k); auto g = [&](int a, int b) { return P[(size_t)(mclamp(a, 0, R - 1) * (BS + 1) + (b + BS) % BS)]; }; Vec3 n = norm(cross(g(i, k + 1) - g(i, k - 1), g(i + 1, k) - g(i - 1, k))); o.p[v] = P[v]; o.a[v] = {packSnorm2(octEnc(n)), 0x00ffffff, packHalf2(bandM.uv[v]), bandM.aux[v]}; }
    }

    // 披肩背面的高度圖（胸口座標、每格一張）：頭髮用它來判斷自己有沒有鑽到披肩底下
    struct Cover { static constexpr int NX = 56, NY = 44; static constexpr f32 H = 0.015f, X0 = -0.42f, Y0 = 0.90f; f32 t0 = 0, fps = 30; int n = 0; std::vector<f32> z, zf; f32 at(f32 t, f32 x, f32 y, bool ahead) const {      // z：布的背面離胸口多遠；zf：正面（往前是正的）
        f32 u = (x - X0) / H - 0.5f, v = (y - Y0) / H - 0.5f; if (n == 0 || u < 0 || v < 0 || u >= NX - 1 || v >= NY - 1) return -1; int i = (int)u, k = (int)v; f32 a = u - i, b = v - k, q = mclamp((t - t0) * fps, 0.0f, (f32)(n - 1)); int f0 = mmin((int)q, n - 1), f1 = mmin(f0 + 1, n - 1); f32 c = q - f0;
        auto g = [&](int f) { const f32* e = &(ahead ? zf : z)[(size_t)f * NX * NY + (size_t)(k * NX + i)]; return mlerp(mlerp(e[0], e[1], a), mlerp(e[NX], e[NX + 1], a), b); }; return mlerp(g(f0), g(f1), c); } };
    void buildCover(Cover& C) const {
        C.t0 = W->simT0(); C.fps = W->fps; C.n = (int)ceilf(W->simSpan() * C.fps) + 3; C.z.assign((size_t)C.n * Cover::NX * Cover::NY, -1.0f); C.zf = C.z; std::vector<Vec3> pts;
        for (int f = 0; f < C.n; f++) {
            f32 t = C.t0 + f / C.fps; cl.sample(t, pts); Pose P; pose(t, P); const Xf& c = P.w[HB_CHEST]; f32 *Z = &C.z[(size_t)f * Cover::NX * Cover::NY], *ZF = &C.zf[(size_t)f * Cover::NX * Cover::NY]; auto L = [&](int q) { return c.inv(pts[(size_t)q]) + at(HB_CHEST); };
            auto tri = [&](Vec3 a, Vec3 b, Vec3 d) { f32 A = (b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x); if (fabsf(A) < 1e-9f) return; auto R = [](f32 lo, f32 hi, f32 o, int n, int& i0, int& i1) { i0 = mmax(0, (int)floorf((lo - o) / Cover::H - 0.5f)); i1 = mmin(n - 1, (int)ceilf((hi - o) / Cover::H - 0.5f)); }; int x0, x1, y0, y1; R(mmin(a.x, mmin(b.x, d.x)), mmax(a.x, mmax(b.x, d.x)), Cover::X0, Cover::NX, x0, x1); R(mmin(a.y, mmin(b.y, d.y)), mmax(a.y, mmax(b.y, d.y)), Cover::Y0, Cover::NY, y0, y1);
                for (int k = y0; k <= y1; k++) for (int i = x0; i <= x1; i++) { f32 px = Cover::X0 + (i + 0.5f) * Cover::H, py = Cover::Y0 + (k + 0.5f) * Cover::H; f32 u = ((px - a.x) * (d.y - a.y) - (py - a.y) * (d.x - a.x)) / A, v = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) / A; if (u < -0.3f || v < -0.3f || u + v > 1.3f) continue; f32 z = a.z + (b.z - a.z) * u + (d.z - a.z) * v; f32 &o = Z[k * Cover::NX + i], &o2 = ZF[k * Cover::NX + i]; o = mmax(o, z); o2 = mmax(o2, -z); } };
            for (int k = 0; k + 1 < shV; k++) for (int i = 0; i + 1 < shU; i++) { int q[4] = {shId[(size_t)(k * shU + i)], shId[(size_t)(k * shU + i + 1)], shId[(size_t)((k + 1) * shU + i)], shId[(size_t)((k + 1) * shU + i + 1)]}; if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0 || cl.pat[(size_t)q[0]].y < 0) continue; Vec3 a = L(q[0]), b = L(q[1]), d = L(q[2]), e = L(q[3]); if (a.y < Cover::Y0 - 0.1f) continue; tri(a, b, d); tri(b, e, d); }
        }
    }
    // ── 姿勢 ──
    static void aimArm(Pose& P, const Skeleton& sk, int ar, f32 g, Vec3 wrist, Vec3 hint, Quat* handQ) {
        Vec3 S = P.w[(size_t)ar].p; f32 a = dist(sk.b[(size_t)ar].at, sk.b[(size_t)ar + 1].at), b = dist(sk.b[(size_t)ar + 1].at, sk.b[(size_t)ar + 2].at); Vec3 d = wrist - S; f32 L = mclamp(len(d), fabsf(a - b) + 0.02f, (a + b) * 0.995f); d = norm(d); Vec3 W2 = S + d * L;
        f32 ca = mclamp((a * a + L * L - b * b) / (2 * a * L), -1.0f, 1.0f), sa = sqrtf(1 - ca * ca); Vec3 e = norm(hint - d * dot(hint, d)), E = S + d * (a * ca) + e * (a * sa);
        auto basis = [&](Vec3 dir, Vec3 to) { Vec3 X = dir * g, Z = -norm(to - dir * dot(to, dir)); return qbasis(X, cross(Z, X), Z); };                    // 靜止時手臂沿 ±X、彎起來朝 -Z
        Quat qa = basis(norm(E - S), norm(W2 - E)), qb; { Vec3 dir = norm(W2 - E), up = rot(qa, Vec3(0, 1, 0)); Vec3 X = dir * g, Y = norm(up - X * dot(up, X)); qb = qbasis(X, Y, cross(X, Y)); }
        P.w[(size_t)ar].q = qa; P.w[(size_t)ar + 1] = Xf(E, qb); P.w[(size_t)ar + 2] = Xf(W2, qb * *handQ); for (int k = 3; k <= 4; k++) P.w[(size_t)(ar + k)] = Xf(P.w[(size_t)ar + 2].pt(sk.b[(size_t)(ar + k)].at - sk.b[(size_t)ar + 2].at), P.w[(size_t)ar + 2].q);
    }
    // 走路線的人先把整條路走一遍，身體每前進 2 公分記一格：兩隻鞋底該多高、骨盆多高、跟拍的鏡頭多高。都前後平滑過，上下台階的時候才不會忽然跳一下
    static constexpr f32 TS = 0.02f; f32 tr0 = 0; std::vector<f32> tread[4];
    f32 trod(int k, f32 d) const { const auto& v = tread[k]; const f32 x = mclamp((d - tr0) / TS, 0.0f, (f32)v.size() - 1.001f); const size_t i = (size_t)x; return mlerp(v[i], v[i + 1], x - i); }
    Xf base(f32 d, int k = 2) const { Vec3 p = path.on(d, path.side); p.y = trod(k, d); return Xf(p, qlook(path.dir(d))); }
    // 腳踝要在哪裡：腳趾的位置和腳的方向來自片段，整隻腳放在高 fl 的地面上
    Vec3 ankle(const WalkClip::Sample& s, int m, f32 d, f32 fl, Quat& fq) const {
        const Vec3 F0 = at(m ? HB_FOOTR : HB_FOOTL), T0 = at(m ? HB_TOER : HB_TOEL), q = path.on(d - s.toe[m].z, path.side + s.toe[m].x); fq = qlook(path.dir(d - s.toe[m].z)) * s.footQ[m]; Vec3 an = Vec3(q.x, fl + s.toe[m].y + T0.y, q.z) - rot(fq, T0 - F0);
        const f32 r = (F0.z - T0.z) / 0.1289f; f32 lo = 1e9f; for (Vec3 e : {Vec3(0, -F0.y, 0.058f * r), Vec3(T0.x - F0.x, -F0.y, T0.z - F0.z)}) lo = mmin(lo, an.y + rot(fq, e).y); an.y += mmax(0.0f, fl - lo); return an;
    }
    void survey() {
        f32 a = 1e9f, b = -1e9f; for (f32 t = -4.5f; t < W->duration + 0.5f; t += 0.05f) { const f32 d = path.dist(t); a = mmin(a, d); b = mmax(b, d); } b = mmin(b, a + 5000); tr0 = a - 2; const int n = (int)((b - a + 4) / TS) + 2;
        // 前後 w 格取最高的，再用半徑 r 格平滑。w ≥ r 的話，平滑完不會比原來低
        auto soft = [&](const std::vector<f32>& v, int w, int r) { std::vector<f32> m((size_t)n), o((size_t)n); for (int i = 0; i < n; i++) { f32 h = v[(size_t)i]; for (int k = mmax(0, i - w); k <= mmin(n - 1, i + w); k++) h = mmax(h, v[(size_t)k]); m[(size_t)i] = h; }
            for (int i = 0; i < n; i++) { f32 h = 0, k = 0; for (int e = -r; e <= r; e++) { const f32 g = sq(1 - sq(e / (r + 1.0f))); h += g * m[(size_t)mclamp(i + e, 0, n - 1)]; k += g; } o[(size_t)i] = h / k; } return o; };
        std::vector<f32> g((size_t)n), foot[2], need((size_t)n);
        // 從影片開頭站的地方一路接著走：下一格找的是「跟現在差不多高」的地板，所以樓梯多高都上得去。起點在樓上的話，路線的點寫 [x, y, z]
        // 忽然低了 35 公分以上，先看前面半公尺：又有比這裡高的地板，就是一條縫，跨過去。影片裡看不到的頭尾（seen = false）不往下掉
        auto next = [&](int i, f32 y) { const Vec3 q = path.on(tr0 + i * TS, path.side); return flr(q.x, q.z, y + 0.15f); };
        auto walk = [&](int i, f32 y, bool seen) { const f32 h = next(i, y); if (h > y - 0.35f) return h; if (!seen) return y; for (int k = 1; k <= 25; k++) if (next(i + k, y) > h + 0.2f) return y; return h; };
        const int i0 = mclamp((int)((path.dist(0) - tr0) / TS), 0, n - 1), i1 = (int)((path.dist(W->duration) - tr0) / TS); { const Vec3 q = path.on(tr0 + i0 * TS, path.side); g[(size_t)i0] = next(i0, mmax(q.y, W->ground ? W->ground->height(q.x * SC, q.z * SC) / SC : 0)); }
        for (int i = i0 + 1; i < n; i++) g[(size_t)i] = walk(i, g[(size_t)i - 1], i <= i1);
        for (int i = i0 - 1; i >= 0; i--) g[(size_t)i] = walk(i, g[(size_t)i + 1], false);
        tread[2] = soft(g, 0, 60); tread[3] = soft(g, 0, 84); std::vector<WalkClip::Sample> S((size_t)n); for (int i = 0; i < n; i++) clip.at(tr0 + i * TS, S[(size_t)i]);
        // 鞋底：腳掌範圍裡最高的地面（腳跟懸在上一階邊緣 5 公分以內不算）
        for (int m = 0; m < 2; m++) { const f32 fr = (at(m ? HB_FOOTR : HB_FOOTL).z - at(m ? HB_TOER : HB_TOEL).z) / 0.1289f; foot[m].resize((size_t)n); for (int i = 0; i < n; i++) { const auto& s = S[(size_t)i]; const f32 D = tr0 + i * TS - s.toe[m].z; foot[m][(size_t)i] = under(path.on(D, path.side + s.toe[m].x), rot(qlook(path.dir(D)) * s.footQ[m], Vec3(0, 0, -1)), 0.187f * fr - 0.05f, 0.062f * fr, tread[2][(size_t)i] + 0.15f); } tread[m] = soft(foot[m], 5, 5); }
        // 骨盆：踩住的腳搆不到（下台階的前腳、上台階的後腳），就降到搆得到為止。平地上本來就差一點的不管
        for (int i = 0; i < n; i++) { const auto& s = S[(size_t)i]; const f32 d = tr0 + i * TS; const Xf bs = base(d); const Vec3 hp = bs.pt(Vec3(s.hip.x, s.hip.y + HUMAN_SOLE, s.hip.z)); for (int m = 0; m < 2; m++) { const int lg = m ? HB_LEGR : HB_LEGL; const f32 fl = trod(m, d); Quat fq; const Vec3 v = hp + rot(bs.q * s.hipQ, at(lg) - at(0)) - ankle(s, m, d, fl, fq); const f32 h2 = len2(xz(v)), L = (dist(at(lg), at(lg + 1)) + dist(at(lg + 1), at(lg + 2))) * 0.9985f, L2 = mmax(L * L, h2 + sq(v.y - bs.p.y + fl)); need[(size_t)i] = mmax(need[(size_t)i], s.plant[m] * mmin(0.4f, v.y - sqrtf(mmax(0.0f, L2 - h2)))); } }
        need = soft(need, 12, 12); for (int i = 0; i < n; i++) tread[2][(size_t)i] -= need[(size_t)i];
    }
    Vec3 handTarget(int s, f32 t, f32 d) const { const Hand& h = hand[s]; if (free) { Vec3 p = h.at + Vec3(0.004f * noise1(t * 0.5f, 90 + (u32)s), 0.004f * noise1(t * 0.43f, 92 + (u32)s), 0); if (!h.tab.empty()) { f32 x = mclamp((t + 2) * tabFps, 0.0f, (f32)h.tab.size() - 1.001f); int i = (int)x; p += lerp(h.tab[(size_t)i], h.tab[(size_t)i + 1], x - i); } return p; } f32 ph = d / clip.loop * TAU * roundf(clip.loop / 1.55f); Vec3 p = h.at + Vec3(0.006f * sinf(ph), 0.008f * sinf(2 * ph + s), (s ? 1.0f : -1.0f) * 0.018f * sinf(ph + 0.6f)); if (!h.tab.empty()) { f32 x = mclamp((t + 2) * tabFps, 0.0f, (f32)h.tab.size() - 1.001f); int i = (int)x; p += lerp(h.tab[(size_t)i], h.tab[(size_t)i + 1], x - i); } return p; }
    void lookDir(f32 t, f32& yaw, f32& pit) const {                           // 想看哪裡：相對身體的偏航、俯仰
        Vec2 e; if (!eyes.empty()) { const f32 x = mclamp((t - ET0) * EFPS, 0.0f, (f32)eyes.size() - 1.001f); const size_t i = (size_t)x; e = lerp(eyes[i], eyes[i + 1], x - i); } yaw = e.x + 0.05f * noise1(t * 0.35f, 71); pit = e.y + 0.03f * noise1(t * 0.31f, 72);
    }
    // 從眼睛看過去，目標在身體的哪個方向。脖子只能轉六十度左右，眼睛再補一點；目標快到正後方就漸漸放掉，不會一下子從左肩甩到右肩
    Vec2 seek(const Look& l, f32 t, const Xf& bs, Vec3 eye, f32* back) const {
        Vec3 p = l.world ? l.at : bs.pt(l.at); if (l.a) { Xf x; l.a->where(l.mark, t, &x); p = x.p * (1 / SC); } const Vec3 v = rot(conj(bs.q), p - eye); const f32 y = atan2f(-v.x, -v.z), k = msmooth(PI, 2.1f, fabsf(y)); if (back) *back = fabsf(y) / DEG; return Vec2(y, asinf(mclamp(v.y / mmax(1e-4f, len(v)), -1.0f, 1.0f))) * k;
    }
    void link(const std::vector<std::unique_ptr<Actor>>& all) override {
        auto find = [&](const std::string& s, std::string& mark) -> const Actor* { const size_t d = s.find('.'); mark = d == std::string::npos ? "" : s.substr(d + 1); for (auto& o : all) if (o->id == s.substr(0, d)) return o.get(); return nullptr; };
        auto miss = [&](const char* key, const std::string& s) { if (!W->partial) C->note(id, strf("%s 找不到角色「%s」", key, s.substr(0, s.find('.')).c_str())); };
        if (!on.empty()) { std::string m; if (!(carrier = find(on, m))) miss("on", on); }
        for (auto& l : gaze) if (!l.who.empty() && !(l.a = find(l.who, l.mark))) miss("gaze", l.who);
        for (int s = 0; s < 2; s++) if (Hand& h = hand[s]; !h.near.empty() && !(h.a = find(h.near, h.mark))) miss(s ? "hands.right.near" : "hands.left.near", h.near);
    }
    void leans(std::vector<const Actor*>& o) const override { if (carrier) o.push_back(carrier); }
    void aim(bool done) override {
        if (done) { if (!gaze.empty()) eyes.swap(eyes2); for (auto& h : hand) if (h.a) { h.at = h.next.at; h.dir = h.next.dir; h.tab.swap(h.next.tab); } return; }
        if (!told) { auto check = [&](const char* key, const std::string& s, const Actor*& a, const std::string& mark) { Xf x; if (a && !a->where(mark, 0, &x)) { C->note(id, strf("%s 找不到「%s」：%s 沒有「%s」這個點", key, s.c_str(), a->id.c_str(), mark.c_str())); a = nullptr; } }; for (auto& l : gaze) check("gaze", l.who, l.a, l.mark); for (int s = 0; s < 2; s++) check(s ? "hands.right.near" : "hands.left.near", hand[s].near, hand[s].a, hand[s].mark); }
        if (!gaze.empty()) {
            const size_t N = (size_t)((W->duration + 1 - ET0) * EFPS) + 2; eyes2.assign(N, Vec2()); const Vec3 e0 = (B.m.marks.at("eye.R").p + B.m.marks.at("eye.L").p) * 0.5f - at(HB_HEAD);
            auto eyeAt = [&](f32 t) { Pose P; pose(t, P); return P.w[HB_HEAD].pt(e0); };
            parallelFor(N, [&](size_t n) { const f32 t = ET0 + n / EFPS; const Xf bs = baseT(t); const Vec3 E = eyeAt(t); size_t i = 0; while (i + 1 < gaze.size() && gaze[i + 1].t <= t) i++; Vec2 d = seek(gaze[i], t, bs, E, nullptr); if (i + 1 < gaze.size()) if (const f32 ov = gaze[i + 1].over, k = ease((t - gaze[i + 1].t + ov) / ov); k > 0) d = lerp(d, seek(gaze[i + 1], t, bs, E, nullptr), k); eyes2[n] = d; }, 8);
            for (int it = 0; it < 2; it++) { const auto o = eyes2; const int R = 3; for (int n = 0; n < (int)N; n++) { Vec2 s; for (int k = -R; k <= R; k++) s = s + o[(size_t)mclamp(n + k, 0, (int)N - 1)]; eyes2[(size_t)n] = s * (1.0f / (2 * R + 1)); } }      // 頭有重量，不會一格之內停下來
            if (!told) for (auto& l : gaze) { f32 b = 0; const f32 t = mclamp(l.t, 0.0f, W->duration); seek(l, t, baseT(t), eyeAt(t), &b); if (b > 125 && l.t <= W->duration) { C->note(id, strf("第 %.1f 秒要看的%s在身體後面（偏 %.0f 度），脖子轉不過去；先讓身體轉過來", t, l.who.empty() ? "地方" : ("「" + l.who + "」").c_str(), b)); break; } }
        }
        told = true;
        // 手跟著別的角色身上的點（例如馬銜環）：抽成一張表，相對於自己的身體
        for (auto& h : hand) if (h.a) {
            const int N = (int)((W->duration + 4) * tabFps) + 2; std::vector<Vec3> raw((size_t)N); parallelFor((size_t)N, [&](size_t i) { const f32 t = i / tabFps - 2; Xf q; h.a->where(h.mark, t, &q); raw[i] = baseT(t).inv(q.p * (1 / SC)); }, 8); Vec3 mean; for (auto& p : raw) mean += p / (f32)N;
            Reach& o = h.next; o.tab.assign((size_t)N, Vec3()); for (int i = 0; i < N; i++) { Vec3 m; f32 k = 0; for (int e = -2; e <= 2; e++) { int q = mclamp(i + e, 0, N - 1); f32 g = 1.0f / (1 + e * e); m += raw[(size_t)q] * g; k += g; } o.tab[(size_t)i] = (m / k - mean) * h.follow; } o.at = len2(h.off) > 0 || !h.fixed ? mean + h.off : h.at0; o.dir = mean - o.at; }
    }
    bool told = false;
    // 兩節的手腳：把末端（腳踝、手腕）搬到 an，中間的關節照原來的方向彎，末端的朝向不變
    static void moveEnd(Pose& P, const Skeleton& sk, size_t lg, Vec3 an, Vec3 front) {
        const Vec3 H = P.w[lg].p, Kc = P.w[lg + 1].p, A0 = P.w[lg + 2].p; const f32 a = dist(H, Kc), b = dist(Kc, A0); Vec3 v = an - H; const f32 L = mclamp(len(v), fabsf(a - b) + 0.03f, (a + b) * 0.9985f); v = norm(v); Vec3 pole = Kc - H; pole = pole - v * dot(pole, v) + front * 0.02f; pole = norm(pole - v * dot(pole, v)); const f32 ca = mclamp((a * a + L * L - b * b) / (2 * a * L), -1.0f, 1.0f); const Vec3 K = H + v * (a * ca) + pole * (a * sqrtf(1 - ca * ca)); an = H + v * L;
        P.w[lg].q = norm(qbetween(norm(Kc - H), norm(K - H)) * P.w[lg].q); P.w[lg + 1].q = norm(qbetween(norm(A0 - Kc), norm(an - K)) * P.w[lg + 1].q); P.w[lg + 1].p = K; P.w[lg + 2].p = an; P.w[lg + 3].p = P.w[lg + 2].pt(sk.b[lg + 3].at - sk.b[lg + 2].at);
    }
    // 鞋底不陷進地裡：腳跟或前腳掌低於地面，整隻腳抬起來；腳尖往下戳，腳趾就彎平
    // fl：地面多高（NAN：看腳底下真正的地面）
    void sole(Pose& P, int m, Vec3 front, f32 fl = NAN) const {
        const Skeleton& sk = B.m.skel; const size_t lg = m ? HB_LEGR : HB_LEGL; const Vec3 F0 = at((int)lg + 2), T0 = at((int)lg + 3); const f32 r = (F0.z - T0.z) / 0.1289f, ty = T0.y, l = 0.062f * r; f32 up = 0; const Xf& ft = P.w[lg + 2];
        const Vec3 fw = ft.dir(Vec3(0, 0, -1)); for (int e = 0; e < 2; e++) { const Vec3 x = ft.pt(e ? Vec3(T0.x - F0.x, -F0.y, T0.z - F0.z) : Vec3(0, -F0.y, 0.058f * r)); up = mmax(up, (fl == fl ? fl : under(x, fw, 0.025f, e ? l : 0.025f, x.y - 0.3f / SC)) - x.y); } if (up > 1e-4f) moveEnd(P, sk, lg, ft.p + Vec3(0, mmin(up, 0.15f), 0), front);
        Xf& to = P.w[lg + 3]; const f32 dn = asinf(mclamp(-rot(to.q, Vec3(0, 0, -1)).y, -1.0f, 1.0f)), h = to.p.y - (fl == fl ? fl : flr(to.p.x, to.p.z, to.p.y - 0.3f / SC)), th = atan2f(l, ty) - acosf(mclamp(h / sqrtf(ty * ty + l * l), -1.0f, 1.0f)); if (dn > th) to.q = norm(to.q * qx(dn - th));
    }
    // 老人的站姿：背微駝、脖子往前伸、頭抬平，膝蓋微彎（骨盆低一點，腳還踩在原來的地方；坐著的時候不套）。手臂還是垂直往下
    static constexpr f32 STOOP = 0.009f;
    void stoop(Rig& g, f32 k) const { for (auto& e : std::initializer_list<std::pair<int, f32>>{{HB_SPINE1, -2}, {HB_SPINE2, -5}, {HB_CHEST, -6}, {HB_NECK1, -9}, {HB_NECK2, 6}, {HB_HEAD, 15}, {HB_ARML, 13}, {HB_ARMR, 13}}) g.r[(size_t)e.first] = norm(qx(e.second * DEG * k) * g.r[(size_t)e.first]); }
    // 不走路線：骨架直接來自 Take；踩住的腳釘好、要看的方向和手要碰的地方再疊上去
    void poseFree(f32 t, Pose& P) const {
        const Skeleton& sk = B.m.skel; Rig g = rig; g.reset(); Take::Frame s; take.at(t, s); const Xf sp = spot(t); Vec3 hp = sp.pt(s.hip); hp.y += rise(hp, sp.p.y); Quat rq = norm(sp.q * s.q[0]); for (int i = 1; i < 30; i++) g.r[(size_t)i] = s.q[i]; g.root = Xf(hp - rot(rq, sk.b[0].at), rq); const Xf bs = baseT(t);
        if (const f32 od = B.shape.me.old; od > 0) {
            stoop(g, od); g.solve(P); const f32 dn = STOOP * od * (1 - mmax(raised(P.w[HB_LEGL]), raised(P.w[HB_LEGR]))); Vec3 an[2]; for (int m = 0; m < 2; m++) an[m] = P.w[(size_t)(m ? HB_FOOTR : HB_FOOTL)].p;
            if (dn > 1e-4f) { g.root.p.y -= dn; g.solve(P); for (int m = 0; m < 2; m++) { const size_t lg = m ? HB_LEGR : HB_LEGL; moveEnd(P, sk, lg, an[m], rot(rq, Vec3(0, 0, -1))); for (size_t e = 0; e < 3; e++) g.r[lg + e] = norm(conj(P.w[(size_t)sk.b[lg + e].parent].q) * P.w[lg + e].q); } }
        }
        g.solve(P);
        if (!gaze.empty()) { f32 yaw, pit; lookDir(t, yaw, pit); f32 hy = mclamp(yaw * 0.80f, -1.1f, 1.1f), hpit = mclamp(pit * 0.75f, -0.5f, 0.5f); const Quat want = bs.q * qy(hy) * qx(hpit + 0.02f); for (auto& e : {std::pair<int, f32>{HB_NECK1, 0.28f}, {HB_NECK2, 0.40f}, {HB_HEAD, 0.92f}}) { Quat dq = want * conj(P.w[HB_HEAD].q), q = P.w[(size_t)sk.b[(size_t)e.first].parent].q; g.r[(size_t)e.first] = norm(conj(q) * qpow(dq, e.second) * q * g.r[(size_t)e.first]); g.solve(P); } }
        for (int m = 0; m < 2; m++) {
            size_t lg = m ? HB_LEGR : HB_LEGL; Vec3 to = P.w[lg + 3].p, fx = sp.dir(s.fix[m]); if (onFloor) fx.y += flr(to.x, to.z, sp.p.y + 0.6f) - sp.p.y - rise(sp.pt(s.hip), sp.p.y); if (len2(fx) < 1e-8f) continue;
            moveEnd(P, sk, lg, P.w[lg + 2].p + fx, rot(rq, Vec3(0, 0, -1)));
        }
        if (!carrier) for (int m = 0; m < 2; m++) sole(P, m, rot(rq, Vec3(0, 0, -1)));
        arms(t, 0, bs, P);
    }
    // 手伸到 grip（拳頭中間的洞）。跟著別人身上的點時（例如牽馬），手腕轉到拇指那一端朝著它：握的東西從拳頭的一端進、另一端出
    void reach(Pose& P, int m, Vec3 grip, const Xf& bs) const {
        const int sh = m ? HB_SHOULDERR : HB_SHOULDERL; const size_t H = (size_t)sh + 3; auto mk = [&](const char* n) { return B.m.marks.at(strf("%s.%s", n, m ? "R" : "L")).p; }; const Vec3 gl = mk("hand") - at((int)H), th = mk("thumb") - mk("pinky"), hint = bs.dir(m ? Vec3(0.30f, -1, 0.55f) : Vec3(-0.55f, -1, 0.45f)); const Quat q0 = m ? qz(-0.10f) * qx(-0.35f) : qz(0.18f) * qx(-0.55f); Quat hq = q0; f32 tw = 0; Vec3 wr = grip;
        for (int k = 0; k < 5; k++) {
            aimArm(P, B.m.skel, sh + 1, m ? 1.0f : -1.0f, wr, hint, &hq); if (k == 4) break;
            if (len2(hand[m].dir) > 1e-4f) { const Vec3 a = rot(hq, th), b = rot(conj(P.w[H - 1].q), bs.dir(norm(hand[m].dir))); if (sq(b.y) + sq(b.z) > 0.04f) { tw = mclamp(tw + atan2f(a.y * b.z - a.z * b.y, a.y * b.y + a.z * b.z), -1.35f, 1.35f); hq = qx(tw) * q0; } }
            wr = grip - rot(P.w[H - 1].q * hq, gl); }
    }
    void arms(f32 t, f32 d, const Xf& bs, Pose& P) const {        // 手要碰的地方；weight 小於 1 就和動作片段裡的手臂混合
        const Skeleton& sk = B.m.skel;
        for (int m = 0; m < 2; m++) {
            int sh = m ? HB_SHOULDERR : HB_SHOULDERL; f32 w = hand[m].use ? hand[m].weight.empty() ? 1.0f : msat(lut(hand[m].weight, t)) : 0.0f; auto chain = [&](const Pose& Q, f32 k) { for (int e = 1; e <= 5; e++) { size_t b = (size_t)(sh + e); P.w[b].q = nlerp(P.w[b].q, Q.w[b].q, k); P.w[b].p = P.w[(size_t)sk.b[b].parent].pt(sk.b[b].at - sk.b[(size_t)sk.b[b].parent].at); } };
            if (w > 0) { Pose Q = P; reach(Q, m, bs.pt(handTarget(m, t, d)), bs); if (w >= 1) P = Q; else chain(Q, w); }
        }
    }
    static f32 raised(const Xf& thigh) { return msmooth(0.35f, 0.85f, rot(thigh.q, Vec3(0, 0, -1)).y); }      // 大腿抬平了幾成（坐著）
    // 腿上最高的地方（布或皮膚；裙子算塌下來以後的），從正面看的高度圖：|x|、y 每格 1 公分，左右合在一起
    static constexpr int LX = 30, LY = 80; std::vector<f32> lapZ;
    void lapMap() {
        const Mesh& m = B.m.mesh; std::vector<f32> dz(m.p.size(), 0.0f); for (auto& l : B.lap) dz[l.v] = l.dz; lapZ.assign((size_t)(LX * LY), 0.0f);
        for (size_t i = 0; i < m.p.size(); i++) { const Vec3 p = m.p[i]; const int x = (int)(fabsf(p.x) * 100), y = (int)((p.y - 0.26f) * 100); if (p.z > 0 || x >= LX || y < 0 || y >= LY) continue; f32 leg = 0; for (int e = 0; e < 4; e++) { int b = m.skin[i].j[e]; if (b >= HB_TWIST) b = B.m.skel.b[(size_t)b].parent; if (b == HB_HIPS || (b >= HB_LEGL && b <= HB_TOER)) leg += m.skin[i].w[e]; } if (leg > 0.5f) { f32& z = lapZ[(size_t)(y * LX + x)]; z = mmin(z, p.z + dz[i]); } }
    }
    f32 lapAt(Vec3 p, int r) const { const int x = (int)(fabsf(p.x) * 100), y = (int)((p.y - 0.26f) * 100); f32 z = 0; for (int j = mmax(0, y - r); j <= mmin(LY - 1, y + r); j++) for (int i = mmax(0, x - r); i <= mmin(LX - 1, x + r); i++) z = mmin(z, lapZ[(size_t)(j * LX + i)]); return z; }
    // 身體加上衣服的外輪廓：離地 0.30–1.44 公尺每 2 公分一層，每 10 度一格，離中心多遠（手臂和手不算）
    static constexpr int EA = 36, EY = 57; static constexpr f32 EY0 = 0.30f, EZ = -0.010f; std::vector<f32> env;
    void envelope() {
        const Mesh& m = B.m.mesh; std::vector<f32> e((size_t)(EA * EY), 0.0f); auto cell = [](std::vector<f32>& v, int a, int y) -> f32& { return v[(size_t)(y * EA + (a + EA) % EA)]; };
        for (size_t i = 0; i < m.p.size(); i++) { const Vec3 p = m.p[i]; const int y = (int)floorf((p.y - EY0) * 50), a = (int)((atan2f(p.x, EZ - p.z) / TAU + 1) * EA) % EA; if (y < 0 || y >= EY) continue; f32 arm = 0; for (int k = 0; k < 4; k++) { int b = m.skin[i].j[k]; if (b >= HB_TWIST) b = B.m.skel.b[(size_t)b].parent; if ((b > HB_SHOULDERL && b <= HB_SHOULDERL + 5) || (b > HB_SHOULDERR && b <= HB_SHOULDERR + 5) || (b >= HB_FINGERL && b < HB_TWIST)) arm += m.skin[i].w[k]; } if (arm > 0.3f) continue; f32& r = cell(e, a, y); r = mmax(r, sqrtf(sq(p.x) + sq(p.z - EZ))); }
        env = e; for (int y = 0; y < EY; y++) for (int a = 0; a < EA; a++) for (int d = 1; d < EA / 2 && cell(env, a, y) <= 0; d++) cell(env, a, y) = mmax(cell(e, a - d, y), cell(e, a + d, y));      // 沒有頂點的格子用旁邊的
        e = env; for (int y = 0; y < EY; y++) for (int a = 0; a < EA; a++) cell(env, a, y) = mmax(cell(e, a, y), mmax(cell(e, a - 1, y), cell(e, a + 1, y)));      // 百褶的褶子要算最凸的地方
        for (int it = 0; it < 2; it++) { e = env; for (int y = 0; y < EY; y++) for (int a = 0; a < EA; a++) { f32 s = 0, k = 0; for (int q = -1; q <= 1; q++) for (int d = -1; d <= 1; d++) { const f32 w = (q ? 1.0f : 2.0f) * (d ? 1.0f : 2.0f); s += w * cell(e, a + d, mclamp(y + q, 0, EY - 1)); k += w; } cell(env, a, y) = s / k; } }
    }
    f32 envAt(f32 y, f32 th) const { const f32 v = mclamp((y - EY0) * 50 - 0.5f, 0.0f, EY - 1.001f), u = (th / TAU + 1) * EA - 0.5f; const int y0 = (int)v, a0 = (int)u; auto E = [&](int a, int k) { return env[(size_t)(k * EA + a % EA)]; }; return mlerp(mlerp(E(a0, y0), E(a0 + 1, y0), u - a0), mlerp(E(a0, y0 + 1), E(a0 + 1, y0 + 1), u - a0), v - y0); }
    // 動作片段裡的人衣服很薄；這裡穿了外套、裙子，垂著的手會插進布裡：看手指、手掌陷進去多深，整隻手往外移那麼多
    bool clearHand(Pose& P, int m, f32 k) const {
        const Skeleton& sk = B.m.skel; const size_t sh = m ? HB_SHOULDERR : HB_SHOULDERL, H = sh + 3; const int f0 = m ? HB_FINGERR : HB_FINGERL; const Xf &hp = P.w[HB_HIPS], &ch = P.w[HB_CHEST]; k *= 1 - raised(P.w[m ? HB_LEGR : HB_LEGL]); if (k <= 0) return false;
        auto local = [&](Vec3 p) { Vec3 l = hp.inv(p) + at(HB_HIPS); const f32 u = msmooth(1.02f, 1.25f, l.y); return u > 0 ? lerp(l, ch.inv(p) + at(HB_CHEST), u) : l; }; f32 need = 0; auto test = [&](Vec3 p, f32 rad) { const Vec3 l = local(p); const f32 r = sqrtf(sq(l.x) + sq(l.z - EZ)), d = envAt(l.y, atan2f(l.x, EZ - l.z)) + rad - r; need = mmax(need, d * msmooth(0.60f, 0.42f, d) * msmooth(EY0, EY0 + 0.06f, l.y) * msmooth(1.42f, 1.30f, l.y)); };
        for (int i = 0; i < 15; i++) { const Vec3 p = P.w[(size_t)(f0 + i)].p; test(p, 0.011f); if (i % 3 == 2) test(p + (p - P.w[(size_t)(f0 + i - 1)].p) * 0.8f, 0.009f); } test(P.w[H].p, 0.024f); if (need < 1e-4f) return false;
        const Vec3 l = local(P.w[(size_t)f0 + 6].p), out = hp.dir(norm(Vec3(l.x, 0, l.z - EZ))), S = P.w[sh + 1].p, E = P.w[sh + 2].p, to = P.w[H].p + out * (need * k), d = norm(to - S); moveEnd(P, sk, sh + 1, to, norm(E - S - d * dot(E - S, d))); P.w[sh + 5].p = P.w[H].pt(at((int)sh + 5) - at((int)H)); return true;
    }
    // 坐著的時候手放在腿上（裙子上）：掌心朝下貼著腿，不陷進去也不浮著。flat：手指要攤平幾成
    void onLap(Pose& P, f32* flat) const {
        const Skeleton& sk = B.m.skel; for (int m = 0; m < 2; m++) {
            const size_t sh = m ? HB_SHOULDERR : HB_SHOULDERL, lg = m ? HB_LEGR : HB_LEGL; const f32 sg = m ? 1.0f : -1.0f; if (hand[m].use) continue; const Xf th = P.w[lg]; const f32 k = raised(th); if (k <= 0) continue;
            const Vec3 S = P.w[sh + 1].p, E = P.w[sh + 2].p, W0 = P.w[sh + 3].p, wj = at((int)sh + 3), lj = at((int)lg); const int f0 = m ? HB_FINGERR : HB_FINGERL; const Quat h0 = P.w[sh + 3].q;
            Vec3 pn = norm(cross(at(f0 + 3) - wj, at(f0 + 12) - wj)); if (pn.y > 0) pn = -pn; pn = norm(pn + Vec3(0, -1, 0)); const Vec3 pc = Vec3(sg * 0.085f, 0, 0) + pn * 0.020f, l0 = th.inv(W0 + rot(h0, pc)) + lj;      // pn：掌面朝哪裡（手腕、食指根、小指根）；pc：掌心
            const f32 dz = l0.z - lapAt(l0, 1), on = k * msmooth(0.34f, 0.25f, fabsf(l0.x)); if (dz < -0.10f || dz > 0.30f || on <= 0) continue;
            const Vec3 in = th.dir(norm(Vec3(0, -(lapAt(l0 + Vec3(0, 0.03f, 0), 1) - lapAt(l0 - Vec3(0, 0.13f, 0), 1)) / 0.16f, 1))); auto on2 = [&](Vec3 v) { return norm(v - in * dot(v, in)); }; auto loc = [&](Vec3 v) { return rot(conj(th.q), v); };      // 掌面跟著腿面的斜度；手指朝前臂和大腿中間的方向
            Quat hw = qbetween(rot(h0, pn), in) * h0; const Vec3 f = on2(rot(hw, at(f0 + 6) - wj)), g = norm(on2(W0 - E) + on2(th.dir(Vec3(0, -1, 0)))); hw = slerp(h0, qaxis(in, mclamp(atan2f(dot(cross(f, g), in), dot(f, g)), -0.7f, 0.7f)) * hw, k);
            const Vec3 lw = th.inv(W0) + lj, lp = lw + loc(rot(hw, pc)), d0(sg * mclamp(sg * lp.x, 0.055f, 0.098f) - lp.x, 0, 0); f32 z = lw.z + lapAt(lp + d0, 1) - lp.z;      // 手腕該在的高度：掌心、每個指節、指尖都不低於腿面
            for (int i = 0; i < 15; i++) for (int e = 0; e < (i % 3 == 2 ? 2 : 1); e++) { const Vec3 j = at(f0 + i), q = lw + d0 + loc(rot(hw, (e ? j + (j - at(f0 + i - 1)) * 0.8f : j) - wj)); z = mmin(z, lw.z + lapAt(q, 0) - 0.0075f - q.z); }
            const Vec3 to = th.pt(Vec3(lw.x, lw.y, z) + d0 - lj), wr = lerp(W0, to, on), d = norm(W0 - S), hint = norm(E - S - d * dot(E - S, d)); for (int it = 0; it < 2; it++) { Quat hq = conj(P.w[sh + 2].q) * slerp(h0, hw, on); aimArm(P, sk, (int)sh + 1, sg, wr, hint, &hq); } flat[m ? 0 : 1] = on;
        }
    }
    // 手指照握法彎（握拳、張開、放鬆、指）；副骨把手腕、肩膀轉的角度分給中間的皮膚
    void pose(f32 t, Pose& P) const {
        f32 flat[2] = {0, 0}; if (free) { poseFree(t, P); onLap(P, flat); } else poseWalk(t, P); const BodyShape& me = B.shape.me; const Skeleton& sk = B.m.skel;
        auto fingers = [&](int s) { const Grip& g = B.shape.grip[s]; const int H = s ? HB_HANDL : HB_HANDR, f0 = s ? HB_FINGERL : HB_FINGERR; const f32 bend = 1 - flat[s]; const Vec3 lon = norm(at(f0 + 6) - at(H)), pal = norm(cross(rot(me.c[H], me.b->flex[f0 + 6]), lon)); const f32 sd = dot(cross(lon, at(f0) - at(H)), pal) > 0 ? 1.0f : -1.0f;      // lon：手的長軸；pal：掌心朝哪裡
            for (int i = 0; i < 15; i++) { const int b = f0 + i, p = sk.b[(size_t)b].parent; Quat q = qaxis(rot(me.c[H], me.b->flex[b]), g.a[i / 3][i % 3] * DEG * bend); if (!i) q = qaxis(lon, g.oppose * DEG * sd * bend) * qaxis(pal, mlerp(16.0f, g.tuck, 1 - flat[s]) * DEG * -sd) * q; P.w[(size_t)b] = Xf(P.w[(size_t)p].pt(at(b) - at(p)), norm(P.w[(size_t)p].q * q)); } };
        for (int s = 0; s < 2; s++) { fingers(s); const Hand& h = hand[s ? 0 : 1]; const f32 k = !h.use ? 1 : h.weight.empty() ? 0 : 1 - msat(lut(h.weight, t)); for (int it = 0; it < 3 && k > 0 && clearHand(P, s ? 0 : 1, k); it++) fingers(s); }      // 手臂伸直了會移不到位，再量一次
        me.twist(P);
    }
    static constexpr f32 PRE = 4.2f;                                          // 影片開始前，布先跟著走幾秒（頭髮走得比較短）。快取認的動作和地面也從這裡算起
    // 布的開場：整個人從 T 字站好（k = 1）慢慢變成這一刻的動作（k = 0），一邊照樣往前走。布是照 T 字裁的，
    // 只把手臂放平的話，跨出去的腿、扭著的腰一開始就戳在裙子外面，之後再也回不來
    void standing(f32 t, Pose& P, f32 k) const {
        pose(t, P); if (k <= 0) return; const Skeleton& sk = B.m.skel; const Pose o = P; const Xf bs = baseT(t); P.w[0] = lerp(o.w[0], Xf(bs.pt(at(0)), bs.q), k);
        for (size_t b = 1; b < HB_TWIST; b++) { const size_t a = (size_t)sk.b[b].parent; const Vec3 d = lerp(o.w[a].inv(o.w[b].p), at((int)b) - at((int)a), k); P.w[b] = Xf(P.w[a].pt(d), norm(P.w[a].q * slerp(norm(conj(o.w[a].q) * o.w[b].q), Quat(), k))); }
        B.shape.me.twist(P);
    }
    void poseWalk(f32 t, Pose& P) const {
        const Skeleton& sk = B.m.skel; Rig g = rig; g.reset(); f32 d = path.dist(t); WalkClip::Sample s; clip.at(d, s); Xf bs = base(d); const f32 G = HUMAN_SOLE;
        for (int i = 1; i < 30; i++) g.r[(size_t)i] = s.q[i]; Quat rq = bs.q * s.hipQ; Vec3 hp = bs.pt(Vec3(s.hip.x, s.hip.y + G, s.hip.z)); g.root = Xf(hp - rot(rq, sk.b[0].at), rq);
        if (const f32 od = B.shape.me.old; od > 0) { stoop(g, od); g.root.p.y -= STOOP * od; }      // 腳還是照片段踩（下面會反推膝蓋），骨盆低一點，膝蓋就彎了
        // 頭：保留片段裡的晃動，再加上想看的方向（脖子分攤）
        f32 yaw, pit; lookDir(t, yaw, pit); f32 hy = mclamp(yaw * 0.80f, -1.1f, 1.1f), hpit = mclamp(pit * 0.75f, -0.5f, 0.5f); for (int b : {HB_NECK1, HB_NECK2, HB_HEAD}) g.r[(size_t)b] = nlerp(g.r[(size_t)b], Quat(), 0.55f);
        g.solve(P); Quat want = bs.q * qy(hy) * qx(hpit + 0.02f), have = P.w[HB_HEAD].q, dq = want * conj(have); auto post = [&](int b, f32 k) { Quat q = P.w[(size_t)sk.b[(size_t)b].parent].q, e = qpow(dq, k); g.r[(size_t)b] = norm(conj(q) * e * q * g.r[(size_t)b]); g.solve(P); }; post(HB_NECK1, 0.28f); { Quat r2 = want * conj(P.w[HB_HEAD].q); dq = r2; } post(HB_NECK2, 0.40f); { Quat r2 = want * conj(P.w[HB_HEAD].q); dq = r2; } post(HB_HEAD, 0.92f);
        g.solve(P);
        // 腿：腳趾的位置與腳的方向來自片段，反推膝蓋
        for (int m = 0; m < 2; m++) {
            const int lg = m ? HB_LEGR : HB_LEGL; const f32 fl = trod(m, d); Quat fq; Vec3 an = ankle(s, m, d, fl, fq);
            Vec3 H = P.w[(size_t)lg].p, Kc = P.w[(size_t)lg + 1].p; f32 a = dist(sk.b[(size_t)lg].at, sk.b[(size_t)lg + 1].at), b = dist(sk.b[(size_t)lg + 1].at, sk.b[(size_t)lg + 2].at); Vec3 v = an - H; f32 L = mclamp(len(v), 0.2f, (a + b) * 0.9985f); v = norm(v); Vec3 pole = Kc - H; pole = pole - v * dot(pole, v) + bs.dir(Vec3(0, 0, -1)) * 0.05f; pole = norm(pole - v * dot(pole, v)); f32 ca = mclamp((a * a + L * L - b * b) / (2 * a * L), -1.0f, 1.0f); Vec3 K = H + v * (a * ca) + pole * (a * sqrtf(1 - ca * ca)); an = H + v * L;
            auto seg = [&](Vec3 r0, Vec3 dir, Vec3 fwd) { Vec3 y = -norm(dir), z = norm(-fwd - y * dot(-fwd, y)); Quat qn = qbasis(cross(y, z), y, z); return qn * qbetween(norm(-r0), Vec3(0, 1, 0)); }; Vec3 fw = pole;
            P.w[(size_t)lg].q = norm(seg(sk.b[(size_t)lg + 1].at - sk.b[(size_t)lg].at, K - H, fw)); Vec3 sd = norm(an - K); Vec3 f2 = norm(fw - sd * dot(fw, sd)); P.w[(size_t)lg + 1] = Xf(K, norm(seg(sk.b[(size_t)lg + 2].at - sk.b[(size_t)lg + 1].at, an - K, f2))); P.w[(size_t)lg + 2] = Xf(an, norm(fq)); Vec3 tp = P.w[(size_t)lg + 2].pt(sk.b[(size_t)lg + 3].at - sk.b[(size_t)lg + 2].at); P.w[(size_t)lg + 3] = Xf(tp, norm(fq)); sole(P, m, bs.dir(Vec3(0, 0, -1)), fl);
        }
        // 手
        if (!hand[0].use || !hand[0].weight.empty() || !hand[1].use || !hand[1].weight.empty()) { arms(t, d, bs, P); return; }      // 有一隻手只是偶爾伸出去，或完全照動作
        for (int m = 0; m < 2; m++) reach(P, m, bs.pt(handTarget(m, t, d)), bs);
    }
    void prepare(World& w, const std::vector<std::unique_ptr<Actor>>&) override {
        std::string dep = key + strf("|%g|%g|%g|%g|%g|%g|%g", w.duration, w.fps, w.wind.strength, w.wind.gust, w.wind.speed, w.wind.dir.x, w.wind.dir.z) + motionKey(w, PRE, [&](f32 t, Pose& p) { pose(t, p); });
        if (haveCloth) { std::vector<f32> h; for (f32 t = w.simT0() - PRE; t < w.simT0() + w.simSpan() + 0.1f; t += 0.1f) { const Vec3 p = baseT(t).p; for (int k = 0; k < 9; k++) h.push_back(roundf(flr(p.x + (k % 3 - 1) * 0.45f, p.z + (k / 3 - 1) * 0.45f, p.y + 0.3f) * 1e3f)); } dep += hashOf(h.data(), h.size() * 4); }      // 裙襬會碰到的地面
        farHands(w);
        f64 t0 = nowSec();
        if (haveCloth) { std::string f = cacheKey(w, id + "-cloth", dep); if (!(w.useCache && cl.load(f, w))) { const f32 pre = roundf(PRE * w.fps) / w.fps, T0 = w.simT0();       /* 對齊整格：差半格，人已經走出去兩公分，布會被猛扯一下 */
            auto pf = [&](f32 t, Pose& p) { standing(t, p, 1 - ease((t - T0 + pre - 0.6f) / 1.4f)); }; Pose p0; pf(T0 - pre, p0); placeCloth(p0); cl.simulate(B.m.skel, w, pf, pre, [&](f32 t) { return baseT(t).p + Vec3(0, 0.8f, 0); }); if (w.useCache) cl.save(f); VLOG("  衣服：%zu 個質點、%zu 條約束，%.1f 秒", cl.x.size(), cl.dist.size(), nowSec() - t0); } }
        t0 = nowSec(); std::string h = cacheKey(w, id + "-hair", dep); size_t n = B.hair.guides.size() * (size_t)B.hair.pts;
        if (!(w.useCache && hc.load(h, n, w))) { f32 pad = 0.031f; if (!B.wear.empty()) { pad = 0.010f; for (auto& g : B.wear) if (!g.head && !g.foot && g.made.idx.empty()) for (Vec3 p : {Vec3(0, 1.32f, 0.10f), Vec3(0.09f, 1.36f, 0.09f)}) if (g.region(p) < 0) pad = mmax(pad, g.off(p) + 0.009f); }      // 頭髮離身體多遠：外套越厚越遠
            // 頭髮撞到的身體分三段，各跟各的骨頭：頭、脖子（跟著頸骨彎的膠囊）、軀幹（只到脖子根部）。不能整個人用同一個表面：那裡面有一顆沒轉過去的頭，一轉頭頭髮就被它推開
            Vec3 nc[2]; f32 nr[2]; const Vec3 n1 = at(HB_NECK1), n2 = at(HB_HEAD); for (int k = 0; k < 2; k++) { const SdfFn own = B.shape.own(); const Vec3 m = lerp(n1, n2, k ? 0.75f : 0.25f); auto ext = [&](Vec3 d) { f32 lo = 0.01f, hi = 0.13f; for (int e = 0; e < 18; e++) { const f32 z = (lo + hi) * 0.5f; (own(m + d * z) < 0 ? lo : hi) = z; } return lo; }; nr[k] = mclamp(0.5f * (ext(Vec3(1, 0, 0)) + ext(Vec3(-1, 0, 0))), 0.035f, 0.090f); nc[k] = m + Vec3(0, 0, ext(Vec3(0, 0, 1)) - nr[k]); }
            const f32 yT = n1.y + 0.015f; auto chest = [&](Vec3 b) { return sd::smax(bust(b), b.y - yT, 0.02f); };
            HairSimOpt o; if (B.shape.me.young) o.gravity /= SC; o.damp = 3.0f; o.wind = 0.50f; o.bend = 0.10f; o.sub = 6; o.shape = 0.22f; o.shapeN = 7; const FaceShape& F = B.shape.face; auto col = [&](const Pose& P, const HairRoot& g, Vec3& x) { const f32 more = g.pad; const Xf& hd = P.w[HB_HEAD]; Vec3 l = hd.inv(x) + at(HB_HEAD), q = F.toQ(l); f32 r = len(q); if (r < 0.125f * F.k + more && r > 1e-4f) { f32 R = F.skull(q) + 0.006f + more; if (more > 0) R = mmax(R, F.skull(q) + F.earOut(q, true) + 0.003f); if (r < R) { x = hd.pt(F.toP(q * (R / r)) - at(HB_HEAD)); } } { const Vec3 a = P.w[HB_NECK1].pt(nc[0] - n1), v = P.w[HB_NECK2].pt(nc[1] - at(HB_NECK2)) - a; const f32 u = msat(dot(x - a, v) / mmax(1e-6f, dot(v, v))); const Vec3 e = x - a - v * u; const f32 l = len(e), R = mlerp(nr[0], nr[1], u) + 0.012f + more; if (l < R && l > 1e-4f) x += e * ((R - l) / l); } const Xf& c = P.w[HB_CHEST]; Vec3 b = c.inv(x) + at(HB_CHEST); if (const f32 pad2 = pad + 0.6f * more; b.y < yT + pad2 + 0.03f) { f32 d2 = chest(b) - pad2; if (d2 < 0) { const f32 e = 0.004f; auto T = [&](Vec3 v) { return chest(v); }; Vec3 g = norm(Vec3(T(b + Vec3(e, 0, 0)) - T(b - Vec3(e, 0, 0)), T(b + Vec3(0, e, 0)) - T(b - Vec3(0, e, 0)), T(b + Vec3(0, 0, e)) - T(b - Vec3(0, 0, e)))); x += c.dir(g) * -d2; } f32 k = msmooth(1.54f, 1.47f, b.y), zf = g.ahead ? mmin(0.0f, -0.030f - b.z) : mmax(0.0f, (g.pad > 0 ? 0.050f : 0.004f) - b.z); if (k > 0 && zf != 0) x += c.dir(Vec3(0, 0, 1)) * (zf * 0.30f * k); /* 披在肩後的不要滑到身體前面，垂在肩前的不要滑到後面 */ } }; Cover cv; if (!shId.empty()) buildCover(cv);
            auto over = [&](const Pose& P, const HairRoot& g, f32 t, Vec3& x) { const Xf& c = P.w[HB_CHEST]; Vec3 b = c.inv(x) + at(HB_CHEST); f32 k = msmooth(1.535f, 1.485f, b.y); if (k <= 0) return; const f32 gap = 0.007f + 0.4f * g.pad, z = g.ahead ? cv.at(t, b.x, b.y, true) + gap + b.z : cv.at(t, b.x, b.y, false) + gap - b.z; if (z > 0 && z < 0.30f) x += c.dir(Vec3(0, 0, g.ahead ? -1 : 1)) * (z * k); };
            simHair(B.hair, B.m.skel, w, [&](f32 t, Pose& p) { pose(t, p); }, col, o, hc, over); if (w.useCache) hc.save(h); VLOG("  頭髮：%zu 條引導髮，%.1f 秒", B.hair.guides.size(), nowSec() - t0); }
        if (size_t bad = badHair(hc, B.hair.pts)) LOG("⚠ %s：%zu 條引導髮算壞了", id.c_str(), bad);
    }
    void farHands(const World& w) const {                                     // 手要碰的地方太遠，手臂伸直了還是搆不到：說出來，不要停在半路
        for (int s = 0; s < 2; s++) { if (!hand[s].use) continue; const auto& mk = B.m.marks.at(s ? "hand.R" : "hand.L"); f32 worst = 0; for (int i = 0; i <= 8; i++) { const f32 t = w.duration * i / 8; if (!hand[s].weight.empty() && lut(hand[s].weight, t) < 0.99f) continue; Pose P; pose(t, P); const f32 d = free ? 0 : path.dist(t); worst = mmax(worst, dist((free ? baseT(t) : base(d)).pt(handTarget(s, t, d)), P.w[(size_t)mk.bone].pt(mk.p - at(mk.bone)))); }
            if (worst > 0.05f) C->note(id, strf("%s手搆不到 hands.%s 寫的地方，還差 %.0f 公分", s ? "右" : "左", s ? "right" : "left", worst * SC * 100)); }
    }
    void placeCloth(const Pose& P) {                                          // 靜止姿勢的裁片 → 開始那一刻的世界位置（T 字姿勢，跟著最近的骨頭）
        const Skeleton& sk = B.m.skel; for (size_t i = 0; i < cl.x.size(); i++) { Vec3 x = cl.x[i]; const std::string& n = cl.pieces[(size_t)cl.piece[i]].name; int b = HB_HIPS; if (n == "披肩") b = HB_CHEST; cl.x[i] = P.w[(size_t)b].pt(x - sk.b[(size_t)b].at); }
    }
    std::vector<DynPart> parts() const override { std::vector<DynPart> r = {{B.m.mesh.p.size(), &B.m.mesh}, {hm.p.size(), &hm, &hd}}; if (haveCloth) { for (auto& p : cl.pieces) if (!p.out.idx.empty()) r.push_back({p.out.p.size(), &p.out}); if (rope0 >= 0) r.push_back({bandM.p.size(), &bandM}); } return r; }
    void eval(f32 t) override {
        if (t == evT) return; evT = t; pose(t, cur); hc.sample(t, hg); if (haveCloth) { cl.sample(t, cp); } Xf bs = baseT(t); f32 yaw, pit; lookDir(t, yaw, pit); f32 st = floorf(t * 1.7f), sx = (hashf(hash32((u32)(int)st + 9)) - 0.5f) * 0.07f, sy = (hashf(hash32((u32)(int)st + 77)) - 0.5f) * 0.04f; Vec3 w = free && gaze.empty() ? cur.w[HB_HEAD].dir(Vec3(0, 0, -1)) : bs.dir(rot(qy(yaw) * qx(pit), Vec3(0, 0, -1))), l = rot(conj(cur.w[HB_HEAD].q), w); gx = mclamp(atan2f(-l.x, -l.z) + sx, -0.55f, 0.55f); gy = mclamp(asinf(mclamp(l.y, -1.0f, 1.0f)) + sy, -0.35f, 0.30f);
        FaceState fs; mood.at(t, fs); gx = mclamp(gx + fs.gx, -0.60f, 0.60f); gy = mclamp(gy + fs.gy, -0.45f, 0.35f); fs.gx = gx; fs.gy = gy; face.pose(B, fs); for (int e : {HB_EYEL, HB_EYER}) cur.w[(size_t)e].q = norm(cur.w[HB_HEAD].q * qy(gx) * qx(gy));
        if (hg.size() >= B.hair.guides.size() * (size_t)B.hair.pts) for (auto& g : B.beard) { const Vec3 d = rot(cur.w[HB_HEAD].q, face.moved(B, g.second)); for (int k = 0; k < B.hair.pts; k++) hg[g.first * (size_t)B.hair.pts + (size_t)k] += d; }
        if (SC != 1) { for (auto& b : cur.w) { b.p = b.p * SC; b.s = SC; } for (auto& p : cp) p = p * SC; for (auto& p : hg) p = p * SC; }      // 內部座標 → 世界
        B.shape.me.bones(cur, bm);
        for (auto& e : ex) { const Xf& b = cur.w[(size_t)e.bone]; const f32 a = e.sway * (0.8f * sinf(t * TAU / e.period + e.seed) + 0.35f * noise1(t * 0.7f, 300 + e.seed)); e.now = mtrs(b.pt(e.p - at(e.bone)), b.q * qy(a)) * e.xf; }
    }
    void write(int part, SkinOut o) override {
        if (part == 0) { skinMesh(B.m, bm, o, face.p, face.n, face.uv); if (const f32 kl = raised(cur.w[HB_LEGL]), kr = raised(cur.w[HB_LEGR]); free && kl + kr > 0) parallelFor(B.lap.size(), [&](size_t i) { const Lap& l = B.lap[i]; const Skin4& w = B.m.mesh.skin[l.v]; const f32 k = mlerp(kl, kr, msmooth(-0.10f, 0.10f, l.x)); const Vec3 n0 = B.m.mesh.n[l.v] + l.n * k; Vec3 d, n; for (int e = 0; e < 4; e++) if (w.w[e] > 0) { d += bm[w.j[e]].dir(Vec3(0, 0, 1)) * w.w[e]; n += bm[w.j[e]].dir(n0) * w.w[e]; } o.p[l.v] += d * (l.dz * k); o.a[l.v].n = packSnorm2(octEnc(norm(n))); }, 1024); return; }
        if (part == 1) { writeHair(B.hair, hg, B.m.skel, cur, o); return; }
        int k = part - 2; for (auto& p : cl.pieces) { if (p.out.idx.empty()) continue; if (k-- == 0) { cl.write(p, cp, o); return; } } writeBand(o);
    }
    void writeGuides(int, HairMap o) override { hairGuides(B.hair, hg, cur, o); }
    void skinBones(std::vector<Mat34>& M) const override { M = bm; }
    bool contact(Vec3 p, f32 reach, Vec3* on, Vec3* n) const override {
        if (pOver < 0 || cp.empty()) return false; const ClothPiece& c = cl.pieces[(size_t)pOver];
        // 正面：以裙子「最前面那一層」當表面（從正前方看的高度圖），繩子才不會夾進褶子裡
        if (skT != evT) { skT = evT; const Xf& h = cur.w[HB_HIPS]; std::vector<f32> z((size_t)(SKX * SKY), -9.0f); std::vector<Vec3> l(c.vn); for (size_t i = 0; i < c.vn; i++) { l[i] = h.inv(cp[c.v0 + i]); l[i].z = -l[i].z; } skZ.assign(z.size(), -9.0f);
            for (size_t t = 0; t < c.tri.size(); t += 3) { Vec3 a = l[c.tri[t]], e = l[c.tri[t + 1]], d = l[c.tri[t + 2]]; int x0 = (int)floorf((mmin(a.x, mmin(e.x, d.x)) - SKX0) / SKH), x1 = (int)ceilf((mmax(a.x, mmax(e.x, d.x)) - SKX0) / SKH), y0 = (int)floorf((mmin(a.y, mmin(e.y, d.y)) - SKY0) / SKH), y1 = (int)ceilf((mmax(a.y, mmax(e.y, d.y)) - SKY0) / SKH); f32 f = mmax(a.z, mmax(e.z, d.z)); if (f < -0.02f) continue; for (int y = mmax(0, y0); y <= mmin(SKY - 1, y1); y++) for (int x = mmax(0, x0); x <= mmin(SKX - 1, x1); x++) z[(size_t)(y * SKX + x)] = mmax(z[(size_t)(y * SKX + x)], f); }
            for (int y = 0; y < SKY; y++) for (int x = 0; x < SKX; x++) { f32 m = 0, k = 0; for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { int X = x + a, Y = y + b; if (X < 0 || Y < 0 || X >= SKX || Y >= SKY) continue; f32 q = z[(size_t)(Y * SKX + X)]; if (q > -1) { m += q; k++; } } skZ[(size_t)(y * SKX + x)] = z[(size_t)(y * SKX + x)] > -1 ? mmax(z[(size_t)(y * SKX + x)] - 0.006f, m / k) : -9.0f; } }
        { const Xf& h = cur.w[HB_HIPS]; Vec3 q = h.inv(p); f32 u = (q.x - SKX0) / SKH - 0.5f, v = (q.y - SKY0) / SKH - 0.5f; int x = (int)floorf(u), y = (int)floorf(v); if (x >= 1 && y >= 1 && x < SKX - 2 && y < SKY - 2) { auto Z = [&](int a, int b) { return skZ[(size_t)((y + b) * SKX + x + a)]; }; bool ok = true; for (int b = -1; b <= 2; b++) for (int a = -1; a <= 2; a++) ok &= Z(a, b) > -1;
              if (ok) { f32 a = u - x, b = v - y, f = mlerp(mlerp(Z(0, 0), Z(1, 0), a), mlerp(Z(0, 1), Z(1, 1), a), b), gx_ = mclamp((mlerp(Z(1, 0), Z(2, 0), a) - mlerp(Z(-1, 0), Z(0, 0), a)) / (2 * SKH), -0.9f, 0.9f), gy_ = mclamp((mlerp(Z(0, 1), Z(0, 2), b) - mlerp(Z(0, -1), Z(0, 0), b)) / (2 * SKH), -0.9f, 0.9f); if (f > 0.03f && -q.z < f + reach) { *on = h.pt(Vec3(q.x, q.y, -f)); *n = h.dir(norm(Vec3(-gx_, -gy_, -1))); return true; } } } }
        f32 b = reach * reach; int bi = -1; for (size_t i = 0; i < c.vn; i++) { f32 d = len2(cp[c.v0 + i] - p); if (d < b) { b = d; bi = (int)i; } } if (bi < 0) return false;
        int i = bi % c.nu, k = bi / c.nu; auto g = [&](int a, int e) { return cp[c.v0 + (size_t)(mclamp(e, 0, c.nv - 1) * c.nu + mclamp(a, 0, c.nu - 1))]; }; Vec3 m; for (int e = -2; e <= 2; e++) m += cross(g(i + 6, k + e * 2) - g(i - 6, k + e * 2), g(i, k + e * 2 + 3) - g(i, k + e * 2 - 3)); if (dot(m, xz(g(i, k) - cur.w[HB_HIPS].p)) < 0) m = -m; *on = g(i, k); *n = norm(m); return true;
    }
    bool where(const std::string& n0, f32 t, Xf* x) const override { const std::string n = n0.empty() ? "head" : n0; auto it = B.m.marks.find(n); const int b = it != B.m.marks.end() ? it->second.bone : B.m.skel.find(n); if (b < 0) return false; Pose P; pose(t, P); const Xf& w = P.w[(size_t)b]; *x = Xf((it != B.m.marks.end() ? w.pt(it->second.p - at(b)) : w.p) * SC, w.q); return true; }
    bool mark(const std::string& n, Vec3* p) const override { auto it = B.m.marks.find(n); if (it != B.m.marks.end()) { *p = cur.w[(size_t)it->second.bone].pt(it->second.p - at(it->second.bone)); return true; } int b = B.m.skel.find(n); if (b < 0) return false; *p = cur.w[(size_t)b].p; return true; }
    bool frame(const std::string& n, Xf* x) const override { auto it = B.m.marks.find(n); int b = it != B.m.marks.end() ? it->second.bone : B.m.skel.find(n); if (b < 0 || !mark(n, &x->p)) return false; x->q = cur.w[(size_t)b].q; return true; }
    Xf root(f32 t) const override { Xf r = free ? baseT(t) : base(path.dist(t), 3); if (SC != 1) r.p = r.p * SC; return r; }
};
ActorReg r1("human", []() -> std::unique_ptr<Actor> { return std::make_unique<HumanActor>(); }, "人。走路線：path、start、side、speed、motion（走路的片段）；不走路線：at、turn（或 on 放在別的角色上）＋ motion（一段或 [{ t, clip, from, to, speed, loop, blend }]）或 pose（stand、sit，或關鍵格 [{ t, base, 關節名: [x,y,z] }]）。身體 height、body { sex, weight }；衣著 wear [{ kind: top／pants／skirt／shoes／hat… }] 或 dress；表情 expression（{ smile, talk, mouth: \"a i u - \", step }，或帶 t、over 的關鍵格）；hands、hair*；gaze（一個點、\"別人的 id.head\"，或 [{ t, at, world }]）；換零件 parts [{ model, on, at [右, 上, 前], turn, scale, mirror, sway }]、hide（head、neck、hand.R、foreArm.L、leg.R…）");
}  // namespace
}  // namespace i2m
