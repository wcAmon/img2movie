#include "parcel.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <map>

#include "../net/http.h"
#include "format.h"

namespace i2m {

std::string pieceName(const std::string& d) { const std::string h = sha1(d); std::string s; for (size_t i = 0; i < 12; i++) s += strf("%02x", (u8)h[i]); return s; }
bool goodPiece(const std::string& s) { return s.size() == 24 && s.find_first_not_of("0123456789abcdef") == std::string::npos; }
bool goodId(const std::string& s) { return !s.empty() && s.size() <= 40 && s[0] != '-' && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos; }
std::string makeId(const std::string& name) {
    std::string o; bool odd = false;
    for (char c : name) { if (c >= 'A' && c <= 'Z') c = (char)(c + 32); if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o += c; else if ((u8)c >= 0x80) odd = true; else if (!o.empty() && o.back() != '-') o += '-'; }
    while (!o.empty() && o.back() == '-') o.pop_back(); if (o.size() > 32) o.resize(32);
    if (odd || o.empty()) o += (o.empty() ? "scene-" : "-") + strf("%06x", hashStr(name) & 0xffffff);      // 有寫不進網址的字：加一段雜湊，免得兩個不同的名字變成同一個代號
    return o;
}
// 從 i 開始的一個 UTF-8 字（i 往後移）；不是正確的 UTF-8 就回 -1
static i64 letter(const std::string& s, size_t& i) {
    const u8 c = (u8)s[i]; const int n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0; if (!n || i + (size_t)n > s.size()) return -1;
    u32 u = n == 1 ? c : c & (0x7Fu >> n); for (int k = 1; k < n; k++) { const u8 d = (u8)s[i + (size_t)k]; if ((d & 0xC0) != 0x80) return -1; u = u << 6 | (d & 63); }
    if ((n == 3 && (u < 0x800 || (u >= 0xD800 && u < 0xE000))) || (n == 4 && (u < 0x10000 || u > 0x10FFFF))) return -1; i += (size_t)n; return u;
}
bool goodText(const std::string& s, size_t most) {
    if (s.size() > most) return false; for (size_t i = 0; i < s.size();) { const i64 u = letter(s, i); if (u < 0 || (u < 0x20 && u != '\n') || (u >= 0x7F && u < 0xA0) || (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069)) return false; } return true;      // 最後兩段是「倒著顯示」的控制字：可以把名字偽裝成別的樣子
}
std::string rawValue(const std::string& s, const char* key) {
    size_t i = 0; const size_t n = s.size(); auto ws = [&] { while (i < n && strchr(" \t\r\n", s[i])) i++; };
    auto skipStr = [&] { for (i++; i < n && s[i] != '"'; i++) if (s[i] == '\\') i++; i = mmin(i + 1, n); };
    auto skip = [&] { int deep = 0; do { ws(); if (i >= n) return; const char c = s[i]; if (c == '"') skipStr(); else if (c == '{' || c == '[') { deep++; i++; } else if (c == '}' || c == ']') { deep--; i++; } else if (c == ',' || c == ':') i++; else while (i < n && !strchr(",:]} \t\r\n", s[i])) i++; } while (deep > 0 && i < n); };
    ws(); if (i >= n || s[i] != '{') return ""; i++; const std::string want = Json(key).dump();
    for (;;) { ws(); if (i >= n || s[i] != '"') return ""; const size_t a = i; skipStr(); const bool hit = s.compare(a, i - a, want) == 0; ws(); if (i >= n || s[i] != ':') return ""; i++; ws(); const size_t b = i; skip(); if (hit) return s.substr(b, i - b); ws(); if (i >= n || s[i] != ',') return ""; i++; }
}
const char* pictureType(const std::string& d, int* w, int* h) {
    auto b = [&](size_t i) { return i < d.size() ? (u32)(u8)d[i] : 0u; }; int W = 0, H = 0; const char* t = nullptr;
    if (d.size() < 16) return nullptr;
    if (d.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0 && d.compare(12, 4, "IHDR") == 0) { t = "image/png"; W = (int)(b(16) << 24 | b(17) << 16 | b(18) << 8 | b(19)); H = (int)(b(20) << 24 | b(21) << 16 | b(22) << 8 | b(23)); }
    else if (d.compare(0, 4, "RIFF") == 0 && d.compare(8, 4, "WEBP") == 0) {
        t = "image/webp"; const std::string k = d.substr(12, 4); if (k == "VP8X") { W = (int)(b(24) | b(25) << 8 | b(26) << 16) + 1; H = (int)(b(27) | b(28) << 8 | b(29) << 16) + 1; } else if (k == "VP8 ") { W = (int)((b(26) | b(27) << 8) & 0x3FFF); H = (int)((b(28) | b(29) << 8) & 0x3FFF); } else if (k == "VP8L") { const u32 v = b(21) | b(22) << 8 | b(23) << 16 | b(24) << 24; W = (int)(v & 0x3FFF) + 1; H = (int)(v >> 14 & 0x3FFF) + 1; }
    } else if (b(0) == 0xFF && b(1) == 0xD8 && b(2) == 0xFF) {
        t = "image/jpeg"; for (size_t i = 2; i + 9 < d.size() && b(i) == 0xFF;) { const u32 m = b(i + 1), n = b(i + 2) << 8 | b(i + 3); if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) { H = (int)(b(i + 5) << 8 | b(i + 6)); W = (int)(b(i + 7) << 8 | b(i + 8)); break; } if (n < 2) break; i += 2 + n; }
    }
    if (!t || W < 16 || H < 16 || W > 8192 || H > 8192) return nullptr; if (w) *w = W; if (h) *h = H; return t;
}

