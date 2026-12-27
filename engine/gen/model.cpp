#include "model.h"

namespace i2m {

std::map<std::string, GenInfo>& generators() { static std::map<std::string, GenInfo> g; return g; }

u32 GenCtx::slot(Model& m, const std::string& name, const std::string& where) {
    for (size_t i = 0; i < m.matNames.size(); i++) if (m.matNames[i] == name) return (u32)i;
    auto it = materials.find(name);
    if (it == materials.end()) { error(where.empty() ? "材質" : where, "沒有叫「" + name + "」的材質（寫在 materials 裡，或用內建的）"); it = materials.find("stone"); }
    m.matNames.push_back(name);
    m.mats.push_back(it == materials.end() ? Material() : it->second);
    return (u32)m.mats.size() - 1;
}
u32 GenCtx::slot(Model& m, const std::string& name, Vec3 col, const std::string& where) {
    auto it = materials.find(name); if (it == materials.end()) return slot(m, name, where); Material q = it->second; auto r = [](f32 a, f32 b) { return mclamp(a / mmax(0.004f, b), 0.3f, 3.2f); };
    q.base2 = Vec3(mmin(0.95f, col.x * r(q.base2.x, q.base.x)), mmin(0.95f, col.y * r(q.base2.y, q.base.y)), mmin(0.95f, col.z * r(q.base2.z, q.base.z))); q.base = col; std::string n = name + strf("~%08x", packRgba(col)); materials[n] = q; return slot(m, n, where);
}
bool generate(GenCtx& c, const Json& def, Model& out, const std::string& where) {
    std::string k = def.str("make", "");
    auto& g = generators();
    auto it = g.find(k);
    if (it == g.end()) {
        std::string all; for (auto& x : g) all += (all.empty() ? "" : "、") + x.first;
        c.error(where, k.empty() ? "少了 make（要做什麼）" : "不認得 make：「" + k + "」。可以用的有：" + all);
        return false;
    }
    size_t e = c.errors.size();
    it->second.fn(c, def, out, where);
    if (out.mesh.idx.empty() && out.parts.empty() && c.errors.size() == e) c.error(where, "產生出來是空的");
    return c.errors.size() == e;
}
Material parseMaterial(const Json& j, const Material& b, GenCtx* c, const std::string& where) {
    Material m = b;
    std::string k = j.str("kind", "");
    if (!k.empty()) {
        bool f = false;
        for (u32 i = 0; i < K_COUNT; i++) if (k == MAT_KIND_NAME[i]) { m.kind = i; f = true; }
        if (!f && c) c->error(where + ".kind", "不認得「" + k + "」");
    }
    m.base = j.color("color", m.base); m.base2 = j.color("color2", m.base2); m.c3 = j.color("color3", m.c3);
    if (j.has("color") && !j.has("color2") && b.kind == K_CLOTH && b.base.x > 0.99f && b.base.y > 0.99f && b.base.z > 0.99f) m.base2 = m.base * b.base2;      // 白底的布：第二個顏色（織紋的暗處）是白色的幾成，換了顏色也是那個顏色的幾成；不然會留下一塊塊白斑
    m.rough = j.f("rough", m.rough); m.metal = j.f("metal", m.metal); m.bump = j.f("bump", m.bump); m.scale = j.f("scale", m.scale); m.moss = j.f("moss", m.moss);
    m.trans = j.f("trans", m.trans); m.sheen = j.f("sheen", m.sheen); m.spec = j.f("spec", m.spec); m.x1 = j.f("x1", m.x1); m.x2 = j.f("x2", m.x2); m.x3 = j.f("x3", m.x3);
    return m;
}
std::map<std::string, Material> stdMaterials() {
    std::map<std::string, Material> r;
    auto mk = [&](const char* n, u32 kind, u32 c, u32 c2, f32 rough) -> Material& { Material m; m.kind = kind; m.base = srgb(c); m.base2 = srgb(c2); m.rough = rough; return r[n] = m; };
    { auto& m = mk("stone", K_STONE, 0xb7aa90, 0x655c49, 0.86f); m.c3 = srgb(0x434f1d); }
    { auto& m = mk("soil", K_GROUND, 0x6a5840, 0x3b3021, 0.95f); m.c3 = srgb(0x4d5a22); }
    { auto& m = mk("bark", K_BARK, 0x7a6a55, 0x2e251b, 0.92f); m.c3 = srgb(0x4a5a22); m.bump = 1.2f; }
    { auto& m = mk("leaf", K_LEAF, 0x3f5f1e, 0x5f7f2a, 0.42f); m.c3 = srgb(0xa89a35); m.trans = 0.75f; m.spec = 0.7f; }
    { auto& m = mk("ivy", K_LEAF, 0x2f5220, 0x4d742c, 0.50f); m.c3 = srgb(0x8d8a34); m.trans = 0.6f; m.spec = 0.6f; }
    { auto& m = mk("fern", K_LEAF, 0x456d20, 0x6b8f2e, 0.5f); m.c3 = srgb(0x9a8a3a); m.trans = 0.8f; }
    { auto& m = mk("grass", K_GRASS, 0x64822c, 0x33431a, 0.5f); m.c3 = srgb(0xa99a55); m.trans = 0.7f; }
    { auto& m = mk("moss", K_MOSS, 0x5c6a20, 0x98a038, 1.0f); m.bump = 1; }
    { auto& m = mk("petal", K_PETAL, 0xe8c21a, 0xe8c21a, 0.6f); m.trans = 0.5f; }
    { auto& m = mk("skin", K_SKIN, 0xffffff, 0xffffff, 0.54f); (void)m; }
    { auto& m = mk("eye", K_EYE, 0x6b4a2a, 0x2c1a0e, 0.05f); m.c3 = srgb(0xe6ddd2); m.x1 = 0.50f; m.x2 = 0.20f; }
    { auto& m = mk("teeth", K_PLAIN, 0xe8e0d0, 0xd6cbb8, 0.20f); m.x1 = 0.05f; }
    { auto& m = mk("hair", K_HAIR, 0x4f3a29, 0x8c6c4a, 0.34f); m.x1 = 0.55f; m.x2 = 0.5f; }
    { auto& m = mk("coat", K_COAT, 0xffffff, 0xffffff, 0.46f); m.sheen = 0.16f; m.spec = 0.7f; }
    { auto& m = mk("linen", K_CLOTH, 0xb9a98c, 0xa3937a, 0.85f); m.trans = 0.5f; m.sheen = 0.35f; }
    { auto& m = mk("leather", K_LEATHER, 0x3a2418, 0x6b452c, 0.42f); (void)m; }
    { auto& m = mk("iron", K_METAL, 0x9a958c, 0x5a4a3c, 0.32f); m.x1 = 0.12f; }
    { auto& m = mk("hoof", K_HOOF, 0x6a5c4c, 0x3a3028, 0.55f); (void)m; }
    { auto& m = mk("horseEye", K_EYE, 0x2a1609, 0x0c0604, 0.04f); m.c3 = srgb(0x2a1a12); m.x1 = 0.95f; m.x2 = 0.52f; }
    { auto& m = mk("dress", K_CLOTH, 0xb27a69, 0x9a6353, 0.85f); m.sheen = 0.35f; m.trans = 0.30f; m.bump = 1.0f; }
    { auto& m = mk("gauze", K_CLOTH, 0xc6b196, 0xb29b7e, 0.88f); m.sheen = 0.35f; m.trans = 0.55f; m.bump = 0.9f; }
    { auto& m = mk("petticoat", K_CLOTH, 0xd2c2a8, 0xbfab8e, 0.88f); m.sheen = 0.35f; m.trans = 0.45f; m.bump = 1.0f; }
    { auto& m = mk("sash", K_CLOTH, 0xbba488, 0xa58c6e, 0.88f); m.sheen = 0.30f; m.trans = 0.15f; m.bump = 1.1f; }
    { auto& m = mk("brow", K_HAIR, 0x4a3324, 0x6a4c36, 0.5f); m.x1 = 0.3f; m.x2 = 0.5f; m.spec = 0.12f; }
    { auto& m = mk("mane", K_HAIR, 0x0d0a09, 0x2a1a12, 0.36f); m.x1 = 0.7f; m.x2 = 0.5f; m.spec = 0.35f; }
    { auto& m = mk("wool", K_CLOTH, 0x75624a, 0x57462f, 0.95f); m.sheen = 0.4f; m.scale = 1.6f; m.bump = 0.45f; }
    { auto& m = mk("plain", K_PLAIN, 0x9a9a9a, 0x9a9a9a, 0.7f); (void)m; }
    // 一般用途：顏色都可以在 materials 裡用 { "from": "paint", "color": "#…" } 改，或在零件上寫 color
    { auto& m = mk("paint", K_PLAIN, 0xffffff, 0xd8d4cc, 0.45f); m.x1 = 0.10f; }
    { auto& m = mk("paper", K_PLAIN, 0xf0efec, 0xf0efec, 0.62f); (void)m; }      // 印刷品（picture）的底；純白的紙會比旁邊的白牆還亮，看起來像在發光
    { auto& m = mk("canvas", K_PLAIN, 0xf0efec, 0xf0efec, 0.88f); m.x1 = 0.05f; m.scale = 2; m.bump = 2; }
    { auto& m = mk("plastic", K_PLAIN, 0xffffff, 0xffffff, 0.30f); (void)m; }
    { auto& m = mk("rubber", K_PLAIN, 0x1a1a1a, 0x262524, 0.80f); m.x1 = 0.3f; }
    { auto& m = mk("ceramic", K_PLAIN, 0xffffff, 0xf4efe6, 0.12f); m.x1 = 0.05f; }
    { auto& m = mk("plaster", K_PLAIN, 0xd9d0c0, 0xb5a98f, 0.92f); m.x1 = 0.45f; m.scale = 0.8f; }
    { auto& m = mk("concrete", K_PLAIN, 0x9d9a93, 0x76736c, 0.90f); m.x1 = 0.6f; m.scale = 0.7f; }
    { auto& m = mk("asphalt", K_PLAIN, 0x4a4a4b, 0x343435, 0.92f); m.x1 = 0.7f; m.scale = 1.4f; m.bump = 2.0f; }
    { auto& m = mk("wood", K_WOOD, 0xa9794c, 0x6b4526, 0.60f); (void)m; }
    { auto& m = mk("planks", K_WOOD, 0x9a7048, 0x5f3f24, 0.65f); m.x2 = 0.14f; }
    { auto& m = mk("brick", K_TILE, 0x9c5440, 0x7b3b2d, 0.88f); m.c3 = srgb(0xb4aa9a); m.x1 = 0.24f; m.x2 = 0.075f; m.x3 = 0.5f; m.scale = 1.0f; }
    { auto& m = mk("tiles", K_TILE, 0xd8d2c6, 0xc4bcae, 0.25f); m.c3 = srgb(0x8a857b); m.x1 = 0.3f; m.x2 = 0.3f; m.scale = 0.4f; }
    { auto& m = mk("glass", K_GLASS, 0xf2f7f5, 0xffffff, 0.0f); m.x1 = 1.5f; }
    { auto& m = mk("water", K_WATER, 0x3f6f68, 0xffffff, 0.0f); m.x1 = 1.33f; m.x2 = 1.2f; }
    { auto& m = mk("light", K_LIGHT, 0xffd9a0, 0xffffff, 1.0f); m.x1 = 8.0f; }
    { auto& m = mk("steel", K_METAL, 0xb8b6b2, 0x4a3c30, 0.28f); m.x1 = -0.6f; }
    { auto& m = mk("chrome", K_METAL, 0xdcdcdc, 0x4a4a4a, 0.08f); m.x1 = -1.0f; m.bump = 0; }
    { auto& m = mk("gold", K_METAL, 0xf0c060, 0x6a4a20, 0.22f); m.x1 = -0.7f; }
    { auto& m = mk("copper", K_METAL, 0xd08a60, 0x3f6a58, 0.35f); m.x1 = 0.05f; }
    { auto& m = mk("cotton", K_CLOTH, 0xffffff, 0xe8e8e8, 0.86f); m.sheen = 0.18f; m.trans = 0.04f; m.x3 = 0.85f; }
    { auto& m = mk("denim", K_CLOTH, 0xffffff, 0xc4c8d0, 0.90f); m.sheen = 0.22f; m.trans = 0; m.bump = 1.6f; m.x3 = 0.9f; }
    { auto& m = mk("knit", K_CLOTH, 0xffffff, 0xd8d8d8, 0.95f); m.sheen = 0.55f; m.trans = 0; m.bump = 1.3f; m.scale = 0.8f; m.x3 = 1; }
    { auto& m = mk("felt", K_CLOTH, 0xffffff, 0xe0e0e0, 0.95f); m.sheen = 0.45f; m.trans = 0; m.bump = 0.6f; m.x3 = 1; }
    { auto& m = mk("silk", K_CLOTH, 0xffffff, 0xf0f0f0, 0.38f); m.sheen = 0.60f; m.trans = 0.05f; m.bump = 0.3f; m.spec = 1.4f; m.x3 = 1; }
    { auto& m = mk("cloth", K_CLOTH, 0xffffff, 0xe6e6e6, 0.88f); m.sheen = 0.25f; m.trans = 0.08f; }
    return r;
}

// ───────────────────────────── 快取檔 ─────────────────────────────
namespace {
const u32 MAGIC = 0x4d324a00 + (u32)sizeof(Material);       // 改了排法就換
template <class T> void wv(std::string& o, const std::vector<T>& v) { u64 n = v.size(); o.append((const char*)&n, 8); o.append((const char*)v.data(), n * sizeof(T)); }
void ws(std::string& o, const std::string& s) { u64 n = s.size(); o.append((const char*)&n, 8); o += s; }
struct Rd {
    const std::string& s; size_t at = 0; bool ok = true;
    bool get(void* p, size_t n) { if (at + n > s.size()) { ok = false; return false; } memcpy(p, s.data() + at, n); at += n; return true; }
    template <class T> void v(std::vector<T>& o) { u64 n = 0; if (!get(&n, 8) || n * sizeof(T) > s.size() - at) { ok = false; return; } o.resize(n); get(o.data(), n * sizeof(T)); }
    std::string str() { u64 n = 0; if (!get(&n, 8) || n > s.size() - at) { ok = false; return ""; } std::string r = s.substr(at, n); at += n; return r; }
};
}  // namespace
bool Model::save(const std::string& path) const {
    std::string o; o.append((const char*)&MAGIC, 4);
    wv(o, mesh.p); wv(o, mesh.n); wv(o, mesh.c); wv(o, mesh.aux); wv(o, mesh.uv); wv(o, mesh.idx); wv(o, mesh.skin);
    u64 n = matNames.size(); o.append((const char*)&n, 8); for (auto& s : matNames) ws(o, s);
    n = skel.b.size(); o.append((const char*)&n, 8); for (auto& b : skel.b) { ws(o, b.name); o.append((const char*)&b.parent, 4); o.append((const char*)&b.at, 12); }
    n = marks.size(); o.append((const char*)&n, 8); for (auto& m : marks) { ws(o, m.first); o.append((const char*)&m.second.bone, 4); o.append((const char*)&m.second.p, 12); }
    o.append((const char*)&wind, 4); wv(o, mats);
    n = parts.size(); o.append((const char*)&n, 8);
    for (auto& q : parts) { o.append((const char*)&q.pivot, 12); o.append((const char*)&q.wind, 4); o.push_back(q.clear ? 1 : 0); wv(o, q.mesh.p); wv(o, q.mesh.n); wv(o, q.mesh.c); wv(o, q.mesh.aux); wv(o, q.mesh.uv); wv(o, q.mesh.idx); }
    return writeFile(path, o);
}
bool Model::load(const std::string& path) {
    std::string s; if (!readFile(path, s)) return false;
    Rd r{s}; u32 mg = 0; if (!r.get(&mg, 4) || mg != MAGIC) return false;
    r.v(mesh.p); r.v(mesh.n); r.v(mesh.c); r.v(mesh.aux); r.v(mesh.uv); r.v(mesh.idx); r.v(mesh.skin);
    u64 n = 0; r.get(&n, 8); for (u64 i = 0; i < n && r.ok; i++) matNames.push_back(r.str());
    n = 0; r.get(&n, 8); for (u64 i = 0; i < n && r.ok; i++) { Bone b; b.name = r.str(); r.get(&b.parent, 4); r.get(&b.at, 12); skel.b.push_back(b); }
    n = 0; r.get(&n, 8); for (u64 i = 0; i < n && r.ok; i++) { std::string k = r.str(); Mark m; r.get(&m.bone, 4); r.get(&m.p, 12); marks[k] = m; }
    r.get(&wind, 4); r.v(mats); if (mats.size() != matNames.size()) return false;
    n = 0; r.get(&n, 8);
    for (u64 i = 0; i < n && r.ok; i++) { Part q; r.get(&q.pivot, 12); r.get(&q.wind, 4); u8 cl = 0; r.get(&cl, 1); q.clear = cl; r.v(q.mesh.p); r.v(q.mesh.n); r.v(q.mesh.c); r.v(q.mesh.aux); r.v(q.mesh.uv); r.v(q.mesh.idx); parts.push_back(std::move(q)); }
    return r.ok;
}

// ───────────────────────────── 蒙皮 ─────────────────────────────
std::vector<Mat34> boneMats(const Model& m, const Pose& ps) { std::vector<Mat34> M(m.skel.b.size()); for (size_t i = 0; i < M.size(); i++) M[i] = mat34(ps.w[i]) * mtrs(-m.skel.b[i].at); return M; }
template <class F> static void skinT(const Model& m, const std::vector<Mat34>& M, F&& out, const Vec3* P = nullptr, const Vec3* N = nullptr, const Vec2* UV = nullptr) {
    std::vector<u8> tang(m.mats.size() + 1, 0);
    for (size_t i = 0; i < m.mats.size(); i++) tang[i] = m.mats[i].kind == K_HAIR || m.mats[i].kind == K_COAT;
    const Mesh& s = m.mesh; if (!P) { P = s.p.data(); N = s.n.data(); UV = s.uv.data(); }
    parallelFor((s.p.size() + 1023) / 1024, [&](size_t blk) {
        for (size_t i = blk * 1024, e = mmin(s.p.size(), i + 1024); i < e; i++) {
            const Skin4& k = s.skin[i];
            Mat34 a; f32* A = &a.m[0][0]; for (int j = 0; j < 12; j++) A[j] = 0;
            for (int j = 0; j < 4; j++) if (k.w[j] > 0) { const f32* B = &M[k.j[j]].m[0][0]; f32 w = k.w[j]; for (int q = 0; q < 12; q++) A[q] += B[q] * w; }
            Vec2 uv = UV[i];
            if (tang[mmin<size_t>(s.aux[i] & 255, m.mats.size())]) uv = octEnc(norm(a.dir(octDec(uv))));
            out(i, a.pt(P[i]), norm(a.dir(N[i])), uv);
        }
    });
}
void skinMesh(const Model& m, const std::vector<Mat34>& M, SkinOut o) { skinT(m, M, [&](size_t i, Vec3 p, Vec3 n, Vec2 uv) { o.p[i] = p; o.a[i] = {packSnorm2(octEnc(n)), m.mesh.c[i], packHalf2(uv), m.mesh.aux[i]}; }); }
void skinMesh(const Model& m, const std::vector<Mat34>& M, SkinOut o, const std::vector<Vec3>& P, const std::vector<Vec3>& N, const std::vector<Vec2>& U) { skinT(m, M, [&](size_t i, Vec3 p, Vec3 n, Vec2 uv) { o.p[i] = p; o.a[i] = {packSnorm2(octEnc(n)), m.mesh.c[i], packHalf2(uv), m.mesh.aux[i]}; }, P.data(), N.data(), U.data()); }
void skinMesh(const Model& m, const Pose& ps, SkinOut o) { skinT(m, boneMats(m, ps), [&](size_t i, Vec3 p, Vec3 n, Vec2 uv) { o.p[i] = p; o.a[i] = {packSnorm2(octEnc(n)), m.mesh.c[i], packHalf2(uv), m.mesh.aux[i]}; }); }

}  // namespace i2m
