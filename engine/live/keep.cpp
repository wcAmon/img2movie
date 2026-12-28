#include "keep.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <type_traits>

#include "../core/os.h"

extern char** environ;

namespace i2m {
namespace {
// 讀和寫是同一份程式，才不會改了一邊忘了另一邊。結構一律拆成一個一個欄位（auto& [a, b, …]）：之後有人加了欄位、忘了改這裡，就編不過
struct Box { std::string out; const char* p = nullptr; size_t left = 0; bool write = true, ok = true;
    void raw(void* d, size_t n) { if (!n) return; if (write) out.append((const char*)d, n); else if (n <= left) { memcpy(d, p, n); p += n; left -= n; } else ok = false; }
    size_t count(size_t n, size_t each) { u64 k = n; raw(&k, 8); if (!write && ok && each && k > left / each) ok = false; return ok ? (size_t)k : 0; } };
template <class T> std::enable_if_t<std::is_trivially_copyable_v<T>> one(Box& b, T& v) { b.raw(&v, sizeof v); }
void one(Box& b, std::string& v) { const size_t n = b.count(v.size(), 1); if (!b.write) v.resize(n); b.raw(v.data(), n); }
void one(Box& b, StemRec& v); void one(Box& b, Foliage& v); void one(Box& b, Mesh& v); void one(Box& b, LiveSrcModel& v); void one(Box& b, LiveLamp& v); void one(Box& b, LiveGrid& v); void one(Box& b, Track& v); void one(Box& b, CastPart& v); void one(Box& b, CastHair& v); void one(Box& b, CastShot& v); void one(Box& b, CastActor& v); void one(Box& b, BoneTrack& v);
template <class T> void one(Box& b, std::vector<T>& v) {
    if constexpr (std::is_trivially_copyable_v<T>) { const size_t n = b.count(v.size(), sizeof(T)); if (!b.write) v.resize(n); b.raw(v.data(), n * sizeof(T)); }
    else { const size_t n = b.count(v.size(), 1); if (!b.write) { v.clear(); v.resize(n); } for (auto& x : v) one(b, x); } }
template <class... T> void all(Box& b, T&... v) { (one(b, v), ...); }
void one(Box& b, StemRec& v) { auto& [p, r, col, aux, side, limb, u] = v; all(b, p, r, col, aux, side, limb, u); }
void one(Box& b, Foliage& v) { auto& [leaf, blade, fuzz, stem, rest] = v; all(b, leaf, blade, fuzz, stem, rest); }
void one(Box& b, Mesh& v) { auto& [p, n, c, aux, uv, idx, skin] = v; all(b, p, n, c, aux, uv, idx, skin); }
void one(Box& b, LiveSrcModel& v) { auto& [name, f, solid, limb, flat, rough, kinds, limbs, mat, lit, back, imp, hid, copies, sparse, clear] = v; all(b, name, f, solid, limb, flat, rough, kinds, limbs, mat, lit, back, imp, hid, copies, sparse, clear); }
void one(Box& b, LiveLamp& v) { auto& [at, dir, power, radius, in, out, from, to, fps, k, move, open] = v; all(b, at, dir, power, radius, in, out, from, to, fps, k, move, open); }
void one(Box& b, LiveGrid& v) { auto& [x, z, step, a, q, c, nx, ny, nz, floor, sh, sky] = v; all(b, x, z, step, a, q, c, nx, ny, nz, floor, sh, sky); }
void one(Box& b, LiveSrc& v) { auto& [models, items, mats, fine, rate, sun, eye, stand, look, vert, more, grid] = v; auto& [lamps, env] = more; all(b, models, items, mats, fine, rate, sun, eye, stand, look, vert, lamps, env, grid[0], grid[1]); }
void one(Box& b, Track& v) { auto& [step, q] = v; all(b, step, q); }
void one(Box& b, BoneTrack& v) { auto& [mean, way, a, e] = v; all(b, mean, way); for (auto& t : a) one(b, t); for (auto& t : e) one(b, t); }
void one(Box& b, CastPart& v) { auto& [mesh, uvStep, mat, moving, band, basis, cloth, actor, glow, thin, tri, g0] = v; all(b, mesh, uvStep, mat, moving, band, basis, cloth, actor, glow, thin, tri, g0); }
void one(Box& b, CastHair& v) { auto& [mat, mat2, comp, comps, pts, segs, bone, actor, clump, waveLen, width, taper, rest, n, len, basis, tuft, pull, bulge, spread, beard, seed, q, glow, count] = v; all(b, mat, mat2, comp, comps, pts, segs, bone, actor, clump, waveLen, width, taper, rest, n, len, basis, tuft, pull, bulge, spread, beard, seed, q, glow, count); }
void one(Box& b, CastShot& v) { auto& [name, from, to, first, n] = v; all(b, name, from, to, first, n); }
void one(Box& b, CastActor& v) { auto& [id, bone, at] = v; all(b, id, bone, at); }
void one(Box& b, LiveCast& v) { auto& [fps, frames, bones, parts, hairs, actors, shots, turn, slide, coef, comps, track, curve, cam, path, glows, every, glowCurve, glow] = v; all(b, fps, frames, bones, parts, hairs, actors, shots, turn, slide, coef, comps, track, curve, cam, path, glows, every, glowCurve, glow); }
void one(Box& b, KeptScene& v) { auto& [S] = v; one(b, S); }
void one(Box& b, KeptCast& v) { auto& [C, mats, st] = v; auto& [part, hair, notes] = st; all(b, C, mats, part, hair, notes); }

// 影片檔的內容：數字照原本的每一個位元寫。名稱、備註、聲音、參考圖不影響光
void exact(const Json& j, std::string& o) { switch (j.type) { case Json::Null: o += 'n'; break; case Json::Bool: o += j.b ? 't' : 'f'; break; case Json::Num: o += strf("%a", j.n); break; case Json::Str: o += strf("%zu\"", j.s.size()) + j.s; break; case Json::Arr: o += '['; for (auto& x : j.a) exact(x, o), o += ','; o += ']'; break; case Json::Obj: o += '{'; for (size_t i = 0; i < j.a.size(); i++) o += strf("%zu\"", j.k[i].size()) + j.k[i] + ':', exact(j.a[i], o), o += ','; o += '}'; break; } }
std::string film(const Film& F) { std::string o = "影片檔 " + F.path + "\n"; for (size_t i = 0; i < F.doc.k.size(); i++) if (const std::string& k = F.doc.k[i]; k != "title" && k != "note" && k != "sound" && k != "reference") { o += k + '='; exact(F.doc.a[i], o); o += '\n'; } for (auto& q : F.outer) o += "外面的檔案 " + q.first + ' ' + q.second + '\n'; return o; }
// 這個程式：整個執行檔的內容，改了哪一行都不會拿到舊的（讀不到自己的話就每次都不一樣）；還有選顯示卡之類的環境變數
std::string self() {
    static const std::string h = [] { const std::string p = exePath(), x = p.empty() ? "" : fileHash(p); std::vector<std::string> v; for (char** e = environ; e && *e; e++) if (!strncmp(*e, "I2M_", 4)) v.push_back(*e); std::sort(v.begin(), v.end()); std::string s = "程式 " + (x.empty() ? strf("%.0f", nowSec() * 1e6) : x) + "\n"; for (auto& q : v) s += q + "\n"; return s; }(); return h; }
template <class T> std::string bytes(const std::vector<T>& v) { return dataHash(v.data(), v.size() * sizeof(T)); }

typedef std::map<std::string, std::string> Files;                            // 檔名 → 內容的雜湊（讀不到的是空的）
// 不必看的：影片檔自己、這個程式（內容都在鑰匙裡）、這個場景的快取（照別的檔案做出來的）、顯示卡編好的著色器
Files filesOf(const Film& F, const FileLog& l) { const char* h = getenv("HOME"); const std::string a = F.world.cacheDir + "/", b = h ? std::string(h) + "/.cache/img2movie/" : a, me = exePath(); Files r = l.all(); for (auto i = r.begin(); i != r.end();) if (i->first == F.path || i->first == me || i->first.rfind(a, 0) == 0 || i->first.rfind(b, 0) == 0) i = r.erase(i); else ++i; return r; }
const char MAGIC[8] = {'i', '2', 'm', 'k', 'e', 'e', 'p', '1'};
std::string fileOf(const Film& F, const char* what, const std::string& key) { return strf("%s/%s-%s.keep", F.world.cacheDir.c_str(), what, dataHash(key.data(), key.size()).c_str()); }
// 檔案裡依序是：開頭八個字、鑰匙、讀過的檔案、後面內容的雜湊（十六個字）、內容
template <class T> bool load(const Film& F, const char* what, const std::string& key, const FileLog& now, T& v) {
    const std::string f = fileOf(F, what, key); std::string d, k, sum(16, ' '); if (!readFile(f, d) || d.size() < 8 || memcmp(d.data(), MAGIC, 8)) return false;
    Box b; b.write = false; b.p = d.data() + 8; b.left = d.size() - 8; std::vector<std::string> l; one(b, k); if (!b.ok || k != key) return false; one(b, l); b.raw(sum.data(), 16); if (!b.ok || l.size() % 2) return false;
    // 上次讀過的每一個，現在的內容都要一樣；這次多讀了上次沒讀過的，也不算一樣（上次少讀了幾個快取做好的，沒關係）
    Files was; for (size_t i = 0; i < l.size(); i += 2) was[l[i]] = l[i + 1]; const Files seen = filesOf(F, now); for (auto& q : seen) if (const auto i = was.find(q.first); i == was.end() || i->second != q.second) return false; for (auto& q : was) if (!seen.count(q.first) && fileHash(q.first) != q.second) return false;
    if (sum != dataHash(b.p, b.left)) return false; T t; one(b, t); if (!b.ok || b.left) return false; v = std::move(t); touchFile(f); return true;
}
// 寫到一半被中斷的「名字-十六個字.keep.程序編號.tmp」沒有人會清，一份就幾十 MB。放了一天以上的才刪（別的程序可能正在寫），而且只認自己取的這種名字
void sweep(const std::string& dir) {
    namespace fs = std::filesystem; const std::string mid = ".keep.", end = ".tmp"; std::vector<fs::path> old; std::error_code ec; const auto now = fs::file_time_type::clock::now(); auto only = [](const std::string& s, const char* set) { return !s.empty() && s.find_first_not_of(set) == std::string::npos; };
    for (fs::directory_iterator it(dir, ec), z; !ec && it != z; it.increment(ec)) {
        const std::string n = it->path().filename().string(); const size_t a = n.rfind(mid), b = a == std::string::npos ? 0 : a + mid.size(); if (a == std::string::npos || a < 18 || n.size() < b + end.size() || n.compare(n.size() - end.size(), end.size(), end) || n[a - 17] != '-' || !only(n.substr(a - 16, 16), "0123456789abcdef") || !only(n.substr(b, n.size() - end.size() - b), "0123456789")) continue;
        std::error_code e; if (it->is_symlink(e) || !it->is_regular_file(e)) continue; const auto t = fs::last_write_time(it->path(), e); if (!e && now - t > std::chrono::hours(24)) old.push_back(it->path());
    }
    for (auto& p : old) { std::error_code e; fs::remove(p, e); }
}
template <class T> void save(const Film& F, const char* what, const std::string& key, const FileLog& read, const T& v) {
    Box b; b.out.assign(MAGIC, 8); std::vector<std::string> l; for (auto& q : filesOf(F, read)) l.push_back(q.first), l.push_back(q.second); one(b, const_cast<std::string&>(key)); one(b, l); const size_t at = b.out.size() + 16; b.out.resize(at); one(b, const_cast<T&>(v)); const std::string sum = dataHash(b.out.data() + at, b.out.size() - at); memcpy(&b.out[at - 16], sum.data(), 16);
    sweep(F.world.cacheDir); if (!writeFile(fileOf(F, what, key), b.out)) VLOG("快取寫不進 %s", F.world.cacheDir.c_str()); trimCache(F.world.cacheDir, {".keep"}, 1000000000, 60);      // 一直在改的場景，每一次都會多一份：超過 1 GB 就從最久沒用的刪起
}
}  // namespace

std::string keyScene(const Film& G, const LiveSrc& S, const Box3& area, const WalkMap& W, const LiveGather& o) {
    auto& [split, rate, rough, paint, rays, verbose] = o; (void)verbose; auto& [x, z, step, nx, nz, at, h] = W; std::string k = self() + strf("選項 %zu %a %a %a %d\n範圍 %a %a %a %a\n走得到 %a %a %a %d %d ", split, rate, rough, paint, rays, area.lo.x, area.lo.z, area.hi.x, area.hi.z, x, z, step, nx, nz);
    return k + bytes(at) + " " + bytes(h) + "\n鏡頭 " + bytes(S.eye) + "\n" + film(G);
}
std::string keyCast(const Film& F, const LiveSrc& S, const CastBake& o, bool people) {
    auto& [rate, body, skin, cloth, eyes, face, light, comps, hairComps, seeds, beardSeeds, band, clothRate, clothStep, faceStep, hairStep, step, glows, glowEvery, glowRays, glowBlur, probe, room, told, matBase, nobody, verbose] = o; (void)probe; (void)told; (void)verbose; Box b; one(b, const_cast<LiveSrc&>(S));
    return self() + strf("選項 %d %d %a %a %a %a %a %a %a %d %d %d %d %d %a %a %a %a %a %d %d %d %d %a %u\n場景 ", people, nobody, rate, body, skin, cloth, eyes, face, light, comps, hairComps, seeds, beardSeeds, band, clothRate, clothStep, faceStep, hairStep, step, glows, glowEvery, glowRays, glowBlur, room, matBase) + dataHash(b.out.data(), b.out.size()) + "\n" + film(F);
}
bool keepLoad(const Film& F, const char* what, const std::string& key, const FileLog& now, KeptScene& out) { return load(F, what, key, now, out); }
bool keepLoad(const Film& F, const char* what, const std::string& key, const FileLog& now, KeptCast& out) { return load(F, what, key, now, out); }
void keepSave(const Film& F, const char* what, const std::string& key, const FileLog& read, const KeptScene& v) { save(F, what, key, read, v); }
void keepSave(const Film& F, const char* what, const std::string& key, const FileLog& read, const KeptCast& v) { save(F, what, key, read, v); }

}  // namespace i2m
