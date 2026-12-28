// 很多人同時進房間會怎樣：幾秒看得到大廳、幾秒看到第一眼、幾秒全部到齊；伺服器多忙；有沒有人卡住、看到錯誤、被斷線。
//   node --experimental-vm-modules web/nomen/test/crowd.mjs 套件/room --db 有場景的資料庫 [--n 1,5,16,50,200] [--scene ruins|all] [--how watch|mixed] [--span 10 幾秒內進來] [--think 2 看到大廳 1.5 秒以後，再過 0 到幾秒點下去] [--freeze 0 前面幾個人一點完就凍住：手機切到背景、那一刻斷線] [--page 別的套件/room（頁面和 server.js 不同版）] [--rtt 100] [--jitter 20] [--mbps 40] [--extra 0 每個 callback 平台另外要幾毫秒，程式自己看不到] [--scale 3.1] [-v 每種訊息] [-vv 每一秒] [--json]
//
// 真的：server.js、頁面的 net.mjs、pieces.mjs、code.mjs（每個訪客自己一份，記憶體不共用）、資料庫（SQLite，用的是複製出來的一份），內容的雜湊也真的核對。
// 假的：時間。所有的事排成一張時間表，做完一件就跳到下一件的時間。兩百個人的好幾分鐘，這台電腦不到一分鐘就算完；每次跑出來都一樣，不受電腦忙不忙影響。
// 照說明書做的平台（build/living-room/backend、people、match/big）：
//   一次只跑一個 callback，照到達的順序；頁面來的訊息最多 64 則在等，再來的直接丟掉，不會告訴頁面（QUEUE）；一個 callback 100 毫秒，連續三次超過就停掉；
//   每個人任何 5 秒內 20 則，照帳號算，超過就斷線（RATE）；送給一個人的最多 64 則在等，再來的丟掉（SEND）；一組 16 人，整間 256 人。
// 一個 callback 佔住伺服器多久：照它做了幾件事估（engine.mjs 的 guess，用平台的引擎量過再配的），乘上平台比那台電腦慢的倍數（SCALE）。
// 沒有辦法在這裡量、先假設的：
//   進場、離開的 callback 不會被丟掉（說明書只說頁面的訊息會）；「在等的」不含正在做的那一則；每個人的網路一樣（NET：來回 100 毫秒、每一則再晚 0–20 毫秒、每秒 40 Mb）；
//   從按「進入」到頁面連上房間 PAGE 毫秒（真的房間量到 2 秒上下，下載頁面，和人數無關）；第一眼的內容到齊之後，再 DRAW 毫秒看到第一張畫面（引擎準備，真的房間量到 650 毫秒）。
import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import vm from "node:vm"; import { createHash } from "node:crypto"; import { fileURLToPath, pathToFileURL } from "node:url";
import { openD1 } from "./d1.mjs"; import { SCALE, LIMIT, KERNEL, GUESS, guess, bare, script } from "./engine.mjs";

export const NET = { rtt: 100, jitter: 20, mbps: 40, extra: 0 }, PAGE = 1700, AGAIN = 700, DRAW = 650;      // AGAIN：回大廳重新載入，檔案都在瀏覽器裡了（先把送過幾則存起來，來回一次，才真的換掉）
const MORE = 1.2, LOAD = 23.1, DB = { query: 0.03, row: 0.012 }, OUT = { one: 0.03, byte: 2.45e-5 }, EPOCH = 1.8e12, ROOM = { wait: 64, line: 64, count: 20, window: 5000, inMsg: 4096, outMsg: 12288, group: 16, max: 256, overruns: 3 };      // MORE：一個訪客從進場到全部到齊的每一則都用平台的引擎跑過，加起來是 guess 的 1.0–1.3 倍，取 1.2；LOAD：開程式要幾毫秒；DB：資料庫自己的（查一次、一列）；OUT：送一則、送一個位元組（guess 只分幾則，一則「輪到你了」和一則 12 KB 的內容算一樣）。都是用平台的引擎在那台電腦上量的

