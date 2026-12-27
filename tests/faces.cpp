// 臉：16 張預設臉（assets/human/faces.bin）、face.from、照著臉模貼合（face fit）和量臉模（face measure）
#include <set>

#include "../engine/gen/face.h"
#include "../engine/gen/facefit.h"
#include "../engine/gen/human.h"
#include "test.h"

static const FaceLib* lib() { std::string e; const FaceLib* L = FaceLib::get(&e); CHECK(L, "%s", e.c_str()); return L; }
static std::vector<Vec3> headOf(const FaceData& f) { const BodyBase& B = *BodyBase::get(); std::vector<Vec3> p(B.head.size()); for (size_t h = 0; h < p.size(); h++) p[h] = B.mean[B.head[h]] + f.d[h]; return p; }
static std::vector<u32> headSkin() { const BodyBase& B = *BodyBase::get(); std::vector<u32> T; for (size_t f = 0; f < B.quads.size(); f += 4) { const u32* q = &B.quads[f]; bool in = B.mat[q[0]] == BodyBase::SKIN; for (int k = 0; k < 4; k++) in &= B.headOf[q[k]] >= 0; if (in) for (int k : {0, 1, 2, 0, 2, 3}) T.push_back(q[k]); } return T; }
static bool shape(BodyShape& s, const std::string& def, GenCtx& c) { const bool ok = s.build(c, J(def.c_str()), "p"); CHECK(ok && c.errors.empty(), "%s：%s", def.c_str(), c.errors.empty() ? "" : c.errors[0].c_str()); return ok && c.errors.empty(); }
static f32 cm(const BodyShape& s, const std::string& n) { return s.size(s.b->faceSizes[(size_t)s.b->find(s.b->faceSizes, n)]) * 100; }

TEST(f_lib, "臉 16 張預設臉都在：中英文名字、性別、年紀、建議的顏色都合理，沒有壞掉的數字") {
    const FaceLib* L = lib(); if (!L) return; CHECK(L->face.size() == 16, "有 %zu 張", L->face.size()); struct K { const char *en, *zh; int n; f32 male, lo, hi; };
    for (const K& k : {K{"man", "成年男", 4, 1, 20, 55}, K{"woman", "成年女", 4, 0, 20, 55}, K{"boy", "男童", 2, 1, 5, 12}, K{"girl", "女童", 2, 0, 5, 12}, K{"oldman", "老男", 2, 1, 62, 90}, K{"oldwoman", "老女", 2, 0, 62, 90}}) for (int i = 1; i <= k.n; i++) {
        const std::string n = strf("%s-%d", k.en, i); const FaceData *f = L->find(n), *z = L->find(strf("%s%d", k.zh, i)); CHECK(f && f == z, "%s 找不到，或中文名對到別張", n.c_str()); if (!f) continue; CHECK(f->male == k.male && f->age >= k.lo && f->age <= k.hi, "%s：性別 %.1f、%.0f 歲", n.c_str(), f->male, f->age);
        CHECK(f->tones && luma(f->skin) > 0.02f && luma(f->skin) < 0.75f && f->skin.x > f->skin.y && f->skin.y > f->skin.z, "%s 的膚色 %s 不像皮膚", n.c_str(), hexOf(f->skin).c_str()); CHECK(luma(f->iris) < 0.45f && luma(f->brow) < luma(f->skin) && f->lips.x > f->lips.y, "%s 的虹膜 %s、眉毛 %s、嘴唇 %s", n.c_str(), hexOf(f->iris).c_str(), hexOf(f->brow).c_str(), hexOf(f->lips).c_str()); CHECK(f->arch.size() == 18, "%s 沒有眉形", n.c_str());
        int bad = 0; for (auto& d : f->d) bad += !(len(d) < 0.06f); for (auto& t : f->tint) for (int q = 0; q < 3; q++) bad += !(t[q] > 0.15f && t[q] < 2.0f); for (f32 x : f->crease) bad += !(fabsf(x) < 0.0025f); CHECK(bad == 0 && f->d.size() == BodyBase::get()->head.size() && f->tint.size() == HeadFine::get().sd.size() && f->crease.size() == f->tint.size(), "%s 有 %d 個數字不對", n.c_str(), bad);
    }
    CHECK(!L->find("woman-9") && L->names().find("oldwoman-2") != std::string::npos);
}

