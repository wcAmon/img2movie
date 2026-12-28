#include "font.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <map>
#include <mutex>

#include "../core/json.h"

namespace i2m {

// ───────────────────────────── 檔頭 ─────────────────────────────
Font::~Font() { if (map_) munmap(map_, n_); }
FontRef Font::parse(std::string data, int face, std::string* err) { auto f = std::make_shared<Font>(); f->own_ = std::move(data); f->d_ = (const u8*)f->own_.data(); f->n_ = f->own_.size(); return f->init(face, err) ? f : nullptr; }
FontRef Font::open(const std::string& path, int face, std::string* err) {
    auto f = std::make_shared<Font>(); f->path = path; const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC); struct stat st; const bool ok = fd >= 0 && fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 12;
    if (ok) { void* m = mmap(nullptr, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); if (m != MAP_FAILED) { f->map_ = m; f->d_ = (const u8*)m; f->n_ = (size_t)st.st_size; } } if (fd >= 0) close(fd); if (!f->map_) { if (err) *err = "讀不到字型檔 " + path; return nullptr; }
    return f->init(face, err) ? f : nullptr;
}
bool Font::init(int which, std::string* err) {
    auto bad = [&](const char* s) { if (err) *err = (path.empty() ? std::string("字型") : path) + "：" + s; return false; };
    size_t at = 0; if (u4(0) == 0x74746366) { faces = (int)mmin(u4(8), 256u); if (which < 0 || which >= faces) return bad(strf("沒有第 %d 套（裡面一共 %d 套）", which + 1, faces).c_str()); at = u4(12 + 4 * (size_t)which); } else if (which) return bad("裡面只有一套字型"); face = which;
    const u32 tag = u4(at); if (tag != 0x00010000 && tag != 0x74727565 && tag != 0x4F54544F) return bad("不是 TrueType／OpenType 字型"); std::map<u32, Tab> T; for (u32 i = 0, k = u2(at + 4); i < k && i < 256; i++) { const size_t e = at + 12 + 16 * (size_t)i, o = u4(e + 8), l = u4(e + 12); if (o < n_) T[u4(e)] = {o, mmin(l, n_ - o)}; }
    auto tab = [&](const char* s) { const auto it = T.find((u32)(u8)s[0] << 24 | (u32)(u8)s[1] << 16 | (u32)(u8)s[2] << 8 | (u8)s[3]); return it == T.end() ? Tab() : it->second; };
    const Tab head = tab("head"), maxp = tab("maxp"), hhea = tab("hhea"), vhea = tab("vhea"), os2 = tab("OS/2"), cmap = tab("cmap"); em = (f32)u2(head.at + 18); if (head.n < 54 || em < 16 || em > 16384) return bad("檔頭壞了"); count_ = maxp.n >= 6 ? u2(maxp.at + 4) : 0; hmtx_ = tab("hmtx"); vmtx_ = tab("vmtx"); nh_ = hhea.n >= 36 ? u2(hhea.at + 34) : 0; nv_ = vhea.n >= 36 ? u2(vhea.at + 34) : 0; nh_ = (u32)mmin<size_t>(nh_, hmtx_.n / 4); nv_ = (u32)mmin<size_t>(nv_, vmtx_.n / 4);
    italic = u2(head.at + 44) >> 1 & 1; weight = u2(head.at + 44) & 1 ? 700 : 400; if (os2.n >= 72) { weight = mclamp((int)u2(os2.at + 4), 1, 1000); if (weight < 10) weight *= 100; italic |= u2(os2.at + 62) & 1; const f32 a = (f32)s2(os2.at + 68), z = (f32)s2(os2.at + 70); top = fabsf(a - z - em) < em * 0.02f ? a : em * 0.88f; } else top = em * 0.88f;
    for (u32 i = 0, k = cmap.n >= 4 ? u2(cmap.at + 2) : 0; i < k && i < 64; i++) { const size_t e = cmap.at + 4 + 8 * (size_t)i, o = cmap.at + u4(e + 4); const u32 pl = u2(e), en = u2(e + 2), fm = u2(o); if (pl != 0 && pl != 3) continue; if (fm == 12 && (pl == 0 || en == 10)) cmap12_ = o; else if (fm == 4 && (pl == 0 || en == 1 || (en == 0 && !cmap4_))) { cmap4_ = o; symbol_ = pl == 3 && en == 0; } } if (!cmap4_ && !cmap12_) return bad("沒有 Unicode 的字碼表");
    glyf_ = tab("glyf"); loca_ = tab("loca"); longLoca_ = u2(head.at + 50) != 0; cff_ = tab("CFF "); if (cff_.n ? !initCff() : !glyf_.n || !loca_.n) return bad("沒有這裡讀得懂的輪廓（只讀 glyf 和 CFF）");
    names(tab("name")); if (os2.n >= 90 && u2(os2.at) >= 2) cap = (f32)s2(os2.at + 88); else cap = 0; if (cap < em * 0.4f || cap > em) { Rings r; f32 h = 0; if (const u32 g = glyph('H'); g && outline(g, em * 0.01f, r)) for (auto& q : r) for (Vec2 v : q) h = mmax(h, v.y); cap = h > em * 0.3f && h < em * 1.2f ? h : em * 0.7f; } return true;
}
void Font::names(const Tab& t) {
    if (t.n < 6) return; const size_t base = t.at + u2(t.at + 4); std::string fam[3], sub[3], fullName; auto text = [&](size_t a, size_t n, bool wide) { std::string s; for (size_t i = 0; i < n && s.size() < 300; i += wide ? 2 : 1) { u32 c = wide ? u2(a + i) : u1(a + i); if (wide && c >= 0xD800 && c < 0xDC00) { const u32 l = u2(a + i + 2); c = 0x10000 + ((c - 0xD800) << 10) + (l & 0x3FF); i += 2; } if (c >= 32 && (wide || c < 127)) s += utf8Of(c); } return s; };
    for (u32 i = 0, k = u2(t.at + 2); i < k && i < 4000; i++) {
        const size_t e = t.at + 6 + 12 * (size_t)i; const u32 pl = u2(e), lang = u2(e + 4), id = u2(e + 6), len = u2(e + 8); if (pl == 1 && lang) continue; if (id != 1 && id != 2 && id != 4 && id != 6 && id != 16 && id != 17) continue; const std::string s = text(base + u2(e + 10), len, pl != 1); if (s.empty()) continue;
        if (id == 1 || id == 16) fam_.push_back(plainName(s)); if (id == 4 || id == 6) full_.push_back(plainName(s)); const bool en = pl == 1 || (lang & 0x3FF) == 9, zh = pl == 3 && (lang & 0x3FF) == 4; const int L = zh ? (lang == 0x404 || lang == 0xC04 ? 2 : 1) : 0; if (!en && !zh) continue; auto keep = [&](std::string* v, bool best) { if (v[L].empty() || best) v[L] = s; }; if (id == 1 || id == 16) keep(fam, id == 16); if (id == 2 || id == 17) keep(sub, id == 17); if (id == 4 && en) fullName = s;
    }
    family = fam[0].empty() ? fullName : fam[0]; local = fam[2].empty() ? fam[1] : fam[2]; style = sub[0].empty() ? "Regular" : sub[0]; if (local == family) local.clear(); for (auto& f : fam) if (!f.empty()) for (auto& s : sub) if (!s.empty()) full_.push_back(plainName(f + s));
}
bool Font::isFamily(const std::string& q) const { return std::find(fam_.begin(), fam_.end(), q) != fam_.end(); }
bool Font::isFull(const std::string& q) const { return std::find(full_.begin(), full_.end(), q) != full_.end(); }
std::string Font::title() const { return (local.empty() ? family : local) + (style.empty() || style == "Regular" ? "" : " " + style); }
u32 Font::glyph(u32 c) const {
    if (cmap12_) { u32 a = 0, b = mmin(u4(cmap12_ + 12), 1u << 20); while (a < b) { const u32 m = (a + b) / 2; const size_t e = cmap12_ + 16 + 12 * (size_t)m; if (c < u4(e)) b = m; else if (c > u4(e + 4)) a = m + 1; else { const u32 g = u4(e + 8) + (c - u4(e)); return g < 65536 ? g : 0; } } }
    if (!cmap4_ || c > 0xFFFF) return 0; if (symbol_ && c < 256) c += 0xF000; const size_t n = u2(cmap4_ + 6) / 2, end = cmap4_ + 14, start = end + 2 * n + 2, delta = start + 2 * n, off = delta + 2 * n; size_t a = 0, b = n; while (a < b) { const size_t m = (a + b) / 2; if (c > u2(end + 2 * m)) a = m + 1; else b = m; } if (a >= n || c < u2(start + 2 * a)) return 0;
    const u32 o = u2(off + 2 * a); if (!o) return (c + u2(delta + 2 * a)) & 0xFFFF; const u32 g = u2(off + 2 * a + o + 2 * (size_t)(c - u2(start + 2 * a))); return g ? (g + u2(delta + 2 * a)) & 0xFFFF : 0;
}

