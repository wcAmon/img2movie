// 人：年紀（body.age）的比例、衣服、動作；頭髮長在哪裡；皮膚和眼睛哪裡亮哪裡暗
#include "../engine/anim/rig.h"
#include "../engine/gen/human.h"
#include "../engine/live/castbake.h"
#include "test.h"

static bool person(BodyShape& s, const char* def) { GenCtx c; const bool ok = s.build(c, J(def), "p"); CHECK(ok && c.errors.empty(), "%s：%s", def, c.errors.empty() ? "" : c.errors[0].c_str()); return ok; }
static f32 cm(const BodyShape& s, const char* n) { return s.size(s.b->sizes[(size_t)s.b->find(s.b->sizes, n)]) * 100; }
static bool open(Film& F, const char* actors, const char* more = "") {
    F.world.useCache = false; std::string e; Json d = Json::parse(strf(R"({"title":"x","fps":24,"duration":4,"ground":{"noise":0},"paths":{"p":[[-3,0],[3,0]]}%s,"actors":[%s]})", more, actors), &e); const bool ok = e.empty() && F.open(d, "x.json"); CHECK(ok, "%s %s", e.c_str(), F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return ok;
}

TEST(age1, "年紀 身高和頭身比照生長資料（1977 年美國 3900 個小孩量出來的一般值）") {
    struct A { const char* def; f32 h, r; }; for (const A& a : {A{R"({"body":{"age":4}})", 102.2f, 5.68f}, A{R"({"body":{"age":6}})", 115.4f, 6.20f}, A{R"({"body":{"age":8}})", 127.9f, 6.69f}, A{R"({"body":{"age":10,"sex":"male"}})", 138.7f, 7.05f}, A{R"({"body":{"age":12,"sex":"male"}})", 148.8f, 7.40f}, A{R"({"body":{"age":12}})", 151.1f, 7.55f}, A{R"({"body":{"age":14}})", 160.2f, 7.84f}}) {
        BodyShape s; if (!person(s, a.def)) return; const f32 h = s.height * 100, r = h / cm(s, "head"); CHECK(fabsf(h - a.h) < 1.5f && fabsf(r / a.r - 1) < 0.03f, "%s：身高 %.1f（資料 %.1f）、頭身比 %.2f（資料 %.2f）", a.def, h, a.h, r, a.r); }
    f32 last[4] = {0, 0, 0, 0}; for (int y = 4; y <= 17; y++) { BodyShape s; if (!person(s, strf(R"({"body":{"age":%d,"sex":"male"}})", y).c_str())) return; const f32 v[4] = {s.height * 100, cm(s, "shoulders"), cm(s, "legs"), s.height * 100 / cm(s, "head")}; for (int i = 0; i < 4; i++) { CHECK(v[i] > last[i], "%d 歲：第 %d 項 %.2f，比前一年 %.2f 小", y, i, v[i], last[i]); last[i] = v[i]; } }
    BodyShape k, b; if (!person(k, R"({"height":1.30,"seed":4,"body":{"age":8,"waist":60,"shoulders":29}})")) return; CHECK(fabsf(cm(k, "height") - 130) < 0.5f && fabsf(cm(k, "waist") - 60) < 0.5f && fabsf(cm(k, "shoulders") - 29) < 0.5f, "寫的公分要做得到：身高 %.1f、腰 %.1f、肩 %.1f", cm(k, "height"), cm(k, "waist"), cm(k, "shoulders"));
    GenCtx c; CHECK(!b.build(c, J(R"({"body":{"age":1}})"), "p") && !c.errors.empty(), "1 歲做不出來，要說清楚");
}
TEST(age2, "年紀 18 歲以上到中年、沒寫年紀，都是同一個人；老人矮一點、手腳細一點") {
    for (const char* sex : {"male", "female"}) { BodyShape a, b, o; if (!person(a, strf(R"({"seed":5,"body":{"sex":"%s"}})", sex).c_str()) || !person(b, strf(R"({"seed":5,"body":{"sex":"%s","age":35}})", sex).c_str()) || !person(o, strf(R"({"seed":5,"body":{"sex":"%s","age":78}})", sex).c_str())) return;
        CHECK(!memcmp(a.p.data(), b.p.data(), a.p.size() * sizeof(Vec3)) && !memcmp(a.jb, b.jb, sizeof a.jb), "35 歲和沒寫年紀要逐位元相同"); CHECK(o.height < a.height - 0.02f && cm(o, "upperArm") < cm(a, "upperArm") * 0.97f && cm(o, "thigh") < cm(a, "thigh") * 0.96f, "78 歲：身高 %.2f（%.2f）、上臂 %.1f（%.1f）、大腿 %.1f（%.1f）", o.height, a.height, cm(o, "upperArm"), cm(a, "upperArm"), cm(o, "thigh"), cm(a, "thigh")); }
}
TEST(age3, "年紀 小孩和老人的骨架擺成 T 字，皮膚就是 T 字") {
    for (const char* d : {R"({"seed":2,"body":{"age":4}})", R"({"seed":5,"body":{"age":9,"sex":"male"}})", R"({"seed":7,"body":{"age":78}})"}) {
        BodyShape s; if (!person(s, d)) return; Skeleton k; s.skeleton(k); Pose P; P.w.resize(HB_COUNT); for (int i = 0; i < HB_COUNT; i++) P.w[(size_t)i] = Xf(s.jt[i], Quat()); s.twist(P); std::vector<Mat34> M; s.bones(P, M); auto T = s.tpose(); f32 e = 0; for (size_t v = 0; v < T.size(); v++) { Vec3 q; for (int n = 0; n < 4; n++) q += M[s.b->skin[v].j[n]].pt(s.p[v]) * s.b->skin[v].w[n]; e = mmax(e, dist(q, T[v])); } CHECK(e < 2e-5f, "%s：最多差 %.5f 公釐", d, e * 1000); }
}
static void shape(Actor& a, std::vector<Vec3>& P, std::vector<Renderer::DynMap::A>& A) { P.resize(a.parts()[0].verts); A.resize(P.size()); a.write(0, {P.data(), A.data()}); }
TEST(age4, "年紀 小孩和老人走路：一直有一隻腳踩在地上，踩住的腳不會滑") {
    for (const char* who : {R"("body":{"age":5},"speed":0.8)", R"("body":{"age":9,"sex":"male"},"speed":1.0)", R"("body":{"age":78,"sex":"male"},"speed":0.8)"}) {
        Film F; if (!open(F, strf(R"({"id":"a","make":"human","path":"p","motion":"stroll","start":1,"hairStyle":"none","wear":["tshirt","shorts","sneakers"],%s})", who).c_str())) return; Actor& a = *F.actors[0]; std::vector<Vec3> P, Q; std::vector<Renderer::DynMap::A> A; f32 lo = 9, hi = -9, slip = 0; int n = 0;
        for (int i = 0; i < 150; i++) { F.evalActors(0.5f + i / 60.0f); shape(a, P, A); f32 y = 9, v0 = 9; for (auto& p : P) y = mmin(y, p.y); lo = mmin(lo, y); hi = mmax(hi, y); if (!Q.empty()) { for (size_t v = 0; v < P.size(); v++) if (P[v].y < 0.008f) v0 = mmin(v0, len(Vec3(P[v].x - Q[v].x, 0, P[v].z - Q[v].z)) * 60); slip = mmax(slip, v0); n++; } Q = P; }      // 貼著地的點裡面，至少有一個是不動的（大人量出來是 0.07–0.10）
        CHECK(lo > -0.008f && hi < 0.006f, "%s：最低點在 %.1f 到 %.1f 公釐之間", who, lo * 1000, hi * 1000); CHECK(n > 60 && slip < 0.11f, "%s：踩住的腳最快滑 %.3f 公尺／秒（%d 次）", who, slip, n); }
}
TEST(age5, "年紀 小孩和老人的手在外套、裙子外面；坐著的手在腿上") {
    for (const char* who : {R"("body":{"age":6})", R"("body":{"age":10,"sex":"male"})", R"("body":{"age":76})"}) for (const char* wear : {R"(["shirt","trousers",{"kind":"coat","color":"#223344"}])", R"(["tshirt",{"kind":"skirt","flare":0.5}])"}) {
        Film F; if (!open(F, strf(R"({"id":"a","make":"human","at":[0,0],"motion":"idle","hairStyle":"none","wear":%s,%s})", wear, who).c_str())) return; Actor& a = *F.actors[0]; const Mesh* m = a.parts()[0].rest; std::vector<u32> tri; for (size_t i = 0; i < m->idx.size(); i += 3) if (a.mats[m->aux[m->idx[i]] & 255].kind != K_SKIN) tri.insert(tri.end(), {m->idx[i], m->idx[i + 1], m->idx[i + 2]}); int in = 0, n = 0;
        for (f32 t = 0.2f; t < 4; t += 0.6f) { F.evalActors(t); std::vector<Vec3> P; std::vector<Renderer::DynMap::A> A; shape(a, P, A); Bvh b; b.build(P, tri); Vec3 c; a.mark("hips", &c); for (int s = 0; s < 2; s++) { Vec3 h; a.mark(s ? "hand.L" : "hand.R", &h); h.y -= 0.02f; n++; in += b.ray(h, norm(Vec3(h.x - c.x, 0, h.z - c.z)), 0.4f).ok(); } }
        CHECK(in == 0, "%s %s：%d 次裡有 %d 次手在布裡面", who, wear, n, in); }
}
TEST(age6, "年紀 衣服合身：布在身體外面，離身體的距離和大人差不多") {
    f32 base = 0, deep = 0; int in0 = 0; for (const char* who : {R"("seed":3)", R"("seed":3,"body":{"age":4})", R"("seed":3,"body":{"age":8,"sex":"male"})", R"("seed":3,"body":{"age":12})", R"("seed":3,"body":{"age":78})"}) {
        GenCtx c; c.materials = stdMaterials(); HumanBuild B; const bool ok = buildHuman(c, J(strf(R"({"hairStyle":"none","wear":["tshirt","jeans","sneakers"],%s})", who).c_str()), B, "p"); CHECK(ok && c.errors.empty(), "%s", c.errors.empty() ? "" : c.errors[0].c_str()); if (!ok) return; const Dummy& D = Dummy::get(); const std::vector<Vec3>& p = B.shape.me.p; Bvh b; b.build(p, D.tri); int in = 0, n = 0; f32 sum = 0, worst = 0; const Mesh& m = B.m.mesh;
        for (size_t i = B.fine.size(); i < m.p.size(); i++) { if (B.m.mats[m.aux[i] & 255].kind != K_CLOTH) continue; const Vec3 x = m.p[i]; if (x.y < 0.16f) continue; Vec3 q, g; const f32 d = b.closest(x, 0.2f, &q, &g); n++; sum += d; if (dot(x - q, g) < 0) { in += d > 0.0015f; worst = mmax(worst, d); } }
        const f32 mean = sum / mmax(1, n); if (base == 0) base = mean, in0 = in, deep = worst; CHECK(n > 2000 && in < 1.1f * in0 && worst < deep + 0.0005f, "%s：%d 個布的頂點有 %d 個在皮膚裡（大人 %d），最深 %.1f 公釐（大人 %.1f）", who, n, in, in0, worst * 1000, deep * 1000); CHECK(mean > 0.6f * base && mean < 1.6f * base, "%s：布離身體平均 %.1f 公釐（大人 %.1f）", who, mean * 1000, base * 1000); }
}

// 做一個人（不穿動作），連頭髮
static bool made(HumanBuild& B, const std::string& def, bool hair = true) {
    GenCtx c; c.materials = stdMaterials(); const Json j = J(def.c_str()); bool ok = buildHuman(c, j, B, "p"); if (ok && hair) buildHairdo(c, j, B, "p"); ok &= c.errors.empty(); CHECK(ok, "%s：%s", def.c_str(), c.errors.empty() ? "" : c.errors[0].c_str()); return ok;
}
static Vec3 along(const HairSet& H, const HairStrand& s, f32 t) {                // 這根髮絲從根部走到 t（0–1）的地方（還沒模擬的樣子）
    const f32 x = t * s.len * (H.pts - 1); const int a = mmin((int)x, H.pts - 2); Vec3 p = s.off; for (int k = 0; k < 3; k++) { const Vec3* g = &H.rest[(size_t)s.g[k] * (size_t)H.pts]; p += lerp(g[a], g[a + 1], x - a) * s.w[k]; } return p;
}
TEST(hair1, "頭髮 短髮不長到耳朵上；額頭的髮際線由疏到密") {
    for (const char* who : {R"("seed":3,"body":{"sex":"male"})", R"("seed":5,"body":{"age":8,"sex":"male"})", R"("seed":9,"body":{"age":76})"}) {
        HumanBuild B; if (!made(B, strf(R"({"hairStyle":"short",%s})", who))) return; const HairSet& H = B.hair; const BodyShape& me = B.shape.me; const BodyBase& b = *me.b; const FaceShape& F = B.shape.face; const auto& ear = b.maskOf("ears"); std::vector<u32> tri;
        for (size_t f = 0; f + 3 < b.quads.size(); f += 4) { const u32* q = &b.quads[f]; bool e = false; for (int k = 0; k < 4; k++) e |= b.headOf[q[k]] >= 0 && ear[(size_t)b.headOf[q[k]]] > 0.5f; if (e) for (u32 v : {q[0], q[1], q[2], q[0], q[2], q[3]}) tri.push_back(v); }
        Bvh bv; bv.build(me.p, tri); size_t on = 0, edge = 0, deep = 0; for (const auto& s : H.strands) {
            for (int k = 1; k <= 4; k++) { const Vec3 x = along(H, s, k / 4.0f), o(x.x > 0 ? 1.0f : -1.0f, 0, 0); if (bv.ray(x, -o, 0.012f).ok() && !bv.ray(x, o, 0.03f).ok()) { on++; break; } }      // 往裡面馬上碰到耳朵、往外面沒有：長在耳朵的外側
            const Vec3 q = F.toQ(along(H, s, 0)); const f32 az = atan2f(fabsf(q.x), q.z), e = q.y - F.hairline(az); if (az < 0.6f) { edge += e > 0 && e < 0.004f; deep += e > 0.014f && e < 0.018f; } }
        CHECK(H.strands.size() > 40000 && on < H.strands.size() / 150, "%s：%zu 根裡有 %zu 根蓋在耳朵上（以前是三十分之一；剩下的都在耳朵邊緣一公釐內）", who, H.strands.size(), on); CHECK(deep > 200 && edge < deep * 0.6f, "%s：髮際線上 %zu 根，往裡 1.5 公分 %zu 根", who, edge, deep); }
}
TEST(hair2, "頭髮 瀏海：小孩的齊耳預設有、大人沒有；寫了 fringe 就有，不蓋住眼睛") {
    struct A { const char* def; bool want; }; for (const A& a : {A{R"({"seed":3,"hairStyle":"bob","body":{"age":8}})", true}, A{R"({"seed":3,"hairStyle":"bob","body":{"age":8},"fringe":0})", false}, A{R"({"seed":3,"hairStyle":"bob"})", false}, A{R"({"seed":3,"hairStyle":"bob","fringe":1})", true}}) {
        HumanBuild B; if (!made(B, a.def)) return; int n = 0, low = 0; for (const auto& s : B.hair.strands) { const Vec3 q = B.shape.face.toQ(along(B.hair, s, 1)); if (q.z < 0.070f || fabsf(q.x) > 0.030f) continue; n += q.y < 0.050f; low += q.y < 0.014f; } CHECK(a.want ? n > 1500 && low < n / 50 : n < 60, "%s：額頭前面有 %d 根的髮尾，%d 根蓋到眼睛", a.def, n, low); }
}
TEST(hair4, "頭髮 分線：兩邊從同一個高度往外倒，正面沒有缺口、側面頭頂上沒有立起來的髮絲") {
    for (const char* who : {R"("seed":21,"hairStyle":"bob")", R"("seed":12)", R"("seed":3,"hairStyle":"bob","fringe":0,"body":{"age":8})"}) {
        HumanBuild B; if (!made(B, strf("{%s}", who))) return; const HairSet& H = B.hair; const FaceShape& F = B.shape.face; const f32 part = strstr(who, "bob") ? 0.022f : -0.006f; f32 notch = 0; int stand = 0, all = 0;      // part：沒寫 hairPart 時的分線
        for (const f32 az : {0.0f, 75.0f}) {                                  // 從正面、側面看頭頂的輪廓：每 2 公釐一格，頭皮多高、髮絲（從根部起 12 公分）多高
            const f32 c = cosf(az * PI / 180), s = sinf(az * PI / 180); auto bin = [&](Vec3 q) { return (int)floorf((q.x * c - q.z * s) / 0.002f) + 60; }; std::vector<f32> skin(120, -9.0f), top; std::vector<std::vector<f32>> y(120);
            for (int a = -90; a <= 90; a++) for (int b = -90; b <= 110; b++) { const Vec3 d = norm(Vec3(a * 0.01f, 1, b * 0.01f)), q = d * F.skull(d); const int k = bin(q); if (k >= 0 && k < 120) skin[(size_t)k] = mmax(skin[(size_t)k], q.y); }
            for (const auto& t : H.strands) for (int k = 0; k <= 24; k++) { const Vec3 q = F.toQ(along(H, t, k / 24.0f * mmin(1.0f, 0.12f / (H.guides[t.g[0]].len * t.len)))); const int b = bin(q); if (b < 0 || b >= 120 || q.y < 0.05f) continue; y[(size_t)b].push_back(q.y); if (az > 0 && q.z > 0.02f && skin[(size_t)b] > 0.06f && fabsf(q.x - part) < 0.02f) all++, stand += q.y > skin[(size_t)b] + 0.003f; }
            if (az == 0) { for (size_t b = 0; b < 120; b++) { std::sort(y[b].begin(), y[b].end()); top.push_back(mmax(skin[b], y[b].size() > 12 ? y[b][y[b].size() - 12] : -9.0f)); } for (int b = 40; b < 80; b++) { f32 l = -9, r = -9; for (int d = 1; d <= 8; d++) l = mmax(l, top[(size_t)(b - d)]), r = mmax(r, top[(size_t)(b + d)]); notch = mmax(notch, mmin(l, r) - top[(size_t)b]); } } }
        LOG("    %s：缺口 %.1f 公釐，側面 %d/%d 點", who, notch * 1000, stand, all); CHECK(notch < 0.0015f, "%s：頭頂的輪廓有一個 %.1f 公釐深的缺口", who, notch * 1000); CHECK(all > 2000 && stand < all / 200, "%s：側面看，分線兩公分內 %d 點裡有 %d 點比頭皮的輪廓高 3 公釐以上", who, all, stand); }
}
TEST(hair5, "頭髮 長髮：蓋住大半個耳朵、耳朵下面不收窄，有的垂在肩膀前面") {
    for (const char* who : {R"("seed":3)", R"("seed":12,"hairPart":0.03,"hairLength":0.42,"hairVolume":1.4,"hairWave":0.022)", R"("seed":5,"hairStyle":"long","body":{"age":8})"}) {
        HumanBuild B; if (!made(B, strf("{%s}", who))) return; const HairSet& H = B.hair; const BodyShape& me = B.shape.me; const BodyBase& b = *me.b; const FaceShape& F = B.shape.face; const auto& ear = b.maskOf("ears"); std::vector<f32> far(2 * 100 * 100, 0), w[2][3]; const f32 Y[3] = {0.030f, -0.030f, -0.090f}; int ahead = 0;
        for (const auto& s : H.strands) for (int k = 0; k <= 60; k++) { const Vec3 q = F.toQ(along(H, s, k / 60.0f)); const int e = q.x > 0; const f32 x = fabsf(q.x); const int i = (int)floorf(q.y / 0.003f) + 50, j = (int)floorf(q.z / 0.003f) + 50; if (i >= 0 && j >= 0 && i < 100 && j < 100) { f32& o = far[(size_t)((e * 100 + i) * 100 + j)]; o = mmax(o, x); } for (int h = 0; h < 3; h++) if (fabsf(q.y - Y[h]) < 0.006f && fabsf(q.z) < 0.07f) w[e][h].push_back(x); }
        int on = 0, n = 0; for (size_t v = 0; v < me.p.size(); v++) { if (b.headOf[v] < 0 || ear[(size_t)b.headOf[v]] < 0.5f) continue; const Vec3 q = F.toQ(me.p[v]); const int e = q.x > 0, i = (int)floorf(q.y / 0.003f) + 50, j = (int)floorf(q.z / 0.003f) + 50; if (i < 0 || j < 0 || i >= 100 || j >= 100) continue; n++; on += far[(size_t)((e * 100 + i) * 100 + j)] > fabsf(q.x); } CHECK(n > 50 && on > 0.6f * n, "%s：耳朵上 %d 點，頭髮只蓋住 %d 點", who, n, on);
        for (int e = 0; e < 2; e++) { f32 x[3]; for (int h = 0; h < 3; h++) { auto& l = w[e][h]; if (l.size() < 200) { CHECK(false, "%s：耳朵旁邊只有 %zu 點頭髮（高 %.0f 公釐）", who, l.size(), Y[h] * 1000); return; } std::sort(l.begin(), l.end()); x[h] = l[l.size() * 95 / 100]; } CHECK(x[1] > 0.93f * x[0] && x[2] > 0.93f * x[0], "%s：頭髮的邊離中間 %.0f → %.0f → %.0f 公釐（太陽穴、耳垂、下巴）", who, x[0] * 1000, x[1] * 1000, x[2] * 1000); }
        for (auto& g : H.guides) ahead += g.ahead; CHECK(ahead > 0.18f * H.guides.size() && ahead < 0.45f * H.guides.size(), "%s：%zu 束裡有 %d 束垂在肩膀前面", who, H.guides.size(), ahead); }
}
TEST(hair6, "頭髮 長髮模擬完，多半在身體、衣服和披肩外面") {
    for (const char* who : {R"("seed":12,"dress":true,"hairPart":0.03,"hairLength":0.42,"hairVolume":1.4,"hairWave":0.022,"hairWaveLength":0.13)"}) {
        Film F; if (!open(F, strf(R"({"id":"a","make":"human","at":[0,0],"pose":"stand",%s})", who).c_str())) return; Actor& a = *F.actors[0]; F.evalActors(0.8f); const Xf r = a.root(0.8f); Vec3 face; CHECK(a.mark("face", &face), "找不到臉"); std::vector<Vec3> P, hair; std::vector<u32> tri; auto ps = a.parts();
        for (size_t k = 0; k < ps.size(); k++) { std::vector<Vec3> p(ps[k].verts); std::vector<Renderer::DynMap::A> at(ps[k].verts); a.write((int)k, {p.data(), at.data()}); if (ps[k].hair) { hair = p; continue; } const u32 v0 = (u32)P.size(); P.insert(P.end(), p.begin(), p.end()); for (u32 i : ps[k].rest->idx) tri.push_back(v0 + i); }
        Bvh b; b.build(P, tri); int in = 0, n = 0; for (size_t i = 0; i < hair.size(); i += 6) { const Vec3 x = hair[i]; if (x.y > face.y - 0.18f) continue; const Vec3 o = r.inv(x); const Vec3 d = r.dir(norm(Vec3(o.x, 0, o.z))); n++; in += b.ray(x, d, 0.035f).ok(); }      // 往身體外面看，三公分半內有布或皮膚：這一點在裡面
        LOG("    肩膀以下 %d 點，%d 點在裡面", n, in); CHECK(n > 5000 && in < 0.16f * n, "%s：肩膀以下 %d 點頭髮，%d 點在身體或布裡面（以前有三、四成；現在剩下的多半在披肩的領口）", who, n, in); }
}
TEST(hair3, "瀏覽器 短髮的髮絲跟影片一樣，多半跟著最近的那一束") {
    Film F; if (!open(F, R"({"id":"a","make":"human","at":[0,0],"hairStyle":"short","hairSegs":4,"body":{"age":5}})", R"(,"shots":[{"name":"一","from":0,"to":1,"at":[0,1.6,-1],"look":[0,1.5,0],"fov":30}])")) return; CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; std::string e; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); if (C.hairs.size() != 1) { CHECK(false, "%zu 叢頭髮", C.hairs.size()); return; }
    f64 was = 0; size_t n = 0; for (auto& p : F.actors[0]->parts()) if (p.hair) for (auto& s : p.hair->strands) was += mmax(s.w[0], mmax(s.w[1], s.w[2])), n++; std::vector<CastStrand> R; C.hairs[0].roll((u32)n, R); f64 now = 0; for (auto& s : R) now += mmax(s.w[0], mmax(s.w[1], s.w[2])); was /= (f64)mmax((size_t)1, n); now /= (f64)mmax((size_t)1, R.size()); CHECK(!C.hairs[0].seed.empty() && was > 0.6 && fabs(was - now) < 0.025, "最近的那一束佔 %.3f，瀏覽器裡 %.3f（髮根 %zu 個）", was, now, C.hairs[0].seed.size());
}
TEST(skin1, "皮膚 油光在額頭和鼻子、下眼皮貼著眼球的那一條是濕的、上眼皮的影子落在眼球上") {
    for (const char* who : {R"("seed":3)", R"("seed":5,"body":{"age":8})", R"("seed":7,"body":{"sex":"male"})"}) {
        HumanBuild B; if (!made(B, strf(R"({"hairStyle":"none",%s})", who), false)) return; const Mesh& m = B.m.mesh; const FaceShape& F = B.shape.face; f64 oil[2] = {0, 0}; int n[2] = {0, 0}, wet = 0, far = 0; f64 shade[2] = {0, 0}; int k[2] = {0, 0}; f32 top = -9, bot = 9; std::vector<std::pair<f32, f32>> eye;
        for (size_t i = 0; i < m.p.size(); i++) { const int kind = B.m.mats[m.aux[i] & 255].kind; const Vec3 q = F.toQ(m.p[i]); const f32 a = fabsf(q.x), x = (f32)(m.aux[i] >> 8 & 255) / 255, w = (f32)(m.aux[i] >> 24) / 255;
            if (kind == K_SKIN) { if (a < 0.008f && q.y < -0.022f && q.y > -0.034f && q.z > 0.10f) oil[0] += x, n[0]++; if (a > 0.046f && a < 0.056f && q.y < -0.030f && q.y > -0.045f) oil[1] += x, n[1]++; if (w > 0.5f) { wet++; far += q.y > -0.022f && (a < 0.010f || a > 0.052f || q.y > 0.018f); } } else if (kind == K_EYE && q.z > F.skull(norm(Vec3(q.x, q.y, q.z))) - 0.02f && q.x > 0) { eye.push_back({q.y, x}); top = mmax(top, q.y); bot = mmin(bot, q.y); } }
        const f32 mid = F.toQ(B.shape.me.jb[HB_EYER]).y; for (auto& v : eye) { const f32 y = v.first - mid; const int s = y > 0.0015f && y < 0.006f ? 0 : y < -0.001f && y > -0.006f ? 1 : -1; if (s >= 0) shade[s] += v.second, k[s]++; }
        CHECK(n[0] > 4 && n[1] > 4 && oil[0] / n[0] > oil[1] / n[1] + 0.15, "%s：鼻頭的油光 %.2f（%d 點）、臉頰 %.2f（%d 點）", who, oil[0] / mmax(1, n[0]), n[0], oil[1] / mmax(1, n[1]), n[1]); CHECK(wet > 20 && far == 0, "%s：濕的有 %d 點，嘴巴以外有 %d 點不在眼睛旁邊", who, wet, far); CHECK(k[0] > 10 && k[1] > 10 && shade[0] / k[0] > shade[1] / k[1] + 0.3, "%s：眼球上半 %.2f（%d 點）、下半 %.2f（%d 點）", who, shade[0] / mmax(1, k[0]), k[0], shade[1] / mmax(1, k[1]), k[1]); }
}
