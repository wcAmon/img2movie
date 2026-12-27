#include "auth.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

namespace i2m {
namespace {

inline u32 ror(u32 x, int n) { return x >> n | x << (32 - n); }
inline u32 rol(u32 x, int n) { return x << n | x >> (32 - n); }

struct Sha {                                                                  // SHA-256：一段一段餵
    u32 h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}; u8 b[64]; size_t have = 0; u64 all = 0;
    void block(const u8* p) {
        static const u32 K[64] = {0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        u32 w[64], v[8]; for (int i = 0; i < 16; i++) w[i] = (u32)p[i * 4] << 24 | (u32)p[i * 4 + 1] << 16 | (u32)p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(v, h, sizeof v);
        for (int i = 0; i < 64; i++) { const u32 a = v[7] + (ror(v[4], 6) ^ ror(v[4], 11) ^ ror(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], c = (ror(v[0], 2) ^ ror(v[0], 13) ^ ror(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2])); v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + a; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = a + c; }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    void add(const void* d, size_t n) { const u8* p = (const u8*)d; all += n; while (n) { if (!have && n >= 64) { block(p); p += 64; n -= 64; continue; } const size_t k = mmin(n, (size_t)64 - have); memcpy(b + have, p, k); have += k; p += k; n -= k; if (have == 64) { block(b); have = 0; } } }
    void end(u8 out[32]) { const u64 bits = all * 8; u8 t[72] = {0x80}; const size_t pad = (have < 56 ? 56 : 120) - have; for (int i = 0; i < 8; i++) t[pad + (size_t)i] = (u8)(bits >> (56 - 8 * i)); add(t, pad + 8); for (int i = 0; i < 32; i++) out[i] = (u8)(h[i / 4] >> (24 - 8 * (i % 4))); }
};
struct Mac {                                                                  // HMAC：鑰匙先吃進去，之後每次從這個狀態接著算（PBKDF2 要算很多次）
    Sha in, out;
    explicit Mac(const std::string& key) { u8 k[64] = {}, a[64], b[64]; if (key.size() > 64) { Sha s; s.add(key.data(), key.size()); s.end(k); } else memcpy(k, key.data(), key.size()); for (int i = 0; i < 64; i++) { a[i] = k[i] ^ 0x36; b[i] = k[i] ^ 0x5c; } in.add(a, 64); out.add(b, 64); }
    void sum(const void* d, size_t n, const void* e, size_t m, u8 r[32]) const { Sha i = in, o = out; i.add(d, n); if (m) i.add(e, m); i.end(r); o.add(r, 32); o.end(r); }
};

void salsa8(u32 x[16]) {                                                      // RFC 7914 §3
    u32 z[16]; memcpy(z, x, 64); auto q = [&](int a, int b, int c, int d) { z[b] ^= rol(z[a] + z[d], 7); z[c] ^= rol(z[b] + z[a], 9); z[d] ^= rol(z[c] + z[b], 13); z[a] ^= rol(z[d] + z[c], 18); };
    for (int i = 0; i < 4; i++) { q(0, 4, 8, 12); q(5, 9, 13, 1); q(10, 14, 2, 6); q(15, 3, 7, 11); q(0, 1, 2, 3); q(5, 6, 7, 4); q(10, 11, 8, 9); q(15, 12, 13, 14); } for (int i = 0; i < 16; i++) x[i] += z[i];
}
void blockMix(const u32* in, u32* out, u32 r) {                               // §4：2r 塊，偶數的放前半、奇數的放後半
    u32 x[16]; memcpy(x, in + (2 * r - 1) * 16, 64); for (u32 i = 0; i < 2 * r; i++) { for (int k = 0; k < 16; k++) x[k] ^= in[i * 16 + (u32)k]; salsa8(x); memcpy(out + (i / 2 + (i & 1) * r) * 16, x, 64); }
}
void roMix(u32* b, u32 r, u32 N, u32* V, u32* t) {                            // §5
    const u32 n = 32 * r; u32 *x = b, *y = t; for (u32 i = 0; i < N; i++) { memcpy(V + (size_t)i * n, x, n * 4); blockMix(x, y, r); std::swap(x, y); }
    for (u32 i = 0; i < N; i++) { const u32* v = V + (size_t)(x[(2 * r - 1) * 16] & (N - 1)) * n; for (u32 k = 0; k < n; k++) x[k] ^= v[k]; blockMix(x, y, r); std::swap(x, y); } if (x != b) memcpy(b, x, n * 4);
}

}  // namespace

std::string sha256(const std::string& s) { Sha h; h.add(s.data(), s.size()); std::string o(32, 0); h.end((u8*)&o[0]); return o; }
std::string hmac256(const std::string& key, const std::string& s) { std::string o(32, 0); Mac(key).sum(s.data(), s.size(), nullptr, 0, (u8*)&o[0]); return o; }
std::string pbkdf2(const std::string& pass, const std::string& salt, u32 rounds, size_t n) {
    const Mac m(pass); std::string o; for (u32 i = 1; o.size() < n; i++) { const u8 be[4] = {(u8)(i >> 24), (u8)(i >> 16), (u8)(i >> 8), (u8)i}; u8 u[32], t[32]; m.sum(salt.data(), salt.size(), be, 4, u); memcpy(t, u, 32); for (u32 k = 1; k < rounds; k++) { m.sum(u, 32, nullptr, 0, u); for (int j = 0; j < 32; j++) t[j] ^= u[j]; } o.append((const char*)t, mmin((size_t)32, n - o.size())); }
    return o;
}
std::string scrypt(const std::string& pass, const std::string& salt, u32 logN, u32 r, u32 p, size_t n) {
    if (logN < 1 || logN > 20 || r < 1 || r > 32 || p < 1 || p > 64) return ""; const u32 N = 1u << logN; const size_t words = 32 * (size_t)r; u32* V = (u32*)malloc((size_t)N * words * 4); if (!V) return "";
    const std::string b = pbkdf2(pass, salt, 1, (size_t)p * 128 * r); std::vector<u32> x(b.size() / 4), t(words); for (size_t i = 0; i < x.size(); i++) x[i] = (u32)(u8)b[i * 4] | (u32)(u8)b[i * 4 + 1] << 8 | (u32)(u8)b[i * 4 + 2] << 16 | (u32)(u8)b[i * 4 + 3] << 24;
    for (u32 i = 0; i < p; i++) roMix(&x[i * words], r, N, V, t.data()); free(V); std::string c(b.size(), 0); for (size_t i = 0; i < c.size(); i++) c[i] = (char)(x[i / 4] >> (8 * (i % 4))); return pbkdf2(pass, c, 1, n);
}
std::string randomBytes(size_t n) {
    std::string o(n, 0); size_t at = 0; const int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC); while (fd >= 0 && at < n) { const ssize_t k = ::read(fd, &o[at], n - at); if (k <= 0) break; at += (size_t)k; } if (fd >= 0) ::close(fd);
    if (at < n) { fprintf(stderr, "拿不到作業系統的亂數（/dev/urandom），不能安全地繼續\n"); abort(); } return o;
}
std::string hexOf(const std::string& s) { static const char* H = "0123456789abcdef"; std::string o; for (char c : s) { o += H[(u8)c >> 4]; o += H[(u8)c & 15]; } return o; }
bool unhex(const std::string& s, std::string& out) { out.clear(); if (s.size() % 2) return false; auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }; for (size_t i = 0; i < s.size(); i += 2) { const int a = v(s[i]), b = v(s[i + 1]); if (a < 0 || b < 0) return false; out += (char)(a * 16 + b); } return true; }
bool sameBytes(const std::string& a, const std::string& b) { if (a.size() != b.size()) return false; volatile u8 d = 0; for (size_t i = 0; i < a.size(); i++) d = (u8)(d | (a[i] ^ b[i])); return d == 0; }