// ───────────────────────────── 輪廓 ─────────────────────────────
struct Font::Pen {                                                            // 折線：偏差不超過 tol。曲線分幾段看二次微分，彎得多的才切得細
    Rings& r; f32 tol; Vec2 at; bool ok = true; size_t n = 0; std::vector<Vec2> c;
    void put(Vec2 p) { if (++n > 20000 || !(fabsf(p.x) < 1e6f) || !(fabsf(p.y) < 1e6f)) { ok = false; return; } c.push_back(p); at = p; }
    void close() {                                                            // 收掉重複的和幾乎在一條線上的點
        if (c.size() > 2) { std::vector<Vec2> o; const f32 e = tol * 0.12f; const size_t m = c.size(); for (size_t i = 0; i < m; i++) { const Vec2 a = o.empty() ? c[m - 1] : o.back(), b = c[i], d = c[(i + 1) % m]; const Vec2 v = d - a; const f32 l = len(v); if (len(b - a) < e || (l > 0 && fabsf(cross(v, b - a)) < e * l && dot(b - a, v) > 0 && dot(d - b, v) > 0)) continue; o.push_back(b); } if (o.size() > 2) r.push_back(std::move(o)); } c.clear(); }
    void move(Vec2 p) { close(); put(p); }
    void line(Vec2 p) { put(p); }
    void quad(Vec2 b, Vec2 d) { const Vec2 a = at; const int k = mclamp((int)ceilf(sqrtf(len(a - b * 2.0f + d) / (4 * tol)) - 0.05f), 1, 64); for (int i = 1; i <= k; i++) { const f32 t = (f32)i / k, u = 1 - t; put(a * (u * u) + b * (2 * u * t) + d * (t * t)); } }
    void cubic(Vec2 b, Vec2 e, Vec2 d) { const Vec2 a = at; const int k = mclamp((int)ceilf(sqrtf(0.75f * mmax(len(a - b * 2.0f + e), len(b - e * 2.0f + d)) / tol) - 0.05f), 1, 64); for (int i = 1; i <= k; i++) { const f32 t = (f32)i / k, u = 1 - t; put(a * (u * u * u) + b * (3 * u * u * t) + e * (3 * u * t * t) + d * (t * t * t)); } }
};
bool Font::simple(u32 g, std::vector<Pt>& P, int depth, int& left) const {
    if (depth > 8 || --left < 0) return false; const size_t s = longLoca_ ? 4 : 2; if ((g + 2) * s > loca_.n) return false; const size_t a = longLoca_ ? u4(loca_.at + g * s) : 2 * (size_t)u2(loca_.at + g * s), b = longLoca_ ? u4(loca_.at + (g + 1) * s) : 2 * (size_t)u2(loca_.at + (g + 1) * s); if (a >= b) return true; if (b > glyf_.n || b - a < 10) return false;
    size_t q = glyf_.at + a; const int nc = s2(q); q += 10;
    if (nc >= 0) {
        std::vector<u32> end; for (int i = 0; i < nc; i++, q += 2) { const u32 e = u2(q); if (!end.empty() && e <= end.back()) return false; end.push_back(e); } if (end.empty()) return true; const size_t n = end.back() + 1, p0 = P.size(); if (n + p0 > 40000) return false; q += 2 + u2(q); std::vector<u8> f; while (f.size() < n) { if (q >= n_) return false; const u8 v = (u8)u1(q++); f.push_back(v); if (v & 8) for (u32 r = u1(q++); r && f.size() < n; r--) f.push_back(v); }
        P.resize(p0 + n); for (int ax = 0; ax < 2; ax++) { i32 v = 0; const int sh = ax ? 4 : 2, sm = ax ? 32 : 16; for (size_t i = 0; i < n; i++) { if (f[i] & sh) { v += f[i] & sm ? (i32)u1(q) : -(i32)u1(q); q++; } else if (!(f[i] & sm)) { v += s2(q); q += 2; } (ax ? P[p0 + i].y : P[p0 + i].x) = (f32)v; } } for (size_t i = 0; i < n; i++) { P[p0 + i].on = f[i] & 1; P[p0 + i].last = false; } for (u32 e : end) P[p0 + e].last = true; return q <= n_;
    }
    for (u32 f = 32; f & 32;) {                                               // 組合字：把別的字形縮放、搬過來
        if (q + 4 > n_) return false; f = u2(q); const u32 child = u2(q + 2); q += 4; i32 x, y; if (f & 1) { x = f & 2 ? s2(q) : (i32)u2(q); y = f & 2 ? s2(q + 2) : (i32)u2(q + 2); q += 4; } else { x = f & 2 ? (i8)u1(q) : (i32)u1(q); y = f & 2 ? (i8)u1(q + 1) : (i32)u1(q + 1); q += 2; }
        f32 m[4] = {1, 0, 0, 1}; auto fr = [&] { const f32 v = (f32)s2(q) / 16384; q += 2; return v; }; if (f & 8) m[0] = m[3] = fr(); else if (f & 64) { m[0] = fr(); m[3] = fr(); } else if (f & 128) { m[0] = fr(); m[1] = fr(); m[2] = fr(); m[3] = fr(); }
        const size_t p0 = P.size(); if (child == g || !simple(child, P, depth + 1, left)) return false; for (size_t i = p0; i < P.size(); i++) { const f32 u = P[i].x, v = P[i].y; P[i].x = u * m[0] + v * m[2]; P[i].y = u * m[1] + v * m[3]; } f32 dx = (f32)x, dy = (f32)y; if (!(f & 2)) { if (x < 0 || y < 0 || (size_t)x >= p0 || p0 + (size_t)y >= P.size()) return false; dx = P[(size_t)x].x - P[p0 + (size_t)y].x; dy = P[(size_t)x].y - P[p0 + (size_t)y].y; } else if (f & 0x800) { dx *= hypotf(m[0], m[1]); dy *= hypotf(m[2], m[3]); } for (size_t i = p0; i < P.size(); i++) { P[i].x += dx; P[i].y += dy; }
    }
    return true;
}
bool Font::outline(u32 g, f32 tol, Rings& out) const {
    out.clear(); Pen pen{out, mmax(tol, em * 1e-5f), {}, true, 0, {}}; if (cff_.n) { if (!charstring(g, pen)) { out.clear(); return false; } pen.close(); return pen.ok; }
    std::vector<Pt> P; int left = 200; if (!simple(g, P, 0, left)) return false;
    for (size_t a = 0; a < P.size() && pen.ok;) {                             // 兩個控制點中間藏著一個在線上的點
        size_t e = a; while (e < P.size() && !P[e].last) e++; if (e >= P.size()) break; const size_t n = e - a + 1; auto at = [&](size_t i) -> const Pt& { return P[a + i % n]; }; auto V = [](const Pt& p) { return Vec2(p.x, p.y); }; if (n > 1) { size_t s = 0; while (s < n && !at(s).on) s++; const bool none = s == n; if (none) s = 0; const Vec2 st = none ? (V(at(n - 1)) + V(at(0))) * 0.5f : V(at(s)); pen.move(st); for (size_t i = none ? 0 : 1; i < n + (none ? 0 : 1);) { const Pt& p = at(s + i); if (p.on) { pen.line(V(p)); i++; continue; } const bool end = i + 1 >= n + (none ? 0 : 1); const Pt& q = at(s + i + 1); if (end) { pen.quad(V(p), st); i++; } else if (q.on) { pen.quad(V(p), V(q)); i += 2; } else { pen.quad(V(p), (V(p) + V(q)) * 0.5f); i++; } } pen.close(); } a = e + 1;
    }
    if (!pen.ok) out.clear(); return pen.ok;
}