TEST(f_bad, "臉 faces.bin、.face 壞了要講清楚，不能照讀") {
    const FaceLib* L = lib(); if (!L) return; const std::string p = joinPath(tmpDir(), "a.face"); std::string raw, e; CHECK(saveFaces(p, {L->face[0]}) && readFile(p, raw)); std::vector<FaceData> f; CHECK(loadFaces(p, f, &e) && f.size() == 1 && f[0].name == L->face[0].name, "%s", e.c_str());
    auto bad = [&](std::string s, const char* what) { writeFile(p, s); e.clear(); f.clear(); CHECK(!loadFaces(p, f, &e) && e.find("a.face") != std::string::npos, "%s的檔案居然讀得進來：%s", what, e.c_str()); }; bad(raw.substr(0, raw.size() / 2), "只有一半"); bad(raw.substr(0, 9), "只有 9 個位元組"); bad("", "空"); bad("solid", "別種"); { std::string s = raw; s[s.size() * 2 / 3] ^= 4; bad(s, "中間錯一個位元"); } { std::string s = raw; s[4] = 77; bad(s, "別的版本"); } e.clear(); CHECK(!loadFaces(joinPath(tmpDir(), "沒有.face"), f, &e) && !e.empty());
    GenCtx c; c.dir = tmpDir(); BodyShape s; writeFile(p, raw.substr(0, 5000)); CHECK(!s.build(c, J(R"({"face":{"from":"a.face"}})"), "p") && !c.errors.empty() && c.errors[0].find("a.face") != std::string::npos, "影片用到壞的 .face 要說是哪一個檔");
}

TEST(f_clean, "臉 預設臉的皮膚不折起來、不穿過自己，左右差不多") {
    const FaceLib* L = lib(); if (!L) return; const BodyBase& B = *BodyBase::get(); const auto T = headSkin(); const auto &lu = B.maskOf("lipUp"), &ll = B.maskOf("lipLow"), &fm = B.maskOf("face"); const Vec3 c = (B.joint[HB_EYEL] + B.joint[HB_EYER]) * 0.5f; std::vector<std::string> bad(L->face.size());
    parallelFor(L->face.size(), [&](size_t w) {
        const FaceData& f = L->face[w]; std::vector<Vec3> p = B.mean; for (size_t h = 0; h < f.d.size(); h++) p[B.head[h]] += f.d[h]; Bvh V; V.build(p, T); int hit = 0, flip = 0; auto lips = [&](u32 v) { const Vec3 q = B.mean[v] - c; const size_t h = (size_t)B.headOf[v]; return lu[h] + ll[h] > 0.02f || (q.y < -0.045f && q.y > -0.075f && fabsf(q.x) < 0.035f); };      // 上下唇本來就貼在一起
        for (size_t t = 0; t < T.size(); t += 3) { for (size_t k = 0; k < 3; k++) { const u32 x = T[t + k], y = T[t + (k + 1) % 3]; if (x > y || lips(x)) continue; Vec3 o = p[x], d = p[y] - o; const f32 l = len(d); d = d / l; for (f32 s = 0; s < l;) { const Hit h = V.ray(o + d * s, d, l - s); if (!h.ok()) break; const u32* I = &T[(size_t)V.order[h.tri] * 3]; bool own = false; for (int z = 0; z < 3; z++) own |= I[z] == x || I[z] == y; hit += !own; s += h.t + 1e-6f; } }
            const u32* I = &T[t]; auto nr = [&](const std::vector<Vec3>& q) { return norm(cross(q[I[1]] - q[I[0]], q[I[2]] - q[I[0]])); }; flip += !lips(I[0]) && dot(nr(B.mean), nr(p)) < -0.1f; }
        f32 m = 0, n = 0; for (size_t h = 0; h < f.d.size(); h++) if (fm[h] > 0.5f && B.mat[B.head[h]] == BodyBase::SKIN) { const Vec3 a = p[B.head[h]], b = p[B.mirror[B.head[h]]]; m += dist(a, Vec3(-b.x, b.y, b.z)); n++; } m = m / n * 1000;
        if (hit > 0 || flip > 40 || m > 1.5f) bad[w] = strf("皮膚穿過自己 %d 處、翻面 %d 個、左右差 %.2f 公釐", hit, flip, m); }, 1);
    for (size_t w = 0; w < bad.size(); w++) CHECK(bad[w].empty(), "%s：%s", L->face[w].name.c_str(), bad[w].c_str());
}

