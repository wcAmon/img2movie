// 位元組 ↔ 文字、內容的雜湊。前半（到「以下只有頁面用」為止）頁面和 server.js 用同一份，匯出時整段抄進 server.js。
//   房間的訊息和資料庫存文字最省事：4 個位元組寫成 5 個字（85 進位，用的字在 JSON 裡都不必跳脫）。
//   一包切成一列一列，一列 4000 個字＝3200 個位元組：上傳時剛好放進一則訊息（4 KiB），下載時三列一則（12 KiB）。
//   雜湊和引擎的 pieceName 一樣：SHA-1 的前 12 個位元組，寫成 24 個十六進位字。3200＝50 個 64，所以可以一列一列接著算。
export const ROW = 3200, FORMAT = 2;                                    // FORMAT：場景資料是第幾版，和 engine/live/format.h 同一個數字
export const TEXT = /^[0-9A-Za-z!#%()*+\-./:;=?@[\]^_{|}~]*$/, HASH = /^[0-9a-f]{24}$/;
export const rowsOf = (bytes) => Math.ceil(bytes / ROW), sizeOf = (bytes, seq) => Math.min(ROW, bytes - seq * ROW);      // 一包幾列、第 seq 列幾個位元組
export const wideOf = (n) => (n >> 2) * 5 + (n & 3 ? (n & 3) + 1 : 0);                                                  // n 個位元組寫成幾個字

// 一次回答裝得下哪幾列：一則訊息最多 12 KiB、一次最多 64 KiB（平台的上限）。頁面要東西和伺服器回答用同一個算法，每一次才剛好裝滿
export const OUT = 12280, ALL = 65536;
export function crate(left = ALL) { let size = 48, sent = 0; return (w) => { w += 40; const next = size + w > OUT, s = next ? 48 : size, t = next ? sent + size + 64 : sent; if (t + s + w + 64 > left) return false; size = s + w; sent = t; return true; }; }

// ── 以下只有頁面用 ── 平台跑 server.js 的引擎很慢（沒有即時編譯），算一列的雜湊就要四十毫秒以上：核對內容是頁面的事，上傳前、下載後各一次
const CHARS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#%()*+-./:;=?@[]^_{|}~", CODE = new Uint8Array(128), W80 = new Int32Array(80);
for (let i = 0; i < 85; i++) CODE[CHARS.charCodeAt(i)] = i;
export function toText(b) {
  const n = b.length, o = new Uint8Array(wideOf(n) + 4); let k = 0;
  for (let i = 0; i < n; i += 4) {
    let v = ((b[i] << 24) | ((b[i + 1] | 0) << 16) | ((b[i + 2] | 0) << 8) | (b[i + 3] | 0)) >>> 0;
    for (let j = 4; j >= 0; j--) { const d = v % 85; o[k + j] = CHARS.charCodeAt(d); v = (v - d) / 85; }
    k += 5;
  }
  let s = ""; for (let i = 0, w = wideOf(n); i < w; i += 4000) s += String.fromCharCode.apply(null, o.subarray(i, Math.min(w, i + 4000))); return s;
}
export function toBytes(s, out, at) {
  const code = CODE, n = s.length, whole = n - n % 5; let k = at, i = 0;
  for (; i < whole; i += 5) { const v = (((code[s.charCodeAt(i) & 127] * 85 + code[s.charCodeAt(i + 1) & 127]) * 85 + code[s.charCodeAt(i + 2) & 127]) * 85 + code[s.charCodeAt(i + 3) & 127]) * 85 + code[s.charCodeAt(i + 4) & 127]; out[k++] = v >>> 24; out[k++] = v >>> 16; out[k++] = v >>> 8; out[k++] = v; }
  if (i < n) { let v = 0; for (let j = 0; j < 5; j++) v = v * 85 + (i + j < n ? code[s.charCodeAt(i + j) & 127] : 84); for (let j = 0; j < n - i - 1; j++) out[k++] = v >>> (24 - 8 * j); }
  return k - at;
}

export const shaNew = () => ({ h: [0x67452301, 0xefcdab89 | 0, 0x98badcfe | 0, 0x10325476, 0xc3d2e1f0 | 0], n: 0 });
export function shaAdd(S, b, from, to) {                                      // from 到 to 要是 64 的倍數
  const w = W80, H = S.h; let h0 = H[0], h1 = H[1], h2 = H[2], h3 = H[3], h4 = H[4];
  for (let o = from; o < to; o += 64) {
    for (let i = 0, p = o; i < 16; i++, p += 4) w[i] = (b[p] << 24) | (b[p + 1] << 16) | (b[p + 2] << 8) | b[p + 3];
    for (let i = 16; i < 80; i++) { const x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]; w[i] = (x << 1) | (x >>> 31); }
    let a = h0, c = h1, d = h2, e = h3, f = h4;
    for (let i = 0; i < 80; i++) { const g = i < 20 ? ((c & d) | (~c & e)) + 0x5a827999 : i < 40 ? (c ^ d ^ e) + 0x6ed9eba1 : i < 60 ? ((c & d) | (c & e) | (d & e)) + 0x8f1bbcdc : (c ^ d ^ e) + 0xca62c1d6, t = (((a << 5) | (a >>> 27)) + g + f + w[i]) | 0; f = e; e = d; d = (c << 30) | (c >>> 2); c = a; a = t; }
    h0 = (h0 + a) | 0; h1 = (h1 + c) | 0; h2 = (h2 + d) | 0; h3 = (h3 + e) | 0; h4 = (h4 + f) | 0;
  }
  H[0] = h0; H[1] = h1; H[2] = h2; H[3] = h3; H[4] = h4; S.n += to - from;
}
export function shaEnd(S, b, from, to) {                                      // 最後一段：補齊、結束，回傳名字
  const whole = from + ((to - from) >> 6 << 6); shaAdd(S, b, from, whole); const r = to - whole, n = S.n + r, t = new Uint8Array(r < 56 ? 64 : 128); for (let i = 0; i < r; i++) t[i] = b[whole + i]; t[r] = 128;
  const L = t.length, hi = Math.floor(n / 0x20000000), lo = (n << 3) >>> 0; for (let i = 0; i < 4; i++) { t[L - 8 + i] = hi >>> (24 - 8 * i); t[L - 4 + i] = lo >>> (24 - 8 * i); } shaAdd(S, t, 0, L);
  let s = ""; for (let i = 0; i < 3; i++) s += (S.h[i] >>> 0).toString(16).padStart(8, "0"); return s;
}
export const nameOf = (b) => shaEnd(shaNew(), b, 0, b.length);