// ── CFF：輪廓寫成一小段程式（Type 2 charstring），共用的筆畫是副程式 ──
Font::Index Font::index(size_t at) const { Index x; x.at = at; x.n = u2(at); if (!x.n) { x.end = at + 2; return x; } x.sz = u1(at + 2); if (x.sz < 1 || x.sz > 4) { x.n = 0; return x; } x.data = at + 3 + (size_t)(x.n + 1) * x.sz - 1; if (x.data >= n_) { x.n = 0; return x; } u32 e = 0; for (u32 k = 0; k < x.sz; k++) e = e << 8 | u1(at + 3 + (size_t)x.n * x.sz + k); x.end = x.data + e; return x; }
bool Font::item(const Index& x, u32 i, size_t* at, size_t* n) const { if (i >= x.n) return false; u32 o[2] = {0, 0}; for (u32 e = 0; e < 2; e++) for (u32 k = 0; k < x.sz; k++) o[e] = o[e] << 8 | u1(x.at + 3 + (size_t)(i + e) * x.sz + k); if (o[0] < 1 || o[1] < o[0] || x.data + o[1] > n_) return false; *at = x.data + o[0]; *n = o[1] - o[0]; return true; }
size_t Font::dict(size_t at, size_t n, u32 op, f64* v, size_t most) const {      // 找一個欄位；回傳它有幾個數
    f64 s[48]; size_t k = 0; for (size_t i = at, e = mmin(at + n, n_); i < e;) { const u32 b = u1(i++); f64 x = 0; if (b <= 21) { const u32 o = b == 12 ? 1200 + u1(i++) : b; if (o == op) { for (size_t j = 0; j < k && j < most; j++) v[j] = s[j]; return k; } k = 0; continue; } if (b == 28) { x = s2(i); i += 2; } else if (b == 29) { x = (i32)u4(i); i += 4; } else if (b == 30) { std::string t; for (bool go = true; go && i < e && t.size() < 40;) { const u32 c = u1(i++); for (u32 h : {c >> 4, c & 15}) { if (h == 15) { go = false; break; } t += h < 10 ? std::string(1, (char)('0' + h)) : h == 10 ? "." : h == 11 ? "E" : h == 12 ? "E-" : h == 14 ? "-" : ""; } } x = atof(t.c_str()); } else if (b >= 32 && b <= 246) x = (f64)b - 139; else if (b >= 247 && b <= 250) x = ((f64)b - 247) * 256 + u1(i++) + 108; else if (b >= 251 && b <= 254) x = -((f64)b - 251) * 256 - u1(i++) - 108; else continue; if (k < 48) s[k++] = x; } return 0;
}
bool Font::initCff() {
    const Index name = index(cff_.at + u1(cff_.at + 2)), top = index(name.end), str = index(top.end); gsub_ = index(str.end); size_t a, n; if (!item(top, 0, &a, &n)) return false; f64 v[2]; if (!dict(a, n, 17, v, 1) || v[0] <= 0 || v[0] >= (f64)cff_.n) return false; chars_ = index(cff_.at + (size_t)v[0]); if (!chars_.n) return false;
    auto priv = [&](size_t a, size_t n) { Index s; f64 p[2]; if (dict(a, n, 18, p, 2) == 2 && p[0] > 0 && p[1] > 0 && p[1] < (f64)cff_.n) { const size_t at = cff_.at + (size_t)p[1]; f64 o; if (dict(at, (size_t)mmin(p[0], (f64)cff_.n), 19, &o, 1) && o > 0 && o < (f64)cff_.n) s = index(at + (size_t)o); } sub_.push_back(s); };
    if (dict(a, n, 1236, v, 1) && v[0] > 0 && v[0] < (f64)cff_.n) { fds_ = index(cff_.at + (size_t)v[0]); for (u32 i = 0; i < fds_.n && i < 256; i++) { size_t b, m; if (item(fds_, i, &b, &m)) priv(b, m); else sub_.push_back({}); } if (dict(a, n, 1237, v, 1) && v[0] > 0 && v[0] < (f64)cff_.n) fdsel_ = cff_.at + (size_t)v[0]; } else priv(a, n); return true;
}
bool Font::charstring(u32 g, Pen& pen) const {
    size_t a, n; if (!item(chars_, g, &a, &n)) return false; u32 fd = 0; if (fdsel_) { if (u1(fdsel_) == 0) fd = u1(fdsel_ + 1 + g); else if (u1(fdsel_) == 3) { u32 lo = 0, hi = u2(fdsel_ + 1); while (hi - lo > 1) { const u32 m = (lo + hi) / 2; if (g >= u2(fdsel_ + 3 + 3 * (size_t)m)) lo = m; else hi = m; } fd = u1(fdsel_ + 5 + 3 * (size_t)lo); } } const Index none, &loc = fd < sub_.size() ? sub_[fd] : none;
    struct Ret { size_t at, end; }; std::vector<Ret> back; f32 s[64]; int k = 0, hints = 0; size_t i = a, e = a + n; Vec2 p; bool open = false, first = true; int steps = 0;
    auto wide = [&](int need) { if (first && k > need) { for (int j = 0; j + 1 < k; j++) s[j] = s[j + 1]; k--; } first = false; };      // 最前面可能多一個數：字寬
    auto go = [&](f32 x, f32 y) { p = p + Vec2(x, y); pen.move(p); open = true; }; auto line = [&](f32 x, f32 y) { p = p + Vec2(x, y); if (open) pen.line(p); }; auto curve = [&](f32 x1, f32 y1, f32 x2, f32 y2, f32 x3, f32 y3) { const Vec2 b = p + Vec2(x1, y1), c = b + Vec2(x2, y2); p = c + Vec2(x3, y3); if (open) pen.cubic(b, c, p); };
    auto call = [&](const Index& x) { if (k < 1 || back.size() >= 10) return false; const int bias = x.n < 1240 ? 107 : x.n < 33900 ? 1131 : 32768, w = (int)s[--k] + bias; size_t b, m; if (w < 0 || !item(x, (u32)w, &b, &m)) return false; back.push_back({i, e}); i = b; e = b + m; return true; };
    while (pen.ok) {
        if (++steps > 200000) return false; if (i >= e) { if (back.empty()) return true; i = back.back().at; e = back.back().end; back.pop_back(); continue; }
        const u32 b = u1(i++); f32 x; if (b >= 32 || b == 28) { if (b == 28) { x = (f32)s2(i); i += 2; } else if (b <= 246) x = (f32)b - 139; else if (b <= 250) x = ((f32)b - 247) * 256 + (f32)u1(i++) + 108; else if (b <= 254) x = -((f32)b - 251) * 256 - (f32)u1(i++) - 108; else { x = (f32)(i32)u4(i) / 65536; i += 4; } if (k >= 64) return false; s[k++] = x; continue; }
        switch (b) {
            case 1: case 3: case 18: case 23: wide(k & ~1); hints += k / 2; k = 0; break;
            case 19: case 20: wide(k & ~1); hints += k / 2; k = 0; i += (size_t)(hints + 7) / 8; break;
            case 21: wide(2); if (k < 2) return false; go(s[0], s[1]); k = 0; break;
            case 22: wide(1); if (k < 1) return false; go(s[0], 0); k = 0; break;
            case 4: wide(1); if (k < 1) return false; go(0, s[0]); k = 0; break;
            case 5: for (int j = 0; j + 1 < k; j += 2) line(s[j], s[j + 1]); k = 0; break;
            case 6: case 7: for (int j = 0; j < k; j++) if ((b == 6) == !(j & 1)) line(s[j], 0); else line(0, s[j]); k = 0; break;
            case 8: for (int j = 0; j + 5 < k; j += 6) curve(s[j], s[j + 1], s[j + 2], s[j + 3], s[j + 4], s[j + 5]); k = 0; break;
            case 24: { int j = 0; for (; j + 7 < k; j += 6) curve(s[j], s[j + 1], s[j + 2], s[j + 3], s[j + 4], s[j + 5]); if (j + 1 < k) line(s[j], s[j + 1]); k = 0; break; }
            case 25: { int j = 0; for (; j + 7 < k; j += 2) line(s[j], s[j + 1]); if (j + 5 < k) curve(s[j], s[j + 1], s[j + 2], s[j + 3], s[j + 4], s[j + 5]); k = 0; break; }
            case 26: { int j = k & 1; f32 d = j ? s[0] : 0; for (; j + 3 < k; j += 4) { curve(d, s[j], s[j + 1], s[j + 2], 0, s[j + 3]); d = 0; } k = 0; break; }
            case 27: { int j = k & 1; f32 d = j ? s[0] : 0; for (; j + 3 < k; j += 4) { curve(s[j], d, s[j + 1], s[j + 2], s[j + 3], 0); d = 0; } k = 0; break; }
            case 30: case 31: { bool h = b == 31; for (int j = 0; j + 3 < k; j += 4, h = !h) { const f32 z = k - j == 5 ? s[j + 4] : 0; if (h) curve(s[j], 0, s[j + 1], s[j + 2], z, s[j + 3]); else curve(0, s[j], s[j + 1], s[j + 2], s[j + 3], z); } k = 0; break; }
            case 10: if (!call(loc)) return false; break;
            case 29: if (!call(gsub_)) return false; break;
            case 11: if (back.empty()) return true; i = back.back().at; e = back.back().end; back.pop_back(); break;
            case 14: return true;
            case 12: {
                const u32 c = u1(i++); if (c == 35 && k >= 12) { curve(s[0], s[1], s[2], s[3], s[4], s[5]); curve(s[6], s[7], s[8], s[9], s[10], s[11]); } else if (c == 34 && k >= 7) { curve(s[0], 0, s[1], s[2], s[3], 0); curve(s[4], 0, s[5], -s[2], s[6], 0); } else if (c == 36 && k >= 9) { curve(s[0], s[1], s[2], s[3], s[4], 0); curve(s[5], 0, s[6], s[7], s[8], -(s[1] + s[3] + s[7])); }
                else if (c == 37 && k >= 11) { const f32 dx = s[0] + s[2] + s[4] + s[6] + s[8], dy = s[1] + s[3] + s[5] + s[7] + s[9]; const bool h = fabsf(dx) > fabsf(dy); curve(s[0], s[1], s[2], s[3], s[4], s[5]); curve(s[6], s[7], s[8], s[9], h ? s[10] : -dx, h ? -dy : s[10]); }
                else if (c == 12 && k >= 2) { s[k - 2] = s[k - 1] != 0 ? s[k - 2] / s[k - 1] : 0; k--; break; } else return false; k = 0; break; }
            default: return false;
        }
    }
    return false;
}