// 眼皮在每一種張開的程度、每個視線都包著眼球，閉緊了沒有縫；大笑看得到牙齒；68 個基本表情的幅度和一般的臉差不多
static void moves(const std::vector<std::string>& from, const std::string& dir = "") {
    auto build = [&](const std::string& f, HumanBuild& B, FaceRig& F) { GenCtx c; c.dir = dir; c.materials = stdMaterials(); const std::string t = "{\"make\":\"human\",\"id\":\"a\",\"wear\":[\"tshirt\"],\"hairStyle\":\"none\",\"face\":{\"from\":" + f + "}}"; const Json j = J(t.c_str()); const bool ok = buildHuman(c, j, B, "p"); CHECK(ok && c.errors.empty(), "%s", c.errors.empty() ? "" : c.errors[0].c_str()); if (ok) buildHairdo(c, j, B, "p"), F.init(B); return ok; };
    auto reach = [](const HumanBuild& B, FaceRig& F) { std::vector<f32> r; FaceState z; F.pose(B, z); const std::vector<Vec3> p0 = F.p; for (size_t k = 0; k < 68; k++) { FaceState s; s.w[k] = 1; F.pose(B, s); f32 m = 0; for (size_t i = 0; i < p0.size(); i++) { const f32 d = dist(F.p[i], p0[i]); m = !(d < 1) ? 9 : mmax(m, d); } r.push_back(m / B.shape.me.k); } return r; };
    HumanBuild N; FaceRig R; if (!build(R"({"woman-1":1,"woman-2":1,"woman-3":1,"woman-4":1,"man-1":1,"man-2":1,"man-3":1,"man-4":1})", N, R)) return; const std::vector<f32> usual = reach(N, R);
    for (auto& name : from) {
        HumanBuild B; FaceRig F; if (!build("\"" + name + "\"", B, F)) continue; const char* id = name.c_str(); const Mesh& m = B.m.mesh; std::vector<u32> tri; for (size_t i = 0; i < m.idx.size(); i += 3) if (m.p[m.idx[i]].y > B.shape.me.jb[HB_NECK2].y && B.m.mats[m.aux[m.idx[i]] & 255].kind != K_HAIR) tri.insert(tri.end(), {m.idx[i], m.idx[i + 1], m.idx[i + 2]});
        auto look = [&](const FaceState& s) { std::vector<Vec3> p = F.p; for (size_t i = 0; i < p.size(); i++) if (B.m.mats[m.aux[i] & 255].kind == K_EYE) { const Vec3 e = B.shape.me.jb[p[i].x > 0 ? HB_EYER : HB_EYEL]; p[i] = e + rot(qy(s.gx) * qx(s.gy), p[i] - e); } Bvh b; b.build(p, tri); return b; };
        for (f32 sh : {0.0f, 0.3f, 0.6f, 0.85f, 1.0f}) for (Vec2 g : {Vec2(0, 0), Vec2(0.4f, 0.2f), Vec2(-0.3f, -0.35f)}) {
            FaceState s; s.shut[0] = s.shut[1] = sh; s.gx = g.x; s.gy = g.y; F.pose(B, s); const Bvh b = look(s); f32 gap = 0, over = 0, most = 0; int out = 0, seen = 0;
            for (int e = 0; e < 2; e++) for (int i = 0; i < 24; i++) { const f32 u = mlerp(0.06f, 0.94f, i / 23.0f), x = F.lidX(e, u); const Vec2 y = F.lids(B, e, u); if (sh >= 1) { gap = mmax(gap, y.x - y.y); over = mmax(over, y.y - y.x); } for (int v = -20; v <= 20; v++) { const f32 yy = 0.5f * (y.x + y.y) + v * 0.0006f; const Hit h = b.ray(Vec3(x, yy, -0.4f), Vec3(0, 0, 1), 1); if (!h.ok() || B.m.mats[m.aux[tri[b.order[h.tri] * 3]] & 255].kind != K_EYE) continue; seen++; const f32 o = mmax(yy - y.x, y.y - yy); out += o > 0.0012f; most = mmax(most, o); } }
            CHECK(out == 0, "%s 閉 %.2f、視線 (%.1f, %.1f)：眼球在 %d 個地方穿出眼皮，最多 %.2f 公釐", id, sh, g.x, g.y, out, most * 1000); if (sh >= 1) CHECK(gap < 0.0004f && over < 0.0006f && seen < 6, "%s 閉緊以後還留 %.2f 公釐的縫、疊過頭 %.2f 公釐，看得到 %d 點眼球", id, gap * 1000, over * 1000, seen); if (sh <= 0 && g.x == 0) CHECK(seen > 90, "%s 張開的時候只看到 %d 點眼球", id, seen);
        }
        { FaceState s; s.add("laugh", 1); F.pose(B, s); const Bvh b = look(s); const Vec3 q = B.shape.me.point("lip.middle"); int teeth = 0; for (int i = -16; i <= 16; i++) for (int v = -14; v <= 14; v++) { const Hit h = b.ray(Vec3(q.x + i * 0.0015f, q.y + v * 0.001f, -0.4f), Vec3(0, 0, 1), 1); teeth += h.ok() && B.m.matNames[m.aux[tri[b.order[h.tri] * 3]] & 255] == "teeth"; } CHECK(teeth > 50, "%s 大笑只看到 %d 點牙齒", id, teeth); }
        const std::vector<f32> r = reach(B, F); f32 lo = 9, hi = 0; size_t a = 0, b2 = 0; for (size_t k = 0; k < r.size(); k++) if (usual[k] > 0.0010f) { const f32 q = r[k] / usual[k]; if (q < lo) lo = q, a = k; if (q > hi) hi = q, b2 = k; } CHECK(lo > 0.5f && hi < 1.8f, "%s 的表情幅度：%s 只有一般的 %.2f 倍、%s 有 %.2f 倍", id, FaceState::basic()[a].c_str(), lo, FaceState::basic()[b2].c_str(), hi);
    }
}
TEST(f_moves1, "臉 表情 成年女 1–4：眼皮閉合、眼球不穿出來、大笑看得到牙齒、68 個表情的幅度") { moves({"woman-1", "woman-2", "woman-3", "woman-4"}); }
TEST(f_moves2, "臉 表情 成年男 1–4：眼皮閉合、眼球不穿出來、大笑看得到牙齒、68 個表情的幅度") { moves({"man-1", "man-2", "man-3", "man-4"}); }
TEST(f_moves3, "臉 表情 男童、女童：眼皮閉合、眼球不穿出來、大笑看得到牙齒、68 個表情的幅度") { moves({"boy-1", "boy-2", "girl-1", "girl-2"}); }
TEST(f_moves4, "臉 表情 老男、老女：眼皮閉合、眼球不穿出來、大笑看得到牙齒、68 個表情的幅度") { moves({"oldman-1", "oldman-2", "oldwoman-1", "oldwoman-2"}); }