namespace {
// 目錄是別人給的，而且之後會被兩種程式讀（這裡的 Json、瀏覽器的 JSON.parse）。兩邊看到的只要有一點不同，就能「檢查的時候是一個樣子、用的時候是另一個」。
// 所以只收照規定寫的 JSON：同一個物件裡的鍵不能重複（\u0065 這種寫法解開了再比），不收註解、多的逗號、奇怪的跳脫和數字。
struct Strict {
    const std::string& s; size_t i = 0; std::string why;
    bool no(const char* w) { if (why.empty()) why = strf("%s（第 %zu 個位元組）", w, i); return false; }
    void ws() { while (i < s.size() && strchr(" \t\r\n", s[i]) && s[i]) i++; }
    bool hex4(u32& u) { u = 0; for (int k = 0; k < 4; k++, i++) { const char c = i < s.size() ? s[i] : 0; const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (v < 0) return no("\\u 後面要有四個十六進位字"); u = u << 4 | (u32)v; } return true; }
    bool str(std::string* out) {
        for (i++;; ) {
            if (i >= s.size()) return no("文字沒有結尾"); const u8 c = (u8)s[i]; if (c == '"') { i++; return true; } if (c < 0x20) return no("文字裡有控制字元"); if (c != '\\') { if (out) *out += (char)c; i++; continue; }
            const char e = ++i < s.size() ? s[i] : 0; static const char *A = "\"\\/bfnrt", *B = "\"\\/\b\f\n\r\t"; if (const char* k = e ? strchr(A, e) : nullptr) { if (out) *out += B[k - A]; i++; continue; } if (e != 'u') return no("看不懂的跳脫字"); i++; u32 u; if (!hex4(u)) return false;
            if (u >= 0xDC00 && u < 0xE000) return no("\\u 寫了半個字"); if (u >= 0xD800 && u < 0xDC00) { u32 v; if (s.compare(i, 2, "\\u") != 0) return no("\\u 寫了半個字"); i += 2; if (!hex4(v)) return false; if (v < 0xDC00 || v >= 0xE000) return no("\\u 寫了半個字"); u = 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00); }
            if (!out) continue; if (u < 0x80) *out += (char)u; else { const int n = u < 0x800 ? 1 : u < 0x10000 ? 2 : 3; *out += (char)((n == 1 ? 0xC0 : n == 2 ? 0xE0 : 0xF0) | u >> (6 * n)); for (int k = n; k-- > 0;) *out += (char)(0x80 | (u >> (6 * k) & 63)); }
        }
    }
    bool num() {
        const size_t a = i; auto digits = [&] { const size_t b = i; while (i < s.size() && s[i] >= '0' && s[i] <= '9') i++; return i > b; }; if (s[i] == '-') i++; if (i < s.size() && s[i] == '0') i++; else if (!digits()) return no("看不懂的東西"); if (i < s.size() && s[i] == '.') { i++; if (!digits()) return no("數字寫法不對"); } if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) { i++; if (i < s.size() && (s[i] == '+' || s[i] == '-')) i++; if (!digits()) return no("數字寫法不對"); }
        return i - a < 64 && std::isfinite(strtod(s.substr(a, i - a).c_str(), nullptr)) ? true : no("數字太大或太長");
    }
    bool val(int deep) {
        if (deep > 60) return no("一層包一層，包太多層"); ws(); if (i >= s.size()) return no("內容不完整"); const char c = s[i]; if (c == '"') return str(nullptr); for (const char* w : {"true", "false", "null"}) if (s.compare(i, strlen(w), w) == 0) { i += strlen(w); return true; } if (c != '{' && c != '[') return num();
        const char end = c == '{' ? '}' : ']'; std::vector<std::string> keys; i++; ws(); if (i < s.size() && s[i] == end) { i++; return true; }
        for (;;) {
            if (c == '{') { ws(); if (i >= s.size() || s[i] != '"') return no("這裡要有鍵的名字"); keys.emplace_back(); if (!str(&keys.back())) return false; ws(); if (i >= s.size() || s[i] != ':') return no("少了冒號"); i++; }
            if (!val(deep + 1)) return false; ws(); if (i >= s.size()) return no("內容不完整"); if (s[i] == ',') { i++; continue; } if (s[i] != end) return no("少了逗號或括號"); i++; break;
        }
        std::sort(keys.begin(), keys.end()); const auto two = std::adjacent_find(keys.begin(), keys.end()); if (two == keys.end()) return true; why = "同一個鍵寫了兩次：" + (two->size() <= 40 && goodText(*two, 40) ? *two : std::string("（奇怪的名字）")); return false;
    }
    bool all() { if (!val(0)) return false; ws(); return i == s.size() || no("後面多了東西"); }
};
}  // namespace