// ── 時間表 ──
export function clockwork(seed = 1) {
  const H = []; let now = 0, n = 0, s = seed | 0; const less = (a, b) => a.at < b.at || (a.at === b.at && a.n < b.n);
  const W = {
    get now() { return now; }, rand() { s = (s + 0x6d2b79f5) | 0; let t = Math.imul(s ^ (s >>> 15), 1 | s); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; },
    at(t, f) { const e = { at: Math.max(now, t), n: n++, f }; let i = H.push(e) - 1; while (i) { const p = (i - 1) >> 1; if (!less(e, H[p])) break; H[i] = H[p]; i = p; } H[i] = e; return e; },
    stop(e) { if (e && typeof e === "object") e.f = null; }, sleep: (ms) => new Promise((r) => W.at(now + ms, r)),
    async run(until, done) {      // 每做完一件，等所有接著要做的（promise）都做完，才往下
      while (H.length && !done()) { if (H[0].at > until) { now = until; return; } const top = H[0], last = H.pop(); if (H.length) { let i = 0; for (;;) { let c = 2 * i + 1; if (c >= H.length) break; if (c + 1 < H.length && less(H[c + 1], H[c])) c++; if (!less(H[c], last)) break; H[i] = H[c]; i = c; } H[i] = last; } if (!top.f) continue; now = top.at; const f = top.f; top.f = null; f(); await new Promise(setImmediate); }
    },
  };
  return W;
}