std::string makePass(const std::string& pass) { const std::string salt = randomBytes(16); return "scrypt$15$8$3$" + hexOf(salt) + "$" + hexOf(scrypt(pass, salt, 15, 8, 3, 32)); }
bool checkPass(const std::string& pass, const std::string& saved) {
    std::vector<std::string> f; for (size_t i = 0;;) { const size_t e = saved.find('$', i); f.push_back(saved.substr(i, e == std::string::npos ? e : e - i)); if (e == std::string::npos) break; i = e + 1; }
    std::string salt, want; if (f.size() != 6 || f[0] != "scrypt" || !unhex(f[4], salt) || !unhex(f[5], want) || want.size() != 32) return false; return sameBytes(scrypt(pass, salt, (u32)atoi(f[1].c_str()), (u32)atoi(f[2].c_str()), (u32)atoi(f[3].c_str()), 32), want);
}
namespace {
// 最常被猜的字。比對之前先轉小寫、把 @ 0 1 3 $ 5 7 這些代替的寫法換回字母，所以 P@ssw0rd 也認得
const char* COMMON[] = {"password", "passwort", "passwd", "passcode", "pass", "qwerty", "qwertz", "azerty", "asdfgh", "zxcvbn", "iloveyou", "ilove", "loveyou", "lovely", "woaini", "letmein", "welcome", "admin", "administrator", "root", "login", "master", "secret", "default", "changeme", "guest", "test", "user",
    "monkey", "dragon", "football", "baseball", "basketball", "soccer", "sunshine", "princess", "superman", "batman", "pokemon", "starwars", "shadow", "michael", "jennifer", "jordan", "jessica", "charlie", "hello", "freedom", "whatever", "trustno", "computer", "internet", "samsung", "google", "facebook", "iphone", "android", "windows", "summer", "winter", "spring", "autumn", "january", "december",
    "money", "love", "baby", "angel", "flower", "happy", "lucky", "family", "friend", "god", "taiwan", "taipei", "china", "hongkong", "japan", "movie", "cinema", "film", "video", "scene", "site", "website", "server", "nomen", "img", "abc", "xyz"};
int at(char c, int& row) { static const char* K[] = {"`1234567890-=", "\tqwertyuiop[]", "\tasdfghjkl;'", "\tzxcvbnm,./"}; for (row = 0; row < 4; row++) if (const char* p = strchr(K[row], c)) return (int)(p - K[row]); return -9; }      // 鍵盤上第幾排、第幾個
bool follows(char a, char b) {      // 看到前一個字就猜得到下一個：一樣的、連續的、鍵盤上隔壁的
    if (a == b || (isalnum((u8)a) && isalnum((u8)b) && (b - a == 1 || a - b == 1)) || (a == '9' && b == '0') || (a == '0' && b == '9')) return true; int r, q; const int x = at(a, r), y = at(b, q); return x >= 0 && y >= 0 && abs(x - y) + abs(r - q) <= 1; }
}  // namespace

