#include "film.h"

#include <stdexcept>

#include "../gen/font.h"

#include "genhash.inc"
#include "../gen/facelib.h"

namespace i2m {

std::map<std::string, ActorInfo>& actorKinds() { static std::map<std::string, ActorInfo> m; return m; }

f32 World::floor(f32 x, f32 z, f32 y) const {
    f32 h = ground ? ground->walk(x, z) : 0;
    if (!floorBvh.empty()) { Hit a = floorBvh.ray(Vec3(x, y + 0.6f, z), Vec3(0, -1, 0), 1.6f); if (a.ok()) h = mmax(h, y + 0.6f - a.t); }
    return h;
}
Vec3 World::windAt(Vec3 p, f32 t) const {
    f32 g = fbm(Vec3(p.x * 0.10f - wind.dir.x * t * wind.speed * 0.10f, t * 0.12f, p.z * 0.10f - wind.dir.z * t * wind.speed * 0.10f), 3, 901);
    f32 s = wind.strength * mmax(0.0f, 1 + wind.gust * 1.8f * g);
    f32 side = 0.35f * noise1(t * 0.55f + p.x * 0.07f + p.z * 0.05f, 17);
    return (wind.dir + Vec3(-wind.dir.z, 0, wind.dir.x) * side) * s;
}

static bool seeThrough(const Material& m) { return m.kind == K_GLASS || m.kind == K_WATER || m.kind == K_LIGHT; }
// 混在模型裡的玻璃、水、發光體另外分成一塊：它們不擋光（窗戶照得進太陽、燈罩裡的燈照得出來）
static void splitClear(Model& m) {
    bool any = false, all = true; for (auto& q : m.mats) { bool c = seeThrough(q); any |= c; all &= c; } if (!any || all || m.mesh.idx.empty() || !m.mesh.skin.empty()) return;
    std::vector<u32> keep; Mesh g; std::vector<u32> map(m.mesh.p.size(), ~0u);
    for (size_t t = 0; t < m.mesh.idx.size(); t += 3) { u32 s = m.mesh.aux[m.mesh.idx[t]] & 255; if (s >= m.mats.size() || !seeThrough(m.mats[s])) { for (int k = 0; k < 3; k++) keep.push_back(m.mesh.idx[t + (size_t)k]); continue; } for (int k = 0; k < 3; k++) { u32 v = m.mesh.idx[t + (size_t)k]; if (map[v] == ~0u) map[v] = g.vert(m.mesh.p[v], m.mesh.n[v], m.mesh.uv[v], m.mesh.c[v], m.mesh.aux[v]); g.idx.push_back(map[v]); } }
    if (g.idx.empty()) return; m.mesh.idx = std::move(keep); m.mesh.compact(); Part p; p.mesh = std::move(g); p.wind = 0; p.clear = true; m.parts.push_back(std::move(p));
}
// 這個模型讀了哪些外面的檔案（.glb、圖、字型、臉）：內容變了、換了一台沒有那個字型的電腦，快取就不能用。group 連裡面的一起算
std::string Film::outside(const Json& d, const std::string& where) {
    std::string h; std::vector<std::pair<const Json*, std::string>> todo{{&d, where}}; for (size_t i = 0; i < todo.size() && i < 10000; i++) {
        const auto [q, w] = todo[i]; const std::string k = q->str("make", ""); if (k == "glb") h += fileHash(joinPath(dir, q->str("file", ""))); if (k == "picture") h += fileHash(joinPath(dir, q->str("image", ""))); if (k == "human") h += faceFiles(*q, dir);
        if (k == "shape" || k == "sculpt") { std::vector<std::string> say; h += fontsIn(dir, *q, w, &say); for (auto& s : say) if (std::find(told.begin(), told.end(), s) == told.end()) { told.push_back(s); VLOG("· %s", s.c_str()); } }
        if (k == "group") for (auto& e : (*q)["items"].a) { const Json& m = e["model"]; const bool nm = m.isStr(); const Json* p = nm ? &doc["models"][m.str()] : &m; bool seen = false; for (auto& t : todo) seen |= t.first == p; if (!seen && p->isObj()) todo.push_back({p, nm ? "models." + m.str() : w}); }
    } return h;
}
const Model* Film::model(const Json& ref, const std::string& where, std::string* name) {
    std::string key; const Json* def = nullptr;
    if (ref.isStr()) { key = ref.str(); def = &doc["models"][key]; if (def->isNull()) { ctx.error(where, "models 裡沒有「" + key + "」"); return nullptr; } }
    else if (ref.isObj()) { key = "#" + strf("%08x", hashStr(ref.dump())); def = &ref; }
    else { ctx.error(where, "model 要寫名字或一個 { make: … }"); return nullptr; }
    if (name) *name = ref.isStr() ? key : where;
    auto it = models.find(key); if (it != models.end()) return it->second.get();
    auto m = std::make_unique<Model>();
    std::string kind = def->str("make", ""); auto g = generators().find(kind); bool world_ = g != generators().end() && g->second.world;
    f64 t0 = nowSec();
    // 和世界有關的（鋪石、藤蔓）連同它們依附的東西一起雜湊
    std::string h = def->dump() + "|" + doc["materials"].dump(); if (world_) { h += doc["paths"].dump() + doc["ground"].dump(); for (auto& id : (*def)["on"].a) for (auto& p : doc["place"].a) if (p.str("id", p["model"].str("")) == id.str("")) h += p.dump() + (p["model"].isStr() ? doc["models"][p["model"].str()].dump() : ""); }
    if (kind == "group") h += doc["models"].dump();                           // 裡面引用的模型改了也要重做
    const std::string out = outside(*def, ref.isStr() ? "models." + key : where); if (!out.empty()) outer[key] = out; h += out;
    std::string cp = strf("%s/%s-%08x%08x.mdl", world.cacheDir.c_str(), kind.c_str(), hashStr(h + strf("%08x", GEN_HASH)), hashStr("x" + h));
    if (world.useCache && m->load(cp)) { touchFile(cp); def->markAll(); if (kind == "group") { std::vector<std::string> todo, seen; auto refs = [&](const Json& g) { for (auto& q : g["items"].a) if (q["model"].isStr()) todo.push_back(q["model"].str()); }; refs(*def); while (!todo.empty()) { std::string n = todo.back(); todo.pop_back(); if (std::find(seen.begin(), seen.end(), n) != seen.end()) continue; seen.push_back(n); const Json& d = doc["models"][n]; refs(d); d.markAll(); } } }
    else { *m = Model(); const std::string at = ref.isStr() ? "models." + key : where; if (generate(ctx, *def, *m, at) && world.useCache) { m->save(cp); made.push_back({at + ".", cp}); } }
    splitClear(*m); size_t nt = m->mesh.tris(); for (auto& p : m->parts) nt += p.mesh.tris();
    f64 dt = nowSec() - t0; if (dt > 0.25) VLOG("  %s（%s）：%.2f M 三角形，%.2f 秒", key.c_str(), kind.c_str(), nt / 1e6, dt);
    return (models[key] = std::move(m)).get();
}
static u8 maskOf(const Json& j, const Model* md) { u8 m = 7; bool clear = !md->mats.empty(); for (auto& q : md->mats) clear &= seeThrough(q); /* 整個都是玻璃、水、發光體的模型：預設不擋光 */ if (!j.boolean("camera", true)) m &= (u8)~1; if (!j.boolean("shadow", !clear)) m &= (u8)~2; if (!j.boolean("bounce", true)) m &= (u8)~4; return m; }

void Film::place(const Json& j, size_t idx) {
    std::string where = strf("place[%zu]", idx);
    if (j.has("scatter")) { scatter(j, where); return; }
    std::string name; const Model* m = model(j["model"], where, &name); if (!m) return;
    std::string kind = j["model"].isStr() ? doc["models"][j["model"].str()].str("make", "") : j["model"].str("make", ""); bool world_ = generators().count(kind) && generators()[kind].world;
    Item it; it.model = m; it.id = j.str("id", name); it.seed = (u32)j.i("seed", (int)(idx * 37 + 1)) & 0xffff; it.tint = j.color("tint", Vec3(1)); it.wind = j.f("wind", m->wind); it.mask = maskOf(j, m);
    if (!world_) {
        const Json& a = j["at"]; const bool flat = a.isArr() && a.size() == 2, follow = flat || j.boolean("ground", false); const Vec3 p0 = flat ? Vec3(a[0].f(), 0, a[1].f()) : a.vec3(Vec3()); const f32 sink = j.f("sink", 0), turn = j.f("turn", 0);
        Vec2 tl = j.vec2("tilt", Vec2()); Vec3 sc = j["scale"].isArr() ? j["scale"].vec3(Vec3(1)) : Vec3(j.f("scale", 1));
        // repeat：同一個模型排成一排、一片或一圈，寫法和 shape 的零件一樣。每一份都是獨立的一件，資料只有一份；group 是併成一大塊
        const Json& r = j["repeat"]; const bool ring = r.has("ring"); const int n = mclamp(r.i("ring", r.i("count", 1)), 1, 2000), rows = ring ? 1 : mclamp(r.i("rows", 1), 1, 2000); const Vec3 st = r["step"].vec3(Vec3()), rs = r["rowStep"].vec3(Vec3()); const f32 R = r.f("radius", 0), dt = r.f("turn", 0);
        if ((size_t)n * (size_t)rows > 20000) { ctx.error(where + ".repeat", strf("%d 份太多了，最多 20000", n * rows)); return; }
        for (int w = 0; w < rows; w++) for (int k = 0; k < n; k++) {
            const f32 more = ring ? 360.0f * (f32)k / (f32)n : dt * (f32)k; Vec3 p = p0 + (ring ? rot(qy(more * DEG), Vec3(0, 0, -R)) : st * (f32)k + rs * (f32)w); if (follow) p.y += ground.height(p.x, p.z);
            p.y -= sink; it.xf = mtrs(p, qy((turn + more) * DEG) * qx(tl.x * DEG) * qz(tl.y * DEG), sc);
            if (k + 1 < n || w + 1 < rows) { items.push_back(it); if (!m->mesh.idx.empty()) ctx.placed.push_back({it.id, m, it.xf}); it.seed = (it.seed + 37) & 0xffff; }      // 打包只留 16 位元：影片也只用這麼多，花紋才會一樣
        }
    }
    items.push_back(it);
    if (!m->mesh.idx.empty()) ctx.placed.push_back({it.id, m, it.xf});
}
void Film::scatter(const Json& j, const std::string& where) {
    std::vector<const Model*> ms; const Json& s = j["scatter"];
    if (s.isArr()) { for (auto& q : s.a) if (auto* m = model(q, where + ".scatter", nullptr)) ms.push_back(m); } else if (auto* m = model(s, where + ".scatter", nullptr)) ms.push_back(m);
    if (ms.empty()) return;
    Rng r((u64)j.i("seed", 1) * 7919 + 11, 3);
    const Json& in = j["in"]; Vec2 sc = j["scale"].isNum() ? Vec2(j["scale"].f(), j["scale"].f()) : j.vec2("scale", Vec2(0.75f, 1.25f)), tn = j.vec2("tint", Vec2(0.8f, 1.0f));
    f32 A = 0; std::function<Vec3()> pick; const Polyline* L = nullptr;
    if (in.has("circle")) { Vec3 c = in["circle"].vec3(); A = PI * c.z * c.z; pick = [&r, c] { f32 a = r.f() * TAU, k = sqrtf(r.f()) * c.z; return Vec3(c.x + cosf(a) * k, 0, c.y + sinf(a) * k); }; }
    else if (in.has("ring") && in["ring"].size() >= 4) { f32 x = in["ring"][0].f(), z = in["ring"][1].f(), a0 = in["ring"][2].f(), a1 = in["ring"][3].f(); A = PI * (a1 * a1 - a0 * a0); pick = [=, &r] { f32 a = r.f() * TAU, k = sqrtf(mlerp(a0 * a0, a1 * a1, r.f())); return Vec3(x + cosf(a) * k, 0, z + sinf(a) * k); }; }
    else if (in.has("box") && in["box"].size() >= 4) { f32 x0 = in["box"][0].f(), z0 = in["box"][1].f(), x1 = in["box"][2].f(), z1 = in["box"][3].f(); A = fabsf((x1 - x0) * (z1 - z0)); pick = [=, &r] { return Vec3(r.range(x0, x1), 0, r.range(z0, z1)); }; }
    else if (in.has("along")) {
        auto q = world.paths.find(in.str("along", "")); if (q == world.paths.end()) { ctx.error(where + ".in.along", "沒有這條路線"); return; }
        L = &q->second; f32 a = in.f("near", 0.9f), b = in.f("far", 2.5f), f0 = in.f("from", 0), f1 = in.f("to", L->length()); int side = in.i("side", 0); A = 2 * (b - a) * (f1 - f0) * (side ? 0.5f : 1);
        pick = [=, &r] { f32 d = r.range(f0, f1); Vec3 p = L->at(d), e = cross(L->dir(d), Vec3(0, 1, 0)); f32 k = a + (b - a) * r.f(); return xz(p + e * (k * (side ? (f32)side : r.chance(0.5f) ? 1.0f : -1.0f))); };
    } else { ctx.error(where + ".in", "要寫範圍：circle [x,z,半徑]、ring [x,z,內,外]、box [x0,z0,x1,z1]、along 路線名"); return; }
    int n = j.has("density") ? (int)(A * j.f("density", 1)) : j.i("count", 50);
    f32 minD = j.f("minDist", 0), clump = j.f("clump", 0), cs = j.f("clumpSize", 1.5f), align = j.f("align", 0.4f), sink = j.f("sink", 0.01f), tilt = j.f("tilt", 4), slope = j.f("maxSlope", 1); u32 cseed = (u32)j.i("clumpSeed", j.i("seed", 1));
    struct Av { Vec3 p; f32 r; }; std::vector<Av> av; for (auto& a : j["avoid"].a) { Vec3 q = a.vec3(); av.push_back({Vec3(q.x, 0, q.y), q.z}); }
    std::vector<std::pair<const Polyline*, f32>> ap; for (size_t k = 0; k < j["avoidPath"].k.size(); k++) { auto q = world.paths.find(j["avoidPath"].k[k]); if (q == world.paths.end()) ctx.error(where + ".avoidPath", "沒有叫「" + j["avoidPath"].k[k] + "」的路線"); else ap.push_back({&q->second, j["avoidPath"][k].f(1)}); } if (j.has("avoidPath")) j["avoidPath"].markAll();
    auto bvhOf = [&](const Json& ids, Bvh& b) { std::vector<Vec3> p; std::vector<u32> ix; for (auto& id : ids.a) { bool f = false; for (auto& q : ctx.placed) if (q.id == id.str()) { f = true; u32 o = (u32)p.size(); for (auto& v : q.model->mesh.p) p.push_back(q.xf.pt(v)); for (u32 i : q.model->mesh.idx) ix.push_back(o + i); } if (!f) ctx.error(where, "place 裡沒有 id「" + id.str() + "」"); } if (!ix.empty()) b.build(p, ix); };
    Bvh on, below, clear; if (j.has("on")) bvhOf(j["on"], on); if (j.has("gaps")) bvhOf(j["gaps"], below); if (j.has("clear")) bvhOf(j["clear"], clear);
    std::vector<Vec3> got; std::unordered_map<u64, std::vector<u32>> grid; auto key = [&](Vec3 p, int dx, int dz) { return (u64)(u32)((i32)floorf(p.x / mmax(minD, 0.01f)) + dx) << 32 | (u32)((i32)floorf(p.z / mmax(minD, 0.01f)) + dz); };
    f32 wd = j.f("wind", -1); u8 mk = maskOf(j, ms[0]); std::string id = j.str("id", where); bool sizeByClump = j.boolean("sizeByClump", true);
    int tries = minD > 0 ? n * 6 : n;
    for (int i = 0, made = 0; i < tries && made < n; i++) {
        Vec3 p = pick(); f32 cl = 1;
        if (clump > 0) { f32 v = 0.5f + 0.8f * fbm(Vec3(p.x / cs, 1.7f, p.z / cs), 3, cseed + 500); cl = msmooth(clump - 0.22f, clump + 0.22f, v); if (r.f() > cl) { if (minD <= 0) made++; continue; } }
        bool bad = false;
        for (auto& a : av) if (len2(p - a.p) < a.r * a.r) { bad = true; break; }
        if (!bad) for (auto& q : ap) if (q.first->dist(p) < q.second * (0.85f + 0.3f * r.f())) { bad = true; break; }
        if (bad) { if (minD <= 0) made++; continue; }
        if (minD > 0) { for (int dx = -1; dx <= 1 && !bad; dx++) for (int dz = -1; dz <= 1 && !bad; dz++) { auto it = grid.find(key(p, dx, dz)); if (it != grid.end()) for (u32 k : it->second) if (len2(xz(got[k] - p)) < minD * minD) { bad = true; break; } } if (bad) continue; }
        Vec3 nrm(0, 1, 0);
        if (!on.empty()) { Hit h = on.ray(Vec3(p.x, 60, p.z), Vec3(0, -1, 0)); if (!h.ok()) continue; nrm = on.triN(h.tri); if (nrm.y < 0) nrm = -nrm; if (nrm.y < 0.35f) continue; p.y = 60 - h.t; if (j.has("height")) { Vec2 q = j["height"].vec2(); if (p.y < q.x || p.y > q.y) continue; } }
        else { p.y = ground.height(p.x, p.z); nrm = ground.normal(p.x, p.z); if (1 - nrm.y > slope) continue; }
        if (!below.empty()) { Hit h = below.ray(Vec3(p.x, p.y + 3, p.z), Vec3(0, -1, 0), 6); if (h.ok() && 3 - h.t > 0.004f) { if (minD <= 0) made++; continue; } }
        if (!clear.empty()) { Hit h = clear.ray(Vec3(p.x, p.y + 0.02f, p.z), Vec3(0, 1, 0), 3); if (h.ok()) continue; }
        Item it; it.model = ms[r.next() % ms.size()]; it.id = id; it.seed = r.next() & 0xffff; it.tint = Vec3(r.range(tn.x, tn.y)); it.wind = wd >= 0 ? wd : it.model->wind; it.mask = mk;
        f32 sz = mlerp(sc.x, sc.y, r.f()) * (clump > 0 && sizeByClump ? 0.65f + 0.35f * cl : 1);
        Quat q = qbetween(Vec3(0, 1, 0), norm(lerp(Vec3(0, 1, 0), nrm, align))) * qaxis(norm(Vec3(r.sgn(), 0.01f, r.sgn())), r.f() * tilt * DEG) * qy(r.f() * TAU);
        it.xf = mtrs(p - nrm * sink, q, Vec3(sz, sz * r.range(0.9f, 1.1f), sz)); items.push_back(it);
        if (minD > 0) { grid[key(p, 0, 0)].push_back((u32)got.size()); got.push_back(p); }
        made++;
    }
}

bool Film::load(const std::string& p) {
    Json d; std::string err; if (!Json::load(p, d, &err)) { path = p; ctx.errors.push_back(err); return false; } return open(d, p);
}
bool Film::open(const Json& d, const std::string& p) {
    path = p; dir = dirOf(p); std::string err; f64 t0 = nowSec(); doc = d;
    for (auto& o : overrides) {                                               // a.b.0.c＝值
        Json* q = &doc; std::string k = o.first, part; Json v = Json::parse(o.second, &err); if (!err.empty()) { v = Json(o.second); err.clear(); }
        for (size_t at = 0; q && at <= k.size();) { size_t d = mmin(k.find('.', at), k.size()); part = k.substr(at, d - at); bool last = d >= k.size(); at = d + 1; if (q->isArr()) { size_t i = (size_t)atoi(part.c_str()); if (!isdigit((u8)part[0])) { i = q->a.size(); for (size_t e = 0; e < q->a.size(); e++) if (q->a[e]["id"].str("") == part || q->a[e]["name"].str("") == part) i = e; } q = i < q->a.size() ? &q->a[i] : nullptr; if (q && last) *q = v; } else if (last) q->set(part, v); else { if (!q->has(part.c_str())) q->set(part, Json::obj()); for (size_t e = 0; e < q->k.size(); e++) if (q->k[e] == part) { q = &q->a[e]; break; } } if (last) break; }
        if (!q) ctx.errors.push_back("--set " + o.first + "：找不到這個位置");
    }
    ctx.dir = dir; world.dir = dir; world.cacheDir = joinPath(dir, "cache"); if (world.useCache) makeDirs(world.cacheDir);
    title = doc.str("title", "未命名"); Vec2 sz = doc.vec2("size", Vec2(1920, 1080)); for (int k = 0; k < 2; k++) if (f32& v = k ? sz.y : sz.x; !(v >= 16 && v <= 16384)) { ctx.error("size", strf("%g 超出範圍；寬和高要在 16–16384 像素之間", v)); v = 1024; } width = (int)sz.x & ~1; height = (int)sz.y & ~1; fps = ctx.num(doc, "fps", 24, 1, 240, "影片"); duration = ctx.num(doc, "duration", 10, 0.04f, 3600, "影片"); world.duration = duration; world.fps = fps;
    { const Json& s = doc["sky"]; sky.azimuth = s.f("azimuth", sky.azimuth); sky.elevation = s.f("elevation", sky.elevation); sky.sunSize = s.f("sunSize", sky.sunSize); sky.sunPower = s.f("sunPower", 1); sky.skyPower = s.f("skyPower", 1); sky.haze = s.f("haze", 1); sky.sunTint = s.color("sunTint", Vec3(1)); sky.skyTint = s.color("skyTint", Vec3(1)); sky.clouds = s.f("clouds", 0); sky.cloudScale = s.f("cloudScale", 1); sky.seed = (u32)s.i("seed", 1);
      sky.puffy = msat(s.f("puffy", 0)); sky.stars = s.f("stars", 0); sky.disc = s.boolean("disc", true); sky.paint = s.has("zenith") || s.has("horizon");      // 寫了 zenith 或 horizon＝自己指定顏色
      if (sky.paint) { sky.horizon = s.color("horizon", s.color("zenith", Vec3(0.5f))); sky.zenith = s.color("zenith", sky.horizon); sky.ground = s.color("ground", sky.horizon * 0.4f); } sky.glow = s.color("glow", Vec3()); sky.glowSize = s.f("glowSize", 20); }
    { const Json& s = doc["fog"]; fog.density = s.f("density", 0); fog.base = s.f("base", 0); fog.height = s.f("height", 8); fog.g = s.f("forward", 0.6f); fog.color = s.color("color", Vec3(1)); fog.maxDist = s.f("maxDist", 80); fog.ambient = s.f("ambient", 1); fog.noise = s.f("noise", 0); fog.noiseScale = s.f("noiseScale", 0.3f); }
    { const Json& s = doc["grade"]; grade.exposure = s.f("exposure", 0.2f); grade.bloom = s.f("bloom", 0.05f); grade.vignette = s.f("vignette", 0.3f); grade.grain = s.f("grain", 0.02f); grade.contrast = s.f("contrast", 1); grade.saturation = s.f("saturation", 1); grade.warmth = s.f("warmth", 0); grade.tint = s.f("tint", 0); grade.lift = s["lift"].vec3(Vec3()); grade.gain = s["gain"].vec3(Vec3(1)); }
    { const Json& s = doc["wind"]; world.wind.dir = norm(xz(s.vec3("dir", Vec3(1, 0, 0)))); world.wind.strength = s.f("strength", 1); world.wind.gust = s.f("gust", 0.6f); world.wind.speed = s.f("speed", 3); }
    { const Json& s = doc["render"]; bounces = s.i("bounces", 4); denoise = s.f("denoise", 1); spp = mmax(1, s.i("spp", 64)); slices = mmax(1, s.i("slices", 4)); shutter = s.f("shutter", 0.5f); }
    refImage = doc["reference"].str("image", ""); refTime = doc["reference"].f("time", 0); doc["reference"].markAll();
    { const Json& e = doc["explore"]["area"]; if (e.size() == 4) explore = Vec4(e[0].f(), e[1].f(), e[2].f(), e[3].f()); else if (e.size()) ctx.error("explore.area", "要四個數：[x 起, z 起, x 到, z 到]"); doc["explore"].markAll(); }
    ctx.materials = stdMaterials(); ctx.model = [this](const Json& r, const std::string& w) { return model(r, w, nullptr); };
    for (size_t i = 0; i < doc["materials"].k.size(); i++) { const std::string& k = doc["materials"].k[i]; const Json& j = doc["materials"][k]; std::string b = j.str("from", k); Material base = ctx.materials.count(b) ? ctx.materials[b] : Material(); if (j.has("from") && !ctx.materials.count(b)) ctx.error("materials." + k, "from 指到不存在的材質「" + b + "」"); ctx.materials[k] = parseMaterial(j, base, &ctx, "materials." + k); }
    for (size_t i = 0; i < doc["paths"].k.size(); i++) { const std::string& k = doc["paths"].k[i]; const Json& j = doc["paths"][k]; j.markAll(); std::vector<Vec3> q; for (auto& a : j.a) q.push_back(a.size() == 2 ? Vec3(a[0].f(), 0, a[1].f()) : a.vec3()); if (q.size() < 2) { ctx.error("paths." + k, "至少要兩點"); continue; } ctx.paths[k] = q; world.paths[k].build(q); }
    auto gm = std::make_unique<Model>();
    if (doc.has("ground")) { ground.parse(doc["ground"], ctx); hasGround = true; } else ground.hillH = ground.noiseH = 0;      // 沒寫 ground 就是平的：不畫出來的地形，不能把走遠的人墊高，近處的起伏也會讓腳離地一兩公分
    ctx.ground = &ground; world.ground = &ground;
    if (hasGround) {
        ground.mesh(ctx, *gm); Item it; it.model = gm.get(); it.id = "ground"; it.seed = 1; it.tint = Vec3(1); it.wind = 0; it.mask = 7; items.push_back(it); models["#ground"] = std::move(gm);
        ctx.placed.push_back({"ground", it.model, Mat34()});
    }
    for (size_t i = 0; i < doc["place"].a.size(); i++) place(doc["place"][i], i);
    // 腳踩得到的東西
    { std::vector<Vec3> P; std::vector<u32> ix; for (size_t i = 0; i < doc["place"].a.size(); i++) { const Json& j = doc["place"].a[i]; if (!j.boolean("floor", false)) continue; std::string id = j.str("id", j["model"].str("")); for (auto& q : ctx.placed) if (q.id == id) { u32 b = (u32)P.size(); for (auto& v : q.model->mesh.p) P.push_back(q.xf.pt(v)); for (u32 k : q.model->mesh.idx) ix.push_back(b + k); } } if (!ix.empty()) world.floorBvh.build(P, ix); }
    // 角色（only：只載入這幾個，看單一角色或場景時不必等布料模擬）
    if (!only.empty()) { Json A = doc["actors"]; std::vector<Json> keep; for (auto& q : A.a) { std::string id = q["id"].str(""); for (auto& o : only) if (o == id) { keep.push_back(q); break; } } A.a = keep; doc.set("actors", A); world.partial = true; }
    for (size_t i = 0; i < doc["actors"].a.size(); i++) {
        const Json& j = doc["actors"][i]; std::string k = j.str("make", ""), w = strf("actors[%zu]", i); j["name"].markAll(); auto it = actorKinds().find(k);
        if (it == actorKinds().end()) { std::string all; for (auto& x : actorKinds()) all += (all.empty() ? "" : "、") + x.first; ctx.error(w + ".make", "不認得「" + k + "」。可以用的有：" + all); continue; }
        auto a = it->second.fn(); a->id = j.str("id", k); if (j.has("id")) for (auto& o : actors) if (o->id == a->id) { ctx.note(w + ".id", "前面已經有叫「" + a->id + "」的角色；提到這個名字的地方只會找到前面那個"); break; } f64 t1 = nowSec(); if (a->init(ctx, j, world, w)) actors.push_back(std::move(a)); VLOG("  角色 %s：%.2f 秒", j.str("id", k).c_str(), nowSec() - t1);
    }
    std::stable_sort(actors.begin(), actors.end(), [](auto& a, auto& b) { return a->order() < b->order(); });
    if (ctx.errors.empty()) {
        for (auto& a : actors) a->link(actors);
        for (auto& a : actors) { std::vector<const Actor*> go, seen; a->leans(go); while (!go.empty()) { const Actor* p = go.back(); go.pop_back(); if (p == a.get()) { ctx.error(a->id, "on（或 hold）繞了一圈又回到自己，不知道該站在哪裡"); break; } if (std::find(seen.begin(), seen.end(), p) == seen.end()) { seen.push_back(p); p->leans(go); } } }
    }
    if (ctx.errors.empty()) for (int k = 0; k < 3; k++) { for (auto& a : actors) a->aim(false); for (auto& a : actors) a->aim(true); }      // 兩個人互相看、互相牽手，要來回幾次才會對準
    if (ctx.errors.empty()) for (auto& a : actors) { f64 t1 = nowSec(); a->prepare(world, actors); if (nowSec() - t1 > 0.3) VLOG("  準備 %s：%.2f 秒", a->id.c_str(), nowSec() - t1); }
    for (size_t i = 0; i < doc["lights"].a.size(); i++) {
        const Json& j = doc["lights"][i]; std::string w = strf("lights[%zu]", i); LampDef l; l.at = j["at"]; l.look = j["look"]; j["at"].markAll(); j["look"].markAll(); l.power = j.color("color", Vec3(1, 0.78f, 0.5f)) * j.f("power", 10); l.radius = j.f("radius", 0.05f); l.flicker = j.f("flicker", 0); l.from = j.f("from", -1e9f); l.to = j.f("to", 1e9f);
        if (j.has("spot")) { Vec2 q = j["spot"].isNum() ? Vec2(j["spot"].f() * 0.8f, j["spot"].f()) : j.vec2("spot", Vec2(20, 30)); l.in = q.x; l.out = mclamp(q.y, 1.0f, 89.0f); }
        j.str("note", ""); Vec3 v; if (l.at.isNull() || !point(l.at, 0, &v)) ctx.error(w + ".at", "要寫位置：[x,y,z] 或 { \"of\": 角色, \"offset\": [右,高,前] }"); else lamps.push_back(l);
    }
    if (lamps.size() > 16) warnings.push_back(strf("lights 有 %zu 盞，只會用前 16 盞", lamps.size()));
    parseShots(doc["shots"], shots, "shots");
    if (shots.empty()) { Shot s; s.to = duration; s.name = "預設"; CamKey k; k.at = Json::vec(Vec3(0, 1.6f, 6)); k.look = Json::vec(Vec3(0, 1, 0)); s.keys.push_back(k); shots.push_back(s); }
    for (auto& n : ctx.notes) warnings.push_back(n);
    for (const char* k : {"models", "materials", "paths", "place", "actors", "lights"}) doc[k];      // 寫成空的不算多餘
    std::vector<std::string> un; doc["shots"].markAll(); doc.unused("", un); if (ctx.errors.empty()) { for (auto& u : un) if (only.empty() || (u.compare(0, 7, "models.") && u.compare(0, 10, "materials."))) warnings.push_back("沒有用到的欄位：" + u); std::vector<std::string> odd; doc.wrong("", odd); for (auto& u : odd) { warnings.push_back(u); un.push_back(u); } }      // 有錯的時候讀到一半就停了，沒讀到的欄位不算多餘
    bool any = false; for (int group = 0; group < 2; group++) for (auto& q : made) { bool drop = group && any && q.second.find("/group-") != std::string::npos; for (auto& u : un) drop |= u.compare(0, q.first.size(), q.first) == 0; if (drop) { any = true; remove(q.second.c_str()); } } made.clear();      // 有話要說的模型不留在快取裡：從快取讀回來就不會再看它的欄位，下次就不說了（用到它的 group 也一樣）
    if (world.useCache) { const char* g = getenv("I2M_CACHE_GB"); size_t n = trimCache(world.cacheDir, {".mdl", ".pts"}, (u64)((g ? atof(g) : 2.0) * 1e9)); if (n) VLOG("清掉 %zu 個很久沒用的快取檔", n); }
    size_t nt = 0; for (auto& i : items) { nt += i.model->mesh.tris(); for (auto& q : i.model->parts) nt += q.mesh.tris(); }
    VLOG("載入 %s：%zu 個模型、%zu 個東西（畫面上共 %.1f M 三角形）、%zu 個角色、%zu 個鏡頭，%.1f 秒", p.c_str(), models.size(), items.size(), nt / 1e6, actors.size(), shots.size(), nowSec() - t0);
    return ctx.errors.empty();
}
bool Film::parseShots(const Json& list, std::vector<Shot>& out, const std::string& where) {
    size_t bad = ctx.errors.size(); out.clear();
    for (size_t i = 0; i < list.a.size(); i++) {
        const Json& j = list[i]; Shot s; std::string w = strf("%s[%zu]", where.c_str(), i); s.from = j.f("from", i && !out.empty() ? out.back().to : 0); s.to = j.f("to", duration); s.name = j.str("name", strf("%zu", i + 1)); s.shake = j.f("shake", 0); s.ease = j.f("ease", 0);
        // 鏡頭本身寫的 at、look、fov… 是所有鍵的預設；鍵裡沒寫的沿用上一個鍵
        auto known = [&](const Json& q, const std::string& where2, bool top) { for (auto& k : q.k) { static const char* A[] = {"t", "at", "look", "focus", "fov", "lens", "fstop", "roll", "exposure"}; static const char* B[] = {"name", "from", "to", "keys", "shake", "ease", "note", "glb", "camera", "shift"}; bool ok = false; for (auto z : A) ok |= k == z; if (top) for (auto z : B) ok |= k == z; if (!ok) warnings.push_back(where2 + "：不認得的欄位「" + k + "」"); } };
        auto key = [&](const Json& q, CamKey k) {
            k.t = q.f("t", k.t); if (q.has("at")) k.at = q["at"]; if (q.has("look")) k.look = q["look"]; if (q.has("focus")) k.focus = q["focus"]; k.fov = q.f("fov", k.fov); k.roll = q.f("roll", k.roll); k.exposure = q.f("exposure", k.exposure);
            if (q.has("fstop")) { f32 n = q.f("fstop", 0); k.lens = n > 0 ? 0.012f / tanf(k.fov * DEG * 0.5f) / n * 0.5f : 0; } else k.lens = q.f("lens", k.lens); if (k.lens > 0.1f && q.has("lens")) warnings.push_back(w + "：lens 是光圈半徑（公尺），" + strf("%g", k.lens) + " 太大了；要寫 f 值請用 fstop"); q.markAll(); return k; };
        if (j.has("glb")) {                                                   // Blender 裡動好的攝影機
            std::string f = j.str("glb", ""), er; auto& g = glbs[f]; if (!g) { auto q = std::make_shared<Gltf>(); if (!q->load(joinPath(dir, f), &er, false)) { ctx.error(w + ".glb", er); continue; } g = q; } s.glb = g; std::string cn = j.str("camera", ""), all; s.glbShift = j.f("shift", 0);
            for (size_t k = 0; k < g->node.size(); k++) { const auto& n = g->node[k]; if (n.cam < 0 || (size_t)n.cam >= g->cam.size()) continue; all += (all.empty() ? "" : "、") + n.name; if (s.glbNode < 0 && (cn.empty() || n.name == cn || g->cam[(size_t)n.cam].name == cn)) s.glbNode = (int)k; } if (s.glbNode < 0) { ctx.error(w + ".camera", "檔案裡沒有這台攝影機；有：" + (all.empty() ? "（一台都沒有，匯出時要勾 Cameras）" : all)); continue; }
        }
        known(j, w, true); CamKey base; base.t = s.from; base = key(j, base); base.t = s.from;
        if (j.has("keys")) for (size_t q = 0; q < j["keys"].size(); q++) { known(j["keys"][q], strf("%s.keys[%zu]", w.c_str(), q), false); s.keys.push_back(key(j["keys"][q], s.keys.empty() ? base : s.keys.back())); } else s.keys.push_back(base);
        if (s.keys.empty() || (!s.glb && (s.keys[0].at.isNull() || s.keys[0].look.isNull()))) { ctx.error(w, "第一個鍵要有 at 與 look"); continue; }
        if (s.to <= s.from) ctx.error(w, "to 要大於 from");
        for (size_t k = 1; k < s.keys.size(); k++) if (s.keys[k].t <= s.keys[k - 1].t) ctx.error(strf("%s.keys[%zu]", w.c_str(), k), "t 要比前一個鍵大");
        out.push_back(s);
        Vec3 v; for (auto& q : s.keys) for (const Json* e : {&q.at, &q.look, &q.focus}) if (!e->isNull() && !(e == &q.focus && e->isNum()) && !point(*e, q.t, &v)) ctx.error(w, "看不懂的位置：" + e->dump());
    }
    return ctx.errors.size() == bad;
}
Xf Film::actorRoot(const std::string& id, f32 t) const { for (auto& a : actors) if (a->id == id) return a->root(t); return Xf(); }
int Film::shotAt(f32 t) const { for (size_t i = 0; i < shots.size(); i++) if (t >= shots[i].from - 1e-4f && t < shots[i].to - 1e-4f) return (int)i; return t < shots[0].from ? 0 : (int)shots.size() - 1; }
void Film::evalActors(f32 t) { if (t == evalT_) return; evalT_ = t; for (auto& a : actors) a->eval(t); }
bool Film::point(const Json& j, f32 t, Vec3* out) {
    if (j.isArr()) { if (j.size() == 2) { *out = Vec3(j[0].f(), ground.height(j[0].f(), j[1].f()), j[1].f()); return true; } if (j.size() != 3) return false; *out = j.vec3(); return true; }
    if (j.isStr()) { std::string s = j.str(); size_t d = s.find('.'); std::string id = s.substr(0, d), mk = d == std::string::npos ? "" : s.substr(d + 1); for (auto& a : actors) if (a->id == id) { if (mk.empty()) { *out = a->root(t).p; return true; } evalActors(t); return a->mark(mk, out); } if (!only.empty()) { *out = Vec3(); return true; } return false; }
    if (j.isObj()) { std::string id = j.str("of", ""); Vec3 o = j.vec3("offset", Vec3()); o.z = -o.z; /* [右, 高, 前] */ for (auto& a : actors) if (a->id == id) { Xf r = a->root(t); f32 lag = j.f("ahead", 0); if (lag != 0) r = a->root(t + lag); *out = r.pt(o); if (j.has("mark")) { evalActors(t); Vec3 m; if (!a->mark(j.str("mark", ""), &m)) return false; *out = m + r.dir(o); } return true; } if (!only.empty()) { *out = o; return true; } return false; }
    return false;
}
Camera Film::camera(f32 t) {
    const Shot& s = shots[(size_t)shotAt(t)]; const auto& K = s.keys; size_t n = K.size();
    if (s.glb) {                                                              // 位置、方向、視角照 Blender 的攝影機；光圈、對焦、曝光照這裡寫的
        std::vector<Mat34> W; s.glb->pose(-1, t + s.glbShift, W); Xf x = toXf(W[(size_t)s.glbNode]); Camera c; c.pos = x.p; c.q = x.q * qz(K[0].roll * DEG); c.fovy = s.glb->cam[(size_t)s.glb->node[(size_t)s.glbNode].cam].fovy; c.lens = K[0].lens; c.exposure = K[0].exposure; Vec3 f; c.focus = K[0].focus.isNum() ? K[0].focus.f() : !K[0].focus.isNull() && point(K[0].focus, t, &f) ? mmax(0.05f, dot(f - x.p, c.fwd())) : 5; return c;
    }
    auto pose = [&](size_t i, Vec3* a, Vec3* l, f32* fc) { point(K[i].at, t, a); point(K[i].look, t, l); Vec3 f; if (K[i].focus.isNum()) *fc = K[i].focus.f(); else if (!K[i].focus.isNull() && point(K[i].focus, t, &f)) *fc = len(f - *a); else *fc = len(*l - *a); };
    size_t i = 0; f32 u = 0;
    if (n > 1) { while (i + 2 < n && t > K[i + 1].t) i++; u = msat((t - K[i].t) / mmax(1e-4f, K[i + 1].t - K[i].t)); if (s.ease > 0) u = mlerp(u, u * u * (3 - 2 * u), s.ease); }
    size_t id[4] = {i ? i - 1 : 0, i, mmin(i + 1, n - 1), mmin(i + 2, n - 1)}; Vec3 a[4], l[4]; f32 fc[4];
    for (int k = 0; k < 4; k++) pose(id[k], &a[k], &l[k], &fc[k]);
    Vec3 P = catmull(a[0], a[1], a[2], a[3], u), L = catmull(l[0], l[1], l[2], l[3], u); f32 fov = mlerp(K[id[1]].fov, K[id[2]].fov, u), lens = mlerp(K[id[1]].lens, K[id[2]].lens, u), roll = mlerp(K[id[1]].roll, K[id[2]].roll, u), ex = mlerp(K[id[1]].exposure, K[id[2]].exposure, u), focus = mlerp(fc[1], fc[2], u);
    if (s.shake > 0) { f32 q = s.shake; P += Vec3(noise1(t * 0.9f, 1), noise1(t * 1.1f, 2), noise1(t * 0.8f, 3)) * (0.022f * q); L += Vec3(noise1(t * 1.3f, 4), noise1(t * 1.5f, 5), noise1(t * 1.2f, 6)) * (0.010f * q * len(L - P)); }
    Camera c; c.pos = P; c.q = qlook(L - P) * qz(roll * DEG); c.fovy = fov; c.lens = lens; c.focus = mmax(0.05f, focus); c.exposure = ex;
    return c;
}

void Film::evalLamps(f32 t, std::vector<Lamp>& out) {
    out.clear();
    for (size_t i = 0; i < lamps.size(); i++) {
        const LampDef& d = lamps[i]; if (t < d.from || t > d.to) continue; Lamp l; if (!point(d.at, t, &l.at)) continue;
        f32 k = 1 + d.flicker * (0.75f * noise1(t * 9.0f, 300 + (u32)i) + 0.45f * noise1(t * 23.0f, 400 + (u32)i)); l.power = d.power * mmax(0.0f, k); l.radius = mmax(0.002f, d.radius);
        if (d.out > 0) { Vec3 q; l.dir = !d.look.isNull() && point(d.look, t, &q) ? norm(q - l.at) : Vec3(0, -1, 0); l.cosOut = cosf(d.out * DEG); l.cosIn = cosf(mmin(d.in, d.out * 0.98f) * DEG); }
        out.push_back(l);
    }
}
// ───────────────────────────── 發亮的東西 ─────────────────────────────
static void glowPoints(const Mesh& m, const std::vector<Material>& mats, std::vector<GlowPt>& out) {
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        const u32* v = &m.idx[t]; const u32 s = m.aux[v[0]] & 255; if (s >= mats.size() || mats[s].kind != K_LIGHT) continue; const Material& q = mats[s]; const Vec3 a = m.p[v[0]], b = m.p[v[1]] - a, c = m.p[v[2]] - a, n = cross(b, c); const f32 A = len(n) * 0.5f; if (A < 1e-10f) continue;
        Vec3 e; for (int k = 0; k < 3; k++) { const u32 x = m.c[v[k]]; e += Vec3(srgbToLin((f32)(x & 255) / 255), srgbToLin((f32)(x >> 8 & 255) / 255), srgbToLin((f32)(x >> 16 & 255) / 255)) / 3; } e = e * q.base * (q.x1 > 0 ? q.x1 : 1.0f);
        const int K = mclamp((int)ceilf(sqrtf(A / 0.04f)), 1, 12); const f32 w = A / (f32)(K * K); auto put = [&](f32 i, f32 j) { out.push_back({a + b * (i / (f32)K) + c * (j / (f32)K), n / (2 * A), e * w, w}); };      // 大的三角形切成二十公分左右的小塊
        for (int i = 0; i < K; i++) for (int j = 0; i + j < K; j++) { put((f32)i + 1 / 3.0f, (f32)j + 1 / 3.0f); if (i + j + 1 < K) put((f32)i + 2 / 3.0f, (f32)j + 2 / 3.0f); }
    }
}
static void glowMove(const std::vector<GlowPt>& v, const Mat34& x, Vec3 tint, std::vector<GlowPt>& out) { const f32 k = len(x.col(0)) * len(x.col(1)); for (auto& q : v) out.push_back({x.pt(q.p), norm(x.nrm(q.n)), q.e * tint * k, q.a * k}); }
// 靠在一起的收成一顆球；太多顆就把「靠在一起」放寬
static std::vector<Lamp> glowBalls(const std::vector<GlowPt>& v, size_t most) {
    struct C { Vec3 s, p, n, e; f32 a, q; }; std::vector<C> c; if (v.empty() || !most) return {};
    for (f32 R = 0.5f;; R *= 1.6f) { c.clear(); for (auto& x : v) { size_t k = 0; while (k < c.size() && len2(c[k].s - x.p) > R * R) k++; if (k == c.size()) c.push_back({x.p, Vec3(), Vec3(), Vec3(), 0, 0}); C& o = c[k]; const Vec3 d = x.p - o.s; o.p += d * x.a; o.q += len2(d) * x.a; o.n += x.n * x.a; o.e += x.e; o.a += x.a; if (c.size() > most) break; } if (c.size() <= most) break; }
    std::vector<Lamp> out; for (auto& o : c) { const Vec3 m = o.p / o.a; Lamp l; l.at = o.s + m; l.radius = mmax(0.004f, sqrtf(mmax(0.0f, o.q / o.a - len2(m)))); l.power = o.e * (0.25f + 0.25f * len(o.n) / o.a); out.push_back(l); } return out;      // 封閉的形狀從哪邊看都是表面積的四分之一；一張紙平均是一半
}
// ───────────────────────────── 接到算圖器 ─────────────────────────────
bool Stage::attach(Renderer& R, Film& F, std::string* err) {
    r = &R; f = &F;
    try {
        std::vector<Material> mats; std::map<const Model*, std::pair<u32, std::vector<int>>> gm;
        insts.clear(); st_.clear();
        auto add = [&](int mesh, const Film::Item& it, const Mat34& xf, u32 mb, Vec3 pivot, f32 wind, u8 kind) { RInst q; q.mesh = mesh; q.xf = q.prev = xf; q.matBase = mb; q.seed = it.seed; q.tint = it.tint; q.mask = it.mask; insts.push_back(q); st_.push_back({xf, pivot, wind, kind, it.seed}); };
        auto upload = [&](const Model* md) {
            auto g = gm.find(md);
            if (g == gm.end()) { std::vector<int> ids{md->mesh.idx.empty() ? -1 : R.addMesh(md->mesh)}; for (auto& p : md->parts) ids.push_back(p.mesh.idx.empty() ? -1 : R.addMesh(p.mesh)); u32 mb = (u32)mats.size(); for (auto& m : md->mats) mats.push_back(m); g = gm.insert({md, {mb, ids}}).first; }
            return g;
        };
        for (auto& it : F.items) {
            auto g = upload(it.model);
            if (g->second.second[0] >= 0) add(g->second.second[0], it, it.xf, g->second.first, it.xf.col(3), it.wind, it.wind > 0 ? 1 : 0);
            for (size_t k = 0; k < it.model->parts.size(); k++) if (g->second.second[k + 1] >= 0) { const Part& p = it.model->parts[k]; Mat34 x = it.xf * mtrs(p.pivot); add(g->second.second[k + 1], it, x, g->second.first, x.col(3), p.wind, p.wind > 0 ? 2 : 0); if (p.clear) insts.back().mask &= (u8)~2; }
        }
        nStatic_ = insts.size(); glow_.clear(); glowRig_.clear(); std::map<const Model*, std::vector<GlowPt>> gp; auto glowOf = [&](const Model* md) -> const std::vector<GlowPt>& { auto g = gp.find(md); if (g == gp.end()) { std::vector<GlowPt> v; glowPoints(md->mesh, md->mats, v); for (auto& p : md->parts) { std::vector<GlowPt> w; glowPoints(p.mesh, md->mats, w); for (auto& q : w) { q.p += p.pivot; v.push_back(q); } } g = gp.emplace(md, std::move(v)).first; } return g->second; };
        for (auto& it : F.items) if (it.mask & 4) if (auto& v = glowOf(it.model); !v.empty()) glowMove(v, it.xf, it.tint, glow_);
        dyn_.clear(); hair_.clear();
        for (auto& a : F.actors) {
            u32 mb = (u32)mats.size(); for (auto& m : a->mats) mats.push_back(m);
            std::vector<int> ids; std::vector<u8> hr; for (auto& p : a->parts()) { int id = p.hair && !p.hair->strands.empty() ? R.addHair(*p.hair) : p.rest && !p.rest->idx.empty() ? R.addMesh(*p.rest, true) : -1; ids.push_back(id); hr.push_back(p.hair != nullptr); if (id >= 0) { RInst q; q.mesh = id; q.matBase = mb; q.seed = 7; insts.push_back(q); } }
            dyn_.push_back(ids); hair_.push_back(hr);
        }
        rig_.clear();
        for (size_t a = 0; a < F.actors.size(); a++) { auto rs = F.actors[a]->rigids(); for (size_t k = 0; k < rs.size(); k++) {
            const Actor::Rigid& q = rs[k]; auto g = upload(q.model); if (q.mask & 4) if (auto& v = glowOf(q.model); !v.empty()) { std::vector<GlowPt> w; glowMove(v, Mat34(), q.tint, w); glowRig_.push_back({rig_.size(), std::move(w)}); } bool clear = !q.model->mats.empty(); for (auto& m : q.model->mats) clear &= seeThrough(m);
            for (size_t e = 0; e < g->second.second.size(); e++) if (g->second.second[e] >= 0) { RInst s; s.mesh = g->second.second[e]; s.matBase = g->second.first; s.seed = q.seed; s.tint = q.tint; s.mask = q.mask; if (clear || (e && q.model->parts[e - 1].clear)) s.mask &= (u8)~2; rig_.push_back({a, (int)k, insts.size(), e ? q.model->parts[e - 1].pivot : Vec3(), true}); insts.push_back(s); } } }
        if (mats.empty()) mats.push_back(Material());
        R.setMaterials(mats);
        R.buildStatic();
        SkyMap sm; bakeSky(F.sky, sm); R.setSky(sm); R.setSunSize(F.sky.sunSize); R.setGrade(F.grade);
        if (!R.w()) R.resize(F.width, F.height);
        R.setGlows(glowBalls(glow_, 24));
    } catch (std::exception& e) { if (err) *err = e.what(); return false; }
    last_ = -1e9f; moved_ = false;
    return true;
}
void Stage::frame(f32 t) {
    if (insts.empty()) return;
    bool same = t == last_;
    if (!same) {
        if (fabsf(t - last_) > 0.25f) r->rebuildAll();
        f->evalActors(t);
        parallelFor(nStatic_, [&](size_t i) {
            Static& s = st_[i]; insts[i].prev = insts[i].xf; if (!s.kind) return;
            Vec3 w = f->world.windAt(s.pivot, t); f32 ph = hashf(hash32(s.seed + (u32)i * 13)) * 20, fl = noise1(t * 1.7f + ph, 31), f2 = noise1(t * 1.3f + ph, 32);
            Vec3 b = w * (0.75f + 0.55f * fl) + Vec3(-w.z, 0, w.x) * (0.45f * f2);
            if (s.kind == 1) { f32 kx = b.x * s.wind, kz = b.z * s.wind; Mat34 m = s.xf; for (int c = 0; c < 3; c++) { m.m[0][c] += kx * m.m[1][c]; m.m[2][c] += kz * m.m[1][c]; } insts[i].xf = m; }
            else { Vec3 ax(b.z, 0.35f * f2 * len(w), -b.x); f32 a = len(ax) * s.wind; insts[i].xf = mtrs(s.pivot) * mtrs(Vec3(), qaxis(norm(ax), a)) * mtrs(-s.pivot) * s.xf; }
        }, 256);
        for (auto& q : rig_) { RInst& s = insts[q.inst]; Mat34 m = f->actors[q.actor]->rigid(q.k) * mtrs(q.pivot); s.prev = q.first ? m : s.xf; s.xf = m; q.first = false; }
        if (!f->lamps.empty()) { std::vector<Lamp> l; f->evalLamps(t, l); r->setLamps(l); }
        if (!glowRig_.empty()) { std::vector<GlowPt> v; for (auto& g : glowRig_) glowMove(g.v, f->actors[rig_[g.rig].actor]->rigid(rig_[g.rig].k), Vec3(1, 1, 1), v); std::vector<Lamp> a = glowBalls(glow_, 12), b = glowBalls(v, 12); a.insert(a.end(), b.begin(), b.end()); r->setGlows(a); }
        for (size_t a = 0; a < f->actors.size(); a++) for (size_t p = 0; p < dyn_[a].size(); p++) if (int m = dyn_[a][p]; m >= 0) { if (hair_[a][p]) f->actors[a]->writeGuides((int)p, r->mapHair(m)); else { auto d = r->mapDynamic(m); f->actors[a]->write((int)p, {d.p, d.a}); } }
    }
    r->setAir(f->fog, t);
    bool settle = same && moved_; if (settle) for (auto& q : insts) q.prev = q.xf;
    r->frameScene(insts, !same || settle, same);
    last_ = t; moved_ = !same;
}
void renderFrame(Stage& s, f32 t, const RenderJob& j, Image& out, const Camera* cam) {
    Renderer& R = *s.r; Film& F = *s.f; RenderOpt o; o.bounces = F.bounces; o.denoise = F.denoise; o.debug = j.debug; o.fogSky = true;
    R.resize(j.w, j.h);
    int ns = mmax(1, mmin(j.slices, j.spp)), done = 0; Camera mid;
    // 一格切成幾個時間片，每片各自擺姿勢再累積：這就是動態模糊
    int shot = F.shotAt(t);
    for (int k = 0; k < ns; k++) {
        f32 tt = ns > 1 ? t + ((k + 0.5f) / ns - 0.5f) * j.shutter / F.fps : t;
        if (F.shotAt(tt) != shot) tt = t;                                     // 不要跨過剪接點
        tt = mclamp(tt, 0.0f, F.duration);
        Camera c = cam ? *cam : F.camera(tt); if (k == ns / 2) mid = c;
        s.frame(tt); R.setCamera(c);
        int n = (j.spp * (k + 1)) / ns - (j.spp * k) / ns;
        for (int i = 0; i < n; i += j.batch) { int b = mmin(j.batch, n - i); R.trace(done, b, done == 0, o, 1 + (u32)lrintf(t * F.fps) * 7); done += b; }
    }
    R.finish(done, o, j.w, j.h); R.readback(out);
}

}  // namespace i2m