TEST(f_lids, "臉 眼睛改寬、睜大、臉改窄以後，原本貼在眼球外面的眼皮還在外面") {
    if (!lib()) return; const BodyBase& B = *BodyBase::get(); GenCtx c;
    struct K { const char *from, *sizes; }; for (const K& k : {K{"", R"("eyeOpen":0.6,"eyeWidth":2.9)"}, K{"woman-2", R"("eyeWidth":3.3,"eyeOpen":1.15)"}, K{"man-1", R"("width":12.4,"eyeWidth":3.2)"}, K{"boy-2", R"("eyeOpen":1.15,"eyeWidth":3.0)"}}) {
        const std::string f = *k.from ? strf("\"from\":\"%s\"", k.from) : std::string(); BodyShape a, b; if (!shape(a, "{\"face\":{" + f + "}}", c) || !shape(b, "{\"face\":{" + f + (f.empty() ? "" : ",") + k.sizes + "}}", c)) return;
        auto room = [&](const BodyShape& s, bool right) { const Vec3 e = s.rawJ[right ? HB_EYER : HB_EYEL]; const auto ball = eyeProfile(B, s.raw, right, e); std::vector<f32> g(B.head.size(), 9.0f); for (size_t h = 0; h < g.size(); h++) { const u32 v = B.head[h]; if (B.mat[v] != BodyBase::SKIN || (B.mean[v].x > 0) != right) continue; const Vec3 q = s.raw[v] - e; const f32 l = len(q), an = acosf(mclamp(-q.z / l, -1.0f, 1.0f)); if (l < 1.5f * ball[30] && an < 70 * DEG) g[h] = l - eyeRadius(ball, an); } return g; };
        int near = 0, in = 0; f32 most = 0; for (bool right : {true, false}) { const auto g0 = room(a, right), g1 = room(b, right); for (size_t h = 0; h < g0.size(); h++) if (g0[h] < 9 && g0[h] > 0.0002f && g1[h] < 9) { near++; in += g1[h] < -0.00005f; most = mmin(most, g1[h]); } }
        CHECK(near > 200 && in == 0, "%s{%s}：%d 個點有 %d 個陷進眼球，最深 %.2f 公釐", k.from, k.sizes, near, in, -most * 1000); }
}

