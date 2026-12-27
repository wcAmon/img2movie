#include "body.h"
#include "facelib.h"
#include "growth.h"

#include <mutex>

namespace i2m {
namespace {
const Vec3 THIGH = norm(Vec3(0, -1, 0.0186f)), SHIN = norm(Vec3(0, -1, 0.0826f));      // T 字骨架的腿：直的，膝蓋以下略往後
const Vec3 FX(-1, 1, 1);                                                                 // 左右鏡射

struct BaseFile {                                                             // "I2MB"、版本、JSON 的長度、後面全部的 crc32。接著是 JSON，後面接一塊塊的陣列（格式見 tools/human/make_base.py）
    std::string raw; Json h; size_t at = 0;
    bool open(const std::string& path, std::string* err) {
        if (!readFile(path, raw)) { *err = "讀不到 " + path; return false; } u32 hd[4]; if (raw.size() < 16) { *err = path + " 不完整"; return false; } memcpy(hd, raw.data(), 16);
        if (memcmp(raw.data(), "I2MB", 4) || hd[1] != 2) { *err = path + " 的格式不對（用 tools/human/make_base.py 重做）"; return false; }
        if (16 + (size_t)hd[2] > raw.size() || crc32(raw.data() + 16, raw.size() - 16) != hd[3]) { *err = path + " 壞掉了或沒有下載完整；從版本庫重新取出這個檔（git checkout -- assets/human/base.bin）"; return false; }
        std::string e; h = Json::parse(raw.substr(16, hd[2]), &e); if (!e.empty()) { *err = path + "：" + e; return false; } at = 16 + hd[2]; return true;
    }
    template <class T> std::vector<T> arr(const char* name, int* cols = nullptr) const {      // 不管存成哪一種數字，都轉成 T
        const Json& a = h["arrays"][name]; size_t n = 1; for (auto& s : a["shape"].a) n *= (size_t)s.i(); if (cols) *cols = a["shape"].size() ? a["shape"].a.back().i() : 0; std::vector<T> r(a.isObj() ? n : 0); const std::string t = a.str("type", ""); const char* s = raw.data() + at + (size_t)a["at"].num(); const size_t w = t == "f32" || t == "u32" ? 4 : t == "i16" || t == "u16" ? 2 : 1;
        if (!a.isObj() || at + (size_t)a["at"].num() + n * w > raw.size()) return std::vector<T>(); auto get = [&](auto z) { for (size_t i = 0; i < n; i++) { memcpy(&z, s + i * sizeof(z), sizeof(z)); r[i] = (T)z; } };
        if (t == "f32") get(f32()); else if (t == "u32") get(u32()); else if (t == "i16") get(i16()); else if (t == "u16") get(u16()); else if (t == "i8") get(i8()); else get(u8()); return r;
    }
    std::vector<Vec3> vecs(const char* name) const { auto f = arr<f32>(name); std::vector<Vec3> r(f.size() / 3); for (size_t i = 0; i < r.size(); i++) r[i] = {f[i * 3], f[i * 3 + 1], f[i * 3 + 2]}; return r; }
};
}  // namespace
bool BodyBase::load(const std::string& path, BodyBase& B, std::string* err) {
    BaseFile F; if (!F.open(path, err)) return false; const Json& H = F.h;
    B.mirror = F.arr<u32>("mirror"); B.head = F.arr<u32>("head"); B.quads = F.arr<u32>("quads"); B.mean = F.vecs("mean"); B.joint = F.vecs("joint"); B.bodyJ = F.vecs("bodyJoint"); B.faceJ = F.vecs("faceJoint"); B.nv = (int)B.mean.size(); B.nh = (int)B.head.size();
    B.headOf.assign((size_t)B.nv, -1); for (size_t i = 0; i < B.head.size(); i++) B.headOf[B.head[i]] = (int)i;
    // 對稱的方向只存一半，這裡鏡射成完整的；不對稱的方向鏡射時還要變號
    auto dirs = [&](const char* name, const char* half, bool headOnly, f32 sign) {
        auto q = F.arr<f32>(name), s = F.arr<f32>((std::string(name) + ".s").c_str()); auto hf = F.arr<u32>(half); const size_t D = s.size(), H2 = hf.size(), N = headOnly ? (size_t)B.nh : (size_t)B.nv; std::vector<Vec3> r(D * N); auto slot = [&](u32 v) { return headOnly ? (size_t)B.headOf[v] : (size_t)v; };
        parallelFor(D, [&](size_t d) { for (size_t i = 0; i < H2; i++) { const f32* x = &q[(d * H2 + i) * 3]; Vec3 v = Vec3(x[0], x[1], x[2]) * s[d]; u32 a = hf[i], m = B.mirror[a]; r[d * N + slot(a)] = v; if (m != a) r[d * N + slot(m)] = v * FX * sign; } }); return r; };
    B.body = dirs("body", "half", false, 1); B.face = dirs("face", "headHalf", true, 1); B.asym = dirs("asym", "headHalf", true, -1); B.nb = (int)(B.body.size() / (size_t)B.nv); B.nf = (int)(B.face.size() / (size_t)B.nh); B.na = (int)(B.asym.size() / (size_t)B.nh);
    B.stdZ = F.arr<f32>("std"); B.womanZ = F.arr<f32>("woman"); B.manZ = F.arr<f32>("man");
    { auto j = F.arr<u32>("skinJ"); auto w = F.arr<f32>("skinW"); B.skin.resize((size_t)B.nv); for (size_t i = 0; i < B.skin.size(); i++) for (int k = 0; k < 4; k++) { B.skin[i].j[k] = (u16)j[i * 4 + (size_t)k]; B.skin[i].w[k] = w[i * 4 + (size_t)k] / 65535.0f; } }
    B.mat = F.arr<u8>("mat"); { auto m = F.arr<f32>("mask"); for (size_t i = 0; i < H["masks"].size(); i++) { B.maskId[H["masks"][i].str()] = (int)i; B.mask.emplace_back(m.begin() + (long)(i * (size_t)B.nh), m.begin() + (long)((i + 1) * (size_t)B.nh)); for (auto& x : B.mask.back()) x /= 255.0f; } }
    { auto f = F.vecs("flex"); for (size_t i = 0; i < 60 && i < f.size(); i++) B.flex[i] = f[i]; }
    { auto v = F.arr<u32>("ptV"); auto w = F.arr<f32>("ptW"); for (size_t i = 0; i < H["points"].size(); i++) { BodyBase::Point p; p.name = H["points"][i].str(); for (size_t k = 0; k < 3; k++) { p.v[k] = v[i * 3 + k]; p.w[k] = w[i * 3 + k]; } B.pointId[p.name] = (int)i; B.points.push_back(p); } }
    B.loopV = F.arr<u32>("loopV"); B.loopT = F.arr<f32>("loopT"); std::map<std::string, int> bone; for (size_t i = 0; i < H["bones"].size(); i++) bone[H["bones"][i].str()] = (int)i;
    auto pairs = [&](const Json& j) { std::vector<std::pair<int, int>> r; auto id = [&](const std::string& n) { return n == "wrist.R" ? -2 : B.pointId.at(n); }; for (auto& p : j.a) r.push_back({id(p[(size_t)0].str()), id(p[1].str())}); return r; };
    auto axis = [](const std::string& a) { return a == "-z" ? 'Z' : a.empty() ? (char)0 : a[0]; };
    for (auto& m : H["measures"].a) { BodyBase::Measure q; q.name = m.str("name", ""); std::string k = m.str("kind", ""); q.kind = k == "up" ? BodyBase::UP : k == "bones" ? BodyBase::BONES : k == "around" ? BodyBase::AROUND : BodyBase::SPAN; if (q.kind == BodyBase::UP) q.point = B.pointId.at(m.str("point", "")); for (auto& x : m[q.kind == BodyBase::AROUND ? "axis" : "bones"].a) q.bones.push_back(bone.at(x.str())); if (q.kind == BodyBase::AROUND) { q.a = (u32)m["loop"][(size_t)0].i(); q.b = (u32)m["loop"][1].i(); } if (q.kind == BodyBase::SPAN) { q.pairs = pairs(m["pairs"]); q.axis = axis(m.str("axis", "")); } B.sizes.push_back(q); }
    for (auto& m : H["face"].a) { BodyBase::Measure q; q.name = m.str("name", ""); q.kind = BodyBase::SPAN; q.pairs = pairs(m["pairs"]); q.axis = axis(m.str("axis", "")); B.faceSizes.push_back(q); }
    { auto o = F.arr<u32>("exOff"), v = F.arr<u32>("exV"); auto s = F.arr<f32>("exS"); auto d = F.vecs("exD"); for (size_t i = 0; i < H["expressions"].size(); i++) { BodyBase::Expr e; e.name = H["expressions"][i].str("name", ""); e.mirror = H["expressions"][i].str("mirror", ""); for (u32 k = o[i]; k < o[i + 1]; k++) { e.v.push_back(v[k]); e.d.push_back(d[k] * s[i]); } B.expr.push_back(std::move(e)); } }
    { auto l = F.arr<u32>("lineV"); const Json& L = H["lines"]; for (size_t i = 0; i < L.size(); i++) B.lines[L.k[i]] = std::vector<u32>(l.begin() + L.a[i][(size_t)0].i(), l.begin() + L.a[i][1].i()); }
    { auto h = F.arr<f32>("handle"), s = F.arr<f32>("handle.s"); const size_t N = (size_t)B.nh; for (size_t i = 0; i < H["handles"].size(); i++) { BodyBase::Handle q; q.name = H["handles"][i].str("name", ""); q.center = H["handles"][i].vec3("center", Vec3()); q.move.resize(N); q.scale.resize(N); const size_t r = i * 4; for (size_t v = 0; v < N; v++) { q.move[v] = h[r * N + v] * s[r]; q.scale[v] = {h[(r + 1) * N + v] * s[r + 1], h[(r + 2) * N + v] * s[r + 2], h[(r + 3) * N + v] * s[r + 3]}; } B.handles.push_back(std::move(q)); } }
    for (const char* n : {"height", "head", "chestOut", "waist", "ribs", "hips", "chest", "thigh", "upperArm", "neck", "calf"}) if (B.find(B.sizes, n) < 0) { *err = std::string("assets/human/base.bin 少了尺寸 ") + n + "（用 tools/human/make_base.py 重做）"; return false; }
    if (B.nv == 0 || B.nh == 0 || B.nb == 0 || B.nf == 0 || B.joint.size() != 60 || B.stdZ.size() != (size_t)(B.nb + B.nf) || B.quads.size() % 4) { *err = "assets/human/base.bin 的內容不完整"; return false; }
    B.ring.resize((size_t)B.nv); for (size_t i = 0; i < B.quads.size(); i++) { u32 a = B.quads[i], b = B.quads[(i & 3) == 3 ? i - 3 : i + 1]; for (int s = 0; s < 2; s++) { auto& r = B.ring[s ? b : a]; u32 o = s ? a : b; if (std::find(r.begin(), r.end(), o) == r.end()) r.push_back(o); } }
    return true;
}
namespace {

// ── 量尺寸。at(v)：第 v 個頂點的位置；J：60 個關節 ──
f64 hullLen(std::vector<Vec2>& q) {                                           // 二維凸包的周長：皮尺拉緊的樣子
    std::sort(q.begin(), q.end(), [](Vec2 a, Vec2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); }); std::vector<Vec2> h(q.size() * 2); size_t n = 0;
    auto add = [&](Vec2 p, size_t lo) { while (n >= lo + 2 && cross(h[n - 1] - h[n - 2], p - h[n - 2]) <= 0) n--; h[n++] = p; };
    for (auto& p : q) add(p, 0); size_t lo = n - 1; for (size_t i = q.size() - 1; i-- > 0;) add(q[i], lo); f64 L = 0; for (size_t i = 1; i < n; i++) L += len(h[i] - h[i - 1]); return L;
}
template <class F> Vec3 pointAt(const BodyBase& B, int id, const F& at, const Vec3* J) { if (id < 0) return J[HB_HANDR]; const auto& p = B.points[(size_t)id]; return at(p.v[0]) * p.w[0] + at(p.v[1]) * p.w[1] + at(p.v[2]) * p.w[2]; }
template <class F> f64 legLift(const BodyBase& B, const F& at, const Vec3* J) {      // 腿站直以後，任何高度＝原本的 y ＋ 這個數
    static thread_local int sole = -1; if (sole < 0) sole = B.pointId.at("sole");
    return (f64)dist(J[HB_LEGR], J[HB_SHINR]) * -THIGH.y + (f64)dist(J[HB_SHINR], J[HB_FOOTR]) * -SHIN.y + J[HB_FOOTR].y - pointAt(B, sole, at, J).y - J[HB_LEGR].y;
}
template <class F> f64 measure(const BodyBase& B, const BodyBase::Measure& m, const F& at, const Vec3* J) {
    if (m.kind == BodyBase::UP) return pointAt(B, m.point, at, J).y + legLift(B, at, J);
    if (m.kind == BodyBase::BONES) { f64 s = 0; for (size_t i = 1; i < m.bones.size(); i++) s += dist(J[m.bones[i]], J[m.bones[i - 1]]); return s; }
    if (m.kind == BodyBase::AROUND) { Vec3 x = m.bones.size() == 2 ? norm(J[m.bones[1]] - J[m.bones[0]]) : Vec3(0, 1, 0), u = norm(cross(x, Vec3(0, 0, 1))), w = cross(x, u); static thread_local std::vector<Vec2> q; q.clear(); for (u32 i = m.a; i < m.b; i++) { Vec3 p = lerp(at(B.loopV[i * 2]), at(B.loopV[i * 2 + 1]), B.loopT[i]); q.push_back({dot(p, u), dot(p, w)}); } return hullLen(q); }
    f64 s = 0; for (auto& p : m.pairs) { Vec3 d = pointAt(B, p.first, at, J) - pointAt(B, p.second, at, J); s += m.axis == 'x' ? fabsf(d.x) : m.axis == 'y' ? d.y : m.axis == 'z' ? d.z : m.axis == 'Z' ? -d.z : len(d); } return s / (f64)m.pairs.size();
}

// 小孩：形狀還是在大人身上調，量的時候換算成長得沒那麼大的樣子（g 是 null 就是大人）
template <class F> f64 measure(const BodyBase& B, const BodyBase::Measure& m, const F& at, const Vec3* J, const Grow* g) {
    if (!g) return measure(B, m, at, J); Vec3 O[60]; g->joints(J, O); return measure(B, m, [&](u32 v) { return g->pt(B, v, at(v), J, O); }, O);
}

struct Shape { std::vector<Vec3> v; Vec3 j[60]; std::vector<Vec3> extra; };      // extra：頭部每個頂點另外加的位移（預設臉）
void shapeOf(const BodyBase& B, const std::vector<f64>& z, Shape& S) {
    S.v = B.mean; for (int i = 0; i < 60; i++) { S.j[i] = B.joint[(size_t)i]; for (int d = 0; d < B.nb + B.nf; d++) S.j[i] += (d < B.nb ? B.bodyJ[(size_t)(d * 60 + i)] : B.faceJ[(size_t)((d - B.nb) * 60 + i)]) * (f32)z[(size_t)d]; }
    const size_t G = 1024; parallelFor(((size_t)B.nv + G - 1) / G, [&](size_t g) { size_t a = g * G, e = mmin(a + G, (size_t)B.nv); for (int d = 0; d < B.nb; d++) { const Vec3* D = &B.body[(size_t)d * (size_t)B.nv]; f32 k = (f32)z[(size_t)d]; for (size_t i = a; i < e; i++) S.v[i] += D[i] * k; } });
    parallelFor(((size_t)B.nh + G - 1) / G, [&](size_t g) { size_t a = g * G, e = mmin(a + G, (size_t)B.nh); for (int d = 0; d < B.nf; d++) { const Vec3* D = &B.face[(size_t)d * (size_t)B.nh]; f32 k = (f32)z[(size_t)(B.nb + d)]; for (size_t i = a; i < e; i++) S.v[B.head[i]] += D[i] * k; } if (!S.extra.empty()) for (size_t i = a; i < e; i++) S.v[B.head[i]] += S.extra[i]; });
}
bool solveSym(std::vector<f64>& A, std::vector<f64>& b, int n) {              // 小型的對稱正定方程組（部分選主元的消去法就夠了）
    for (int c = 0; c < n; c++) { int p = c; for (int r = c + 1; r < n; r++) if (fabs(A[(size_t)(r * n + c)]) > fabs(A[(size_t)(p * n + c)])) p = r; if (fabs(A[(size_t)(p * n + c)]) < 1e-18) return false; if (p != c) { for (int k = 0; k < n; k++) std::swap(A[(size_t)(p * n + k)], A[(size_t)(c * n + k)]); std::swap(b[(size_t)p], b[(size_t)c]); }
        for (int r = c + 1; r < n; r++) { f64 f = A[(size_t)(r * n + c)] / A[(size_t)(c * n + c)]; if (f == 0) continue; for (int k = c; k < n; k++) A[(size_t)(r * n + k)] -= f * A[(size_t)(c * n + k)]; b[(size_t)r] -= f * b[(size_t)c]; } }
    for (int r = n - 1; r >= 0; r--) { for (int k = r + 1; k < n; k++) b[(size_t)r] -= A[(size_t)(r * n + k)] * b[(size_t)k]; b[(size_t)r] /= A[(size_t)(r * n + r)]; } return true;
}
struct Aim { const BodyBase::Measure* first; f64 second, hold; };              // 一個目標：尺寸、多少公尺、hold＝0 一定要做到，其他＝盡量維持（偏離一個自然的標準差要付 hold² 的代價）
typedef std::vector<Aim> Want;
// 離 z 最近、又符合 want 的形狀（只動 [d0, d0+nd) 這些方向）。圍度不是線性的，所以走幾步 Gauss–Newton；限制比未知數少，用對偶的小方程組解
void solveSizes(const BodyBase& B, const Want& want, int d0, int nd, std::vector<f64>& z, Shape& S, int steps, f64 W, const Grow* g = nullptr) {
    const int n = (int)want.size(); if (!n) { shapeOf(B, z, S); return; } const std::vector<f64> z0 = z; const f64 h = 0.3; std::vector<f64> M((size_t)(n * nd)), f((size_t)n);
    for (int it = 0; it < steps; it++) {
        shapeOf(B, z, S); auto at0 = [&](u32 v) { return S.v[v]; }; for (int i = 0; i < n; i++) f[(size_t)i] = measure(B, *want[(size_t)i].first, at0, S.j, g);
        parallelFor((size_t)nd, [&](size_t q) { int d = d0 + (int)q; Vec3 J[60]; const bool bd = d < B.nb; for (int i = 0; i < 60; i++) J[i] = S.j[i] + (bd ? B.bodyJ[(size_t)(d * 60 + i)] : B.faceJ[(size_t)((d - B.nb) * 60 + i)]) * (f32)h; const Vec3* D = bd ? &B.body[(size_t)d * (size_t)B.nv] : &B.face[(size_t)(d - B.nb) * (size_t)B.nh]; auto at = [&](u32 v) { if (bd) return S.v[v] + D[v] * (f32)h; int k = B.headOf[v]; return k < 0 ? S.v[v] : S.v[v] + D[k] * (f32)h; }; for (int i = 0; i < n; i++) M[(size_t)i * (size_t)nd + q] = (measure(B, *want[(size_t)i].first, at, J, g) - f[(size_t)i]) / h; });
        std::vector<f64> A((size_t)(n * n)), r((size_t)n); for (int i = 0; i < n; i++) { f64 s = want[(size_t)i].second - f[(size_t)i], var = 0; for (int d = 0; d < nd; d++) { f64 m = M[(size_t)(i * nd + d)]; s += m * (z[(size_t)(d0 + d)] - z0[(size_t)(d0 + d)]); var += m * m; } r[(size_t)i] = s; const f64 hd = want[(size_t)i].hold; for (int k = 0; k < n; k++) { f64 a = i == k ? (hd > 0 ? var / (hd * hd) : 1 / W) : 0; for (int d = 0; d < nd; d++) a += M[(size_t)(i * nd + d)] * M[(size_t)(k * nd + d)]; A[(size_t)(i * n + k)] = a; } }
        if (!solveSym(A, r, n)) break; for (int d = 0; d < nd; d++) { f64 s = 0; for (int i = 0; i < n; i++) s += M[(size_t)(i * nd + d)] * r[(size_t)i]; z[(size_t)(d0 + d)] = z0[(size_t)(d0 + d)] + s; }
    }
    shapeOf(B, z, S);
}
f32 twistAngle(Quat q, Vec3 ax) { if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w}; return 2 * atan2f(q.x * ax.x + q.y * ax.y + q.z * ax.z, q.w); }
struct Limb { int base, driver, end; bool own; };                             // 上臂、大腿：靠近軀幹的皮膚少轉一點（own）；前臂、小腿：越靠近手腕、腳踝轉得越多
const Limb LIMB[8] = {{HB_ARML, HB_ARML, HB_FOREARML, true}, {HB_FOREARML, HB_HANDL, HB_HANDL, false}, {HB_ARMR, HB_ARMR, HB_FOREARMR, true}, {HB_FOREARMR, HB_HANDR, HB_HANDR, false}, {HB_LEGL, HB_LEGL, HB_SHINL, true}, {HB_SHINL, HB_FOOTL, HB_FOOTL, false}, {HB_LEGR, HB_LEGR, HB_SHINR, true}, {HB_SHINR, HB_FOOTR, HB_FOOTR, false}};
const i8 SOMA_PARENT[30] = {-1, 0, 1, 2, 3, 4, 5, 6, 6, 6, 3, 10, 11, 12, 13, 13, 3, 16, 17, 18, 19, 19, 0, 22, 23, 24, 0, 26, 27, 28};
int parentOf(int j) { return j < 30 ? SOMA_PARENT[j] : j < HB_TWIST ? ((j - 30) % 3 ? j - 1 : j < HB_FINGERR ? HB_HANDL : HB_HANDR) : LIMB[(j - HB_TWIST) / 3].base; }
}  // namespace
int boneParent(int j) { return parentOf(j); }

