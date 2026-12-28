// 和房間說話：連線、限速、一問一答。
//   平台的規矩：任何 5 秒內最多 20 則（照帳號算，重新載入也不歸零），超過就永久斷線。它算的是「收到的時間」，網路卡一下，幾則會擠在一起到；
//   所以每一則要等到伺服器回答之後再過 5 秒，才把名額還回來：這樣不管網路怎麼卡，任何 5 秒內到達的都不會超過。
//   伺服器的程式做到一半被平台停掉的話，那一次要送的全部不算，也不會有人告訴這一頁：所以有事在等、又整整 QUIET 毫秒什麼都沒收到，就再問一次。
import { room } from "nomen/room";
const SPAN = 5000, MOST = 19, LATE = 12000, QUIET = 1800, BYTES = 4096, SPARE = 1500;       // LATE：這麼久沒有回答的，當作到了（名額再過 5 秒還回來）；SPARE：不知道到了沒有的，再多等一下（這一頁自己卡住十幾秒的話，那幾則可能現在才送出去）

// 整頁重新載入（回大廳）也要記得送過幾則：房間只知道它處理過的，人多的時候被平台丟掉的那幾則，房間不知道，平台卻算進去。main.mjs 把 sent() 存在這次造訪裡，新的一頁用 seed() 接著算
//   記下來以後，這一頁就不再送了（shut）：到真的換掉之前還有一小段時間，那時候送的，新的一頁不會知道。房間說的、比記下來的時間還晚的，也一起算
let shut = 0, known = 0; export const sent = () => { const now = performance.now(), wall = Date.now(); shut = now + 3000; setTimeout(poke, 3050); return { at: wall, L: slots.map((s) => Math.round(wall - (s.until === Infinity ? 0 : Math.max(0, now + SPAN - s.until)))) }; };
export const seed = (S) => { if (!S || !Array.isArray(S.L) || typeof S.at !== "number") return; known = S.at; for (let i = slots.length; i--;) if (slots[i].told <= known) slots.splice(i, 1); const now = performance.now(), wall = Date.now(); for (const t of S.L.slice(0, 24)) if (typeof t === "number" && wall - t < SPAN) slots.push({ q: 0, until: now + SPAN - Math.max(0, wall - t) + 200 }); };

export const N = { online: false, up: false, hi: null, scenes: null, state: "" };      // up：可不可以上傳；state："" 連線中或正常、"lost" 斷線重連、其他是不會自己好的（RATE、FULL…）
const subs = new Map(); export const on = (t, f) => { if (!subs.has(t)) subs.set(t, new Set()); subs.get(t).add(f); return () => subs.get(t).delete(f); }; export const tell = (t, x) => { for (const f of [...(subs.get(t) || [])]) f(x); };
const slots = [], line = [], flying = new Map(), sources = []; let n = 0, timer = 0, cat = [], last = 0, calm = 1;      // last：最近一次收到東西；calm：連續等不到就一次比一次有耐心（網路真的很慢的時候，重問只會更慢）
const wide = new TextEncoder(); export const sizeOfMessage = (m) => wide.encode(JSON.stringify(m)).length;

// 問一件事：回傳最後那一則回答；each 會先收到前面的每一則。斷線、逾時會自己再問一次（每一種要求重複做都沒關係）
export const ask = (msg, each = null, first = false) => new Promise((ok, no) => { line[first ? "unshift" : "push"]({ msg, each, ok, no, tries: 0 }); pump(); });
// 大批的東西（下載、上傳）：有名額的時候才來要下一則，make() 沒有要送的就回 null。輕重：數字小的先
export const source = (rank, make, most) => { const s = { rank, make, most, busy: 0 }; sources.push(s); sources.sort((a, b) => a.rank - b.rank); return s; };
let due = false; export const poke = () => { if (due) return; due = true; queueMicrotask(() => { due = false; pump(); }); };      // 一口氣登記很多包的時候，等都登記完再裝：每一則都要裝滿，名額才不會浪費

