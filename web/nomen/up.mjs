// 屋主上傳場景：選一個 .i2m 檔，伺服器說缺哪幾列就傳哪幾列（房間裡已經有的包不重傳）。
//   斷線、換版本、關掉頁面都不會白傳：再選同一個檔（或重新連上），從還缺的地方接著。好幾個人可以一起傳同一個檔。
import { ROW, rowsOf, sizeOf, wideOf, toText, nameOf } from "./code.mjs"; import { ask, source, poke, on, N, sizeOfMessage } from "./net.mjs"; import { openParcel } from "../app/parcel.mjs";
const ascii = (s) => s.replace(/[^\x00-\x7f]/g, (c) => "\\u" + c.charCodeAt(0).toString(16).padStart(4, "0"));      // JSON 文字裡的中文寫成 \u 開頭的六個字，讀回來一樣
const WHY = {
  FILE: "這個檔的內容不對，請重新匯出", NEWER: "這個場景的格式比房間的引擎新，請先更新房間", OLDER: "這個場景是舊版打包的：用現在的 img2movie 重新 pack、export scene 一次", BIG: "這個場景太大，放不進房間", FULL: "房間的空間不夠，先刪掉不要的場景", MANY: "場景或傳到一半的檔太多了，先刪掉幾個", ROW: "傳上去的內容不對，請重新載入頁面再試一次",
  DENIED: "只有屋主可以上傳", ERROR: "房間的程式出了點問題，等一下會自己再試",
};
export const files = [];                                                      // 畫面上的每一個檔：{ name, title, step, all, left, secs, why }；step：read 檢查檔案、wait 排隊、send 傳送中、done、fail
const subs = new Set(); export const onUpload = (f) => subs.add(f); const tell = () => { for (const f of subs) f(); };
let job = null; export const busy = () => !!job || files.some((f) => f.step === "read" || f.step === "wait");

export function add(file) { const f = { name: file.name, title: file.name, step: "read", all: 0, left: 0, secs: null, why: "" }; files.push(f); tell(); read(f, file).then(next, (e) => fail(f, e instanceof DOMException ? "讀不到這個檔，它可能被搬走或改過了。請再選一次" : e.message)); }
const fail = (f, why) => { f.step = "fail"; f.why = why; f.run = null; if (job === f) job = null; tell(); next(); };
const next = () => { if (job) return; job = files.find((f) => f.step === "wait") || null; if (job) { job.step = "send"; begin(job); } tell(); };

// 先把整個檔核對一遍：壞掉的檔不要傳了五分鐘才知道
async function read(f, file) {
  const P = await openParcel(file), D = P.dir, data = new Map(), need = new Map(D.list.pieces.map((p) => [p[3], p[4]])); f.title = String(D.title || file.name); tell();
  for (const [h, n] of D.pieces) { const b = new Uint8Array(await P.blob(h).arrayBuffer()); if (b.length !== n || nameOf(b) !== h) throw new Error("檔案壞了：有一段內容對不上，請重新匯出或重新複製一次"); data.set(h, b); }
  const cover = D.meta && data.get(D.meta.cover); ready(f, nameOf(new Uint8Array(P.raw)), { id: D.id, title: D.title, about: D.meta && D.meta.about || "", list: D.list }, need, data, cover ? await small(new Blob([cover])).catch(() => null) : null);
}
// 目錄排好（list 先寫成只有 ASCII 的文字：房間存起來、送出去都不必再看一遍）：封面的縮圖放第一個（大廳用小圖就好，大封面不佔房間的空間）
function ready(f, k, D, need, data, pic) {
  const h = pic && nameOf(pic); if (h) { data.set(h, pic); need = new Map([[h, pic.length], ...need]); } Object.assign(f, { k, data, cover: h ? [h, pic.length] : null, P: [...need], dir: JSON.stringify({ ...D, list: ascii(JSON.stringify(D.list)), cover: h || "", pieces: [...need] }), all: 0, left: 0, step: "wait", work: [], out: 0, past: [] }); f.all = f.left = f.P.reduce((a, p) => a + rowsOf(p[1]), 0);
}
export async function small(blob, w = 640, h = 360, most = 8 * ROW) {         // WebP 小三成；Safari 寫不出來，就用 JPEG
  const b = await createImageBitmap(blob), c = document.createElement("canvas"), k = Math.max(w / b.width, h / b.height); c.width = w; c.height = h; const g = c.getContext("2d"); g.imageSmoothingQuality = "high"; g.drawImage(b, (w - b.width * k) / 2, (h - b.height * k) / 2, b.width * k, b.height * k); let o, type = "image/webp";
  for (const q of [0.82, 0.72, 0.6, 0.48, 0.36, 0.25]) { const as = (t) => new Promise((r) => c.toBlob(r, t, q)); let x = await as(type); if (x.type !== type) x = await as(type = "image/jpeg"); o = new Uint8Array(await x.arrayBuffer()); if (o.length <= most) break; } return o;      // 一則要求拿得到兩張
}

