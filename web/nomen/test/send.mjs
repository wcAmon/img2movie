// 不經瀏覽器上傳一個 .i2m：用假的訪客照頁面的協定對房間說話。測試用（放測試內容、量上傳要多久、好幾個人一起傳）。
import fs from "node:fs"; import { createBot } from "./roomhost.mjs"; import { ROW, sizeOf, toText, nameOf } from "../code.mjs"; import { openParcel } from "../../live/parcel.mjs";
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
export const readScene = async (path) => { const P = await openParcel(new Blob([fs.readFileSync(path)])), D = P.dir, data = new Map(); for (const [h] of D.pieces) data.set(h, new Uint8Array(await P.blob(h).arrayBuffer())); const used = new Set([D.meta.cover, ...D.list.pieces.map((p) => p[3])]), pieces = D.pieces.filter((p) => used.has(p[0])).sort((a, b) => (b[0] === D.meta.cover) - (a[0] === D.meta.cover)); return { k: nameOf(new Uint8Array(P.raw)), data, pieces, dir: { id: D.id, title: D.title, about: D.meta.about || "", cover: D.meta.cover || "", list: D.list, pieces } }; };
// bots：幾個人一起傳；fast：不照限速等（把房間限速用的時鐘往前撥）；until：傳到幾成就停（0–1，看接著傳）
export async function sendScene(H, path, { bots = 1, fast = false, until = 1, info = { test: true }, scene = null, name = "bot" } = {}) {
  const S = scene || await readScene(path), t0 = Date.now(); let messages = 0, end = null, left = Infinity, all = 0, wrong = null;
  await Promise.all(Array.from({ length: bots }, async (_, me) => {
    const b = createBot(H, `${name}-${me}`, info); b.hello(); await b.wait((m) => m.t === "message" && m.data.t === "hi"); let q = 0; const slots = [], work = [], flying = new Map();
    const say = async (m) => { for (;;) { const now = Date.now(); for (let i = slots.length; i--;) if (slots[i].until <= now) slots.splice(i, 1); if (fast || slots.length < 18) break; await wait(15); } if (fast) H.ahead += 300; const s = { until: Infinity }; slots.push(s); m.q = ++q; messages++; return new Promise((ok) => { flying.set(m.q, (a) => { s.until = Date.now() + 5060; ok(a); }); b.send(m); }); };
    const pump = setInterval(() => { for (const m of b.msgs()) if (m.q && flying.has(m.q)) { const f = flying.get(m.q); flying.delete(m.q); f(m); } b.clear(); }, 1), more = (a) => { if (a.t === "no") throw new Error(a.why); if (a.t === "done") { end = a; return; } left = a.left; all = a.all; for (const [i, s, n] of a.r || []) for (let j = 0; j < n; j++) work.push([i, s + j]); };
    try {
      let a = await say({ op: "up", k: S.k }); if (a.t === "send") { const T = JSON.stringify(S.dir), of = Math.ceil(T.length / 1200), p = []; for (let i = 0; i < of; i++) p.push(say({ op: "dir", k: S.k, i, of, d: T.slice(i * 1200, (i + 1) * 1200) })); a = (await Promise.all(p)).find((x) => x.t !== "part"); } more(a);
      const busy = new Set(); while (!end) {
        if (wrong) throw wrong;
        if (all && left / all <= 1 - until && until < 1) break; const w = work.shift(); if (!w) { if (busy.size) { await Promise.race(busy); continue; } more(await say({ op: "more", k: S.k })); if (!work.length && !end) await wait(left ? 300 : 1); continue; }
        const [i, s] = w, [h, n] = S.pieces[i], p = say({ op: "put", k: S.k, r: [[i, s, toText(S.data.get(h).subarray(s * ROW, s * ROW + sizeOf(n, s)))]] }).then((x) => { busy.delete(p); more(x); }).catch((e) => { busy.delete(p); wrong ??= e; }); busy.add(p); if (busy.size >= 8) await Promise.race(busy); await 0;
      }
      await Promise.race([Promise.all(busy), wait(300)]); if (wrong && !end) throw wrong;
    } finally { clearInterval(pump); b.leave(); }
  }));
  return { messages, seconds: (Date.now() - t0) / 1000, end, left, all, scene: S };
}