TEST(f_pick, "臉 沒寫 face.from：照性別、年紀從同一類挑兩張混合；同一個 seed 永遠一樣，不同的人不一樣") {
    if (!lib()) return; GenCtx c; const Json none = Json::obj(); auto key = [](const FaceMix& m) { std::string s; for (auto& x : m.of) s += strf("%s %.2f ", x.first->name.c_str(), x.second); return s; };
    struct K { f32 male, age; const char* pre; size_t n; }; for (const K& k : {K{0, 8, "girl-", 2}, K{1, 8, "boy-", 2}, K{0, 30, "woman-", 4}, K{1, 30, "man-", 4}, K{0, 72, "oldwoman-", 2}, K{1, 72, "oldman-", 2}}) {
        std::set<std::string> seen; for (u32 s = 1; s <= 40; s++) { const FaceMix m = pickFace(c, none, k.male, k.age, s, "p"); f32 sum = 0; bool in = true; for (auto& x : m.of) sum += x.second, in &= x.first->name.rfind(k.pre, 0) == 0; CHECK(m.on() && !m.given && in && m.of.size() == 2 && fabsf(sum - 1) < 1e-4f, "%s seed %u：%s", k.pre, s, key(m).c_str()); CHECK(key(m) == key(pickFace(c, none, k.male, k.age, s, "p"))); seen.insert(key(m)); } CHECK(seen.size() >= 25, "%s 40 個人只有 %zu 種臉", k.pre, seen.size());
        const FaceMix a = pickFace(c, none, k.male, k.age, 0, "p"); CHECK(a.of.size() == k.n && fabsf(a.of[0].second - 1.0f / k.n) < 1e-4f, "seed 0 是這一類的平均：%s", key(a).c_str()); }
    { const FaceMix a = pickFace(c, none, 0, 15, 5, "p"), b = pickFace(c, none, 0, 15.3f, 5, "p"); f32 kid = 0, grown = 0, d = 0; for (size_t i = 0; i < a.of.size(); i++) { (a.of[i].first->age < 13 ? kid : grown) += a.of[i].second; if (i < b.of.size()) d = mmax(d, fabsf(a.of[i].second - b.of[i].second)); } CHECK(kid > 0.2f && grown > 0.2f && d < 0.08f, "15 歲：小孩的臉 %.2f、大人的臉 %.2f；差三個月變了 %.2f", kid, grown, d); }
}