async function begin(f) {                                                     // 開始，或接著傳
  const run = f.run = {}; f.work = []; f.out = 0; let a = await ask({ op: "up", k: f.k, c: f.cover }).catch(() => null); if (f.run !== run) return;
  if (a && a.t === "send") { const parts = []; for (let i = 0; i < f.dir.length;) { let n = 3900; while (n > 200 && sizeOfMessage({ op: "dir", q: 9999999, k: f.k, i: 99, of: 99, d: f.dir.slice(i, i + n) }) > 4090) n = Math.floor(n * 0.9); parts.push(f.dir.slice(i, i + n)); i += n; } const b = await Promise.all(parts.map((d, i) => ask({ op: "dir", k: f.k, i, of: parts.length, d }).catch(() => null))); if (f.run !== run) return; a = b.find((x) => x && x.t !== "part") || null; if (!a && b.every((x) => x)) { a = await ask({ op: "up", k: f.k, c: f.cover }).catch(() => null); if (f.run !== run) return; if (a && a.t === "send") a = null; } }      // 每一段都收到了，只是伺服器這一次沒時間接著說：再問一次
  if (!a) { again(f, run); return; } heard(f, a, run);
}
const again = (f, run, ms = 1500) => setTimeout(() => { if (f.run === run && job === f && N.online) begin(f); }, ms);
on("hi", () => { if (job) begin(job); });                                     // 斷線回來、房間換了版本：問一次還缺什麼就好

function heard(f, a, run) {
  if (f.run !== run) return; if (a.t === "done") { f.step = "done"; f.left = 0; f.same = !!a.same; f.run = null; f.data = null; job = null; tell(); next(); return; }
  if (a.t === "no") { if (a.why === "NOJOB") return void begin(f); if (a.why === "ERROR") return again(f, run, 4000); return fail(f, WHY[a.why] || a.why); }
  if (a.t !== "ok") return; if (f.past.length && N.hi) N.hi.rows += Math.max(0, f.left - a.left); f.left = a.left; f.all = a.all; for (const [i, s, n] of a.r || []) for (let j = 0; j < n; j++) if (f.data.has(f.P[i][0]) && !f.work.some((w) => w[0] === i && w[1] === s + j)) f.work.push([i, s + j]);      // 別人幫忙又還回來的，可能已經在這裡了
 
  const t = performance.now(); f.past.push([t, a.left]); while (f.past.length > 2 && t - f.past[0][0] > 40000) f.past.shift(); const [t0, l0] = f.past[0], v = l0 - a.left > 9 ? (l0 - a.left) / (t - t0 + 5000) * 1000 : 3.8; f.secs = a.left / v; tell();      // 名額是 5 秒一批：剛用掉的這一批也要算它的 5 秒
  if (!f.work.length && !f.out) { setTimeout(() => { if (f.run === run && !f.work.length && !f.out) ask({ op: "more", k: f.k }).then((x) => heard(f, x, run), () => again(f, run)); }, a.left ? 1500 : 30); } else poke();      // 剩下的都在別人手上，或伺服器還在上架：過一下再問
}
// 一則訊息：一整列，或好幾包的尾巴湊在一起
//   f.out：現在這一輪有幾則在路上。重新開始（begin）就從 0 算起，上一輪的晚一點才回來，不可以再扣：扣成負的，手上沒東西可傳的時候就不會再問，永遠停在快傳完的地方
source(4, () => {
  const f = job; if (!f || !f.run || !f.work || !f.work.length) return null; const r = []; let left = 4096 - 72;
  for (let j = 0; j < f.work.length && r.length < 24; j++) { const [i, s] = f.work[j], [h, n] = f.P[i], z = sizeOf(n, s), w = wideOf(z) + 18; if (w > left) { if (z === ROW && r.length) continue; if (r.length) continue; } left -= w; r.push([i, s, toText(f.data.get(h).subarray(s * ROW, s * ROW + z))]); f.work.splice(j--, 1); if (left < 100) break; }
  const run = f.run, back = () => { if (f.run === run) f.out--; }; f.out++; return { msg: { op: "put", k: f.k, r }, ok: (a) => { back(); heard(f, a, run); }, no: () => { back(); again(f, run); } };
}, 8);

export function stop(f) { const mine = job === f; if (mine) { f.run = null; job = null; ask({ op: "drop", k: f.k }).catch(() => {}); } files.splice(files.indexOf(f), 1); tell(); next(); }
export const clear = () => { for (let i = files.length; i--;) if (files[i].step === "done" || files[i].step === "fail") files.splice(i, 1); tell(); };
// 用現在的畫面當封面：場景的包都已經在房間裡，只會傳那張小圖
export function setCover(scene, list, blob) { return small(blob).then((pic) => new Promise((ok, no) => { const f = { name: scene.title, title: scene.title, hidden: true }, end = () => { if (f.step === "done") ok(); else if (f.step === "fail") no(new Error(f.why)); else return; subs.delete(end); files.splice(files.indexOf(f), 1); }; ready(f, nameOf(new TextEncoder().encode(scene.id + nameOf(pic) + scene.at)), { id: scene.id, title: scene.title, list }, new Map(list.pieces.map((p) => [p[3], p[4]])), new Map(), pic); files.push(f); subs.add(end); next(); })); }
