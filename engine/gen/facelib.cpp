#include "facelib.h"

#include <mutex>

namespace i2m {
namespace {
const u32 VERSION = 1; const f32 TINT = 85;                                    // 顏色的倍率存成 log2：1 對應 170，一格 1/85 級光圈（約 0.8%），範圍 1/4 到 2 倍
bool soft(u8 m) { return m <= BodyBase::SOCK; }                               // 皮膚、眼窩、口腔內壁：每個頂點自己存。其餘（眼球、牙齒、舌頭）整塊移動、縮放
int lump(const BodyBase& B, u32 v) { return B.mat[v] >= BodyBase::WHITE ? (B.mean[v].x > 0 ? 0 : 1) : 2; }      // 右眼、左眼、嘴裡的東西
std::vector<Vec3> lumpCenter(const BodyBase& B) { std::vector<Vec3> c(3); f32 n[3] = {}; for (u32 v : B.head) if (!soft(B.mat[v])) { const int k = lump(B, v); c[(size_t)k] += B.mean[v]; n[k]++; } for (int k = 0; k < 3; k++) c[(size_t)k] = c[(size_t)k] / mmax(1.0f, n[k]); return c; }
}  // namespace
std::string hexOf(Vec3 c) { const u32 p = packRgba(c); return strf("#%02x%02x%02x", p & 255, p >> 8 & 255, p >> 16 & 255); }

const HeadFine& HeadFine::get() {
    static const HeadFine H = [] {
        HeadFine h; const BodyBase& B = *BodyBase::get(); std::vector<u32> q; h.slot.assign(B.quads.size() / 4, ~0u);
        for (size_t f = 0; f < h.slot.size(); f++) { const u32* v = &B.quads[f * 4]; bool in = B.mat[v[0]] == BodyBase::SKIN; for (int k = 0; k < 4; k++) in &= B.headOf[v[k]] >= 0; if (!in) continue; h.slot[f] = (u32)h.quad.size(); h.quad.push_back((u32)f); q.insert(q.end(), v, v + 4); }
        h.sd.build(q); std::vector<Vec3> p(h.sd.size()); h.sd.apply(B.mean.data(), p.data()); const Vec3 e = (B.joint[HB_EYEL] + B.joint[HB_EYER]) * 0.5f;      // 後腦勺和頭頂在頭髮裡，不存
        for (size_t i = 0; i < p.size(); i++) { const Vec3 q2 = p[i] - e; if (q2.y < 0.085f && q2.y > -0.150f && q2.z < 0.100f - 0.35f * mmax(0.0f, q2.y + 0.02f)) h.keep.push_back((u32)i); } return h; }();
    return H;
}
std::vector<u32> HeadFine::match(const Subdiv& o, const std::vector<u32>& of) const {
    std::vector<u32> r(o.size(), ~0u); for (size_t f = 0; f < of.size(); f++) { const u32 s = slot[of[f]]; if (s == ~0u) continue; for (size_t k = f * 16, j = (size_t)s * 16; k < f * 16 + 16; k++, j++) r[o.quads[k]] = sd.quads[j]; } return r;
}

// ── 檔案："I2MF"、版本、JSON 的長度、後面全部的 crc32；接著 JSON，後面是每張臉的數字 ──
bool saveFaces(const std::string& path, const std::vector<FaceData>& L) {
    const BodyBase& B = *BodyBase::get(); const HeadFine& H = HeadFine::get(); const auto c = lumpCenter(B); std::string blob; Json doc = Json::obj(), arr = Json::arr(); doc.set("head", Json((int)B.nh)); doc.set("keep", Json((int)H.keep.size()));
    auto put = [&](const void* p, size_t n) { blob.append((const char*)p, n); };
    for (auto& f : L) {
        Json j = Json::obj(); j.set("name", f.name); if (!f.zh.empty()) j.set("zh", f.zh); j.set("male", f.male); j.set("age", f.age); if (f.tones) { j.set("skin", hexOf(f.skin)); j.set("lips", hexOf(f.lips)); j.set("brow", hexOf(f.brow)); j.set("iris", hexOf(f.iris)); } if (f.arch.size() == 18) { Json a = Json::arr(); for (f32 x : f.arch) a.push(Json((f64)lroundf(x * 1e5f) / 1e5)); j.set("arch", a); } j.set("at", Json((f64)blob.size()));
        f32 big = 1e-6f; for (size_t h = 0; h < B.head.size(); h++) if (soft(B.mat[B.head[h]])) for (int k = 0; k < 3; k++) big = mmax(big, fabsf(f.d[h][k])); const f32 step = big / 32767; j.set("step", Json((f64)step));
        std::vector<i16> q; for (size_t h = 0; h < B.head.size(); h++) if (soft(B.mat[B.head[h]])) for (int k = 0; k < 3; k++) q.push_back((i16)lroundf(f.d[h][k] / step)); put(q.data(), q.size() * 2);
        Json lumps = Json::arr(); for (int g = 0; g < 3; g++) { Vec3 t; f64 a = 0, b = 0; int n = 0; for (size_t h = 0; h < B.head.size(); h++) { const u32 v = B.head[h]; if (soft(B.mat[v]) || lump(B, v) != g) continue; t += f.d[h]; n++; } t = t / (f32)mmax(1, n); for (size_t h = 0; h < B.head.size(); h++) { const u32 v = B.head[h]; if (soft(B.mat[v]) || lump(B, v) != g) continue; const Vec3 x = B.mean[v] - c[(size_t)g]; a += dot(x, f.d[h] - t); b += len2(x); } Json l = Json::vec(t); l.push(Json(a / mmax(1e-12, b))); lumps.push(l); } j.set("lumps", lumps);
        if (!f.tint.empty()) { std::vector<u8> t; for (u32 i : H.keep) for (int k = 0; k < 3; k++) t.push_back((u8)mclamp(lroundf(170 + TINT * log2f(mmax(f.tint[i][k], 1e-4f))), 0L, 255L)); put(t.data(), t.size()); } j.set("tint", Json(!f.tint.empty()));
        if (!f.crease.empty()) { std::vector<i8> t; for (u32 i : H.keep) t.push_back((i8)mclamp(lroundf(f.crease[i] / 0.00002f), -127L, 127L)); put(t.data(), t.size()); } j.set("crease", Json(!f.crease.empty())); arr.push(j);
    }
    doc.set("faces", arr); std::string js = doc.dump(); while (js.size() % 16) js += ' '; std::string body = js + blob, o = "I2MF"; const u32 hd[3] = {VERSION, (u32)js.size(), crc32(body.data(), body.size())}; o.append((const char*)hd, 12); return writeFile(path, o + body);
}
bool loadFaces(const std::string& path, std::vector<FaceData>& out, std::string* err) {
    const BodyBase* bb = BodyBase::get(err); if (!bb) return false; const BodyBase& B = *bb; const HeadFine& H = HeadFine::get(); std::string raw; const bool lib = path.size() > 9 && path.compare(path.size() - 9, 9, "faces.bin") == 0; const std::string redo = lib ? "；從版本庫重新取出這個檔（git checkout -- assets/human/faces.bin）" : "；用 img2movie face fit 重做";
    if (!readFile(path, raw)) { *err = "讀不到 " + path; return false; } u32 hd[4]; if (raw.size() < 16 || memcmp(raw.data(), "I2MF", 4)) { *err = path + " 不是臉的檔案（.face）" + redo; return false; } memcpy(hd, raw.data(), 16); if (hd[1] != VERSION) { *err = path + strf(" 是第 %u 版的格式，這個引擎讀第 %u 版", hd[1], VERSION) + redo; return false; }
    if (16 + (size_t)hd[2] > raw.size() || crc32(raw.data() + 16, raw.size() - 16) != hd[3]) { *err = path + " 壞掉了或不完整" + redo; return false; } std::string e; const Json J = Json::parse(raw.substr(16, hd[2]), &e); if (!e.empty() || J["faces"].size() == 0) { *err = path + " 的內容不對" + redo; return false; }
    if (J.i("head", 0) != B.nh || J.i("keep", 0) != (int)H.keep.size()) { *err = path + " 是照另一版的人物底模做的" + redo; return false; } const auto c = lumpCenter(B); size_t ns = 0; for (u32 v : B.head) ns += soft(B.mat[v]);
    for (auto& j : J["faces"].a) {
        FaceData f; f.name = j.str("name", ""); f.zh = j.str("zh", ""); f.male = j.f("male", 0); f.age = j.f("age", 30); f.tones = j.has("skin"); f.skin = j.color("skin", srgb(0xcf9d7f)); f.lips = j.color("lips", f.skin); f.brow = j.color("brow", Vec3(0.03f)); f.iris = j.color("iris", Vec3(0.05f)); if (j["arch"].size() == 18) for (auto& x : j["arch"].a) f.arch.push_back(x.f());
        size_t at = 16 + (size_t)hd[2] + (size_t)j["at"].num(); const bool ti = j.boolean("tint", false), cr = j.boolean("crease", false); if (at + ns * 6 + (ti ? H.keep.size() * 3 : 0) + (cr ? H.keep.size() : 0) > raw.size() || j["lumps"].size() != 3) { *err = path + " 裡「" + f.name + "」的資料不完整" + redo; return false; }
        const f32 step = (f32)j["step"].num(); f.d.resize((size_t)B.nh); Vec3 t[3]; f32 s[3]; for (size_t g = 0; g < 3; g++) { t[g] = j["lumps"][g].vec3(); s[g] = j["lumps"][g][3].f(); }
        for (size_t h = 0; h < B.head.size(); h++) { const u32 v = B.head[h]; if (soft(B.mat[v])) { i16 q[3]; memcpy(q, raw.data() + at, 6); at += 6; f.d[h] = Vec3(q[0], q[1], q[2]) * step; } else { const size_t g = (size_t)lump(B, v); f.d[h] = t[g] + (B.mean[v] - c[g]) * s[g]; } }
        if (ti) { f.tint.assign(H.sd.size(), Vec3(1)); const u8* q = (const u8*)raw.data() + at; for (size_t i = 0; i < H.keep.size(); i++) for (int k = 0; k < 3; k++) f.tint[H.keep[i]][k] = exp2f((q[i * 3 + (size_t)k] - 170) / TINT); at += H.keep.size() * 3; }
        if (cr) { f.crease.assign(H.sd.size(), 0); const i8* q = (const i8*)raw.data() + at; for (size_t i = 0; i < H.keep.size(); i++) f.crease[H.keep[i]] = q[i] * 0.00002f; }
        out.push_back(std::move(f));
    }
    return true;
}
const FaceLib* FaceLib::get(std::string* err) {
    static std::once_flag once; static FaceLib L; static std::string e; static bool ok = false; std::call_once(once, [] { ok = loadFaces(joinPath(I2M_ROOT, "assets/human/faces.bin"), L.face, &e); }); if (!ok && err) *err = e; return ok ? &L : nullptr;
}
const FaceData* FaceLib::find(const std::string& n) const { for (auto& f : face) if (f.name == n || f.zh == n) return &f; return nullptr; }
std::string FaceLib::names() const { std::string s; for (auto& f : face) s += (s.empty() ? "" : "、") + f.name + (f.zh.empty() ? "" : "（" + f.zh + "）"); return s; }

// ── 混合 ──
f32 FaceMix::age() const { f32 a = 0; for (auto& x : of) a += x.first->age * x.second; return a; }
f32 FaceMix::male() const { f32 a = 0; for (auto& x : of) a += x.first->male * x.second; return a; }
Vec3 FaceMix::tone(Vec3 FaceData::*what, Vec3 none) const { Vec3 c; f32 w = 0; for (auto& x : of) if (x.first->tones) { c += (*x.first).*what * x.second; w += x.second; } return w > 0 ? c / w : none; }
template <class T> static std::vector<T> sumOf(const FaceMix& m, std::vector<T> FaceData::*what, T none) {
    std::vector<T> r; for (auto& x : m.of) { const std::vector<T>& a = (*x.first).*what; if (!a.empty() && r.empty()) r.assign(a.size(), T()); } if (r.empty()) return r;
    for (auto& x : m.of) { const std::vector<T>& a = (*x.first).*what; for (size_t i = 0; i < r.size(); i++) r[i] = r[i] + (a.empty() ? none : a[i]) * x.second; } return r;
}
std::vector<f32> FaceMix::arch() const { std::vector<f32> r(of.empty() ? 0 : 18, 0.0f); for (auto& x : of) { if (x.first->arch.size() != 18) return {}; for (size_t i = 0; i < 18; i++) r[i] += x.first->arch[i] * x.second; } return r; }
std::vector<Vec3> FaceMix::offsets() const { return sumOf(*this, &FaceData::d, Vec3()); }
std::vector<Vec3> FaceMix::tint() const { return sumOf(*this, &FaceData::tint, Vec3(1)); }
std::vector<f32> FaceMix::crease() const { return sumOf(*this, &FaceData::crease, 0.0f); }

const std::vector<f32>& faceFade(const BodyBase& B) {                         // 量脖子的那一圈再往上半公分還是脖子，將近五公分（下巴的底下）以上全部是臉
    static const std::vector<f32> W = [&] { const Vec3 ax = norm(B.joint[HB_HEAD] - B.joint[HB_NECK1]); const auto& m = B.sizes[(size_t)B.find(B.sizes, "neck")]; f32 o = 0; for (u32 i = m.a; i < m.b; i++) o += dot(lerp(B.mean[B.loopV[i * 2]], B.mean[B.loopV[i * 2 + 1]], B.loopT[i]), ax) / (f32)(m.b - m.a); std::vector<f32> w; for (u32 v : B.head) w.push_back(msmooth(0.005f, 0.048f, dot(B.mean[v], ax) - o)); return w; }();
    return W;
}
std::vector<Vec3> FaceMix::onto(const BodyBase& B, const std::vector<Vec3>& v) const {
    const std::vector<Vec3> d = offsets(); const std::vector<f32>& w = faceFade(B); std::vector<Vec3> p(d.size()); for (size_t h = 0; h < p.size(); h++) p[h] = B.mean[B.head[h]] + d[h];
    auto pt = [&](const char* n, bool mine) { const auto& q = B.points[(size_t)B.pointId.at(n)]; Vec3 r; for (int k = 0; k < 3; k++) r += (mine ? p[(size_t)B.headOf[q.v[k]]] : v[q.v[k]]) * q.w[k]; return r; };
    const Vec3 c0 = pt("crown", true), c1 = pt("crown", false); const f32 s = (c1.y - pt("chin", false).y) / mmax(0.05f, c0.y - pt("chin", true).y); f32 z = 0, n = 0; for (size_t h = 0; h < p.size(); h++) { const f32 k = w[h] * (1 - w[h]); z += k * (v[B.head[h]].z - s * p[h].z); n += k; }
    const Vec3 t(0, c1.y - s * c0.y, n > 0 ? z / n : 0); std::vector<Vec3> r(p.size()); for (size_t h = 0; h < p.size(); h++) r[h] = (p[h] * s + t - v[B.head[h]]) * w[h]; return r;
}

// ── film.json 的 face.from ──
static bool isFile(const std::string& n) { return n.size() > 5 && n.compare(n.size() - 5, 5, ".face") == 0; }
std::string faceFiles(const Json& def, const std::string& dir) { const Json& f = def["face"]["from"]; std::string h; auto add = [&](const std::string& n) { if (isFile(n)) h += "|" + fileHash(joinPath(dir, n)); }; if (f.isStr()) add(f.str()); for (auto& k : f.k) add(k); return h; }
FaceMix pickFace(GenCtx& c, const Json& def, f32 male, f32 age, u32 seed, const std::string& where) {
    FaceMix m; std::string err; const Json& from = def["face"]["from"]; const FaceLib* L = FaceLib::get(&err); auto lib = [&](const FaceData* f) { return std::shared_ptr<const FaceData>(std::shared_ptr<void>(), f); };
    auto one = [&](const std::string& n, const std::string& at) -> std::shared_ptr<const FaceData> {
        if (isFile(n)) { std::vector<FaceData> f; std::string e; if (!loadFaces(joinPath(c.dir, n), f, &e)) { c.error(at, e); return nullptr; } return std::make_shared<FaceData>(std::move(f[0])); }
        if (!L) { c.error(at, err); return nullptr; } if (auto f = L->find(n)) return lib(f); c.error(at, "沒有叫「" + n + "」的臉；預設臉有 " + L->names() + "；自己貼出來的寫檔名，例如 faces/阿明.face"); return nullptr; };
    if (!from.isNull()) {
        m.given = true; const std::string at = where + ".face.from"; if (from.isStr()) { if (auto f = one(from.str(), at)) m.of.push_back({f, 1}); return m; } if (!from.isObj() || from.size() == 0) { c.error(at, "寫一張臉的名字（\"woman-1\"），或幾張臉的比例（{ \"woman-1\": 0.6, \"woman-3\": 0.4 }）"); return m; }
        f32 sum = 0; for (size_t i = 0; i < from.k.size(); i++) { const std::string& n = from.k[i]; if (n == "note" || n.rfind("//", 0) == 0) continue; from.a[i].used = true; if (!from.a[i].isNum() || from.a[i].f() < 0) { c.error(at + "." + n, "比例要寫 0 以上的數字"); continue; } if (from.a[i].f() > 0) if (auto f = one(n, at)) { m.of.push_back({f, from.a[i].f()}); sum += from.a[i].f(); } }
        for (auto& x : m.of) x.second /= sum; return m;
    }
    if (!L) return m;
    // 沒有指定：同一類裡挑兩張混合（同一個 seed 永遠一樣）。小孩、老人照年紀慢慢換過去
    const f32 kid = 1 - msmooth(12, 19, age), old = msmooth(48, 68, age); Rng r(seed * 2654435761ull + 101); struct G { f32 male, lo, hi, w; }; const G g[] = {{0, 0, 13, kid * (1 - male)}, {1, 0, 13, kid * male}, {0, 13, 60, (1 - kid - old) * (1 - male)}, {1, 13, 60, (1 - kid - old) * male}, {0, 60, 200, old * (1 - male)}, {1, 60, 200, old * male}};
    for (auto& q : g) { std::vector<const FaceData*> l; for (auto& f : L->face) if ((f.male > 0.5f) == (q.male > 0.5f) && f.age >= q.lo && f.age < q.hi) l.push_back(&f); const f32 a = r.f(), b = r.f(), k = r.range(0.55f, 0.85f); if (q.w <= 0.001f || l.empty()) continue;
        if (!seed || l.size() == 1) { for (auto f : l) m.of.push_back({lib(f), q.w / (f32)l.size()}); continue; } const size_t i = mmin((size_t)(a * l.size()), l.size() - 1), j = (i + 1 + mmin((size_t)(b * (l.size() - 1)), l.size() - 2)) % l.size(); m.of.push_back({lib(l[i]), q.w * k}); m.of.push_back({lib(l[j]), q.w * (1 - k)}); }
    return m;
}
}  // namespace i2m