const BodyBase* BodyBase::get(std::string* err) {
    static std::once_flag once; static BodyBase B; static std::string e; static bool ok = false; std::call_once(once, [] { ok = load(joinPath(I2M_ROOT, "assets/human/base.bin"), B, &e); }); if (!ok && err) *err = e; return ok ? &B : nullptr;
}
f32 BodyShape::size(const BodyBase::Measure& m) const { return (f32)measure(*b, m, [&](u32 v) { return raw[v]; }, rawJ.data()); }
Vec3 BodyShape::point(const std::string& n) const { auto it = b->pointId.find(n); return it == b->pointId.end() ? Vec3() : pointAt(*b, it->second, [&](u32 v) { return p[v]; }, jb); }
std::vector<Vec3> BodyShape::line(const std::string& n) const { std::vector<Vec3> r; auto it = b->lines.find(n); if (it != b->lines.end()) for (u32 v : it->second) r.push_back(p[v]); return r; }

void BodyShape::finish(f32 neck) {
    const BodyBase& B = *b; k = HUMAN_HEIGHT / height; auto at = [&](u32 v) { return raw[v]; }; const f32 up = (f32)legLift(B, at, rawJ.data()); if (neck > 0) k = neck / (rawJ[HB_NECK1].y + up); sc = neck > 0 ? 1 / k : height / HUMAN_HEIGHT; Quat a2b[HB_COUNT];      // a2b：檔案姿勢 → 綁定姿勢的旋轉
    for (int i = 0; i < 60; i++) jb[i] = rawJ[(size_t)i] + Vec3(0, up, 0);
    for (int s = 0; s < 2; s++) {                                             // 腿：接成直的，腳只轉水平方向（腳掌要平貼地面）
        const int g = s ? HB_LEGR : HB_LEGL; const Vec3 *J = &rawJ[(size_t)g]; Vec3 t = J[3] - J[2]; a2b[g] = qbetween(J[1] - J[0], THIGH); a2b[g + 1] = qbetween(J[2] - J[1], SHIN); a2b[g + 2] = a2b[g + 3] = qbetween(Vec3(t.x, 0, t.z), Vec3(0, 0, -1));
        jb[g + 1] = jb[g] + THIGH * dist(J[0], J[1]); jb[g + 2] = jb[g + 1] + SHIN * dist(J[1], J[2]); jb[g + 3] = jb[g + 2] + rot(a2b[g + 2], t);
    }
    for (int l = 0; l < 8; l++) {                                             // 腳轉正的那幾度，要分給小腿的副骨，腳踝上面才不會擰出一圈
        const Limb& L = LIMB[l]; ax0[l] = norm(rawJ[(size_t)L.end] - rawJ[(size_t)L.base]); an0[l] = twistAngle(conj(a2b[parentOf(L.driver)]) * a2b[L.driver], ax0[l]); for (int i = 0; i < 3; i++) { int h = HB_TWIST + l * 3 + i; f32 f = 0.25f * (i + 1); a2b[h] = a2b[L.base] * qaxis(ax0[l], an0[l] * (L.own ? f - 1 : f)); jb[h] = jb[L.base]; }
    }
    p.resize(raw.size()); parallelFor(raw.size(), [&](size_t i) { Vec3 q; for (int n = 0; n < 4; n++) { int j = B.skin[i].j[n], r = j < 60 ? j : parentOf(j); q += (jb[j] + rot(a2b[j], raw[i] - rawJ[(size_t)r])) * B.skin[i].w[n]; } p[i] = q * k + Vec3(0, HUMAN_SOLE, 0); }, 1024);
    for (auto& q : jb) q = q * k + Vec3(0, HUMAN_SOLE, 0);
    for (int i = 0; i < HB_COUNT; i++) { c[i] = Quat(); jt[i] = jb[i]; }
    for (int s = 0; s < 2; s++) {                                             // 手臂：轉到 ±X；整隻手一起轉，手指的相對位置不變
        const int A = s ? HB_ARMR : HB_ARML, F = A + 1, H = A + 2, f = s ? HB_FINGERR : HB_FINGERL; const Vec3 X(s ? 1.0f : -1.0f, 0, 0); c[A] = qbetween(jb[F] - jb[A], X); c[F] = qbetween(jb[H] - jb[F], X); c[H] = qbetween(jb[f + 7] - jb[H], X);
        jt[F] = jt[A] + X * dist(jb[A], jb[F]); jt[H] = jt[F] + X * dist(jb[F], jb[H]); for (int i = 0; i < 17; i++) { int j = i < 15 ? f + i : H + 1 + (i - 15); c[j] = c[H]; jt[j] = jt[H] + rot(c[H], jb[j] - jb[H]); }
    }
    for (int i = HB_TWIST; i < HB_COUNT; i++) { int g = parentOf(i); c[i] = c[g]; jt[i] = jt[g]; }
    for (int i = 0; i < 30; i++) f2t[i] = c[i] * a2b[i];
    local.assign((size_t)B.nh, 1); parallelFor((size_t)B.nh, [&](size_t h) { u32 v = B.head[h]; f32 x = 0, y = 0; for (u32 o : B.ring[v]) { x += dist(B.mean[o], B.mean[v]); y += dist(raw[o], raw[v]); } local[h] = mclamp(y / mmax(x, 1e-9f), 0.4f, 2.5f) * k; }, 1024);
    for (int it = 0; it < 6; it++) { auto q = local; for (size_t h = 0; h < local.size(); h++) { f32 s = 0; int n = 0; for (u32 o : B.ring[B.head[h]]) if (B.headOf[o] >= 0) { s += q[(size_t)B.headOf[o]]; n++; } if (n) local[h] = 0.5f * q[h] + 0.5f * s / n; } }
}
std::vector<Vec3> BodyShape::tpose() const {                                  // 照骨架的靜止姿勢蒙皮（副骨也算，才會和動作裡擺成 T 字的樣子完全一樣）
    Pose P; for (auto& q : jt) P.w.push_back(Xf(q)); twist(P); std::vector<Mat34> M; bones(P, M); std::vector<Vec3> r(p.size());
    parallelFor(p.size(), [&](size_t i) { Vec3 q; for (int n = 0; n < 4; n++) q += M[b->skin[i].j[n]].pt(p[i]) * b->skin[i].w[n]; r[i] = q; }, 1024); return r;
}
void BodyShape::skeleton(Skeleton& K) const {
    static const char* NM[30] = {"Hips", "Spine1", "Spine2", "Chest", "Neck1", "Neck2", "Head", "Jaw", "LeftEye", "RightEye", "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand", "LeftHandThumbEnd", "LeftHandMiddleEnd", "RightShoulder", "RightArm", "RightForeArm", "RightHand", "RightHandThumbEnd", "RightHandMiddleEnd", "LeftLeg", "LeftShin", "LeftFoot", "LeftToeBase", "RightLeg", "RightShin", "RightFoot", "RightToeBase"};
    static const char* FN[5] = {"Thumb", "Index", "Middle", "Ring", "Pinky"}; K.b.clear();
    for (int i = 0; i < HB_COUNT; i++) { int g = parentOf(i); std::string n = i < 30 ? NM[i] : i < HB_TWIST ? strf("%sHand%s%d", i < HB_FINGERR ? "Left" : "Right", FN[(i - 30) % 15 / 3], (i - 30) % 3 + 1) : strf("%sTwist%d", NM[g], (i - HB_TWIST) % 3 + 1); K.add(n, g, jt[i]); }
}
// 這一節沿著骨頭多轉了幾度（從底模檔的姿勢量，再扣掉綁定姿勢已經有的）；axis：骨頭的方向（T 字座標）
f32 BodyShape::limbTwist(const Pose& P, int l, Vec3* axis) const {
    const Limb& L = LIMB[l]; const int g = parentOf(L.driver); *axis = rot(f2t[L.base], ax0[l]); return twistAngle(conj(P.w[(size_t)g].q * f2t[g]) * (P.w[(size_t)L.driver].q * f2t[L.driver]), ax0[l]) - an0[l];
}
void BodyShape::twist(Pose& P) const {
    for (int l = 0; l < 8; l++) { const Limb& L = LIMB[l]; Vec3 at; const f32 an = limbTwist(P, l, &at); for (int i = 0; i < 3; i++) { f32 f = 0.25f * (i + 1); const Xf& w = P.w[(size_t)L.base]; P.w[(size_t)(HB_TWIST + l * 3 + i)] = Xf(w.p, norm(w.q * qaxis(at, an * (L.own ? f - 1 : f))), w.s); } }
}
void BodyShape::bones(const Pose& P, std::vector<Mat34>& M) const {
    M.resize(HB_COUNT); for (int i = 0; i < HB_COUNT; i++) { const Xf& w = P.w[(size_t)i]; Quat q = w.q; for (int l = 0; l < 8; l++) if (LIMB[l].own && LIMB[l].base == i) { Vec3 at; f32 an = limbTwist(P, l, &at); q = norm(q * qaxis(at, -an)); }      // 上臂、大腿的主骨管的是靠近軀幹的皮膚：只跟著擺動，不跟著擰
        q = q * c[i]; M[(size_t)i] = mtrs(w.p - rot(q, jb[i]) * w.s, q, Vec3(w.s)); }
}