const free = () => { const now = performance.now(); let k = 0; for (let i = slots.length; i--;) { const s = slots[i]; if (s.until === Infinity && now - s.at > LATE) s.until = now + SPAN + SPARE; if (s.until <= now) slots.splice(i, 1); else k++; } return MOST - k; };
function send(j) {
  j.q = j.msg.q = ++n; j.at = performance.now(); if (sizeOfMessage(j.msg) > BYTES) { j.no(new Error("要送的內容太大")); return; } slots.push({ q: j.q, at: j.at, until: Infinity }); flying.set(j.q, j); if (j.from) j.from.busy++; room.send(j.msg);
}
function pump() {
  if (!N.online || performance.now() < shut) return; clearTimeout(timer); timer = 0; let k = free();
  while (k > 0) { let j = line.shift(); if (!j) for (const s of sources) { if (s.busy >= s.most) continue; const m = s.make(); if (m) { j = { ...m, from: s, tries: 0 }; break; } } if (!j) break; send(j); k--; }
  const now = performance.now(); let next = Infinity; if (k <= 0) for (const s of slots) next = Math.min(next, s.until === Infinity ? s.at + LATE : s.until); for (const j of flying.values()) next = Math.min(next, due2(j)); if (next < Infinity) timer = setTimeout(() => { timer = setTimeout(late, 150); }, Math.max(20, next - now + 5));      // 時間到了再等一下：這一頁自己忙了一陣子（準備畫面）的話，已經收到的還排在後面沒看，先讓它們進來
}
const due2 = (j) => Math.max(j.at, last) + QUIET * calm;                       // 這一則等到什麼時候就再問一次。別的回答還在來的話，就是排在後面，不算沒有回答
function late() { const now = performance.now(), J = [...flying.values()].filter((j) => now >= due2(j)); if (J.length) calm = Math.min(8, calm * 2); for (const j of J) { land(j); back(j, "等不到房間回答"); } pump(); }
const land = (j) => { flying.delete(j.q); if (j.from) j.from.busy--; };
function back(j, why) { if (j.from || j.tries++ >= 5) { j.no(new Error(why)); return; } if (j.tries < 3) line.unshift(j); else setTimeout(() => { line.unshift(j); pump(); }, 200 << j.tries); }      // 大批的不重問同一則：讓來源重新決定要什麼。別的連掉兩次，就是房間很忙：等一下再問

function heard(m) {
  const now = last = performance.now(); if (m.q) { calm = 1; for (const s of slots) if (s.q <= m.q && s.until === Infinity) s.until = now + SPAN + 60; }      // 一條連線裡的訊息照順序到：收到第 q 則的回答，q 以前的都到了
  if (m.t === "hi") return join(m); if (m.t === "cat") { if (!m.k) cat = []; cat[m.k] = JSON.parse(m.j); if (m.k + 1 === m.of) { N.scenes = cat.flat(); tell("scenes", N.scenes); } return; }
  if (m.t === "go") return tell("go", m); if (m.f) { tell("free", m); return; }      // 伺服器主動送的（進場時的封面）
  const j = flying.get(m.q); if (!j) { if (m.t === "d") tell("late", m); return; } if (j.each) j.each(m); if (m.e || !/^(d|list|cam|cams)$/.test(m.t)) { land(j); j.ok(m); for (const x of [...flying.values()]) if (x.q < m.q) { land(x); back(x, "房間沒有回答"); } pump(); }      // 回答照順序到：後面的都答了，前面還沒答的就是掉了，馬上再問，不必等逾時
}
function join(m) {                                                            // 進場、重新連上、房間換了版本，都會收到這一則
  const now = performance.now(), first = !N.hi; N.hi = m; N.up = m.up; if (first) for (const a of m.sent || []) { const t = Date.now() - a; if (t > known) slots.push({ q: 0, told: t, until: now + SPAN - a + 200 }); } for (const s of slots) if (s.until === Infinity) s.until = now + SPAN + SPARE;      // 斷線前送的，可能剛剛才到，也可能還在路上
  clearTimeout(door); N.online = true; N.state = ""; const again = [...flying.values()]; flying.clear(); for (const s of sources) s.busy = 0; for (const j of again.reverse()) { j.from ? j.no(new Error("斷線")) : line.unshift(j); } tell("state", ""); tell("hi", m); pump();
}
function gone(why) { N.online = false; if (N.state !== why) { N.state = why; tell("state", why); } knock(); }
// 進場、重新連上的那一則也可能掉（房間的程式剛好那一次被平台停掉），也不會有人告訴這一頁：等不到就自己問，不然會一直停在「正在進場」
let door = 0; const knock = () => { clearTimeout(door); if (!N.online && /^(lost)?$/.test(N.state)) door = setTimeout(() => { slots.push({ q: 0, until: performance.now() + SPAN + 200 }); room.send({ op: "hi" }); knock(); }, 4000); };

room.on("message", (e) => { if (e.from === null && e.data && typeof e.data === "object") heard(e.data); });
room.on("close", (e) => gone(e.reconnecting ? "lost" : e.reason || "CLOSED")); room.on("server", (e) => { if (e.state === "down") gone("DOWN"); }); room.on("updated", () => tell("updated"));
export async function connect() { for (let k = 0; ; k++) { try { await room.ready(); knock(); return; } catch (e) { if (e.code !== "TIMEOUT" || k > 5) { gone(e.code || "CLOSED"); return; } } } }