// 真正要猜的有幾個字：常見的字、年份、重複的、連續的、照鍵盤順序的，整串只算一個
std::string weakPass(const std::string& s) {
    size_t n = 0; for (char c : s) n += ((u8)c & 0xC0) != 0x80; if (n < 10) return "密碼至少要 10 個字"; if (s.size() > 200) return "密碼太長（最多 200 個位元組）";
    std::string low, plain; for (char c : s) { if (c >= 'A' && c <= 'Z') c = (char)(c + 32); low += c; static const char *A = "@430!1$57", *B = "aaeoiisst"; const char* k = c ? strchr(A, c) : nullptr; plain += k ? B[k - A] : c; }
    size_t left = 0, run = 0; std::string word; char last = 0;
    for (size_t i = 0; i < low.size();) {
        size_t hit = 0; for (const char* w : COMMON) { const size_t m = strlen(w); if (m > hit && (low.compare(i, m, w) == 0 || plain.compare(i, m, w) == 0)) hit = m; } if (hit) { if (hit > word.size()) word = s.substr(i, hit); left++; i += hit; last = 0; continue; }
        if (i + 4 <= low.size() && (low.compare(i, 2, "19") == 0 || low.compare(i, 2, "20") == 0) && isdigit((u8)low[i + 2]) && isdigit((u8)low[i + 3])) { left++; i += 4; last = 0; continue; }      // 年份
        const char c = low[i]; if ((u8)c >= 0x80) { size_t m = 1; while (i + m < low.size() && ((u8)low[i + m] & 0xC0) == 0x80) m++; const size_t was = low.rfind(low.substr(i, m), i ? i - 1 : 0); left += !i || was == std::string::npos; i += m; last = 0; continue; }      // 中文等等：同一個字只算一次
        if (last && follows(last, c)) run++; else { size_t again = 0; for (size_t m = 2; m <= 6 && !again; m++) if (i >= m && i + m <= low.size() && low.compare(i, m, low, i - m, m) == 0) again = m; if (again) { run += again; i += again; last = low[i - 1]; continue; } left++; }      // abab、123abc123abc：重複前面剛出現過的一小段
        last = c; i++;
    }
    if (left >= 7) return ""; if (!word.empty()) return "密碼太好猜：「" + word + "」是最常被猜的字，加上數字或換幾個字母也一樣。用幾個不相干的詞接起來最好記，例如四個詞";
    if (run >= 3) return "密碼太好猜：重複的字（aaaa）、連續的字（1234、abcd）和鍵盤上隔壁的字（qwer）整串只算一個。用幾個不相干的詞接起來最好記，例如四個詞"; return "密碼太好猜：用到的字太少。用幾個不相干的詞接起來最好記，例如四個詞";
}

void Guard::miss(const std::string& ip, f64 now) {
    if (who.size() > 20000) for (auto it = who.begin(); it != who.end();) it = !it->second.known && it->second.until < now && it->second.last < now - 3600 ? who.erase(it) : std::next(it);
    if (who.size() > 100000) for (auto it = who.begin(); it != who.end();) it = it->second.known ? std::next(it) : who.erase(it);      // 真的有十萬個位址在猜：記不下就重來，擋不擋得住要靠密碼夠長
    Who& w = who[netOf(ip)]; if (w.last < now - 3600) w.bad = 0; w.last = now; if (++w.bad >= 5) w.until = now + mmin(900.0, 30.0 * (f64)(1 << mmin(w.bad - 5, 5)));      // 一小時沒有再錯就重新算
    Who& r = who["圈" + netOf(ip, true)]; if (r.last < now - 3600) r.bad = 0; r.last = now; r.bad++;
}
void Guard::undo(const std::string& ip) { for (const std::string& k : {netOf(ip), "圈" + netOf(ip, true)}) { const auto it = who.find(k); if (it != who.end() && it->second.bad > 0) { it->second.bad--; if (it->second.bad < 5) it->second.until = 0; } } }
i64 Guard::rank(const std::string& ip) const { const auto a = who.find(netOf(ip)), b = who.find("圈" + netOf(ip, true)); if (a != who.end() && a->second.known && a->second.bad < 5) return -1; return (a == who.end() ? 0 : (i64)a->second.bad * 1000) + (b == who.end() ? 0 : b->second.bad); }

}  // namespace i2m