TEST(f_from, "臉 face.from：中英文名字、比例、自己的 .face 檔；再疊上公分數；寫錯要說有哪些") {
    const FaceLib* L = lib(); if (!L) return; const BodyBase& B = *BodyBase::get(); GenCtx c; c.dir = tmpDir(); BodyShape a, b; if (!shape(a, R"({"seed":4,"face":{"from":"man-2"}})", c) || !shape(b, R"({"seed":4,"face":{"from":"成年男2"}})", c)) return; f32 d = 0; for (size_t i = 0; i < a.raw.size(); i++) d = mmax(d, dist(a.raw[i], b.raw[i])); CHECK(d == 0, "中文名和英文名做出來差 %.3f 公釐", d * 1000);
    { const FaceData &x = *L->find("woman-1"), &y = *L->find("woman-3"); const FaceMix m = pickFace(c, J(R"({"face":{"from":{"woman-1":3,"成年女3":2}}})"), 0, 30, 1, "p"); const auto o = m.offsets(); f32 e = 0; for (size_t h = 0; h < o.size(); h++) e = mmax(e, dist(o[h], x.d[h] * 0.6f + y.d[h] * 0.4f)); CHECK(m.given && m.of.size() == 2 && e < 1e-6f, "3：2 的混合差 %.4f 公釐", e * 1000); const Vec3 s = m.tone(&FaceData::skin, Vec3()); CHECK(luma(s) > luma(y.skin) && luma(s) < luma(x.skin), "混合的膚色要在兩個人中間"); }
    { CHECK(saveFaces(joinPath(tmpDir(), "mine.face"), {*L->find("oldwoman-1")})); BodyShape p, q; if (!shape(p, R"({"seed":2,"face":{"from":"oldwoman-1"}})", c) || !shape(q, R"({"seed":2,"face":{"from":"mine.face"}})", c)) return; f32 e = 0; for (size_t i = 0; i < p.raw.size(); i++) e = mmax(e, dist(p.raw[i], q.raw[i])); CHECK(e < 0.00005f, "存成 .face 再用，差 %.3f 公釐", e * 1000); }
    { Json w = Json::obj(); w.set("from", Json("man-2")); struct K { const char* n; f32 k; }; const K ks[] = {{"jaw", 1.06f}, {"mouth", 0.94f}, {"noseWidth", 1.08f}, {"eyeGap", 1.04f}, {"length", 0.97f}}; for (auto& k : ks) w.set(k.n, Json(cm(a, k.n) * k.k)); BodyShape s; if (!shape(s, "{\"seed\":4,\"face\":" + w.dump() + "}", c)) return; for (auto& k : ks) CHECK(fabsf(cm(s, k.n) - w[k.n].f()) < 0.05f, "%s 要 %.2f、做出 %.2f 公分", k.n, w[k.n].f(), cm(s, k.n)); }
    { BodyShape k, g; if (!shape(k, R"({"seed":3,"face":{"from":"boy-1"}})", c) || !shape(g, R"({"seed":3,"body":{"age":30},"face":{"from":"boy-1"}})", c)) return; CHECK(k.height < 1.45f && k.boy > 0.5f && g.height > 1.55f, "指定男童的臉、沒寫年紀：身高 %.2f；寫了 30 歲：%.2f", k.height, g.height); }
    auto wrong = [&](const char* t, const char* say) { GenCtx e; BodyShape s; CHECK(!s.build(e, J(t), "p") && !e.errors.empty() && e.errors[0].find(say) != std::string::npos, "%s：%s", t, e.errors.empty() ? "沒有說哪裡錯" : e.errors[0].c_str()); }; wrong(R"({"face":{"from":"woman-7"}})", "woman-4"); wrong(R"({"face":{"from":{"woman-1":0.5,"阿明":0.5}}})", "阿明"); wrong(R"({"face":{"from":{"woman-1":-1}}})", "0 以上"); wrong(R"({"face":{"from":[1,2]}})", "比例"); wrong(R"({"face":{"from":"faces/沒有.face"}})", "沒有.face");
    (void)B;
}

TEST(f_cache, "臉 重貼過的 .face 檔，內容變了快取就要重做") {
    const FaceLib* L = lib(); if (!L) return; const std::string d = tmpDir(), p = joinPath(d, "c.face"); const Json one = J(R"({"face":{"from":"c.face"}})"), mix = J(R"({"face":{"from":{"c.face":0.5,"man-1":0.5}}})"); saveFaces(p, {L->face[0]}); const std::string a = faceFiles(one, d), b = faceFiles(mix, d); saveFaces(p, {L->face[1]}); CHECK(!a.empty() && !b.empty() && faceFiles(one, d) != a && faceFiles(mix, d) != b); CHECK(faceFiles(J(R"({"face":{"from":"man-1"}})"), d).empty(), "預設臉跟著引擎的版本走，不必看檔案");
}