// 有寫就一定要是數字（true、null、寫成文字的都不算）；不是就回 -1，沒寫就回 miss
static f64 numberOf(const Json& o, const char* key, f64 miss) { for (size_t i = 0; i < o.k.size(); i++) if (o.k[i] == key) return o.a[i].isNum() ? o.a[i].num() : -1; return miss; }
bool parseParcel(const std::string& dir, Parcel& p, std::string* err) {
    auto fail = [&](const std::string& w) { if (err) *err = w; return false; }; p = Parcel(); if (dir.size() > PARCEL_HEAD) return fail("目錄太大"); for (size_t i = 0; i < dir.size();) if (letter(dir, i) < 0) return fail("目錄不是正確的 UTF-8"); { Strict k{dir}; if (!k.all()) return fail("目錄看不懂：" + k.why); } std::string e; const Json j = Json::parse(dir, &e); if (!e.empty() || !j.isObj()) return fail("目錄看不懂：" + (e.empty() ? std::string("不是一個物件") : e));
    if (numberOf(j, "v", -1) != 1) return fail("這個檔是比較新的格式，請更新程式"); p.id = j.str("id", ""); p.title = j.str("title", ""); if (!goodId(p.id)) return fail("場景的代號只能用小寫英文、數字和減號，最多 40 個字"); if (p.title.empty() || !goodText(p.title, 240) || p.title.find('\n') != std::string::npos) return fail("場景的名稱是空的、太長，或有看不懂的字");
    p.about = j["meta"].str("about", ""); p.cover = j["meta"].str("cover", ""); if (!goodText(p.about, 2000)) return fail("說明太長（最多大約 600 個字），或有看不懂的字"); if (!p.cover.empty() && !goodPiece(p.cover)) return fail("封面的名字不對");
    const Json &L = j["list"], &I = j["pieces"]; if (!L.isObj() || !L["pieces"].isArr() || !I.isArr()) return fail("目錄少了 list 或 pieces"); if (const f64 f = numberOf(L, "format", 0); f != LIVE_FORMAT) return fail(f > LIVE_FORMAT ? "這個場景的格式比較新，請更新程式" : "這個場景是舊版打包的：用現在的 img2movie 重新 pack、export scene 一次"); if (I.size() > PARCEL_COUNT || L["pieces"].size() > PARCEL_COUNT) return fail("包太多了"); p.list = rawValue(dir, "list"); if (p.list.empty() || p.list[0] != '{') return fail("目錄裡的 list 看不懂");
    p.seconds = numberOf(L, "seconds", 0); const f64 first = numberOf(L, "first", 0); if (!(p.seconds >= 0 && p.seconds <= PARCEL_SECONDS)) return fail("影片的長度不對（要在 0 秒到一天之間）"); if (!(first >= 0 && first <= (f64)L["pieces"].size()) || first != floor(first)) return fail("list 裡的 first 不對");
    std::map<std::string, u32> have; for (auto& q : I.a) { const std::string h = q[0].str(); const f64 n = q[1].isNum() ? q[1].num() : -1; if (!goodPiece(h) || !(n >= 1 && n <= (f64)PARCEL_PIECE) || n != floor(n)) return fail("有一包的名字或大小不對（一包最多 4 MB）"); if (!have.emplace(h, (u32)n).second) return fail("同一包列了兩次"); p.pieces.push_back({h, (u32)n}); }
    if (L["pieces"].size() == 0) return fail("這個場景是空的"); for (auto& q : L["pieces"].a) { const auto it = have.find(q[3].str()); if (it == have.end() || (f64)it->second != q[4].num(-1)) return fail("場景用到的包沒有全部放進來"); } if (!p.cover.empty() && !have.count(p.cover)) return fail("封面那一包不在檔案裡");
    return true;
}
std::string parcelHead(const Parcel& p) {
    Json m = Json::obj(); if (!p.about.empty()) m.set("about", Json(p.about)); if (!p.cover.empty()) m.set("cover", Json(p.cover));
    std::string d = "{\"v\":1,\"id\":" + Json(p.id).dump() + ",\"title\":" + Json(p.title).dump() + ",\"meta\":" + m.dump() + ",\"list\":" + p.list + ",\"pieces\":["; for (size_t i = 0; i < p.pieces.size(); i++) d += strf("%s[\"%s\",%u]", i ? "," : "", p.pieces[i].first.c_str(), p.pieces[i].second); d += "]}";
    const u32 n = (u32)d.size(); std::string h = "I2M1"; for (int i = 0; i < 4; i++) h += (char)(n >> (8 * i) & 255); return h + d;
}
bool writeParcel(const std::string& path, const Parcel& p, const std::function<bool(const std::string&, std::string&)>& piece, std::string* err) {
    const std::string head = parcelHead(p), tmp = path + strf(".%d.tmp", (int)getpid()); Parcel q; if (!parseParcel(head.substr(8), q, err)) return false; makeDirs(dirOf(path)); FILE* f = fopen(tmp.c_str(), "wb"); if (!f) { if (err) *err = "寫不了 " + path; return false; }
    bool ok = fwrite(head.data(), 1, head.size(), f) == head.size(); std::string why = "寫不完（磁碟滿了？）"; for (auto& it : p.pieces) { if (!ok) break; std::string d; if (!piece(it.first, d) || d.size() != it.second || pieceName(d) != it.first) { ok = false; why = "少了一包，或內容和名字對不上：" + it.first; break; } ok = fwrite(d.data(), 1, d.size(), f) == d.size(); }
    ok = fclose(f) == 0 && ok; if (ok && rename(tmp.c_str(), path.c_str()) == 0) return true; remove(tmp.c_str()); if (err) *err = why; return false;
}
bool readParcel(const std::string& path, Parcel& p, const std::function<bool(const std::string&, const std::string&)>& piece, std::string* err) {
    auto fail = [&](const std::string& w) { if (err) *err = w; return false; }; FILE* f = fopen(path.c_str(), "rb"); if (!f) return fail("讀不到 " + path); struct Close { FILE* f; ~Close() { fclose(f); } } closing{f};
    u8 h[8]; if (fread(h, 1, 8, f) != 8 || memcmp(h, "I2M1", 4) != 0) return fail("這不是 .i2m 檔"); const size_t n = h[4] | (size_t)h[5] << 8 | (size_t)h[6] << 16 | (size_t)h[7] << 24; if (n > PARCEL_HEAD) return fail("目錄太大"); std::string d(n, 0); if (fread(&d[0], 1, n, f) != n) return fail("檔案不完整（目錄沒有結尾）"); if (!parseParcel(d, p, err)) return false;
    for (auto& it : p.pieces) { std::string b(it.second, 0); if (fread(&b[0], 1, b.size(), f) != b.size()) return fail("檔案不完整（後面少了一段）"); if (pieceName(b) != it.first) return fail("檔案壞了：" + it.first + " 這一包的內容對不上"); if (piece && !piece(it.first, b)) return fail("存不了 " + it.first); }
    if (fgetc(f) != EOF) return fail("檔案後面多了東西"); return true;
}

}  // namespace i2m
