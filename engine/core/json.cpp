#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace i2m {

const Json& Json::operator[](const char* key) const {
    static Json nul;
    if (!is(Obj)) return nul;
    for (size_t i = 0; i < k.size(); i++) if (k[i] == key) { a[i].used = true; return a[i]; }
    return nul;
}
Json& Json::set(const std::string& key, const Json& v) {
    if (type != Obj) { type = Obj; a.clear(); k.clear(); }
    for (size_t i = 0; i < k.size(); i++) if (k[i] == key) { a[i] = v; return a[i]; }
    k.push_back(key);
    a.push_back(v);
    return a.back();
}
Vec3 Json::color(Vec3 d) const {
    if (type == Str && s.size() == 7 && s[0] == '#' && strspn(s.c_str() + 1, "0123456789abcdefABCDEF") == 6) { asked |= 1 << Str; return srgb((u32)strtoul(s.c_str() + 1, nullptr, 16)); }
    if (type == Arr && a.size() >= 3) { asked |= 1 << Arr; return {a[0].f(), a[1].f(), a[2].f()}; }
    if (type == Num) { asked |= 1 << Num; return Vec3((f32)n); }
    asked |= 1; return d;
}
std::vector<Vec2> Json::curve() const {
    std::vector<Vec2> r;
    asked |= 1 << Num | 1 << Arr;
    if (type == Num) r.push_back({0, (f32)n});
    for (auto& x : a) if (x.type == Arr && x.a.size() >= 2) r.push_back({x.a[0].f(), x.a[1].f()});
    return r;
}
void Json::unused(const std::string& path, std::vector<std::string>& out) const {
    for (size_t i = 0; i < a.size(); i++) {
        std::string p = type == Obj ? (path.empty() ? k[i] : path + "." + k[i]) : path + "[" + std::to_string(i) + "]";
        if (type == Obj && (k[i].compare(0, 2, "//") == 0 || k[i] == "note")) continue;
        if (!a[i].used) { if (type == Obj) out.push_back(p); continue; }
        a[i].unused(p, out);
    }
}
void Json::wrong(const std::string& path, std::vector<std::string>& out) const {
    static const char* N[] = {"", "true 或 false", "數字", "文字", "[ … ]", "{ … }"};
    for (size_t i = 0; i < a.size(); i++) {
        const Json& x = a[i];
        const std::string p = type == Obj ? (path.empty() ? k[i] : path + "." + k[i]) : path + "[" + std::to_string(i) + "]";
        if (!x.used || (type == Obj && (k[i].compare(0, 2, "//") == 0 || k[i] == "note"))) continue;
        bool inside = false; if (x.type == Arr || x.type == Obj) for (auto& q : x.a) inside |= q.used;      // 裡面的東西有人讀過：這個寫法是對的（例如 model 可以是名字，也可以直接寫一個模型）
        const bool ok = !x.asked || inside || x.type == Null || (x.asked >> x.type & 1) || (x.type == Bool && (x.asked & 64)) || (x.type == Num && (x.asked & 128));
        if (ok) { x.wrong(p, out); continue; }
        std::string w;
        for (int t = Bool; t <= Obj; t++) if (x.asked >> t & 1) w += (w.empty() ? "" : " 或 ") + std::string(N[t]);
        if (x.asked & 1) w = x.type == Arr ? "更多個數字" : "顏色 \"#rrggbb\" 或 [紅, 綠, 藍]";
        out.push_back(p + "：要寫" + w + "，現在是" + (x.type == Bool ? x.b ? "true" : "false" : x.type == Str ? "「" + x.s + "」" : N[x.type]) + "，沒有作用");
    }
}