// 一張臉改過形狀、存成臉模（帶顏色的 OBJ），搬動之後再貼回來
static void back(const char* name, const char* how, const std::function<void(FaceScan&)>& harm, const char* keep = nullptr) {
    const FaceLib* L = lib(); if (!L) return; const BodyBase& B = *BodyBase::get(); FaceData f = *L->find(name); const auto& fm = B.maskOf("face"); const Vec3 eye = (B.joint[HB_EYEL] + B.joint[HB_EYER]) * 0.5f; Vec3 tip; { const auto& t = B.points[(size_t)B.pointId.at("nose.tip")]; for (int k = 0; k < 3; k++) tip += (B.mean[t.v[k]] + f.d[(size_t)B.headOf[t.v[k]]]) * t.w[k]; }
    for (size_t h = 0; h < f.d.size(); h++) { const Vec3 p = B.mean[B.head[h]] + f.d[h] - eye; const f32 low = msmooth(-0.020f, -0.090f, p.y); f.d[h] += Vec3(p.x * 0.05f * low, p.y * 0.03f * low, 0) + Vec3(0, 0, -0.0025f) * expf(-0.5f * len2(p + eye - tip) / sq(0.014f)); }      // 下巴寬一點、長一點，鼻尖高 2.5 公釐
    const std::string path = joinPath(tmpDir(), std::string(name) + ".obj"); CHECK(saveHead(path, f)); FaceScan s; std::string e; CHECK(s.load(path, &e), "%s", e.c_str()); harm(s); s.build(); FaceFitResult r; if (!fitFace(s, {}, r, &e)) { CHECK(false, "%s（%s）：%s", name, how, e.c_str()); return; }
    const std::vector<Vec3> g = headOf(f); auto w = [&](size_t h) { return B.mat[B.head[h]] == BodyBase::SKIN ? fm[h] : 0.0f; }; std::vector<Vec3> q = r.head; f32 W = 0;      // 臉模沒有比例尺、也沒有絕對的朝向：大小、位置、整顆頭的俯仰對齊以後再比
    for (int it = 0; it < 6; it++) { Vec3 ca, cb, t; W = 0; for (size_t h = 0; h < g.size(); h++) ca += q[h] * w(h), cb += g[h] * w(h), W += w(h); ca = ca / W; cb = cb / W; f32 aa = 0, ab = 0; for (size_t h = 0; h < g.size(); h++) { const Vec3 a = q[h] - ca, b = g[h] - cb; aa += w(h) * len2(a); ab += w(h) * dot(a, b); t += cross(a, b) * w(h); } t = t * (1.5f / aa); const Quat z = qaxis(norm(t + Vec3(1e-12f, 0, 0)), len(t)); for (auto& p : q) p = cb + rot(z, p - ca) * (ab / aa); }
    std::vector<Vec3> full = B.mean; for (size_t h = 0; h < g.size(); h++) full[B.head[h]] = g[h]; Bvh V; V.build(full, headSkin()); f32 m = 0, far_ = 0; for (size_t h = 0; h < g.size(); h++) if (w(h) > 0) { m += w(h) * V.closest(q[h], 0.02f, nullptr, nullptr); far_ += w(h) * dist(q[h], g[h]); } m = m / W * 1000; far_ = far_ / W * 1000;
    CHECK(m < 0.3f && far_ < 0.6f, "%s（%s）：貼回來離原來的表面平均 %.2f 公釐、同一個點平均差 %.2f 公釐", name, how, m, far_); const auto a = faceSizes(g, 0.211f), b = faceSizes(q, 0.211f); for (size_t i = 0; i < a.size(); i++) CHECK(fabsf(a[i].second - b[i].second) < (a[i].first == "brow" ? 0.0015f : 0.0010f), "%s（%s）：%s 本來 %.2f 公分，貼回來 %.2f", name, how, a[i].first.c_str(), a[i].second * 100, b[i].second * 100);
    if (keep) { CHECK(saveFaces(joinPath(tmpDir(), keep), {r.face})); moves({keep}, tmpDir()); }
}
TEST(f_fit1, "臉模 改過形狀的臉存成網格再貼回來：回到原樣，表情和閉眼照常") { back("woman-1", "原樣", [](FaceScan&) {}, "woman.face"); }
TEST(f_fit2, "臉模 轉過頭、單位是公分的，一樣貼得回來") { back("man-4", "轉 25 度、公分", [](FaceScan& s) { const Quat q = qy(25 * DEG) * qx(6 * DEG); for (auto& p : s.p) p = rot(q, p) * 100 + Vec3(12, -40, 3); }); }
TEST(f_fit3, "臉模 表面有雜訊、單位是公釐、Z 軸朝上的，一樣貼得回來") { back("oldwoman-2", "雜訊、公釐、Z 朝上", [](FaceScan& s) { Rng r(7); for (auto& p : s.p) { p += Vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)) * 0.00015f; p = Vec3(p.x, -p.z, p.y) * 1000; } }); }

