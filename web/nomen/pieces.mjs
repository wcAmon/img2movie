// 收場景的內容：一包切成好幾列，一次問很多列（伺服器一次最多回 64 KiB），到齊了核對雜湊才交出去。
import { ROW, rowsOf, sizeOf, wideOf, toBytes, nameOf, crate, ALL } from "./code.mjs"; import { ask, source, poke, on, tell } from "./net.mjs";
const want = new Map(), LEAST = 13000;                                        // LEAST：至少要一則訊息裝得滿
export const got = { bytes: 0, asked: 0 }, spare = new Map();                  // spare：還沒有人要、伺服器就先送來的（封面、第一眼的開頭）

export function piece(h, bytes, rank = 1) {
  let w = want.get(h); if (w) { if (rank < w.rank) { w.rank = rank; poke(); } return w.p; } const rows = rowsOf(bytes); w = { h, bytes, rank, rows, at: 0, left: rows, buf: new Uint8Array(bytes + 4), got: new Uint8Array(rows), bad: 0, none: 0 };
  w.p = new Promise((ok, no) => { w.ok = ok; w.no = no; }); w.p.catch(() => {}); want.set(h, w); const S = spare.get(h); if (S) { spare.delete(h); for (const [s, d] of S) place(w, s, d); } poke(); return w.p;
}
export const early = (m) => { let at = 0; for (const [h, s, n] of m.r) { if (want.has(h)) place(want.get(h), s, m.d.slice(at, at + n)); else if (spare.size < 60) { if (!spare.has(h)) spare.set(h, []); const S = spare.get(h); if (!S.some((x) => x[0] === s)) S.push([s, m.d.slice(at, at + n)]); } at += n; } }; on("free", early);      // 每次重新連上，前面幾張封面都會再送一次：已經有的那一列不再留一份
const drop = (w, e) => { want.delete(w.h); w.no(e); };
export const forget = (rank, but) => { for (const w of [...want.values()]) if (w.rank === rank && w.h !== but) drop(w, new Error("不要了")); };      // 改變主意（例如離開大廳，封面就不急了）

// rank：1 第一眼、2 封面、2.5 其餘裡引擎已經在等的、3 其餘。照這個順序裝，前面的裝不滿就拿後面的補
let load = ALL;                                                                // 一次要多少：等不到回答就少要一點，順了再加回來
// 人多的時候，伺服器會說什麼時候輪到這一頁（server.js「人多的時候」）。first、rest：第一眼、其餘，等到什麼時候才問；most：其餘的同時最多幾則在路上；out：現在幾則
//   還在排第一眼的時候，其餘的也不要：伺服器看到有人來要其餘的，就當作他的第一眼收完了
//   line：1 在排。過了伺服器說的時間還沒有叫到，就先拿一則去問（w）：前面的人可能都不見了，房裡又安靜，伺服器要有人說話才會往下叫。輪到了就直接有內容，不然它會說再等多久。2 問了，還沒有回答
//     用要內容的那一則去問，不另外送一則：封面、打開、第一眼加起來剛好 19 則，多一則就要多等 2 秒
//   full：一次最多要多少。人多的時候少要一點點，伺服器才有地方順便叫下一個人
const hold = { first: 0, line: 0, rest: 0, most: 8, out: 0, full: ALL }, REST = 2, calmly = (a, at) => { hold.most = a.m || 8; hold.rest = a.o ? at + a.o : 0; hold.full = a.m ? ALL - 600 : ALL; };
// 只為了封面問的，5 秒內最多 3 則：一次能用 19 則，《遺跡》的第一眼就要 16 則。這樣一進大廳就點下去的人，才不必等名額還回來
const COVERS = 3, AGAIN = 5500, shown = []; let wake = 0;
source(1, () => {
  const now = performance.now(); while (shown.length && now - shown[0] > AGAIN) shown.shift(); const when = (w) => w.rank === 1 ? (hold.line > 1 ? Infinity : hold.first) : w.rank === 2 ? (shown.length >= COVERS ? shown[0] + AGAIN : 0) : hold.line > 1 || hold.out >= hold.most ? Infinity : Math.max(hold.first, hold.rest), L = [...want.values()].filter((w) => when(w) <= now).sort((a, b) => a.rank - b.rank);
  if (!L.length) { let t = Infinity; for (const w of want.values()) t = Math.min(t, when(w)); clearTimeout(wake); if (t < Infinity) wake = setTimeout(poke, t - now + 20); return null; }
  let n = 0, full = false; const r = [], mine = [], into = crate(Math.min(load, hold.full));
  for (const w of L) {
    while (w.at < w.rows && w.got[w.at]) w.at++;      // got：0 還沒問、1 問了、2 收到
    for (let s = w.at; s < w.rows && !full;) { if (w.got[s]) { s++; continue; } const a = s; while (s < w.rows && !w.got[s]) { if (n >= 40 || !into(wideOf(sizeOf(w.bytes, s)))) { full = true; break; } n++; w.got[s] = 1; mine.push([w, s]); s++; } if (s > a) r.push([w.h, a, s - a]); if (r.length >= 16) full = true; } if (full) break;
  }
  if (!r.length) return null; const kind = mine[0][0].rank, slow = kind > REST, asking = kind === 1 && hold.line === 1; if (asking) hold.line = 2; got.asked++; if (kind === 2) shown.push(now); if (slow) hold.out++; const undo = () => { for (const [w, s] of mine) if (w.got[s] === 1) { w.got[s] = 0; w.at = 0; } };
  return { msg: asking ? { op: "get", p: 1, w: 1, r } : { op: "get", p: Math.ceil(kind), r }, each: take, ok: (a) => { if (a.w) { undo(); return lined(a.w); } if (asking && hold.line) tell("go", {}); if (slow) { hold.out--; calmly(a, now); } const lost = new Set(); if (a.c) load = Math.max(LEAST, load * 0.75); else { load = Math.min(ALL, load * 1.5); for (const [w, s] of mine) if (w.got[s] === 1) lost.add(w); } undo(); for (const w of lost) if (++w.none > 4) drop(w, new Error("這個場景剛剛換過內容，重新載入就好")); poke(); }, no: () => { if (asking && hold.line) { hold.line = 1; hold.first = performance.now() + 500 + 500 * Math.random(); } if (slow) { hold.out--; hold.most = Math.max(1, hold.most >> 1); hold.rest = Math.max(hold.rest, performance.now() + 300 + 900 * Math.random()); } load = Math.max(LEAST, load / 2); undo(); poke(); } };      // a.c：伺服器時間不夠，只送了前面的，後面的還有
}, 8);

