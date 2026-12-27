// 熵編碼：自適應的二元區間編碼（和 LZMA 同一類）。每個「問題」有自己的模型，邊用邊學它多常是 0。
// 編碼端（Enc）和解碼端（Dec）長得一樣：同一段樣板程式，寫的時候把值傳進去、讀的時候把值拿出來，兩邊不可能走樣。
// 只用整數運算，所以 Linux、Mac 和瀏覽器（WebAssembly）解出來一個位元都不差。
// 解碼端拿到的可能是壞掉的、別人亂做的檔：每一種個數都要有上限（一個位元組最多代表七千多個是非題，光看檔案多大擋不住），加起來的數用 sum，浮點數用 sane 看過。
#pragma once
#include "../core/base.h"

namespace i2m {

struct Bit {                                                                  // 一個是非題：p＝「是 0」的機率（16 位元），n＝看過幾次（剛開始學得快）
    u16 p = 1 << 15, n = 0;
    void learn(u32 v) { static const int LIM = 40; const i32 d = (v ? 0 : 65535) - (i32)p; p = (u16)mclamp((i32)p + d * 2 / (2 * n + 3), 48, 65535 - 48); if (n < LIM) n++; }
};
struct Enc {
    static constexpr bool W = true; static constexpr bool dry() { return false; }
    std::string out; u64 low = 0, pend = 1; u32 range = ~0u; u8 cache = 0;
    void shift() { if ((u32)low < 0xFF000000u || (low >> 32)) { u8 k = cache; do { out.push_back((char)(u8)(k + (u8)(low >> 32))); k = 0xFF; } while (--pend); cache = (u8)(low >> 24); } pend++; low = (low & 0x00FFFFFFu) << 8; }
    u32 bit(Bit& b, u32 v) { const u32 m = (range >> 16) * b.p; if (!v) range = m; else { low += m; range -= m; } b.learn(v); while (range < (1u << 24)) { range <<= 8; shift(); } return v; }
    u32 raw(u32 v, int n) { while (n-- > 0) { range >>= 1; if ((v >> n) & 1) low += range; while (range < (1u << 24)) { range <<= 8; shift(); } } return v; }
    std::string done() { for (int i = 0; i < 5; i++) shift(); size_t e = out.size(); while (e > 1 && out[e - 1] == 0) e--; return out.substr(1, e - 1); }      // 第一個位元組永遠是 0；尾巴的 0 解碼端會自己補
};
struct Dec {
    static constexpr bool W = false;
    const u8 *p, *e; u32 range = ~0u, code = 0, over = 0;                     // over：資料用完之後又多讀了幾個位元組
    Dec(const void* d, size_t n) : p((const u8*)d), e(p + n) { for (int i = 0; i < 4; i++) code = code << 8 | next(); }
    u32 next() { if (p < e) return *p++; over++; return 0; }
    bool dry() const { return over > 4096; }                                  // 好的一包最多多讀十幾個（尾巴的 0 沒有存）；多讀這麼多，後面全是憑空來的
    u32 bit(Bit& b, u32) { const u32 m = (range >> 16) * b.p; u32 v; if (code < m) { range = m; v = 0; } else { code -= m; range -= m; v = 1; } b.learn(v); while (range < (1u << 24)) { range <<= 8; code = code << 8 | next(); } return v; }
    u32 raw(u32, int n) { u32 v = 0; while (n-- > 0) { range >>= 1; const u32 b = code >= range; if (b) code -= range; v = v << 1 | b; while (range < (1u << 24)) { range <<= 8; code = code << 8 | next(); } } return v; }
};

inline i32 sum(i32 a, i32 b) { return (i32)mclamp<i64>((i64)a + b, -(1 << 28), 1 << 28); }      // 一筆接一筆加上去的數：好的資料遠遠到不了兩億多，壞的停在那裡，不會溢位
inline bool sane(f32 v, f32 most = 1e6f) { return fabsf(v) <= most; }         // NaN 和無限大也不行

template <class C> u32 raw32(C& c, u32 v) { const u32 h = c.raw(v >> 16, 16); return h << 16 | c.raw(v & 0xffff, 16); }      // 先後順序要固定，所以分兩句寫
// 有號整數：是不是 0 → 正負 → 有幾位（一位一題）→ 最高兩位各自學、其餘照抄。小的數字便宜，偶爾一個大的也不會太貴
struct Num {
    Bit z, s, e[24], m[24][3];
    template <class C> i32 io(C& c, i32 v = 0) {
        if (!c.bit(z, v != 0)) return 0;
        const bool neg = c.bit(s, v < 0); const u32 a = (u32)(v < 0 ? -(i64)v : v); return neg ? -(i32)mag(c, a) : (i32)mag(c, a);
    }
    template <class C> u32 mag(C& c, u32 a) {                                 // a ≥ 1
        int k = 0; if constexpr (C::W) { const int K = 31 - __builtin_clz(a); while (k < 23 && c.bit(e[k], k < K)) k++; } else while (k < 23 && c.bit(e[k], 0)) k++;
        u32 r = 1; int at = k; u32 h = 0;
        for (int q = 0; q < 2 && at > 0; q++) { at--; const u32 b = c.bit(m[k][q ? 1 + h : 0], (a >> at) & 1); h = b; r = r << 1 | b; }
        return at > 0 ? r << at | (c.raw(a & ((1u << at) - 1), at) & ((1u << at) - 1)) : r;
    }
};
// 0..2^N-1 的符號：二元樹，每個節點自己學
template <int N> struct Sym { Bit b[1 << N]; template <class C> u32 io(C& c, u32 v = 0) { u32 k = 1; for (int i = N - 1; i >= 0; i--) k = k << 1 | c.bit(b[k], (v >> i) & 1); return k - (1u << N); } };

}  // namespace i2m
