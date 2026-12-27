// 不經瀏覽器上傳一個 .i2m：用假的訪客照頁面的協定對房間說話。測試用（放測試內容、量上傳要多久、好幾個人一起傳）。
import fs from "node:fs"; import { createBot } from "./roomhost.mjs"; import { ROW, sizeOf, toText, nameOf } from "../code.mjs"; import { openParcel } from "../../live/parcel.mjs";
const wait = (ms) => new Promise((r) => setTimeout(r, ms)), ascii = (s) => s.replace(/[^\x00-\x7f]/g, (c) => "\\u" + c.charCodeAt(0).toString(16).padStart(4, "0"));
export const readScene = async (path) => { const P = await openParcel(new Blob([fs.readFileSync(path)])), D = P.dir, data = new Map(); for (const [h] of D.pieces) data.set(h, new Uint8Array(await P.blob(h).arrayBuffer())); const used = new Set([D.meta.cover, ...D.list.pieces.map((p) => p[3])]), pieces = D.pieces.filter((p) => used.has(p[0])).sort((a, b) => (b[0] === D.meta.cover) - (a[0] === D.meta.cover)); return { k: nameOf(new Uint8Array(P.raw)), data, pieces, dir: { id: D.id, title: D.title, about: D.meta.about || "", cover: D.meta.cover || "", list: ascii(JSON.stringify(D.list)), pieces } }; };
// older：照第一版的頁面那樣送（目錄裡的 list 是物件，不是文字）。bots：幾個人一起傳；fast：不照限速等（把房間限速用的時鐘往前撥）；until：傳到幾成就停（0–1，看接著傳）
export async function sendScene(H, path, { bots = 1, fast = false, until = 1, info = { test: true }, scene = null, name = "bot", older = false } = {}) {
  const S = scene || await readScene(path), t0 = Date.now(); let messages = 0, slips = 0, end = null, left = Infinity, all = 0, wrong = null;
  await Promise.all(Array.from({ length: bots }, async (_, me) => {
    const b = createBot(H, `${name}-${me}`, info); b.hello(); await b.wait((m) => m.t === "message" && m.data.t === "hi", 30000); let q = 0, lost = false; const slots = [], work = [], flying = new Map(); let heard = Date.now();
    const say = async (m) => { for (;;) { const now = Date.now(); for (let i = slots.length; i--;) if (slots[i].until <= now) slots.splice(i, 1); if (fast || slots.length < 18) break; await wait(15); } if (fast) H.ahead += 300; const s = { until: Infinity }; slots.push(s); m.q = ++q; messages++; return new Promise((ok) => { flying.set(m.q, (a) => { s.until = Date.now() + 5060; ok(a); }); heard = Date.now(); b.send(m); }); };
    const end1 = (most, a) => { for (const [q, f] of [...flying]) if (q < most) { flying.delete(q); f(a); } };      // 沒有回答的：平台停掉的那一次什麼都不會送。後面的都答了，或 1.8 秒什麼都沒收到，就是掉了
    const pump = setInterval(() => { for (const m of b.msgs()) if (m.q && flying.has(m.q)) { heard = Date.now(); const f = flying.get(m.q); flying.delete(m.q); f(m); end1(m.q, { t: "lost" }); } b.clear(); if (H.serverState === "down") end1(Infinity, { t: "no", why: "DOWN" }); else if (Date.now() - heard > 1800) end1(Infinity, { t: "lost" }); }, 1), more = (a) => { if (a.t === "lost" || a.t === "no" && (a.why === "ERROR" || a.why === "NOJOB")) { slips++; lost = true; return; } if (a.t === "no") throw new Error(a.why); if (a.t === "done") { end = a; return; } left = a.left; all = a.all; for (const [i, s, n] of a.r || []) for (let j = 0; j < n; j++) work.push([i, s + j]); };
    const open = async () => {      // 和頁面一樣：問一次還缺什麼；房間沒有目錄就整份再送（送到一半被平台停掉，房間會說沒有）
      const a = await say({ op: "up", k: S.k }); if (a.t !== "send") return a; const T = JSON.stringify(older ? { ...S.dir, list: JSON.parse(S.dir.list) } : S.dir), of = Math.ceil(T.length / 1200), p = [];
      for (let i = 0; i < of; i++) p.push(say({ op: "dir", k: S.k, i, of, d: T.slice(i * 1200, (i + 1) * 1200) })); return (await Promise.all(p)).find((x) => x.t !== "part" && x.t !== "lost") || { t: "lost" };
    };
    try {
      more(await open());
      const busy = new Set(); while (!end) {
        if (wrong) throw wrong; if (fast && Date.now() - t0 > 60000) throw new Error(`傳不完，還差 ${left} 列`); if (lost) { lost = false; if (slips > 40) throw new Error("一直沒有回答"); work.length = 0; more(await open()); continue; }
        if (all && left / all <= 1 - until && until < 1) break; const w = work.shift(); if (!w) { if (busy.size) { await Promise.race(busy); continue; } more(await say({ op: "more", k: S.k })); if (!work.length && !end) await wait(left ? 300 : 1); continue; }
        const [i, s] = w, [h, n] = S.pieces[i], p = say({ op: "put", k: S.k, r: [[i, s, toText(S.data.get(h).subarray(s * ROW, s * ROW + sizeOf(n, s)))]] }).then((x) => { busy.delete(p); more(x); }).catch((e) => { busy.delete(p); wrong ??= e; }); busy.add(p); if (busy.size >= 8) await Promise.race(busy); await 0;
      }
      await Promise.race([Promise.all(busy), wait(300)]); if (wrong && !end) throw wrong;
    } finally { clearInterval(pump); b.leave(); }
  }));
  return { messages, slips, seconds: (Date.now() - t0) / 1000, end, left, all, scene: S };
}
