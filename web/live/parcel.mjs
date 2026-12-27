// 讀 .i2m：一個場景一個檔（格式寫在 engine/live/parcel.h）。先只讀目錄，每一包要用的時候才從檔案切出來，所以檔案再大也不佔記憶體。
//   const P = await openParcel(檔案);
//   P.dir 目錄（id、title、meta、list、pieces）、P.raw 目錄的原始位元組（上傳時原封不動送出去）、P.blob(雜湊) 那一包、P.bytes 全部幾個位元組
//   檔案是別人給的：代號、雜湊、大小都檢查過才回傳；其他的文字（名稱、說明）要當成文字顯示，不能當成網頁
//   P.from 直接交給 open({ from: P.from })，上傳前就能先看
export const FORMAT = 2;      // 場景資料是第幾版：和 engine/live/format.h 同一個數字
export const LIMIT = { head: 2 << 20, piece: 4 << 20, count: 8000 };
const no = (why) => { throw new Error(why); };
export async function openParcel(file) {
  const h = new DataView(await file.slice(0, 8).arrayBuffer()); if (h.byteLength < 8 || h.getUint32(0) !== 0x49324d31) no("這不是 .i2m 檔"); const n = h.getUint32(4, true); if (n > LIMIT.head) no("檔案的目錄太大");
  const raw = await file.slice(8, 8 + n).arrayBuffer(); if (raw.byteLength !== n) no("檔案不完整（目錄沒有結尾）"); let dir; try { dir = JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(raw)); } catch { no("檔案的目錄看不懂"); }
  if (!dir || dir.v !== 1) no("這個檔是比較新的格式，請更新程式"); if (typeof dir.id !== "string" || !/^[a-z0-9][a-z0-9-]{0,39}$/.test(dir.id) || typeof dir.title !== "string") no("檔案的目錄不對（場景的代號只能用小寫英文、數字和減號）"); if (!Array.isArray(dir.pieces) || !dir.list || !Array.isArray(dir.list.pieces) || dir.pieces.length > LIMIT.count) no("檔案的目錄少了東西"); if (dir.list.format !== FORMAT) no(dir.list.format > FORMAT ? "這個場景的格式比較新，請先更新這裡的程式" : "這個場景是舊版打包的：用現在的 img2movie 重新 pack、export scene 一次");
  const at = new Map(), whole = (x, lo, hi) => Number.isInteger(x) && x >= lo && x <= hi; let p = 8 + n; for (const q of dir.pieces) { const [name, bytes] = Array.isArray(q) ? q : []; if (typeof name !== "string" || !/^[0-9a-f]{24}$/.test(name) || !whole(bytes, 1, LIMIT.piece) || at.has(name)) no("有一包的名字或大小不對"); at.set(name, [p, bytes]); p += bytes; } if (p !== file.size) no("檔案不完整（大小和目錄寫的對不上）");
  const L = dir.list; if (!L.pieces.length || L.pieces.length > LIMIT.count || !whole(L.first ?? 0, 0, L.pieces.length)) no("檔案的目錄不對（場景是空的，或第一眼要幾包寫錯了）"); for (const q of L.pieces) { if (!Array.isArray(q) || !at.has(q[3]) || at.get(q[3])[1] !== q[4]) no("場景用到的包沒有全部在檔案裡"); if (!whole(q[0], 0, 0xffffffff) || !whole(q[1], 0, 0xffffffff)) no("有一包是第幾種、第幾個寫得不對"); }
  const blob = (name) => { const a = at.get(name); return a ? file.slice(a[0], a[0] + a[1]) : no("檔案裡沒有這一包"); };
  return { dir, raw, bytes: file.size - 8 - n, blob, from: { list: async () => dir.list, piece: (q) => blob(q[3]).arrayBuffer() } };
}
// 內容的雜湊（和引擎的 pieceName 一樣：SHA-1 的前 12 個位元組）。沒加密的 http 網頁沒有 crypto.subtle，就自己算
export async function hashOf(data) {
  const b = new Uint8Array(data), hex = (u) => [...u.subarray(0, 12)].map((x) => x.toString(16).padStart(2, "0")).join(""); if (globalThis.crypto?.subtle) return hex(new Uint8Array(await crypto.subtle.digest("SHA-1", b)));
  const L = (b.length + 72) >> 6 << 6, m = new Uint8Array(L), v = new DataView(m.buffer), w = new Int32Array(80), H = [0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0], rol = (x, n) => x << n | x >>> 32 - n; m.set(b); m[b.length] = 128; v.setUint32(L - 8, Math.floor(b.length / 2 ** 29)); v.setUint32(L - 4, b.length << 3);
  for (let o = 0; o < L; o += 64) { for (let i = 0; i < 80; i++) w[i] = i < 16 ? v.getInt32(o + i * 4) : rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1); let [a, c, d, e, f] = H; for (let i = 0; i < 80; i++) { const g = i < 20 ? (c & d | ~c & e) + 0x5a827999 : i < 40 ? (c ^ d ^ e) + 0x6ed9eba1 : i < 60 ? (c & d | c & e | d & e) + 0x8f1bbcdc : (c ^ d ^ e) + 0xca62c1d6, t = rol(a, 5) + g + f + w[i] | 0; f = e; e = d; d = rol(c, 30); c = a; a = t; } [a, c, d, e, f].forEach((x, i) => { H[i] = H[i] + x | 0; }); }
  const r = new DataView(new ArrayBuffer(20)); H.forEach((x, i) => r.setInt32(i * 4, x)); return hex(new Uint8Array(r.buffer));
}