void BodyShape::standard() { b = BodyBase::get(); if (!b) return; male = 0; height = HUMAN_HEIGHT; z = b->stdZ; std::vector<f64> q(z.begin(), z.end()); Shape S; shapeOf(*b, q, S); raw = std::move(S.v); rawJ.assign(S.j, S.j + 60); finish(); }

// 臉改得很短、很扁的時候，口腔的內壁會從嘴唇下面穿出來：離外皮不到 2 公釐的往嘴裡收（唇線上不動，越往裡要求越厚）
static void keepMouthIn(const BodyBase& B, std::vector<Vec3>& P) {
    std::vector<u32> tri; auto is = [&](u32 v, int m) { return B.mat[v] == m; }; std::vector<f32> D(P.size(), 0); std::vector<std::pair<u32, u32>> E; std::vector<u32> in;      // D：離唇線多遠（沿著內壁）
    for (size_t f = 0; f + 3 < B.quads.size(); f += 4) { const u32* q = &B.quads[f]; if (B.headOf[q[0]] < 0) continue; bool sk = true; for (int k = 0; k < 4; k++) { sk &= is(q[k], BodyBase::SKIN); if (is(q[k], BodyBase::SOCK)) D[q[k]] = 1; } if (sk) for (int k : {0, 1, 2, 0, 2, 3}) tri.push_back(q[k]); for (int k = 0; k < 4; k++) if (is(q[k], BodyBase::SOCK) || is(q[(k + 1) & 3], BodyBase::SOCK)) E.push_back({q[k], q[(k + 1) & 3]}); }
    for (bool go = true; go;) { go = false; for (auto& e : E) { const f32 l = dist(P[e.first], P[e.second]); if (D[e.first] > D[e.second] + l) D[e.first] = D[e.second] + l, go = true; if (D[e.second] > D[e.first] + l) D[e.second] = D[e.first] + l, go = true; } }
    Bvh V; V.build(P, tri); const Vec3 c = pointAt(B, B.pointId.at("lip.middle"), [&](u32 v) { return P[v]; }, nullptr) + Vec3(0, 0, 0.030f); std::vector<f32> mv(P.size(), 0); std::vector<Vec3> o(P.size()); bool any = false;
    for (u32 v : B.head) if (is(v, BodyBase::SOCK)) {
        const Vec3 d = o[v] = norm(P[v] - c); const Hit h = V.ray(P[v], d, 0.06f); const bool inside = h.ok() && dot(V.triN(h.tri), d) > 0; f32 deep = h.t; if (!inside) { const Hit g = V.ray(P[v], -d, 0.02f); if (!g.ok() || dot(V.triN(g.tri), d) <= 0) continue; deep = -g.t; }      // 往回打不到皮膚的，是從嘴巴的縫看出去的
        const f32 want = mmin(0.0020f, 0.5f * D[v]); if (deep < want) mv[v] = want - deep, any = true; }
    if (!any) return; for (int k = 0; k < 12; k++) for (auto& e : E) { const f32 l = 0.7f * dist(P[e.first], P[e.second]); if (is(e.first, BodyBase::SOCK)) mv[e.first] = mmax(mv[e.first], mv[e.second] - l); if (is(e.second, BodyBase::SOCK)) mv[e.second] = mmax(mv[e.second], mv[e.first] - l); }      // 旁邊的一起退，不留尖角
    for (u32 v : B.head) if (mv[v] > 0) P[v] += o[v] * -mmin(mv[v], D[v]);
}