// ───────────────────────────── 找字型 ─────────────────────────────
std::string plainName(const std::string& s) { std::string o; for (char c : s) if (c != ' ' && c != '-' && c != '_') o += (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); return o; }
std::string utf8Of(u32 c) { std::string s; if (c < 0x80) s = std::string(1, (char)c); else if (c < 0x800) s = {(char)(0xC0 | c >> 6), (char)(0x80 | (c & 63))}; else if (c < 0x10000) s = {(char)(0xE0 | c >> 12), (char)(0x80 | (c >> 6 & 63)), (char)(0x80 | (c & 63))}; else s = {(char)(0xF0 | (c >> 18 & 7)), (char)(0x80 | (c >> 12 & 63)), (char)(0x80 | (c >> 6 & 63)), (char)(0x80 | (c & 63))}; return s; }
std::vector<u32> codesOf(const std::string& s) { std::vector<u32> o; for (size_t i = 0; i < s.size();) { const u8 c = (u8)s[i++]; int n = c < 0xC0 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3; u32 v = n ? c & (0x3F >> n) : c; for (; n > 0 && i < s.size() && ((u8)s[i] & 0xC0) == 0x80; n--) v = v << 6 | ((u8)s[i++] & 63); o.push_back(v); } return o; }
static void scan(const std::string& dir, int depth, std::vector<std::string>& out) { DIR* d = opendir(dir.c_str()); if (!d) return; std::vector<std::string> v; while (dirent* e = readdir(d)) if (e->d_name[0] != '.') v.push_back(e->d_name); closedir(d); std::sort(v.begin(), v.end()); for (auto& n : v) { const std::string p = joinPath(dir, n); const size_t dot = n.rfind('.'); const std::string x = dot == std::string::npos ? "" : plainName(n.substr(dot)); if (x == ".ttf" || x == ".otf" || x == ".ttc" || x == ".otc") out.push_back(p); else if (depth > 0 && out.size() < 20000) { struct stat st; if (stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) scan(p, depth - 1, out); } } }
static std::vector<FontRef> load(const std::vector<std::string>& files) { std::vector<std::vector<FontRef>> v(files.size()); parallelFor(files.size(), [&](size_t i) { FontRef f = Font::open(files[i]); int n = f ? f->faces : 1; if (f) v[i].push_back(f); for (int k = 1; k < (f ? n : 8); k++) if (FontRef g = Font::open(files[i], k)) { v[i].push_back(g); if (!f) f = g, n = g->faces; } }); std::vector<FontRef> o; for (auto& q : v) o.insert(o.end(), q.begin(), q.end()); return o; }
const std::vector<FontRef>& systemFonts() {
    static std::vector<FontRef> v; static std::once_flag once; std::call_once(once, [] { std::vector<std::string> f; const std::string home = getenv("HOME") ? getenv("HOME") : ""; if (const char* own = getenv("I2M_FONTS")) scan(own, 6, f); else {      // I2M_FONTS：只看這個資料夾（測試用，或字型放在別的地方的電腦）
#ifdef __APPLE__
        for (auto& d : {home + "/Library/Fonts", std::string("/Library/Fonts"), std::string("/System/Library/Fonts")}) scan(d, 6, f);
#else
        for (auto& d : {home + "/.local/share/fonts", home + "/.fonts", std::string("/usr/local/share/fonts"), std::string("/usr/share/fonts")}) scan(d, 6, f);
#endif
    } v = load(f); }); return v;
}
std::vector<FontRef> filmFonts(const std::string& dir) { std::vector<std::string> f; scan(dir.empty() ? "." : dir, 0, f); scan(joinPath(dir, "fonts"), 4, f); return load(f); }
// 通稱 → 各種系統上這一類的字型，由好到差。沒寫 font 就照第一排找（只有英文、數字時先找 LATIN：中文字型裡的英文通常不好看）
static const char* LATIN = "Helvetica Neue|Arial|Noto Sans|DejaVu Sans|Liberation Sans|";
static const struct { const char *names, *list; } KIND[] = {
    {"黑體 sans gothic", "PingFang TC|Heiti TC|Hiragino Sans GB|Noto Sans CJK TC|Noto Sans TC|Source Han Sans TC|Source Han Sans TW|Microsoft JhengHei|WenQuanYi Zen Hei|Droid Sans Fallback|Helvetica Neue|Arial|Noto Sans|DejaVu Sans|Liberation Sans"},
    {"明體 宋體 serif", "Songti TC|LiSong Pro|Noto Serif CJK TC|Noto Serif TC|Source Han Serif TC|Source Han Serif TW|PMingLiU|AR PL UMing TW|AR PL SungtiL GB|Hiragino Mincho ProN|Times New Roman|Noto Serif|DejaVu Serif|Liberation Serif"},
    {"楷體 kai", "Kaiti TC|BiauKaiTC|BiauKai|DFKai SB|TW Kai|AR PL UKai TW|AR PL KaitiM GB"}, {"圓體 rounded", "Yuanti TC|HuninnTC|jf openhuninn 2.0|jf openhuninn 1.1|GenSenRounded TW|Hiragino Maru Gothic ProN|SF Pro Rounded|Arial Rounded MT Bold"}};