TEST(f_odd, "臉模 讀不懂的檔案、不是臉的東西，要說清楚") {
    const std::string d = tmpDir(); std::string e; auto bad = [&](const char* n, const std::string& s, const char* what) { writeFile(joinPath(d, n), s); FaceScan f; e.clear(); const bool ok = f.load(joinPath(d, n), &e); CHECK(!ok && !e.empty(), "%s居然讀得進來", what); }; bad("a.glb", "glTF", "只有四個字的 GLB"); bad("b.glb", std::string("glTF\2\0\0\0\xff\xff\0\0", 12), "只有檔頭的 GLB"); bad("c.obj", "v 0 0 0\nv 1 0 0\n", "沒有面的 OBJ"); bad("d.obj", "v 0 0 0\nf 1 2 3\n", "用到不存在的點的 OBJ"); bad("e.stl", "solid", "別種格式"); { FaceScan f; e.clear(); CHECK(!f.load(joinPath(d, "沒有這個.obj"), &e) && !e.empty()); }
    std::string o; const int n = 24; for (int i = 0; i <= n; i++) for (int k = 0; k <= n; k++) { const f32 a = PI * i / n, b = 2 * PI * k / n; o += strf("v %.4f %.4f %.4f\n", sinf(a) * cosf(b), cosf(a), sinf(a) * sinf(b)); } for (int i = 0; i < n; i++) for (int k = 0; k < n; k++) { const int v = i * (n + 1) + k + 1; o += strf("f %d %d %d %d\n", v, v + 1, v + n + 2, v + n + 1); } writeFile(joinPath(d, "ball.obj"), o); FaceScan f; e.clear(); CHECK(f.load(joinPath(d, "ball.obj"), &e), "%s", e.c_str()); FaceFitResult r; CHECK(!fitFace(f, {}, r, &e) && e.size() > 20, "一顆球不是臉，要說對不起來、可以怎麼辦：%s", e.c_str());
}

TEST(f_near, "臉模 量臉模：找得回是哪兩張臉混的，公分數和做出來的人一樣") {
    if (!lib()) return; GenCtx c; const char* t = R"({"seed":1,"face":{"from":{"man-1":0.65,"man-4":0.35}}})"; const FaceMix m = pickFace(c, J(t), 1, 30, 1, "p"); f32 left = 0; const auto n = nearestFaces(m.offsets(), 3, &left); std::string say; for (auto& x : n) say += strf("%s %.2f ", x.first->name.c_str(), x.second); f32 a = 0, b = 0; for (auto& x : n) { if (x.first->name == "man-1") a = x.second; if (x.first->name == "man-4") b = x.second; } CHECK(fabsf(a - 0.65f) < 0.06f && fabsf(b - 0.35f) < 0.06f && left < 0.0004f, "找到的是 %s（還差 %.2f 公釐）", say.c_str(), left * 1000);
    { const FaceMix far_ = pickFace(c, J(R"({"face":{"from":{"woman-4":0.6,"oldman-2":0.4}}})"), 0, 40, 1, "p"); auto all = [&](f32 male, f32 age, const char* pre) { const auto l = nearestFaces(far_.offsets(), 3, &left, male, age); std::string w; bool ok = !l.empty(); f32 sum = 0; for (auto& x : l) ok &= x.first->name.rfind(pre, 0) == 0, sum += x.second, w += x.first->name + " "; CHECK(ok && fabsf(sum - 1) < 1e-4f, "只能在同性別、同年齡層裡混（%s…），結果是 %s", pre, w.c_str()); }; all(-1, -1, "woman-"); all(1, 30, "man-"); all(1, -1, "oldman-"); all(1, 70, "oldman-"); all(0, 8, "girl-"); }      // 形狀像老男人的女人：不能把老人的皺紋和膚色混進來
    BodyShape s; if (!shape(s, t, c)) return; const BodyBase& B = *BodyBase::get(); const auto o = m.offsets(); std::vector<Vec3> h(o.size()); for (size_t i = 0; i < h.size(); i++) h[i] = B.mean[B.head[i]] + o[i]; for (auto& x : faceSizes(h, s.size(B.sizes[(size_t)B.find(B.sizes, "head")]))) CHECK(fabsf(x.second * 100 - cm(s, x.first)) < 0.05f, "%s：量臉模 %.2f 公分、做出來的人 %.2f 公分", x.first.c_str(), x.second * 100, cm(s, x.first));
}