const lined = (w) => { hold.line = w ? 1 : 0; hold.first = w ? performance.now() + w + 300 : 0; if (w) tell("turn", w); poke(); };
on("go", (m) => { if (m.o) hold.rest = 0; else hold.first = hold.line = 0; poke(); }); on("hi", () => { Object.assign(hold, { first: 0, line: 0, rest: 0, most: 8, full: ALL }); });      // 輪到了；重新連上：房間不記得排到哪裡了
on("late", (m) => take(m));                                                    // 等不到、已經再問一次的，後來還是到了：照樣收下
function take(m) { if (m.t !== "d") return; let at = 0; for (const [h, s, n] of m.r) { const w = want.get(h); if (w) place(w, s, m.d.slice(at, at + n)); at += n; } }
function place(w, s, d) {
  if (s >= w.rows || w.got[s] === 2 || d.length !== wideOf(sizeOf(w.bytes, s))) return; toBytes(d, w.buf, s * ROW); w.got[s] = 2; w.left--; w.none = 0; got.bytes += sizeOf(w.bytes, s); if (w.left) return;
  const b = w.buf.subarray(0, w.bytes); if (nameOf(b) === w.h) { want.delete(w.h); w.ok(b.slice().buffer); } else if (++w.bad > 2) drop(w, new Error("收到的內容不對")); else { w.got.fill(0); w.at = 0; w.left = w.rows; }      // 對不上：整包重收
}

// 打開一個場景：目錄和自己存的鏡頭。第一眼的前面幾包會跟著一起來
export async function openScene(id) {
  const parts = [], cams = [], cam = (m) => { if (m.t === "cam") cams.push([m.k, JSON.parse(m.j)]); }; let many = 0, bad = 0;
  for (let from = 0, of = 1; from < of;) {
    let no = ""; const was = from, at = performance.now(); await ask({ op: "open", id, from, p: 1 }, (m) => { if (m.t === "no") no = m.why; else if (m.t === "list") { parts[m.k] = m.d; of = m.of; from = m.k + 1; } else if (m.t === "cams") many = m.n; else if (m.t === "d") early(m); else if (m.t === "end" && !was) { lined(m.w); calmly(m, at); } else cam(m); }, true);
    if (no === "NONE") throw new Error("這個場景已經不在了"); if (no || from === was) { if (++bad > 3) throw new Error("房間的程式出了點問題，等一下再試"); await new Promise((r) => setTimeout(r, 400 * bad)); }
  }
  for (let from = 0; many && from >= 0;) { const a = await ask({ op: "cams", id, from }, cam, true); from = a.t === "ok" && a.more > from ? a.more : -1; } return { list: JSON.parse(parts.join("")), cams };
}
export function fromRoom(list, ready = () => {}) {                             // ready：第一眼要的包都到了
  const kept = new Map(), times = new Map(), early1 = new Set(); return {      // 先到的先留著等引擎來領；引擎會把內容整塊搬去背景執行緒，同一包用到兩次就要各給一份
    list: async () => { const M = await list; M.pieces.forEach((p, i) => { times.set(p[3], (times.get(p[3]) || 0) + 1); if (i < M.first) early1.add(p[3]); kept.set(p[3], piece(p[3], p[4], i < M.first ? 1 : 3)); }); Promise.all(M.pieces.slice(0, M.first).map((p) => kept.get(p[3]))).then(ready, () => {}); return M; },
    piece: async (p) => { const h = p[3], k = times.get(h) || 1, a = kept.get(h) || piece(h, p[4], early1.has(h) ? 1 : 3); piece1(h); let b; try { b = await a; } catch (e) { kept.delete(h); throw e; } if (k > 1) { times.set(h, k - 1); return b.slice(0); } kept.delete(h); return b; },
  };
}
const piece1 = (h) => { const w = want.get(h); if (w && w.rank === 3) { w.rank = 2.5; poke(); } };      // 引擎已經在等的：排到前面