FontRef pickFont(const std::string& dir, const std::string& want, const std::vector<u32>& codes, std::string* err) {
    if (want.find('|') != std::string::npos) { std::string e; for (std::string l = want + "|"; !l.empty();) { const size_t i = l.find('|'); const std::string one = l.substr(0, i); l = l.substr(i + 1); if (one.empty()) continue; if (FontRef f = pickFont(dir, one, codes, &e)) return f; } if (err) *err = e; return nullptr; }      // 「甲|乙|黑體」：照順序找，前面的沒有（或缺字）就用後面的
    auto lacks = [&](const Font& f) { std::string s; for (u32 c : codes) if (!f.glyph(c) && s.find(utf8Of(c)) == std::string::npos) s += "「" + utf8Of(c) + "」"; return s; }; std::string said; for (u32 c : codes) if (said.find(utf8Of(c)) == std::string::npos) said += utf8Of(c);
    const std::vector<FontRef> all = filmFonts(dir);
    auto can = [&] { std::string s; std::vector<std::string> seen; size_t n = 0; for (auto* v : {&all, &systemFonts()}) for (auto& f : *v) { const std::string t = f->local.empty() ? f->family : f->local; if (t.empty() || t[0] == '.' || std::find(seen.begin(), seen.end(), t) != seen.end() || !lacks(*f).empty()) continue; seen.push_back(t); if (++n <= 8) s += (n > 1 ? "、" : "") + t; } return n ? "這台電腦上有這些字的字型：" + s + (n > 8 ? strf("…一共 %zu 種", n) : "") + "（img2movie list fonts 看全部）" : "這台電腦上沒有一個字型有全部的字；把 .ttf／.otf／.ttc 放進影片資料夾的 fonts/ 就能用"; };
    // 同一家族裡挑哪一個粗細：直立的、最接近 heavy 的
    auto best = [&](const std::vector<FontRef>& v, const std::string& fam, int heavy, bool need) { FontRef b; int e = 1 << 30; for (auto& f : v) if (f->isFamily(fam) && (!need || lacks(*f).empty())) { const int q = abs(f->weight - heavy) + (f->italic ? 2000 : 0) + (lacks(*f).empty() ? 0 : 5000); if (q < e) e = q, b = f; } return b; };
    std::string q = want; const size_t hash = q.rfind('#'); int face = 0; if (hash != std::string::npos && hash + 1 < q.size() && q.size() - hash < 6 && q.find_first_not_of("0123456789", hash + 1) == std::string::npos) { face = mmax(0, atoi(q.c_str() + hash + 1) - 1); q.resize(hash); } FontRef f; const std::string pl = plainName(want); const size_t dot = pl.rfind('.'); const std::string ext = dot == std::string::npos ? "" : pl.substr(dot, 4); const bool file = q.find('/') != std::string::npos || ext == ".ttf" || ext == ".otf" || ext == ".ttc" || ext == ".otc";
    if (file) { std::string e; for (auto& p : {joinPath(dir, q), joinPath(joinPath(dir, "fonts"), q)}) if (!f && fileExists(p)) f = Font::open(p, face, &e); if (!f) { if (err) *err = e.empty() ? "找不到字型檔 " + joinPath(dir, q) + "。" + can() : e; return nullptr; } }
    else {
        std::string list; if (want.empty()) { bool plain = true; for (u32 c : codes) plain &= c < 0x2E80; list = std::string(plain ? LATIN : "") + KIND[0].list; } for (auto& k : KIND) { const std::string n = std::string(" ") + k.names + " "; if (!want.empty() && n.find(" " + want + " ") != std::string::npos) list = k.list; }
        if (!list.empty()) { for (std::string l = list + "|"; !f && !l.empty();) { const size_t e = l.find('|'); const std::string n = plainName(l.substr(0, e)); l = l.substr(e + 1); f = best(all, n, 640, true); if (!f) f = best(systemFonts(), n, 640, true); } if (!f && want.empty()) for (auto* v : {&all, &systemFonts()}) for (auto& g : *v) if (!f && !g->italic && !g->family.empty() && g->family[0] != '.' && lacks(*g).empty()) f = g; if (!f) { if (err) *err = want.empty() ? "找不到有「" + said + "」這些字的字型。" + can() : "這台電腦上沒有" + want + "的字型有「" + said + "」這些字。" + can(); return nullptr; } return f; }
        for (auto* v : {&all, &systemFonts()}) { if (f) break; for (auto& g : *v) { size_t s = g->path.rfind('/'); std::string stem = g->path.substr(s == std::string::npos ? 0 : s + 1); stem = stem.substr(0, stem.rfind('.')); if (g->isFull(pl) || (g->face == 0 && plainName(stem) == pl && !g->isFamily(pl))) { f = g; break; } } if (!f || f->isFamily(pl)) if (FontRef b = best(*v, pl, 400, false)) f = b; }      // 全名（含粗細）優先；只寫家族名就用一般的粗細
        if (!f) { if (err) *err = "找不到叫「" + want + "」的字型。" + can(); return nullptr; }
    }
    if (const std::string s = lacks(*f); !s.empty()) { if (err) *err = "字型「" + f->title() + "」（" + f->path + "）沒有" + s + "。" + can(); return nullptr; } return f;
}
std::string fontsIn(const std::string& dir, const Json& def, const std::string& where, std::vector<std::string>* tell) {
    std::string h; for (auto& p : def["parts"].a) if (p.has("text")) { const std::string s = p["text"].str(), want = p.str("font", ""); std::vector<u32> c; for (u32 q : codesOf(s)) if (q > 32 && q != 0x3000) c.push_back(q); const FontRef f = c.empty() ? nullptr : pickFont(dir, want, c, nullptr); if (!f) continue; struct stat st; if (stat(f->path.c_str(), &st) == 0) h += f->path + strf("#%d|%lld|%lld;", f->face, (long long)st.st_size, (long long)st.st_mtime); if (tell) { std::string t = s; for (char& q : t) if (q == '\n') q = ' '; tell->push_back(where + "：「" + t + "」用的字型是 " + f->title() + "（" + f->path + "）"); } } return h;
}

}  // namespace i2m
