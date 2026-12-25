#include "export.h"

#include <map>

namespace i2m {
namespace {
Vec2 unpackSnorm2(u32 v) { return {mmax(-1.0f, (i16)(v & 0xffff) / 32767.0f), mmax(-1.0f, (i16)(v >> 16) / 32767.0f)}; }
std::string esc(const std::string& s) { std::string o = "\""; for (char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((u8)c < 32) o += ' '; else o += c; } return o + "\""; }
std::string num(f32 v) { return isfinite(v) ? strf("%.7g", v) : "0"; }
std::string v3(Vec3 v) { return "[" + num(v.x) + "," + num(v.y) + "," + num(v.z) + "]"; }
std::string q4(Quat q) { return "[" + num(q.x) + "," + num(q.y) + "," + num(q.z) + "," + num(q.w) + "]"; }
std::string mat(const Mat34& m) { std::string s = "["; for (int c = 0; c < 4; c++) { Vec3 v = m.col(c); s += num(v.x) + "," + num(v.y) + "," + num(v.z) + (c == 3 ? ",1]" : ",0,"); } return s; }
struct Out {
    std::string bin; std::vector<std::string> views, accs, meshes, nodes, mats, cams, lights, samplers, chans;
    int view(const void* p, size_t n, int target) { while (bin.size() & 3) bin += '\0'; size_t at = bin.size(); bin.append((const char*)p, n); views.push_back(strf("{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu%s}", at, n, target ? strf(",\"target\":%d", target).c_str() : "")); return (int)views.size() - 1; }
    int acc(int v, int ct, size_t n, const char* ty, const std::string& more = "") { accs.push_back(strf("{\"bufferView\":%d,\"componentType\":%d,\"count\":%zu,\"type\":\"%s\"%s}", v, ct, n, ty, more.c_str())); return (int)accs.size() - 1; }
    int vec3s(const std::vector<Vec3>& p, bool range) { Box3 b; for (auto& q : p) b.add(q); return acc(view(p.data(), p.size() * 12, 34962), 5126, p.size(), "VEC3", range ? ",\"min\":" + v3(b.lo) + ",\"max\":" + v3(b.hi) : ""); }
    int times(const std::vector<f32>& t) { return acc(view(t.data(), t.size() * 4, 0), 5126, t.size(), "SCALAR", ",\"min\":[" + num(t.front()) + "],\"max\":[" + num(t.back()) + "]"); }
    void anim(int node, const char* path, int in, const void* p, size_t n, int comps) { int o = acc(view(p, n * (size_t)comps * 4, 0), 5126, n, comps == 4 ? "VEC4" : "VEC3"); samplers.push_back(strf("{\"input\":%d,\"output\":%d,\"interpolation\":\"LINEAR\"}", in, o)); chans.push_back(strf("{\"sampler\":%zu,\"target\":{\"node\":%d,\"path\":\"%s\"}}", samplers.size() - 1, node, path)); }
};
template <class T> std::string join(const std::vector<T>& v) { std::string s = "["; for (size_t i = 0; i < v.size(); i++) { if (i) s += ","; if constexpr (std::is_same_v<T, int>) s += strf("%d", v[i]); else s += v[i]; } return s + "]"; }
int addMat(Out& o, const Material& m, const std::string& name) {              // 引擎的材質是算出來的花紋；這裡給平均的顏色、粗糙度、金屬度（形狀與位置才是重點）
    Vec3 c = m.kind == K_SKIN || m.kind == K_COAT ? Vec3(1) : lerp(m.base, m.base2, 0.35f); f32 me = m.kind == K_METAL ? 1 : m.metal, a = 1; std::string x; c = Vec3(msat(c.x), msat(c.y), msat(c.z));
    if (m.kind == K_GLASS || m.kind == K_WATER) { a = 0.35f; x = ",\"alphaMode\":\"BLEND\",\"extensions\":{\"KHR_materials_transmission\":{\"transmissionFactor\":1}}"; } if (m.kind == K_LIGHT) x = ",\"emissiveFactor\":" + v3(c);
    std::string n = name; if (size_t t = n.find('~'); t != std::string::npos) n.resize(t); o.mats.push_back("{\"name\":" + esc(n) + ",\"doubleSided\":true,\"pbrMetallicRoughness\":{\"baseColorFactor\":[" + num(c.x) + "," + num(c.y) + "," + num(c.z) + "," + num(a) + "],\"metallicFactor\":" + num(me) + ",\"roughnessFactor\":" + num(mclamp(m.rough, 0.0f, 1.0f)) + "}" + x + "}"); return (int)o.mats.size() - 1;
}
// 一塊網格 → 依材質分成幾個 primitive（共用頂點）
int addMesh(Out& o, const Mesh& m, int matBase, size_t nMat, const std::string& name, const std::vector<Vec3>* hairPts = nullptr, int hairN = 0, int hairMat = 0) {
    std::vector<std::string> prims;
    if (!m.idx.empty()) {
        std::vector<Vec3> n = m.n; for (auto& v : n) { f32 l = len(v); v = l > 1e-6f && isfinite(l) ? v / l : Vec3(0, 1, 0); } std::vector<u16> c(m.p.size() * 4); for (size_t i = 0; i < m.p.size(); i++) { Vec3 v = unpackRgb(m.c[i]); c[i * 4] = (u16)(v.x * 65535 + 0.5f); c[i * 4 + 1] = (u16)(v.y * 65535 + 0.5f); c[i * 4 + 2] = (u16)(v.z * 65535 + 0.5f); c[i * 4 + 3] = 65535; }
        std::string at = strf("\"POSITION\":%d,\"NORMAL\":%d", o.vec3s(m.p, true), o.vec3s(n, false)); at += strf(",\"COLOR_0\":%d", o.acc(o.view(c.data(), c.size() * 2, 34962), 5123, m.p.size(), "VEC4", ",\"normalized\":true"));
        std::map<u32, std::vector<u32>> by; for (size_t t = 0; t < m.idx.size(); t += 3) { auto& v = by[m.aux[m.idx[t]] & 255]; for (int k = 0; k < 3; k++) v.push_back(m.idx[t + (size_t)k]); }
        for (auto& q : by) prims.push_back("{\"attributes\":{" + at + strf("},\"indices\":%d,\"material\":%d}", o.acc(o.view(q.second.data(), q.second.size() * 4, 34963), 5125, q.second.size(), "SCALAR"), matBase + (int)mmin<size_t>(q.first, nMat ? nMat - 1 : 0)));
    }
    if (hairPts && hairN > 1) { std::vector<u32> ix; for (size_t g = 0; g + (size_t)hairN <= hairPts->size(); g += (size_t)hairN) for (int k = 0; k + 1 < hairN; k++) { ix.push_back((u32)(g + (size_t)k)); ix.push_back((u32)(g + (size_t)k + 1)); } prims.push_back(strf("{\"mode\":1,\"attributes\":{\"POSITION\":%d},\"indices\":%d,\"material\":%d}", o.vec3s(*hairPts, true), o.acc(o.view(ix.data(), ix.size() * 4, 34963), 5125, ix.size(), "SCALAR"), hairMat)); }
    if (prims.empty()) return -1; o.meshes.push_back("{\"name\":" + esc(name) + ",\"primitives\":" + join(prims) + "}"); return (int)o.meshes.size() - 1;
}
}  // namespace

bool exportGlb(Film& F, const std::string& path, const GlbExport& O, std::string* err, std::string* sum) {
    Out o; std::vector<int> roots; auto listed = [](const std::vector<std::string>& v, const std::string& s) { for (auto& q : v) if (q == s) return true; return false; }; auto use = [&](const std::string& id) { return (O.only.empty() || listed(O.only, id)) && !listed(O.skip, id); };
    std::map<const Model*, std::vector<int>> mm; std::map<const Model*, int> mb; size_t tris = 0, inst = 0;
    auto model = [&](const Model* m, const std::string& name) -> const std::vector<int>& {      // 同一個模型只存一份
        auto it = mm.find(m); if (it != mm.end()) return it->second; int b = (int)o.mats.size(); for (size_t i = 0; i < m->mats.size(); i++) addMat(o, m->mats[i], i < m->matNames.size() ? m->matNames[i] : "材質"); if (m->mats.empty()) addMat(o, Material(), "plain"); mb[m] = b; std::vector<int> r;
        auto put = [&](const Mesh& s, const std::string& n) { if (s.idx.empty()) return -1; if (O.keep < 0.999f && s.tris() > 3000) { Mesh q = s; q.skin.clear(); simplify(q, mmax<size_t>(3000, (size_t)(s.tris() * O.keep)), 1e9f); tris += q.tris(); return addMesh(o, q, b, m->mats.size(), n); } tris += s.tris(); return addMesh(o, s, b, m->mats.size(), n); };
        r.push_back(put(m->mesh, name)); for (size_t k = 0; k < m->parts.size(); k++) r.push_back(put(m->parts[k].mesh, name + strf(".%zu", k + 1))); return mm[m] = r; };
    auto node = [&](const std::string& body) { o.nodes.push_back("{" + body + "}"); return (int)o.nodes.size() - 1; };
    auto kids = [&](const Model* m, const std::vector<int>& id, const std::string& name) { std::vector<int> k; for (size_t e = 0; e < m->parts.size(); e++) if (id[e + 1] >= 0) k.push_back(node("\"name\":" + esc(name + strf(".%zu", e + 1)) + strf(",\"mesh\":%d", id[e + 1]) + ",\"translation\":" + v3(m->parts[e].pivot))); return k; };
    std::map<std::string, std::vector<int>> groups; for (auto& it : F.items) {
        if (!use(it.id)) continue; const auto id = model(it.model, it.id); std::vector<int> k = kids(it.model, id, it.id); groups[it.id].push_back(node("\"name\":" + esc(it.id) + (id[0] >= 0 ? strf(",\"mesh\":%d", id[0]) : "") + ",\"matrix\":" + mat(it.xf) + (k.empty() ? "" : ",\"children\":" + join(k)))); inst++; }
    for (auto& g : groups) if (g.second.size() == 1) roots.push_back(g.second[0]); else roots.push_back(node("\"name\":" + esc(g.first + "（" + strf("%zu", g.second.size()) + " 個）") + ",\"children\":" + join(g.second)));      // 撒出來的東西收在一個父節點底下
    // ── 會動的 ──
    const int N = O.anim ? mmax(2, (int)lroundf(F.duration * F.fps) + 1) : 1; std::vector<f32> T; for (int i = 0; i < N; i++) T.push_back(O.anim ? mmin(F.duration, i / F.fps) : O.t); int tAcc = -1; auto tm = [&] { if (tAcc < 0) tAcc = o.times(T); return tAcc; };
    struct Rg { size_t a; int k; int node; std::vector<Vec3> p, s; std::vector<Quat> q; }; std::vector<Rg> rg;
    for (size_t a = 0; a < F.actors.size(); a++) { if (!use(F.actors[a]->id)) continue; auto rs = F.actors[a]->rigids(); for (size_t k = 0; k < rs.size(); k++) { std::string nm = F.actors[a]->id + (rs.size() > 1 ? strf(".%zu", k + 1) : ""); const auto id = model(rs[k].model, nm); std::vector<int> c = kids(rs[k].model, id, nm); int n = node("\"name\":" + esc(nm) + (id[0] >= 0 ? strf(",\"mesh\":%d", id[0]) : "") + (c.empty() ? "" : ",\"children\":" + join(c)) + "@"); roots.push_back(n); Rg r; r.a = a; r.k = (int)k; r.node = n; rg.push_back(r); } }
    if (!rg.empty()) for (f32 t : T) { F.evalActors(t); for (auto& r : rg) { Mat34 m = F.actors[r.a]->rigid(r.k); Vec3 s(len(m.col(0)), len(m.col(1)), len(m.col(2))); if (m.det() < 0) s.x = -s.x; Mat34 u = m; u.setCol(0, m.col(0) / s.x); Quat q = toXf(u).q; if (!r.q.empty() && dot(q, r.q.back()) < 0) q = {-q.x, -q.y, -q.z, -q.w}; r.p.push_back(m.col(3)); r.s.push_back(s); r.q.push_back(q); } }
    F.evalActors(O.t); size_t at = (size_t)(O.anim ? mclamp((int)lroundf(O.t * F.fps), 0, N - 1) : 0);
    for (auto& r : rg) { std::string& s = o.nodes[(size_t)r.node]; s.replace(s.find('@'), 1, ",\"translation\":" + v3(r.p[at]) + ",\"rotation\":" + q4(r.q[at]) + ",\"scale\":" + v3(r.s[at])); if (O.anim) { bool mv = false, rt = false, sc = false; for (size_t i = 1; i < T.size(); i++) { mv |= dist(r.p[i], r.p[0]) > 1e-5f; sc |= dist(r.s[i], r.s[0]) > 1e-5f; rt |= fabsf(dot(r.q[i], r.q[0])) < 0.9999999f; } if (mv) o.anim(r.node, "translation", tm(), r.p.data(), r.p.size(), 3); if (rt) o.anim(r.node, "rotation", tm(), r.q.data(), r.q.size(), 4); if (sc) o.anim(r.node, "scale", tm(), r.s.data(), r.s.size(), 3); } }
    for (auto& a : F.actors) {                                                // 會變形的（人、馬、布）：擺成 t 那一刻
        if (!use(a->id)) continue; int b = (int)o.mats.size(); bool any = false; auto ps = a->parts(); for (size_t k = 0; k < ps.size(); k++) {
            std::string nm = a->id + (ps.size() > 1 ? strf(".%zu", k + 1) : ""); int id = -1; if (!any) { for (auto& m : a->mats) addMat(o, m, a->id); if (a->mats.empty()) addMat(o, Material(), a->id); any = true; }
            if (ps[k].hair) { if (!O.hair || !ps[k].hair->guides) continue; const HairDesc& h = *ps[k].hair; std::vector<Vec3> p((size_t)h.guides * h.pts); std::vector<HairRootGpu> rt(h.guides); a->writeGuides((int)k, {p.data(), rt.data()}); id = addMesh(o, Mesh(), b, a->mats.size(), nm, &p, (int)h.pts, b + (int)mmin<size_t>(h.mat, a->mats.empty() ? 0 : a->mats.size() - 1)); }
            else if (ps[k].rest && !ps[k].rest->idx.empty()) { Mesh m = *ps[k].rest; m.skin.clear(); std::vector<Renderer::DynMap::A> at2(m.p.size()); a->write((int)k, {m.p.data(), at2.data()}); for (size_t i = 0; i < m.p.size(); i++) { m.n[i] = octDec(unpackSnorm2(at2[i].n)); m.c[i] = at2[i].c; m.aux[i] = at2[i].aux; } if (O.keep < 0.999f && m.tris() > 3000) simplify(m, mmax<size_t>(3000, (size_t)(m.tris() * O.keep)), 1e9f); tris += m.tris(); id = addMesh(o, m, b, a->mats.size(), nm); }
            if (id >= 0) roots.push_back(node("\"name\":" + esc(nm) + strf(",\"mesh\":%d", id))); } }
    // ── 攝影機：每個鏡頭一台，只在自己的時間內有動畫 ──
    for (size_t i = 0; i < F.shots.size(); i++) {
        const Shot& s = F.shots[i]; Camera c0 = F.camera(mclamp(O.t, s.from, mmax(s.from, s.to - 1e-3f))); std::string nm = strf("%02zu ", i + 1) + s.name; o.cams.push_back("{\"type\":\"perspective\",\"name\":" + esc(nm) + strf(",\"perspective\":{\"aspectRatio\":%.6f,\"yfov\":%.6f,\"znear\":0.02,\"zfar\":500}}", (f32)F.width / F.height, c0.fovy * DEG)); int n = node("\"name\":" + esc(nm) + strf(",\"camera\":%zu", o.cams.size() - 1) + ",\"translation\":" + v3(c0.pos) + ",\"rotation\":" + q4(c0.q)); roots.push_back(n);
        if (O.anim) { std::vector<f32> t; std::vector<Vec3> p; std::vector<Quat> q; int k0 = (int)ceilf(s.from * F.fps - 1e-3f), k1 = (int)ceilf(s.to * F.fps - 1e-3f) - 1; for (int k = k0; k <= mmax(k0 + 1, k1); k++) { Camera c = F.camera(mclamp(k / F.fps, s.from, s.to - 1e-3f)); Quat r = c.q; if (!q.empty() && dot(r, q.back()) < 0) r = {-r.x, -r.y, -r.z, -r.w}; t.push_back(k / F.fps); p.push_back(c.pos); q.push_back(r); } int ti = o.times(t); o.anim(n, "translation", ti, p.data(), p.size(), 3); o.anim(n, "rotation", ti, q.data(), q.size(), 4); }
    }
    // ── 太陽與燈 ──
    if (F.sky.sunPower > 0) { Vec3 d = sunDirection(F.sky.azimuth, F.sky.elevation); o.lights.push_back("{\"type\":\"directional\",\"name\":\"太陽\",\"intensity\":" + num(3 * 683 * F.sky.sunPower) + ",\"color\":[1,0.95,0.87]}"); roots.push_back(node("\"name\":\"太陽\",\"rotation\":" + q4(qlook(-d)) + ",\"translation\":" + v3(d * 30.0f) + strf(",\"extensions\":{\"KHR_lights_punctual\":{\"light\":%zu}}", o.lights.size() - 1))); }
    std::vector<Lamp> lm; F.evalLamps(O.t, lm); for (size_t i = 0; i < lm.size(); i++) { const Lamp& l = lm[i]; f32 k = mmax(1e-4f, mmax(l.power.x, mmax(l.power.y, l.power.z))); bool sp = l.cosOut > -0.99f; o.lights.push_back(strf("{\"type\":\"%s\",\"name\":\"燈%zu\",\"intensity\":%s,\"color\":%s%s}", sp ? "spot" : "point", i + 1, num(k * 683 * 3 / 20).c_str(), v3(l.power / k).c_str(), sp ? strf(",\"spot\":{\"innerConeAngle\":%.5f,\"outerConeAngle\":%.5f}", acosf(mclamp(l.cosIn, l.cosOut + 1e-4f, 1.0f)), acosf(l.cosOut)).c_str() : "")); roots.push_back(node(strf("\"name\":\"燈%zu\",\"translation\":%s,\"rotation\":%s,\"extensions\":{\"KHR_lights_punctual\":{\"light\":%zu}}", i + 1, v3(l.at).c_str(), q4(qlook(l.dir)).c_str(), o.lights.size() - 1))); }
    if (roots.empty()) { if (err) *err = "沒有東西可以匯出"; return false; }
    while (o.bin.size() & 3) o.bin += '\0';
    if (o.bin.size() > 0xF0000000ULL) { if (err) *err = "超過 4 GB；用 --keep 0.2 減面，或 --skip 去掉一些東西"; return false; }
    std::string j = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"img2movie\"},\"scene\":0,\"scenes\":[{\"name\":" + esc(F.title) + ",\"nodes\":" + join(roots) + "}],\"nodes\":" + join(o.nodes); auto sec = [&](const char* k, const std::vector<std::string>& v) { if (!v.empty()) j += std::string(",\"") + k + "\":" + join(v); };
    sec("meshes", o.meshes); sec("materials", o.mats); sec("cameras", o.cams); sec("accessors", o.accs); sec("bufferViews", o.views); if (!o.chans.empty()) j += ",\"animations\":[{\"name\":\"影片\",\"channels\":" + join(o.chans) + ",\"samplers\":" + join(o.samplers) + "}]"; j += strf(",\"buffers\":[{\"byteLength\":%zu}]", o.bin.size()); j += ",\"extensionsUsed\":[\"KHR_lights_punctual\",\"KHR_materials_transmission\"]"; if (!o.lights.empty()) j += ",\"extensions\":{\"KHR_lights_punctual\":{\"lights\":" + join(o.lights) + "}}"; j += "}"; while (j.size() & 3) j += ' ';
    std::string f; auto p4 = [&](u32 v) { f.append((const char*)&v, 4); }; p4(0x46546C67); p4(2); p4((u32)(12 + 8 + j.size() + 8 + o.bin.size())); p4((u32)j.size()); p4(0x4E4F534A); f += j; p4((u32)o.bin.size()); p4(0x004E4942); f += o.bin;
    makeDirs(dirOf(path)); if (!writeFile(path, f)) { if (err) *err = "寫不進 " + path; return false; }
    if (sum) *sum = strf("%zu 個東西、%zu 個網格（%.2f M 三角形）、%zu 台攝影機、%.1f MB", inst + rg.size(), o.meshes.size(), tris / 1e6, o.cams.size(), f.size() / 1e6); return true;
}
}  // namespace i2m