// ── 平台這一邊 ──
export function openPlatform(W, { dir, db, net = NET, scale = SCALE }) {
  const d1 = openD1(db), src = fs.readFileSync(path.join(dir, "server.js"), "utf8"), people = new Map(), rate = new Map(), line = []; let context, K, program = null, busy = false, down = false, overruns = 0, waiting = 0;
  const T = { busy: 0, by: {}, most: 0, lost: 0, send: 0, rate: 0, faults: [], late: 0, out: 0, spans: [], time: [] }, ms = () => MORE * (guess(d1.use, K.S) + (GUESS.out - OUT.one) * -K.S.out.length + (OUT.byte - GUESS.sent) * K.S.bytes + d1.use.queries * DB.query + d1.use.rows * DB.row) * scale;      // lost：等的人太多被丟掉的；late：等最久的一則等了多久才輪到；spans：伺服器什麼時候在忙
  const tally = (k) => { const s = T.time[Math.floor(W.now / 1000)] ??= {}; s[k] = (s[k] || 0) + 1; };
  const push = (name, c, msg) => { if (down) return; if (name === "onMessage") { const m = JSON.parse(msg), k = m.op + (m.p || ""); tally(k); if (waiting >= ROOM.wait) { T.lost++; tally("丟掉 " + k); return; } if (++waiting > T.most) { T.most = waiting; T.crest = { at: W.now, by: {} }; for (const j of [...line.map((j) => j.k), k]) if (j) T.crest.by[j] = (T.crest.by[j] || 0) + 1; } c.k = k; } line.push({ name, c, msg, at: W.now, k: name === "onMessage" ? c.k : "" }); next(); };
  const next = () => { if (busy || !line.length || down) return; busy = true; const j = line.shift(); if (j.name === "onMessage") waiting--; T.late = Math.max(T.late, W.now - j.at); run(j); };
  const use = (name, cost) => { T.busy += cost; const b = T.by[name] ??= { n: 0, ms: 0, most: 0 }; b.n++; b.ms += cost; b.most = Math.max(b.most, cost); T.spans.push([W.now, cost + net.extra]); };
  async function run(j) {
    let t = 0; if (!program) { context = bare(); vm.runInContext("Math", context).random = W.rand; K = vm.runInContext(KERNEL, context); K.S.wide = (s) => Buffer.byteLength(s); Object.assign(context, { room: K.room, console: K.console, db: d1.db }); d1.reset(); K.S.now = () => EPOCH; program = script(src).runInContext(context); t = LOAD * scale; use("開程式", t); t += (await one("onStart", [], t)).cost; }
    const args = [K.parse(JSON.stringify({ id: j.c.id, name: "訪客", color: "#6fb7e8", operator: false, shard: j.c.shard, away: false }))]; if (j.msg !== undefined) args.push(K.parse(j.msg));
    const { cost, out } = await one(j.name, args, t, j.msg === undefined ? j.name : K.parse(j.msg).op); W.at(W.now + t + cost + net.extra, () => { busy = false; for (const [head, text] of out) { const o = JSON.parse(`{${head}}`); for (const c of people.values()) if (o.to ? c.id === o.to : !o.shard || c.shard === o.shard) give(c, text); } next(); });
  }
  async function one(name, args, t, label = name) {
    const S = K.S, from = W.now + t; d1.reset(); Object.assign(S, { live: true, out: [], bytes: 2, chars: 0, look: 0, deep: 0, bad: "", logs: [], size: 0, now: () => Math.floor(EPOCH + from + ms()) }); let bad = ""; if (typeof program[name] === "function") try { await program[name](...args); } catch (e) { bad = String(e && e.message || e); } S.live = false; const cost = ms(); use(label, cost); if (globalThis.TAPE) globalThis.TAPE.push({ name, id: args[0] && args[0].id, msg: args[1] && JSON.stringify(args[1]), cost, at: W.now, out: S.out.map(([h, m]) => m.length < 200 ? h + m : h + m.length) });
    if (cost > LIMIT.work) { bad = `${label} 做了 ${cost.toFixed(0)} 毫秒`; if (++overruns >= ROOM.overruns) { down = true; bad += "，連續三次，房間的程式停了"; for (const c of people.values()) c.on.server({ state: "down" }); } } else overruns = 0; bad ||= S.bad || (d1.use.queries > LIMIT.queries ? "查太多次" : "") || (S.out.some(([, m]) => m.length > ROOM.outMsg) ? "一則太長" : ""); if (bad) T.faults.push(bad); for (const l of S.logs) T.faults.push("log " + l); T.out += S.bytes; return { cost, out: bad ? [] : S.out };
  }
  const give = (c, text) => {      // 排進這個人的線路：照頻寬一則一則送，順序不變
    const now = W.now, live = c.live; while (c.line.length && c.line[0] <= now) c.line.shift(); if (c.line.length >= ROOM.line) { T.send++; return; } c.free = Math.max(now, c.free) + (text.length + 60) * 8 / net.mbps / 1000; c.line.push(c.free); c.last = Math.max(c.last, c.free + net.rtt / 2 + W.rand() * net.jitter); W.at(c.last, () => { if (c.live === live && !c.frozen) { c.bytes += text.length; c.on.message({ from: null, data: JSON.parse(text) }); } });
  };
  const hear = (c, text) => { const L = (rate.get(c.id) || []).filter((t) => W.now - t < ROOM.window); L.push(W.now); rate.set(c.id, L); if (L.length > ROOM.count) { T.rate++; X.leave(c); c.on.close({ reconnecting: false, reason: "RATE" }); return; } push("onMessage", c, text); };
  const X = {
    T, people, get down() { return down; }, sql: (s, ...a) => d1.query(s, ...a), close: () => d1.close(),
    enter(c) { if (people.size >= ROOM.max) return false; const G = new Map(); for (const p of people.values()) G.set(p.shard, (G.get(p.shard) || 0) + 1); c.shard = 1; while ((G.get(c.shard) || 0) >= ROOM.group) c.shard++; people.set(c.id, c); c.live++; c.online = true; c.line = []; c.free = c.last = W.now; push("onPlayerJoin", c); return true; },
    leave(c) { if (people.get(c.id) !== c) return; people.delete(c.id); c.live++; c.online = false; push("onPlayerLeave", c); },
    send(c, m) { if (!c.online || c.frozen) return; const text = JSON.stringify(m); if (Buffer.byteLength(text) > ROOM.inMsg) throw new Error("一則太長"); c.sent++; const live = c.live; c.up = Math.max(c.up, W.now + net.rtt / 2 + W.rand() * net.jitter); W.at(c.up, () => { if (c.live === live) hear(c, text); }); },
  };
  return X;
}