std::vector<f32> eyeProfile(const BodyBase& B, const std::vector<Vec3>& p, bool right, Vec3 c) {
    const int K = 61; std::vector<f32> r((size_t)K, 0); for (u32 v : B.head) if (B.mat[v] == BodyBase::CORNEA && (B.mean[v].x > 0) == right) { const Vec3 q = p[v] - c; const f32 l = len(q); auto& z = r[(size_t)mclamp((int)(acosf(mclamp(-q.z / l, -1.0f, 1.0f)) / PI * (K - 1) + 0.5f), 0, K - 1)]; z = mmax(z, l); }
    for (int k = 0, last = -1; k < K; k++) if (r[(size_t)k] > 0) { for (int z = last + 1; z < k; z++) r[(size_t)z] = last < 0 ? r[(size_t)k] : mlerp(r[(size_t)last], r[(size_t)k], (f32)(z - last) / (k - last)); last = k; } for (int k = 1; k < K; k++) if (r[(size_t)k] <= 0) r[(size_t)k] = r[(size_t)k - 1]; return r;
}
// 眼睛的關節在眼球的哪裡：跟著眼球的頂點走
static Vec3 eyeJoint(const BodyBase& B, const std::vector<Vec3>& p, bool right, f32 k) { Vec3 a, b; int n = 0; for (u32 v : B.head) if (B.mat[v] == BodyBase::CORNEA && (B.mean[v].x > 0) == right) a += p[v], b += B.mean[v], n++; return n ? a / (f32)n + (B.joint[(size_t)(right ? HB_EYER : HB_EYEL)] - b / (f32)n) * k : B.joint[(size_t)(right ? HB_EYER : HB_EYEL)]; }
// 眼睛附近的皮膚離眼球表面多遠（眼球半徑的幾倍，照頭部頂點的次序；遠的地方是 9）
static std::vector<f32> lidRoom(const BodyBase& B, const std::vector<Vec3>& p, bool right, Vec3 c, const std::vector<f32>& ball) {
    std::vector<f32> g((size_t)B.nh, 9.0f); const f32 r = ball[ball.size() / 2]; for (size_t h = 0; h < g.size(); h++) { const u32 v = B.head[h]; if (B.mat[v] != BodyBase::SKIN || (B.mean[v].x > 0) != right) continue; const Vec3 q = p[v] - c; const f32 l = len(q); if (l < 1.6f * r && q.z < 0.4f * r) g[h] = (l - eyeRadius(ball, acosf(mclamp(-q.z / l, -1.0f, 1.0f)))) / r; } return g;
}
bool BodyShape::build(GenCtx& ctx, const Json& def, const std::string& where) {
    std::string err; b = BodyBase::get(&err); if (!b) { ctx.error(where, err); return false; } const BodyBase& B = *b; const Json &bd = def["body"], &fc = def["face"], &ed = def["edit"]; const size_t e0 = ctx.errors.size();
    auto names = [](const std::vector<BodyBase::Measure>& m) { std::string s; for (auto& x : m) if (x.name != "height") s += (s.empty() ? "" : "、") + x.name; return s; };
    male = bd.str("sex", "female") == "male" ? 1.0f : msat(bd.f("male", 0)); if (bd["sex"].isStr() && bd.str("sex", "") != "male" && bd.str("sex", "") != "female") ctx.error(where + ".body.sex", "只能是 male 或 female；要介於中間就寫 male: 0–1");
    // 同一個 seed 永遠是同一個人；沒寫就用 id。指定了預設臉、又沒寫性別或年紀的，照那張臉
    seed = def["seed"].isNum() ? (u32)def["seed"].i() : def["id"].isStr() ? hashStr(def.str("id", "")) : 0; const f32 vr = ctx.num(def, "vary", 1, 0, 3, where); vary = seed ? vr : 0; if (def["seed"].isNum() && !(def["seed"].n >= 0 && def["seed"].n < 4294967296.0 && def["seed"].n == floor(def["seed"].n))) ctx.note(where + ".seed", "要是 0 到 4294967295 之間的整數，否則不同的數字可能做出同一個人");
    mix = std::make_shared<FaceMix>(pickFace(ctx, def, male, bd["age"].isNum() ? bd["age"].f() : 30, seed, where)); if (mix->given && mix->on() && !bd.has("sex") && !bd.has("male")) male = mix->male();
    age = mix->given && !bd.has("age") ? mix->age() : 0; if (bd.has("age")) { age = bd["age"].f(); if (!bd["age"].isNum() || age < 3 || age > 110) { ctx.error(where + ".body.age", "幾歲：3 到 110 之間的數字（更小的嬰兒做不出來）；沒寫就是成人"); age = age > 0 && age < 3 ? 3 : 0; } } young = age > 0 && age < 18; old = msmooth(55, 80, age); boy = male > 0.5f; manly = male;
    // 小孩：底子是男女各半的大人，到了青春期才慢慢變成這個性別的大人；再套上生長資料的倍率（growth.h）
    const f32 sex = male; std::vector<f64> kid; Grow grow; const Grow* G = nullptr; f32 tall = mlerp(1.65f, 1.78f, male), nape = 0; if (young) { const f32 teen = msmooth(10, 18, age); male = mlerp(0.5f, sex, teen); manly = sex * teen; tall = mlerp(1.65f, 1.78f, male); }
    if (young) { Shape T; kid.resize((size_t)(B.nb + B.nf)); for (size_t i = 0; i < kid.size(); i++) kid[i] = mlerp(B.womanZ[i], B.manZ[i], male); const auto* up = &B.sizes[(size_t)B.find(B.sizes, "height")]; const auto* flat = &B.sizes[(size_t)B.find(B.sizes, "chestOut")]; auto at = [&](u32 v) { return T.v[v]; }; shapeOf(B, kid, T); const f64 out = measure(B, *flat, at, T.j);
        const f64 k = tall / measure(B, *up, at, T.j); Want W{{up, tall, 0}, {flat, mlerp(-0.014f, (f32)out, msmooth(12, 18, age)), 0}}; for (const char* n : {"legs", "arms", "shoulders", "waist", "ribs", "hips", "chest", "neck", "thigh", "upperArm", "head"}) { const auto* m = &B.sizes[(size_t)B.find(B.sizes, n)]; W.push_back({m, k * measure(B, *m, at, T.j), 0}); } solveSizes(B, W, 0, B.nb, kid, T, 4, 3e6); nape = (T.j[HB_NECK1].y + (f32)legLift(B, at, T.j)) * HUMAN_HEIGHT / tall; grow.set(B, T.j, age, sex); const f32 want = tall * grow.tall; f64 h[2]; for (int i = 0; i < 2; i++) { grow.neck((f32)i); h[i] = measure(B, *up, at, T.j, &grow); } grow.neck(mclamp((f32)((want - h[0]) / mmax(1e-6, h[1] - h[0])), 0.3f, 1.2f)); tall = want; G = &grow; }      // 脖子多長＝身高扣掉其他的
    if (old > 0) tall *= 1 - 0.025f * old; const f32 low = young ? 0.55f * tall : 1.2f; height = def.f("height", tall); if (height < low || height > 2.4f) { ctx.error(where + ".height", strf("身高 %.2f 超出範圍；單位是公尺，%.2g–2.4", height, low)); height = mclamp(height, low, 2.4f); } if (G) grow.scale(height / tall);
    if (young && def.has("height") && fabsf(height / tall - 1) > 0.18f) ctx.note(where + ".height", strf("%g 歲的人一般大約 %.0f 公分；差很多的話，先看看是不是年紀寫錯", age, tall * 100));
    // 底子：女、男的混合，再加上這個人自己的一點變化。身材沒寫就只差一點，胖瘦由 weight 和尺寸決定；臉的變化（own）等身體解完再加
    std::vector<f64> z0((size_t)(B.nb + B.nf)); std::vector<f32> own((size_t)B.nf); Rng r(seed * 7919ull + 17); for (size_t i = 0; i < z0.size(); i++) { f32 g = mclamp(r.gauss(), -2.0f, 2.0f); const f32 e = seed && i < (size_t)B.nb ? vary * g * 0.36f : 0; z0[i] = G ? kid[i] + e : mlerp(B.womanZ[i], B.manZ[i], male) + e; if (i >= (size_t)B.nb) own[i - (size_t)B.nb] = seed ? vary * g : 0; }
    if (!mix->on()) for (size_t i = 0; i < own.size(); i++) z0[(size_t)B.nb + i] = (f32)z0[(size_t)B.nb + i] + own[i];
    Shape S; std::vector<f64> q = z0; Want body, face, soft; auto id = [&](const char* n) { return &B.sizes[(size_t)B.find(B.sizes, n)]; }; auto aim = [](Want& W, const BodyBase::Measure* m, f64 v, f64 hold = 0) { for (auto& y : W) if (y.first == m) { y.second = v; y.hold = hold; return; } W.push_back({m, v, hold}); };
    const f64 WB = 3e6, WF = 3e7; aim(body, id("height"), height); if (seed) { Shape T0; std::vector<f64> m = z0; if (G) m = kid; else for (size_t i = 0; i < m.size(); i++) m[i] = mlerp(B.womanZ[i], B.manZ[i], male); shapeOf(B, m, T0); auto at = [&](u32 v) { return T0.v[v]; }; for (const char* n : {"chestOut", "head"}) aim(body, id(n), measure(B, *id(n), at, T0.j, G)); }      // 每個人自己的變化不動這兩項：前者會和性別混淆，後者讓頭忽大忽小
    solveSizes(B, body, 0, B.nb, q, S, 3, WB, G); auto now = [&](const BodyBase::Measure& m) { return measure(B, m, [&](u32 v) { return S.v[v]; }, S.j, G); };
    auto odd = [&](const std::string& at, f64 want, f64 usual, bool round) { const bool fine = usual < 0.03; if (usual > 0.004 && (want < (fine ? 0.5 : round ? 0.65 : 0.75) * usual || want > (fine ? 1.9 : round ? 1.75 : 1.35) * usual)) ctx.note(where + at, strf("%.1f 公分和一般人差很多（這個人本來大約 %.1f）。單位是公分；故意的就不用理", want * 100, usual * 100)); };
    std::map<std::string, f64> w; const f32 wt0 = bd.f("weight", 0), wt = mclamp(wt0, -1.5f, 2.0f); if (wt != wt0) ctx.note(where + ".body.weight", strf("%g 超出範圍（−1.5 到 2），當成 %g；要更胖更瘦就直接寫圍度的公分", wt0, wt));      // 胖瘦：幾個圍度一起變（公分）；瘦的那一邊變得少
    if (wt != 0) for (auto& x : std::initializer_list<std::pair<const char*, f32>>{{"waist", 20}, {"ribs", 13}, {"hips", 14}, {"chest", 14}, {"thigh", 8}, {"upperArm", 5}, {"neck", 3}, {"calf", 3}}) w[x.first] = now(*id(x.first)) + x.second * 0.01 * (wt > 0 ? wt : 0.45f * wt) * (G ? (f64)(height / mlerp(1.65f, 1.78f, male)) : 1.0);
    if (old > 0) for (auto& x : std::initializer_list<std::pair<const char*, f32>>{{"upperArm", -0.05f}, {"foreArm", -0.03f}, {"thigh", -0.06f}, {"calf", -0.06f}, {"hips", -0.02f}, {"waist", 0.04f}, {"shoulders", -0.02f}}) { const f64 v = w.count(x.first) ? w[x.first] : now(*id(x.first)); w[x.first] = v * (1 + x.second * old); }      // 老人：手腳的肌肉變少、腰粗一點、肩膀窄一點
    if (bd.has("bust") && !young) w["chestOut"] = mlerp(-0.021f, 0.022f, bd.f("bust", 1));                                          // 舊寫法：0 平、1 一般
    if (bd.isObj()) for (size_t i = 0; i < bd.k.size(); i++) {
        const std::string& n = bd.k[i]; if (n == "sex" || n == "male" || n == "weight" || n == "bust" || n == "age" || n == "note" || n.rfind("//", 0) == 0) continue; int m = n == "height" ? -1 : B.find(B.sizes, n);
        if (m < 0) { ctx.error(where + ".body." + n, n == "height" ? "身高寫在外面：\"height\": 1.65（公尺）" : "不認得這個尺寸；可以用（公分）：" + names(B.sizes) + "；另外還有 sex、male、age（歲）、weight"); continue; } if (!bd[n].isNum()) { ctx.error(where + ".body." + n, "要寫數字（公分）"); continue; } if (young && n == "chestOut") { ctx.note(where + ".body." + n, "未滿 18 歲不看這一項"); continue; } w[n] = bd[n].f() * 0.01f; if (n != "chestOut") odd(".body." + n, w[n], now(B.sizes[(size_t)m]), B.sizes[(size_t)m].kind == BodyBase::AROUND); }
    // 先只用身高和圍度解一次：這是「其他尺寸本來會是多少」。再加上長度（腿、手臂、肩寬…），沒寫的圍度盡量維持剛才那樣，不然寫了腿長，腰會自己縮一圈
    auto girth = [](const BodyBase::Measure* m) { return m->kind == BodyBase::AROUND || m->name == "chestOut"; }; for (auto& x : w) if (girth(id(x.first.c_str()))) aim(body, id(x.first.c_str()), x.second);
    q = z0; solveSizes(B, body, 0, B.nb, q, S, 5, WB, G); bool longer = false; for (auto& x : w) if (!girth(id(x.first.c_str()))) longer = true;
    if (longer) { for (auto& m : B.sizes) if (girth(&m)) { bool had = false; for (auto& y : body) had |= y.first == &m; if (!had) soft.push_back({&m, now(m), 3}); } for (auto& x : w) if (!girth(id(x.first.c_str()))) aim(body, id(x.first.c_str()), x.second); body.insert(body.end(), soft.begin(), soft.end()); q = z0; solveSizes(B, body, 0, B.nb, q, S, 6, WB, G); }
    auto check = [&](const Want& W, const char* part, f64 tol) { for (auto& x : W) if (x.hold == 0) { f64 g = now(*x.first); if (fabs(g - x.second) > tol) ctx.error(where + (x.first->name == "height" ? "" : std::string(".") + part) + "." + x.first->name, strf("想要 %.1f 公分，最接近只能做到 %.1f；和其他尺寸互相衝突，放寬其中一個", x.second * 100, g * 100)); } }; check(body, "body", 0.008);
    if (mix->on()) {                                                          // 預設臉換掉平均的頭（大小、脖子照這個人的身體）。照年紀、性別挑的再加一點自己的變化，指定的就原樣
        Shape T; for (int i = 0; i < B.nf; i++) q[(size_t)(B.nb + i)] = 0; shapeOf(B, q, T); S.extra = mix->onto(B, S.v); for (size_t h = 0; h < (size_t)B.nh; h++) S.extra[h] += S.v[B.head[h]] - T.v[B.head[h]]; if (!mix->given) for (int i = 0; i < B.nf; i++) q[(size_t)(B.nb + i)] = 0.3 * own[(size_t)i]; shapeOf(B, q, S); }
    // 改尺寸以前，眼皮離眼球多遠：後面把臉改寬、眼睛改大以後，照這個把陷進眼球裡的眼皮推出來
    std::vector<f32> room[2]; { std::vector<Vec3> p0 = B.mean; if (mix->on()) { const auto o = mix->offsets(); for (size_t h = 0; h < o.size(); h++) p0[B.head[h]] += o[h]; } for (int e = 0; e < 2; e++) { const Vec3 c = eyeJoint(B, p0, e == 0, 1); room[e] = lidRoom(B, p0, e == 0, c, eyeProfile(B, p0, e == 0, c)); } }
    if (fc.isObj()) {
        for (size_t i = 0; i < fc.k.size(); i++) { const std::string& n = fc.k[i]; if (n == "from" || n == "note" || n.rfind("//", 0) == 0) continue; int m = B.find(B.faceSizes, n); if (m < 0) { ctx.error(where + ".face." + n, "不認得這個尺寸；可以用（公分）：" + names(B.faceSizes)); continue; } if (!fc[n].isNum()) { ctx.error(where + ".face." + n, "要寫數字（公分）"); continue; } aim(face, &B.faceSizes[(size_t)m], fc[n].f() * 0.01); odd(".face." + n, fc[n].f() * 0.01, now(B.faceSizes[(size_t)m]), false); }
        const size_t hard = face.size(); for (auto& m : B.faceSizes) { bool had = false; for (size_t i = 0; i < hard; i++) had |= face[i].first == &m; if (!had) face.push_back({&m, now(m), 1.5}); } solveSizes(B, face, B.nb, B.nf, q, S, 4, WF, G); check(face, "face", 0.0015); }
    z.assign(q.begin(), q.end()); if (G) { Vec3 O[60]; G->joints(S.j, O); const std::vector<Vec3> v = S.v; parallelFor(v.size(), [&](size_t i) { S.v[i] = G->pt(B, (u32)i, v[i], S.j, O); }, 1024); std::copy(O, O + 60, S.j); } raw = std::move(S.v); rawJ.assign(S.j, S.j + 60); const f32 hz = G ? G->head : 1.0f;      // 從這裡開始，座標是這個人真正的大小；hz：頭是大人的幾倍

    // ── 把手、雕塑、部位的大小。方向一律寫成 [往外側, 往上, 往前]（公分）；正中央的部位，第一個數是人的右邊 ──
    static f32 stdHead = 0; { static std::once_flag o; std::call_once(o, [&] { BodyShape s; s.standard(); stdHead = s.size(*id("head")); }); } const f32 hr = size(*id("head")) / stdHead;
    auto at = [&](u32 v) { return raw[v]; }; auto dir = [](Vec3 v, f32 side) { return Vec3(v.x * side, v.y, -v.z); }; std::vector<Vec3> nrm; auto normals = [&]() { nrm.assign(raw.size(), Vec3()); for (size_t i = 0; i < B.quads.size(); i += 4) { const u32* f = &B.quads[i]; Vec3 n = cross(raw[f[2]] - raw[f[0]], raw[f[3]] - raw[f[1]]); for (int e = 0; e < 4; e++) nrm[f[e]] += n; } for (auto& n : nrm) n = norm(n); };
    auto brush = [&](Vec3 c0, Vec3 push, f32 rad, const std::vector<f32>* only = nullptr) { for (size_t i = 0; i < raw.size(); i++) { if (B.mat[i] > BodyBase::SOCK) continue; f32 d = len2(raw[i] - c0) / (rad * rad); if (d < 1) raw[i] += push * (sq(1 - d) * (only ? (*only)[i] : 1.0f)); } };
    std::vector<f32> earW; auto ears = [&]() {                                  // 耳朵很薄，後面就是頭皮：推耳朵的時候只動耳朵，離根部 1 公分內漸漸變成不動
        if (!earW.empty()) return; const auto& m = B.maskOf("ears"); std::vector<f32> D(raw.size(), 0); for (size_t h = 0; h < m.size(); h++) if (m[h] > 0.5f) D[B.head[h]] = 1; std::vector<std::pair<u32, u32>> E;
        for (size_t i = 0; i < B.quads.size(); i += 4) for (int e = 0; e < 4; e++) { u32 a = B.quads[i + e], b = B.quads[i + (e + 1) % 4]; if (D[a] > 0 || D[b] > 0) E.push_back({a, b}); }
        for (bool go = true; go;) { go = false; for (auto& e : E) { f32 l = dist(raw[e.first], raw[e.second]); if (D[e.first] > D[e.second] + l) D[e.first] = D[e.second] + l, go = true; if (D[e.second] > D[e.first] + l) D[e.second] = D[e.first] + l, go = true; } }
        earW.resize(D.size()); for (size_t i = 0; i < D.size(); i++) earW[i] = msmooth(0, 0.010f, D[i]); };
    auto zoom = [&](int joint, const std::function<bool(int)>& mine, f32 s, bool withJoints) { Vec3 c0 = rawJ[(size_t)joint]; for (size_t i = 0; i < raw.size(); i++) { f32 g = 0; for (int e = 0; e < 4; e++) if (mine(B.skin[i].j[e])) g += B.skin[i].w[e]; if (g > 0) raw[i] += (raw[i] - c0) * ((s - 1) * g); } if (withJoints) for (int i = 0; i < 60; i++) if (i != joint && mine(i)) rawJ[(size_t)i] = c0 + (rawJ[(size_t)i] - c0) * s; };
    static const std::map<std::string, std::pair<std::string, bool>> PART = {{"eyes", {"eye", true}}, {"eye", {"eye", true}}, {"jaw", {"jaw", true}}, {"nose", {"nose", false}}, {"mouth", {"mouth", false}}, {"chin", {"chin", false}}, {"skull", {"skull", false}}, {"brows", {"brow", true}}, {"brow", {"brow", true}}, {"cheeks", {"cheek", true}}, {"cheek", {"cheek", true}}, {"ears", {"ear", true}}, {"ear", {"ear", true}}};
    if (!ed.isNull() && !ed.isArr()) ctx.error(where + ".edit", "要寫成一串：[ { \"part\": \"eyes\", \"scale\": 1.2 }, … ]");
    for (size_t i = 0; i < ed.size() && ed.isArr(); i++) {
        const Json& e = ed[i]; const std::string w2 = where + strf(".edit[%zu]", i); e.str("note", ""); Vec3 mv = e.vec3("move", Vec3()) * 0.01f, sc = e.vec3("scale", Vec3(1));
        if (e.has("part")) {
            std::string n = e.str("part", ""), sd; size_t dt = n.find('.'); if (dt != std::string::npos) { sd = n.substr(dt + 1); n = n.substr(0, dt); } if (sc.x <= 0.05f || sc.y <= 0.05f || sc.z <= 0.05f) { ctx.error(w2 + ".scale", "要大於 0.05"); continue; }
            if (n == "head" || n[0] == 'h' || n == "feet" || n == "foot") { if (e.has("move")) ctx.note(w2 + ".move", "head、hands、feet 只能改大小（scale 一個數字），搬不動；脖子、手臂、腿的長度在 body 裡寫"); if (e["scale"].isArr()) ctx.note(w2 + ".scale", "head、hands、feet 三個方向一起變，只看第一個數字"); }
            if (n == "head") { zoom(HB_HEAD, [](int j) { return j == HB_HEAD || j == HB_JAW || j == HB_EYEL || j == HB_EYER; }, sc.x, true); continue; }
            if (n == "hands" || n == "hand" || n == "feet" || n == "foot") { const bool hand = n[0] == 'h'; for (int s = 0; s < 2; s++) { if (!sd.empty() && sd != (s ? "R" : "L")) continue; const int g = hand ? (s ? HB_HANDR : HB_HANDL) : (s ? HB_FOOTR : HB_FOOTL), f = s ? HB_FINGERR : HB_FINGERL; zoom(g, [=](int j) { return j == g || (hand ? (j >= f && j < f + 15) || j == g + 1 || j == g + 2 : j == g + 1); }, sc.x, true); } continue; }
            auto it = PART.find(n); if (it == PART.end() || (!sd.empty() && sd != "L" && sd != "R")) { std::string a; for (auto& x : PART) if (x.first != "eye" && x.first != "brow" && x.first != "cheek" && x.first != "ear") a += (a.empty() ? "" : "、") + x.first; ctx.error(w2 + ".part", "不認得「" + e.str("part", "") + "」；可以用 " + a + "、head、hands、feet；只改一邊就加 .L 或 .R"); continue; }
            const bool two = it->second.second; const std::string hn = two ? it->second.first + ".R" : it->second.first; const BodyBase::Handle* H = nullptr; for (auto& h : B.handles) if (h.name == hn) H = &h; if (!H) continue;
            for (int s = 0; s < (two ? 2 : 1); s++) { if (two && !sd.empty() && sd != (s ? "L" : "R")) continue; const f32 g = s ? -1.0f : 1.0f; Vec3 m = dir(mv, 1), k1 = Vec3(sc.x, sc.y, sc.z) - Vec3(1); parallelFor((size_t)B.nh, [&](size_t h) { u32 v = B.head[h], o = s ? B.mirror[v] : v; size_t t = (size_t)B.headOf[o]; Vec3 d = m * H->move[t] + H->scale[t] * k1 * hr; raw[v] += Vec3(d.x * g, d.y, d.z); }, 1024); }
        } else if (e.has("at")) {
            std::string n = e.str("at", ""); std::vector<std::pair<int, f32>> P; auto add = [&](const std::string& x, f32 s) { auto it = B.pointId.find(x); if (it != B.pointId.end()) P.push_back({it->second, s}); }; if (B.pointId.count(n)) add(n, n.size() > 2 && n.substr(n.size() - 2) == ".L" ? -1.0f : 1.0f); else { add(n + ".R", 1); add(n + ".L", -1); }
            if (P.empty()) { std::string a; for (auto& x : B.points) { std::string y = x.name; if (y.size() > 2 && y.substr(y.size() - 2) == ".L") continue; if (y.size() > 2 && y.substr(y.size() - 2) == ".R") y = y.substr(0, y.size() - 2); a += (a.empty() ? "" : "、") + y; } ctx.error(w2 + ".at", "不認得這個點「" + n + "」；可以用 " + a); continue; }
            const f32 rad = e.f("radius", 2) * 0.01f; if (rad < 0.002f || rad > 0.4f) { ctx.error(w2 + ".radius", "要在 0.2–40 公分之間"); continue; } if (!e.has("push")) { ctx.error(w2, "少了 push：推多少公分（一個數字＝沿著皮膚往外；三個數字＝[往外側, 往上, 往前]）"); continue; } if (e["push"].isNum()) normals(); const Vec3 off = e.vec3("offset", Vec3()) * 0.01f;
            std::vector<std::pair<Vec3, Vec3>> todo; for (auto& x : P) { Vec3 c0 = pointAt(B, x.first, at, rawJ.data()) + dir(off, x.second), ps; if (e["push"].isNum()) { u32 best = 0; f32 bd2 = 1e9f; for (size_t v = 0; v < raw.size(); v++) if (B.mat[v] == BodyBase::SKIN) { f32 d = len2(raw[v] - c0); if (d < bd2) { bd2 = d; best = (u32)v; } } ps = nrm[best] * (e["push"].f() * 0.01f); if (len2(off) > 0) c0 = raw[best]; } else ps = dir(e.vec3("push", Vec3()) * 0.01f, x.second); todo.push_back({c0, ps}); }
            const bool ear = n.rfind("ear", 0) == 0 || n.rfind("lobe", 0) == 0; if (ear) ears(); for (auto& x : todo) brush(x.first, x.second, rad, ear ? &earW : nullptr);
        } else ctx.error(w2, "每一項要有 part（一整塊：eyes、nose…）或 at（一個點：nose.tip…）");
    }
    if (fc.isArr()) for (auto& e : fc.a) if (e.a.size() >= 3) {                 // 舊寫法：頭表面要經過的點（左右, 高, 前；公尺），原點在兩眼高度、耳道的平面
        Vec3 q0 = e.vec3(), O((rawJ[HB_EYEL].x + rawJ[HB_EYER].x) / 2, (rawJ[HB_EYEL].y + rawJ[HB_EYER].y) / 2, rawJ[HB_HEAD].z - 0.002f); for (f32 s : {1.0f, -1.0f}) { if (s < 0 && fabsf(q0.x) < 1e-4f) break; Vec3 d = norm(Vec3(q0.x * s, q0.y, -q0.z)), c0; f32 bs = -1; for (u32 v : B.head) if (B.mat[v] == BodyBase::SKIN) { f32 cs = dot(norm(raw[v] - O), d); if (cs > bs) { bs = cs; c0 = raw[v]; } } brush(c0, O + d * len(q0) - c0, 0.03f); } }
    // 眼睛的關節跟著眼球走
    for (int e = 0; e < 2; e++) rawJ[(size_t)(e ? HB_EYEL : HB_EYER)] = eyeJoint(B, raw, e == 0, hz);
    const f32 as = ctx.num(def, "asymmetry", !seed || mix->given ? 0.0f : mix->on() ? 0.4f : 0.6f, 0, 4, where); if (as != 0) { std::vector<f32> a((size_t)B.na); for (size_t i = 0; i < a.size(); i++) a[i] = as * (i == 0 ? 1.0f : mclamp(r.gauss(), -1.5f, 1.5f)); for (size_t h = 0; h < (size_t)B.nh; h++) for (size_t i = 0; i < a.size(); i++) raw[B.head[h]] += B.asym[i * (size_t)B.nh + h] * (a[i] * hz); }
    for (int e = 0; e < 2; e++) {                                             // 尺寸、雕塑、左右不對稱都套完了：眼皮原本貼在眼球外面，現在也要在外面（最多補到眼球半徑的 4%）
        const Vec3 c = rawJ[(size_t)(e ? HB_EYEL : HB_EYER)]; const std::vector<f32> ball = eyeProfile(B, raw, e == 0, c); const f32 er = ball[ball.size() / 2];
        for (size_t h = 0; h < room[e].size(); h++) if (room[e][h] < 9) { Vec3& p = raw[B.head[h]]; const Vec3 q = p - c; const f32 l = len(q), need = eyeRadius(ball, acosf(mclamp(-q.z / l, -1.0f, 1.0f))) + mmin(room[e][h], 0.04f) * er; if (l < need) p = c + q * (need / l); }
    }
    keepMouthIn(B, raw); finish(nape); hs = G ? G->head * k / (HUMAN_HEIGHT / mlerp(1.65f, 1.78f, male)) : 1.0f; return ctx.errors.size() == e0;
}
}  // namespace i2m
