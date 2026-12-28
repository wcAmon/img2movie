// img2movie 核心：型別、亂數、雜湊、計時、平行迴圈。整個引擎只用 C++20 標準庫與 POSIX，沒有第三方函式庫。
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <map>
#include <string>
#include <vector>

namespace i2m {

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;
typedef float f32;
typedef double f64;

template <class T> constexpr T mmin(T a, T b) { return a < b ? a : b; }
template <class T> constexpr T mmax(T a, T b) { return a > b ? a : b; }
template <class T> constexpr T mclamp(T x, T lo, T hi) { return x < lo ? lo : x > hi ? hi : x; }

// 32 位元雜湊：程式化生成用它當「可重現的亂數」
constexpr u32 hash32(u32 x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
constexpr u32 hash2(u32 a, u32 b) { return hash32(a * 0x9e3779b9U + hash32(b + 0x85ebca6bU)); }
constexpr u32 hash3(u32 a, u32 b, u32 c) { return hash2(hash2(a, b), c); }
u32 crc32(const void* p, size_t n);                                           // 和 PNG、zip 用的同一種
inline u32 hashStr(const std::string& s) { u32 h = 2166136261U; for (char c : s) { h ^= (u8)c; h *= 16777619U; } return h; }
constexpr f32 hashf(u32 h) { return (f32)(h >> 8) * (1.0f / 16777216.0f); }

// PCG32
struct Rng {
    u64 s = 0x853c49e6748fea9bULL, inc = 0xda3e39cb94b95bdbULL;
    Rng() {}
    explicit Rng(u64 seed, u64 seq = 1) { s = 0; inc = (seq << 1) | 1; next(); s += seed; next(); }
    u32 next() {
        u64 o = s;
        s = o * 6364136223846793005ULL + inc;
        u32 x = (u32)(((o >> 18) ^ o) >> 27), r = (u32)(o >> 59);
        return (x >> r) | (x << ((32 - r) & 31));
    }
    f32 f() { return (f32)(next() >> 8) * (1.0f / 16777216.0f); }                     // [0,1)
    f32 range(f32 a, f32 b) { return a + (b - a) * f(); }
    f32 sgn() { return f() * 2 - 1; }                                                   // [-1,1)
    f32 gauss() { f32 u = mmax(f(), 1e-7f), v = f(); return sqrtf(-2 * logf(u)) * cosf(6.2831853f * v); }
    i32 irange(i32 a, i32 b) { return a + (i32)(next() % (u32)(b - a + 1)); }           // 含兩端
    bool chance(f32 p) { return f() < p; }
};

f64 nowSec();
// 把 [0,n) 分給所有執行緒；grain＝一次拿幾個。可以巢狀呼叫（內層就地執行）
void parallelFor(size_t n, const std::function<void(size_t)>& fn, size_t grain = 1);
int threadCount();
void setThreadCount(int n);

// 訊息：一般訊息走 stderr，stdout 留給機器讀的輸出
extern bool gVerbose; extern FILE* gLog;
void logf_(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#define LOG(...) ::i2m::logf_(__VA_ARGS__)
#define VLOG(...) do { if (::i2m::gVerbose) ::i2m::logf_(__VA_ARGS__); } while (0)
std::string strf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

bool readFile(const std::string& path, std::string& out);
bool writeFile(const std::string& path, const void* data, size_t n);
inline bool writeFile(const std::string& path, const std::string& s) { return writeFile(path, s.data(), s.size()); }
bool fileExists(const std::string& path);
std::string dirOf(const std::string& path);
std::string joinPath(const std::string& a, const std::string& b);
bool makeDirs(const std::string& path);
std::string dataHash(const void* d, size_t n);                                // 一段位元組的雜湊（16 個十六進位字）
// 這個物件活著的時候，整個程式讀過哪些檔案、內容的雜湊是多少（讀不到的記成空的）
struct FileLog { std::map<std::string, std::string> seen; FileLog(); ~FileLog(); std::map<std::string, std::string> all() const; FileLog(const FileLog&) = delete; FileLog& operator=(const FileLog&) = delete; };
std::string fileHash(const std::string& path);                                // 內容的雜湊（16 個十六進位字）；讀不到＝空字串
void touchFile(const std::string& path);                                      // 把時間改成現在（快取：剛用過）
// 快取的整理：dir 底下結尾是 ext 的東西（檔案，或 ext 空白時的整個子資料夾）超過 maxBytes 就從最久沒用的開始刪；minAge 秒內用過的不刪
size_t trimCache(const std::string& dir, const std::vector<std::string>& ext, u64 maxBytes, f64 minAge = 3600);

}  // namespace i2m