namespace {
struct P {
    const char* p; const char* e; std::string err;
    void ws() {
        for (;;) {
            while (p < e && (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r')) p++;
            if (p + 1 < e && p[0] == '/' && p[1] == '/') { while (p < e && *p != '\n') p++; continue; }   // 允許 // 註解
            break;
        }
    }
    bool fail(const char* m) { if (err.empty()) { char b[96]; snprintf(b, sizeof b, "%s（位置 %ld）", m, (long)(p - (e - len))); err = b; } return false; }
    long len = 0;
    bool str(std::string& out) {
        p++;
        while (p < e && *p != '"') {
            if (*p == '\\' && p + 1 < e) {
                p++;
                switch (*p) {
                    case 'n': out += '\n'; break; case 't': out += '\t'; break; case 'r': out += '\r'; break; case 'b': out += '\b'; break; case 'f': out += '\f'; break;
                    case 'u': {
                        if (p + 4 >= e) return fail("\\u 不完整");
                        char h[5] = {p[1], p[2], p[3], p[4], 0};
                        u32 c = (u32)strtoul(h, nullptr, 16);
                        p += 4;
                        if (c >= 0xD800 && c < 0xDC00 && p + 6 < e && p[1] == '\\' && p[2] == 'u') { char h2[5] = {p[3], p[4], p[5], p[6], 0}; c = 0x10000 + ((c - 0xD800) << 10) + ((u32)strtoul(h2, nullptr, 16) - 0xDC00); p += 6; }
                        if (c < 0x80) out += (char)c;
                        else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 63)); }
                        else if (c < 0x10000) { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
                        else { out += (char)(0xF0 | (c >> 18)); out += (char)(0x80 | ((c >> 12) & 63)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
                        break;
                    }
                    default: out += *p;
                }
                p++;
            } else out += *p++;
        }
        if (p >= e) return fail("字串沒有結尾");
        p++;
        return true;
    }
    bool val(Json& j, int depth) {
        if (depth > 64) return fail("巢狀太深");
        ws();
        if (p >= e) return fail("內容不完整");
        char c = *p;
        if (c == '{') {
            j = Json::obj(); p++; ws();
            if (p < e && *p == '}') { p++; return true; }
            for (;;) {
                ws();
                if (p >= e || *p != '"') return fail("物件的鍵要用雙引號");
                std::string key;
                if (!str(key)) return false;
                ws();
                if (p >= e || *p != ':') return fail("少了冒號");
                p++;
                Json v;
                if (!val(v, depth + 1)) return false;
                j.k.push_back(key); j.a.push_back(std::move(v));
                ws();
                if (p < e && *p == ',') { p++; ws(); if (p < e && *p == '}') { p++; return true; } continue; }
                if (p < e && *p == '}') { p++; return true; }
                return fail("物件少了逗號或右大括號");
            }
        }
        if (c == '[') {
            j = Json::arr(); p++; ws();
            if (p < e && *p == ']') { p++; return true; }
            for (;;) {
                Json v;
                if (!val(v, depth + 1)) return false;
                j.a.push_back(std::move(v));
                ws();
                if (p < e && *p == ',') { p++; ws(); if (p < e && *p == ']') { p++; return true; } continue; }
                if (p < e && *p == ']') { p++; return true; }
                return fail("陣列少了逗號或右中括號");
            }
        }
        if (c == '"') { j.type = Json::Str; return str(j.s); }
        if (e - p >= 4 && !strncmp(p, "true", 4)) { j = Json(true); p += 4; return true; }
        if (e - p >= 5 && !strncmp(p, "false", 5)) { j = Json(false); p += 5; return true; }
        if (e - p >= 4 && !strncmp(p, "null", 4)) { j = Json(); p += 4; return true; }
        // 只收一般寫法的有限數。Python 的 json.dumps 預設會寫出 NaN、Infinity，放進來後面全部會算壞
        const char* q = p + (*p == '-' || *p == '+');
        if (e - q >= 3 && (!strncasecmp(q, "nan", 3) || !strncasecmp(q, "inf", 3))) return fail("NaN、Infinity 不能當數字；看看產生這個檔的程式是不是除以零了");
        if (q >= e || !((*q >= '0' && *q <= '9') || *q == '.') || (e - q >= 2 && *q == '0' && (q[1] == 'x' || q[1] == 'X'))) return fail("看不懂的值");
        char* end = nullptr;
        f64 v = strtod(p, &end);
        if (end == p) return fail("看不懂的值");
        if (!(fabs(v) <= 3e38)) return fail("數字太大");
        j = Json(v); p = end;
        return true;
    }
};
void esc(const std::string& s, std::string& o) {
    o += '"';
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\t') o += "\\t";
        else if (c == '\r') o += "\\r";
        else if ((u8)c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += c;
    }
    o += '"';
}
// 數字印成「讀回來會是同一個值」的最短寫法。引擎裡大部分的數字原本是 f32：0.1f 印成 0.1，而不是 0.100000001。
void fmtNum(f64 n, char* b, size_t cap) {
    if (!(n == n) || n > 1.7e308 || n < -1.7e308) { snprintf(b, cap, "0"); return; }          // JSON 沒有 NaN／無限大
    if (n > -1e15 && n < 1e15 && n == (f64)(i64)n) { snprintf(b, cap, "%lld", (long long)n); return; }
    if ((f64)(f32)n == n) { for (int p = 6; p <= 9; p++) { snprintf(b, cap, "%.*g", p, n); if ((f32)strtod(b, nullptr) == (f32)n) return; } return; }
    for (int p = 15; p <= 17; p++) { snprintf(b, cap, "%.*g", p, n); if (strtod(b, nullptr) == n) return; }
}
void dumpTo(const Json& j, std::string& o, int indent, int level) {
    auto nl = [&](int l) { if (indent) { o += '\n'; o.append((size_t)(l * indent), ' '); } };
    switch (j.type) {
        case Json::Null: o += "null"; break;
        case Json::Bool: o += j.b ? "true" : "false"; break;
        case Json::Num: { char b[40]; fmtNum(j.n, b, sizeof b); o += b; break; }
        case Json::Str: esc(j.s, o); break;
        case Json::Arr: {
            bool flat = true;
            for (auto& x : j.a) if (x.type == Json::Arr || x.type == Json::Obj) flat = false;
            o += '[';
            for (size_t i = 0; i < j.a.size(); i++) { if (i) o += indent && flat ? ", " : ","; if (!flat) nl(level + 1); dumpTo(j.a[i], o, indent, level + 1); }
            if (!flat && !j.a.empty()) nl(level);
            o += ']';
            break;
        }
        case Json::Obj:
            o += '{';
            for (size_t i = 0; i < j.a.size(); i++) { if (i) o += ','; nl(level + 1); esc(j.k[i], o); o += indent ? ": " : ":"; dumpTo(j.a[i], o, indent, level + 1); }
            if (!j.a.empty()) nl(level);
            o += '}';
            break;
    }
}
}  // namespace

Json Json::parse(const std::string& text, std::string* err) {
    P ps{text.data(), text.data() + text.size(), {}};
    ps.len = (long)text.size();
    Json j;
    bool ok = ps.val(j, 0);
    if (ok) { ps.ws(); if (ps.p != ps.e) ok = ps.fail("結尾有多餘的內容"); }
    if (!ok) { if (err) *err = ps.err; return Json(); }
    if (err) err->clear();
    return j;
}
std::string Json::dump(int indent) const { std::string o; dumpTo(*this, o, indent, 0); return o; }

bool Json::load(const std::string& path, Json& out, std::string* err) {
    std::string t, e;
    if (!readFile(path, t)) { if (err) *err = "讀不到檔案 " + path; return false; }
    out = parse(t, &e);
    if (!e.empty()) {
        // 把「位置」換成第幾行，比較好找
        if (err) {
            size_t at = e.rfind("位置 "); long pos = at == std::string::npos ? 0 : atol(e.c_str() + at + strlen("位置 "));
            int line = 1; for (long i = 0; i < pos && i < (long)t.size(); i++) if (t[(size_t)i] == '\n') line++;
            *err = path + " 第 " + std::to_string(line) + " 行：" + e;
        }
        return false;
    }
    return true;
}

}  // namespace i2m
