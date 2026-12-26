// 小型 JSON（從 mooso-engine 移植）：物件保留鍵的順序、允許 // 註解與結尾逗號。
// 多了一件事：記得每個欄位有沒有被讀過、當成什麼讀，check 可以指出「寫了但引擎不認得」和「型別寫錯所以沒作用」的欄位。
#pragma once
#include <string>
#include <vector>

#include "math.h"

namespace i2m {

struct Json {
    enum Type : u8 { Null, Bool, Num, Str, Arr, Obj };
    Type type = Null;
    bool b = false;
    mutable bool used = false;                             // 有沒有被 operator[] 取過
    mutable u8 asked = 0;                                  // 被當成哪些型別讀過（1 << Type；1：型別對但內容不對，64：要數字但 true 也行，128：要 true／false 但數字也行）
    f64 n = 0;
    std::string s;
    std::vector<Json> a;                                   // 陣列的元素；物件的值
    std::vector<std::string> k;                            // 物件的鍵（和 a 一一對應）

    Json() {}
    Json(f64 v) : type(Num), n(v) {}
    Json(f32 v) : type(Num), n(v) {}
    Json(int v) : type(Num), n(v) {}
    Json(bool v) : type(Bool), b(v) {}
    Json(const char* v) : type(Str), s(v) {}
    Json(const std::string& v) : type(Str), s(v) {}
    static Json arr() { Json j; j.type = Arr; return j; }
    static Json obj() { Json j; j.type = Obj; return j; }
    static Json vec(Vec3 v) { Json j = arr(); j.a = {Json(v.x), Json(v.y), Json(v.z)}; return j; }

    bool isNull() const { return type == Null; }
    bool is(Type t) const { asked |= (u8)(1 << t); return type == t; }
    bool isObj() const { return is(Obj); }
    bool isArr() const { return is(Arr); }
    bool isNum() const { return is(Num); }
    bool isStr() const { return is(Str); }
    size_t size() const { return a.size(); }
    const Json& operator[](const char* key) const;         // 沒有這個鍵回 Null
    const Json& operator[](const std::string& key) const { return (*this)[key.c_str()]; }
    const Json& operator[](size_t i) const { static Json nul; asked |= 1 << Arr; if (i < a.size()) { a[i].used = true; return a[i]; } return nul; }
    const Json& operator[](int i) const { return (*this)[(size_t)i]; }
    bool has(const char* key) const { return !(*this)[key].isNull(); }
    Json& set(const std::string& key, const Json& v);      // 物件：設定或新增
    Json& push(const Json& v) { if (type != Arr) { type = Arr; a.clear(); } a.push_back(v); return a.back(); }

    f64 num(f64 d = 0) const { asked |= 1 << Num | 64; return type == Num ? n : type == Bool ? (b ? 1 : 0) : d; }
    f32 f(f32 d = 0) const { return (f32)num(d); }
    int i(int d = 0) const { return !is(Num) ? d : n >= -2147483648.0 && n < 4294967296.0 ? (int)(u32)(i64)n : n < 0 ? -2147483647 - 1 : 2147483647; }      // 2³¹ 到 2³² 之間轉成負的 int，(u32) 再轉回來還是原來的數（seed 常常這麼大）
    bool boolean(bool d = false) const { asked |= 1 << Bool | 128; return type == Bool ? b : type == Num ? n != 0 : d; }
    const std::string& str(const std::string& d = empty()) const { return is(Str) ? s : d; }
    Vec2 vec2(Vec2 d = Vec2()) const { if (!list(2)) return d; return Vec2(a[0].f(), a[1].f()); }
    Vec3 vec3(Vec3 d = Vec3()) const { if (list(3)) return Vec3(a[0].f(), a[1].f(), a[2].f()); return type == Num && is(Num) ? Vec3((f32)n) : d; }
    bool list(size_t n_) const { const bool ok = type == Arr && a.size() >= n_; asked |= ok || type != Arr ? 1 << Arr : 1; return ok; }
    Vec3 color(Vec3 d = Vec3(0.5f)) const;                 // "#rrggbb"（螢幕色）或 [r,g,b]（線性 0–1）→ 線性
    std::vector<Vec2> curve() const;                       // [[x,y],…]，或單一數字（常數）
    // 取物件的欄位，沒有就用預設值
    f32 f(const char* key, f32 d) const { return (*this)[key].f(d); }
    int i(const char* key, int d) const { return (*this)[key].i(d); }
    bool boolean(const char* key, bool d) const { return (*this)[key].boolean(d); }
    std::string str(const char* key, const std::string& d) const { return (*this)[key].str(d); }
    Vec3 color(const char* key, Vec3 d) const { return (*this)[key].color(d); }
    Vec3 vec3(const char* key, Vec3 d) const { return (*this)[key].vec3(d); }
    Vec2 vec2(const char* key, Vec2 d) const { return (*this)[key].vec2(d); }

    void markAll() const { used = true; asked = 0xFF; for (auto& x : a) x.markAll(); }      // 讀的人自己負責檢查裡面寫得對不對
    void unused(const std::string& path, std::vector<std::string>& out) const;    // 列出沒被讀過的欄位（// 開頭與 note 不算）
    void wrong(const std::string& path, std::vector<std::string>& out) const;     // 列出讀了但型別不對、所以沒有作用的欄位

    static Json parse(const std::string& text, std::string* err = nullptr);
    static bool load(const std::string& path, Json& out, std::string* err);
    std::string dump(int indent = 0) const;
    static const std::string& empty() { static std::string e; return e; }
};

}  // namespace i2m
