// 年紀（body.age）：小孩和老人的比例、衣服、動作
#include "../engine/anim/rig.h"
#include "../engine/gen/human.h"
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