// ── 頁面這一邊：真的 net.mjs、pieces.mjs，每次載入都是新的一份 ──
const text = new Map(), read = (f) => { if (!text.has(f)) text.set(f, fs.readFileSync(f, "utf8")); return text.get(f); };
export async function openPage(W, X, id, dir, code) {
  const c = { id, on: {}, live: 0, online: false, shard: 1, line: [], free: 0, last: 0, up: 0, sent: 0, bytes: 0 }; let ok = null; const hello = new Promise((r) => { ok = r; });
  const room = { ready: () => { W.at(W.now + NET.rtt * 1.5, () => { X.enter(c); W.at(W.now + NET.rtt / 2, ok); }); return hello; }, on: (e, f) => { c.on[e] = f; }, send: (m) => X.send(c, m) };
  const context = vm.createContext({ performance: { now: () => W.now }, setTimeout: (f, ms = 0) => W.at(W.now + Math.max(1, ms), f), clearTimeout: (e) => W.stop(e), queueMicrotask, TextEncoder, Date: { now: () => EPOCH + W.now }, console: { log() {}, warn() {}, error() {} } }), have = new Map(); vm.runInContext("Math", context).random = W.rand;
  const given = (o, name) => new vm.SyntheticModule(Object.keys(o), function () { for (const k in o) this.setExport(k, o[k]); }, { context, identifier: name }), open = (name) => { if (!have.has(name)) have.set(name, name === "nomen/room" ? given({ room }, name) : name === "./code.mjs" ? given(code, name) : new vm.SourceTextModule(read(path.join(dir, "room", name)), { context, identifier: name })); return have.get(name); };
  const top = open("./pieces.mjs"); await top.link(open); await top.evaluate(); return { c, P: top.namespace, N: open("./net.mjs").namespace };
}
// 引擎要包的樣子（app/engine.mjs 的 boot）：照順序拿，同時拿六包，一包試四次
async function engine(W, from) { const M = await from.list(), T = M.pieces; let next = 0, over = false; await Promise.all(Array.from({ length: 6 }, async () => { while (next < T.length && !over) { const p = T[next++]; for (let k = 0; ; k++) try { const b = await from.piece(p); if (b.byteLength !== p[4]) throw new Error("長度不對"); break; } catch (e) { if (k >= 3) { over = true; throw e; } await W.sleep(400 << k); } } })); }

// 一個訪客。plan：at 什麼時候按「進入」、think 看到大廳幾毫秒之後點、see 依序看哪些場景（每一個 [代號, 看多久]，多久＝0 是看到全部到齊）、blip 點了之後幾毫秒斷線、quit 點了之後幾毫秒離開、freeze 點了之後幾毫秒凍住（連線還在，什麼都不收也不送）；see 是空的：只開著大廳
export async function visit(W, X, dir, code, id, plan, V = {}) {
  Object.assign(V, { id, at: plan.at, lobby: null, seen: [], error: "", state: "", sent: 0, bytes: 0, done: false }); await W.sleep(plan.at - W.now); let start = plan.at, wait = PAGE, kept = null;
  for (const [k, [scene, stay]] of (plan.see.length ? plan.see : [["", 0]]).entries()) {
    await W.sleep(wait - NET.rtt * 2); const { c, P, N } = await openPage(W, X, id, dir, code); if (kept && N.seed) N.seed(kept); const S = new Promise((r) => N.on("scenes", r)); N.on("state", (s) => { if (s && s !== "lost") V.state ||= s; }); N.connect(); const L = await S; if (V.lobby === null) V.lobby = W.now - start; const pics = L.slice(0, 8).map((s) => { const p = s.cover && P.piece(s.cover, s.size, 2); if (p) p.catch(() => {}); return s; }), end = () => { V.sent += c.sent; V.bytes += c.bytes; }; if (!scene) { end(); break; }
    await W.sleep(plan.think); const s = L.find((x) => x.id === scene), O = { scene, from: W.now, first: null, all: null }, t0 = W.now; V.seen.push(O); N.on("turn", (ms) => { O.told = W.now - t0 + ms; }); if (!s) { V.error = "大廳沒有這個場景"; break; } P.forget(2, s.cover); const list = P.openScene(scene).then((o) => { O.list = W.now - t0; return o.list; }); list.catch(() => {}); let bye = null; const gone = new Promise((r) => { bye = r; });
    if (plan.blip) W.at(t0 + plan.blip, () => { if (!c.online) return; X.leave(c); c.on.close({ reconnecting: true, reason: "NETWORK" }); W.at(W.now + 1200, () => X.enter(c)); }); if (plan.quit) W.at(t0 + plan.quit, () => bye("quit")); if (plan.freeze) W.at(t0 + plan.freeze, () => { c.frozen = true; bye("freeze"); }); if (stay) W.at(t0 + stay, () => bye("next"));
    const r = await Promise.race([gone, engine(W, P.fromRoom(list, () => { O.first = W.now - t0 + DRAW; if (O.told) O.off = O.first - DRAW - O.told; })).then(() => "all", (e) => e)]); if (r === "all") O.all = Math.max(O.first, W.now - t0); if (r instanceof Error) V.error = r.message; end(); if (r !== "all" && !(r instanceof Error)) O.left = true; if (r === "next" || (r === "all" && k + 1 < plan.see.length)) { kept = N.sent ? N.sent() : null; await W.sleep(NET.rtt + 50); X.leave(c); wait = AGAIN; start = W.now; continue; } if (r === "quit") X.leave(c); break;
  }
  V.done = true; return V;
}

const mid = (L) => { const a = [...L].sort((x, y) => x - y); return a.length ? a[a.length >> 1] : null; }, sec = (x) => x === null || x === undefined ? "—" : (x / 1000).toFixed(1);
// n 個人在 span 毫秒裡平均進來。scenes：大家開的場景，輪流；how：watch 每個人都看到全部到齊；mixed 六種人輪流：看完、看到一半離開、斷線一次、換兩次場景、只開著大廳、第一眼還沒到就走
export async function crowd({ dir, page = dir, db, n, scenes = null, how = "watch", span = 10000, wander = 2000, freeze = 0, limit = 900000, seed = 7, plan = null, scale = SCALE }) {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "crowd-")), file = path.join(tmp, "room.db"); fs.copyFileSync(db, file); const W = clockwork(seed), X = openPlatform(W, { dir, db: file, scale }), code = { ...(await import(pathToFileURL(path.join(page, "room/code.mjs")))) }; code.nameOf = (b) => createHash("sha1").update(b).digest("hex").slice(0, 24);      // 雜湊用現成的，算出來一樣，快十倍
  scenes ??= X.sql("SELECT id FROM scene ORDER BY ord").map((s) => s.id); const V = [], at = Array.from({ length: n }, () => W.rand() * span).sort((a, b) => a - b); at[0] = 0; let left = n; const go = performance.now();
  for (let i = 0; i < n; i++) { const s = (k = 0) => scenes[(i + k) % scenes.length], think = 1500 + W.rand() * wander, p = { at: at[i], think, see: [[s(), 0]] }; if (how === "mixed") { const k = i % 6; if (k === 1) p.quit = 4000 + W.rand() * 8000; if (k === 2) p.blip = 500 + W.rand() * 6000; if (k === 3) p.see = [[s(), 5000], [s(1), 3000], [s(2), 0]]; if (k === 4) p.see = []; if (k === 5) p.quit = 300 + W.rand() * 700; } if (i < freeze) p.freeze = 60; if (plan) plan(p, i); const v = {}; V.push(v); visit(W, X, page, code, `v${i}`, p, v).then(() => { left--; }, (e) => { v.error = String(e && e.stack || e); left--; }); }
  await W.run(limit, () => left === 0); const end = W.now; await W.run(end + 3000, () => false); const O = V.flatMap((v) => v.seen), T = X.T, busy = (a, b) => T.spans.reduce((s, [t, c]) => s + Math.max(0, Math.min(b, t + c) - Math.max(a, t)), 0) / (b - a);
  const r = { n, how, scenes: scenes.length, end, lobby: [mid(V.filter((v) => v.lobby !== null).map((v) => v.lobby)), Math.max(...V.map((v) => v.lobby ?? Infinity))], first: [mid(O.filter((o) => o.first !== null).map((o) => o.first)), Math.max(0, ...O.filter((o) => o.first !== null).map((o) => o.first))], all: [mid(O.filter((o) => o.all).map((o) => o.all)), Math.max(0, ...O.filter((o) => o.all).map((o) => o.all))], busy: busy(0, end), peak: Math.max(...Array.from({ length: Math.max(1, Math.ceil(end / 1000) - 4) }, (_, i) => busy(i * 1000, i * 1000 + 5000))),
    asked: V.reduce((s, v) => s + (v.sent || 0), 0), stuck: V.filter((v) => !v.done).length, errors: V.filter((v) => v.error).map((v) => v.error), states: V.filter((v) => v.state).map((v) => v.state), off: O.filter((o) => o.off !== undefined).map((o) => o.off).sort((a, b) => a - b), noFirst: O.filter((o) => o.first === null && !o.left).length, T: { ...T, spans: undefined }, V, spent: (performance.now() - go) / 1000 };
  X.close(); fs.rmSync(tmp, { recursive: true, force: true }); return r;
}
const pair = ([a, b]) => `${sec(a)}／${Number.isFinite(b) ? sec(b) : "—"}`, count = (L) => Object.entries(L.reduce((o, x) => { o[x] = (o[x] || 0) + 1; return o; }, {})).map(([k, v]) => `${k}×${v}`).join("、");
export const title = "人數  大廳：中位／最慢（秒）  第一眼      全部到齊       忙：全程／最忙 5 秒  在等最多  丟掉幾則";
export const say = (r) => `${String(r.n).padStart(4)}  ${pair(r.lobby).padEnd(24)}  ${pair(r.first).padEnd(10)}  ${pair(r.all).padEnd(13)}  ${`${(100 * r.busy).toFixed(0)}%／${(100 * r.peak).toFixed(0)}%`.padEnd(18)}  ${String(r.T.most).padStart(6)}  ${String(r.T.lost).padStart(7)}　　${[r.errors.length && `網頁說打不開 ${count(r.errors)}`, r.states.length && `被斷線 ${count(r.states)}`, r.stuck && `${r.stuck} 個人沒有等到`, r.T.send && `送不出去 ${r.T.send} 則`, r.T.faults.length && `程式出錯 ${count(r.T.faults).slice(0, 200)}`].filter(Boolean).join("；") || "沒有出錯"}（房間的 ${sec(r.end)} 秒，算了 ${r.spent.toFixed(0)} 秒）`;

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const a = process.argv.slice(2), val = (k, d) => { const i = a.indexOf(k); return i < 0 ? d : a[i + 1]; }, dir = path.resolve(a[0]), db = val("--db"), pick = val("--scene", "ruins"), scenes = pick === "all" ? null : pick.split(",");
  for (const k in NET) NET[k] = Number(val("--" + k, NET[k])); const scale = Number(val("--scale", SCALE)); if (!a.includes("--json")) console.log(title);
  for (const n of val("--n", "1,5,16").split(",").map(Number)) { const r = await crowd({ dir, page: path.resolve(val("--page", dir)), span: Number(val("--span", 10)) * 1000, wander: Number(val("--think", 2)) * 1000, freeze: Number(val("--freeze", 0)), db, n, scenes, scale, how: val("--how", "watch"), limit: Number(val("--limit", 900)) * 1000, seed: Number(val("--seed", 7)) }); if (a.includes("--json")) console.log(JSON.stringify({ ...r, V: undefined })); else { console.log(say(r)); if (a.includes("-v")) console.log("      ", Object.entries(r.T.by).map(([k, b]) => `${k} ${b.n} 則、平均 ${(b.ms / b.n).toFixed(1)}、最久 ${b.most.toFixed(1)}`).join("；"), "｜等最久", Math.round(r.T.late), "毫秒", `｜在等最多的時候（第 ${sec(r.T.crest.at)} 秒）：${Object.entries(r.T.crest.by).map(([k, v]) => `${k} ${v}`).join("、")}`, r.off.length ? `｜說要等的 ${r.off.length} 人，第一眼的內容比說的時間晚幾秒：最早 ${sec(r.off[0])}、中位 ${sec(mid(r.off))}、最晚 ${sec(r.off.at(-1))}` : ""); if (a.includes("-vv")) r.T.time.forEach((t, i) => t && console.log("       第", String(i).padStart(3), "秒", Object.entries(t).sort().map(([k, v]) => `${k} ${v}`).join("、"))); } }
}
