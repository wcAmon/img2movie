// 房間的替身（平台那一側）：誰在房間裡、把 server.js 跑起來、訊息怎麼進出，並且照平台的限制擋。
// 這裡沒有 HTTP：room.mjs 把它接到瀏覽器；測試也可以不經瀏覽器，直接用「假的訪客」對它說話（send.mjs）。
// （從「電影院」那個專案的 tools/ 搬來，加上：限速照「到達的時間」算、每個人 64 則的佇列、頻寬和來回時間）
//
// server.js 在另一個行程裡跑（engine.mjs：關掉即時編譯的 Node）。環境變數 ROOM_ENGINE 可以換成別的引擎：一樣是「程式 資料庫檔 倍數」，一行一個 JSON。
//
// 照著做的規則（來自 build/living-room 和 build/living-room/backend 兩份說明）：
//   server.js 在第一個人進來時啟動（模組本體 → onStart），空了 60 秒後停掉；記憶體沒了，資料庫留著。callback 一次跑一個。
//   一個 callback：工作 100 毫秒（這台機器量到的 CPU 時間乘上 cpuScale）、50 個查詢；出錯或超過，這個 callback 送的訊息全部不算，連續三次超過就整個停掉。
//   伺服器送出：一則 12 KiB（JSON）、一個 callback 288 則／64 KiB。console.log 一個 callback 4 KiB，只留最近 50 行。
//   頁面送來：一則 4 KiB、任何 5 秒內最多 20 則（照帳號算，重新載入不會歸零），超過就永久斷線（RATE／TOO_LARGE）。算的是到達的時間：網路卡一下，幾則會擠在一起到。
//   頁面來的訊息，整個房間最多 64 則在等伺服器做；再來的直接丟掉，頁面不會知道，記一筆 QUEUE。整間 256 人，16 人一組（room.broadcast 可以只給一組）。
//   送給一個人的訊息排成一列，最多 64 則還沒送出去；滿了，後面的就丟掉，記一筆 SEND。
//   換版本：同一個資料庫上重跑 onStart，再對裡面每個人跑 onPlayerJoin；頁面收到 updated。

import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import readline from "node:readline";
import { spawn } from "node:child_process";
import { fileURLToPath } from "node:url";
import { openD1, DB_LIMITS } from "./d1.mjs";
import { SCALE } from "./engine.mjs";

export const ROOM_LIMITS = {
  serverJs: 262144, inMsg: 4096, inCount: 20, inWindow: 5000, outMsg: 12288, outCount: 288, outBytes: 65536, envelope: 64,
  queue: 64, logLines: 50, work: 100, overruns: 3, idleStop: 60000, max: 256, group: 16, wait: 64,
};
const PROBE = 62.8;      // 用平台的引擎（ROOM_ENGINE）量的時候，它會先跑一小段固定的程式：電腦不忙時是 62.8 微秒，忙的時候照比例換算回來
const COLORS = ["#e8b04a", "#6fb7e8", "#e87a6f", "#8fd694", "#c79be8", "#e8d36f"];

// 一則訊息的原文：自己寫程式連進來的人，可以送瀏覽器寫不出來的 JSON（例如 1e999，讀進來是無限大）
class Raw { constructor(text) { this.text = text; } toJSON() { return JSON.parse(this.text); } }

// 跑 server.js 的行程
function openEngine(db, scale, old) {
  const other = process.env.ROOM_ENGINE, me = path.join(path.dirname(fileURLToPath(import.meta.url)), "engine.mjs"), c = other ? spawn(other, [db, String(scale)], { stdio: ["pipe", "pipe", "inherit"] }) : spawn(process.execPath, ["--jitless", "--no-lazy", "--no-expose-wasm", "--expose-gc", "--max-semi-space-size=64", me, db, String(scale), ...(old ? ["old"] : [])], { stdio: ["pipe", "pipe", "inherit"] }), wait = []; let dead = null;
  readline.createInterface({ input: c.stdout, crlfDelay: Infinity }).on("line", (l) => wait.shift()(JSON.parse(l))); c.on("exit", (code) => { dead = { err: `跑 server.js 的行程結束了（${code}）`, kind: "HOST" }; for (const f of wait.splice(0)) f(dead); }); c.stdin.on("error", () => {});
  const put = (l) => dead ? Promise.resolve(dead) : new Promise((ok) => { wait.push(ok); c.stdin.write(l + "\n"); }), ask = (o) => put(JSON.stringify(o));
  return { load: (src) => ask({ op: "load", src }), call: (cb, player, msg) => msg instanceof Raw ? put(JSON.stringify({ op: "call", cb, player, text: msg.text }).slice(0, -1) + `,"msg":${msg.text}}`) : ask({ op: "call", cb, player, msg }), stop: () => ask({ op: "stop" }), cut: (n) => ask({ op: "cut", n }), close: () => new Promise((ok) => { if (dead) return ok(); c.on("exit", ok); c.stdin.end(); }) };
}

export function createRoomHost(opts = {}) {
  const L = ROOM_LIMITS, cpuScale = opts.cpuScale == null ? SCALE : opts.cpuScale, tmp = opts.dbFile && opts.dbFile !== ":memory:" ? "" : fs.mkdtempSync(path.join(os.tmpdir(), "room-")), file = tmp ? path.join(tmp, "room.db") : opts.dbFile;
  const E = openEngine(file, cpuScale, opts.old); let d1 = null; const look = () => d1 ??= openD1(file, { wal: !process.env.ROOM_ENGINE });      // look：測試直接看資料庫用的（server.js 自己的在另一個行程裡）
  const H = {
    dir: opts.dir, version: 1, players: new Map(), faults: [], violations: [], logs: [], calls: [],
    net: { drop: 0, dropIn: 0, rtt: 0, jitter: 0, rate: 0 }, serverState: "none",
    held: null,   // 測試用：放一個陣列，離開的就先扣著，測試自己決定什麼時候告訴房間的程式（同一個人的第二個分頁換掉第一個，平台可能先說新的進來）
    ahead: 0,   // 測試用：限速看的時鐘往前撥幾毫秒，不必真的等 5 秒
    real: false, // 每一則都等到平台做完的時間才回答（給瀏覽器看的房間要開，量到的等待時間才像真的）
    lose: null, // 測試用：{ op, n }：接下來 n 則這種訊息（或 onPlayerJoin），伺服器做完了但要送的全部不算（和平台中途停掉一樣，頁面什麼都收不到）；lost：不見的那一則
    stats: { callbacks: 0, maxMs: 0, maxWork: 0, maxQueries: 0, maxOutBytes: 0, maxOutCount: 0, maxMsgBytes: 0, maxInBytes: 0, maxInWindow: 0, maxQueue: 0, sent: 0, dropped: 0, droppedIn: 0, received: 0, starts: 0, maxWaiting: 0, lost: 0 },
    onHost: opts.onHost || (() => {}),   // 給主機頁的指示（換版本了、重新載入）
  };
  const say = opts.log || (() => {});
  let now = "", chain = Promise.resolve(), overruns = 0, idleTimer = null, closed = false, waiting = 0;      // now：正在跑哪一個 callback；waiting：頁面來的有幾則在等
  const rate = new Map();   // 訪客 id → 最近送來的時間（照帳號算：重新連線也不歸零）

  const fault = (code, detail) => { H.faults.push({ at: Date.now(), code, detail: String(detail || "").slice(0, 400), callback: now || null }); say(`[fault] ${code} ${detail || ""}`); };
  const violation = (code, detail) => { H.violations.push({ at: Date.now(), code, detail: String(detail || "").slice(0, 400) }); say(`[違反限制] ${code} ${detail || ""}`); };

  // ---- 把 server.js 跑起來 ----
  async function loadProgram() {
    const file = path.join(H.dir, "server.js"); H.serverState = "none"; if (!fs.existsSync(file)) return; const src = fs.readFileSync(file, "utf8");
    if (Buffer.byteLength(src) > L.serverJs) { fault("SERVER_JS_TOO_LARGE", Buffer.byteLength(src)); H.serverState = "down"; return; }
    const a = await E.load(src); if (a.err) { fault("SERVER_JS_COMPILE", a.err); H.serverState = "down"; } else { H.serverState = "up"; H.stats.starts++; } overruns = 0;
  }
  // 一次跑一個 callback
  function call(name, p, msg, tag) { chain = chain.then(() => run(name, p, msg, tag)).catch((e) => { now = ""; fault("HOST", e && e.stack ? e.stack : e); }); return chain; }
  // 程式還沒跑就跑起來（模組本體 → onStart）；排在隊伍裡，所以不會和別的 callback 交錯
  function ensureProgram(fresh) {
    chain = chain.then(async () => { if (closed) return; if (fresh) H.serverState = "none"; if (H.serverState !== "none") return; await loadProgram(); if (H.serverState === "up") await run("onStart"); }).catch((e) => { now = ""; fault("HOST", e && e.stack ? e.stack : e); });
    return chain;
  }
  async function run(name, p, msg, tag) {
    if (name === "onMessage") waiting--; if (closed || H.serverState !== "up") return; now = name; const t0 = performance.now(), a = await E.call(name, p, msg), ms = (a.us || 0) / 1000 * (a.probe ? PROBE / a.probe : 1), dbMs = (a.db || 0) / 1000, work = ms * cpuScale, S = H.stats, out = (a.commands || []).map((c) => ({ to: c.op === "broadcast" ? null : c.to, shard: c.shard || 0, text: JSON.stringify(c.msg) })); let bytes = 0;
    for (const m of out) { m.bytes = Buffer.byteLength(m.text); bytes += m.bytes + L.envelope; S.maxMsgBytes = Math.max(S.maxMsgBytes, m.bytes); } S.callbacks++; S.maxMs = Math.max(S.maxMs, ms); S.maxWork = Math.max(S.maxWork, work); S.maxQueries = Math.max(S.maxQueries, a.queries || 0); S.maxOutBytes = Math.max(S.maxOutBytes, bytes); S.maxOutCount = Math.max(S.maxOutCount, out.length);
    const rest = H.real ? work - (performance.now() - t0) : 0; if (rest > 1) await new Promise((r) => setTimeout(r, rest));
    H.calls.push({ at: Date.now(), name, tag, ms: +ms.toFixed(2), dbMs: +dbMs.toFixed(2), work: +work.toFixed(1), queries: a.queries || 0, out: out.length, outBytes: bytes, failed: !!a.err }); if (H.calls.length > 4000) H.calls.shift();
    if (process.env.CB_TOP && work > Number(process.env.CB_TOP)) console.error(`[callback] ${name} 工作 ${work.toFixed(0)}（這台 ${ms.toFixed(1)}，資料庫 ${dbMs.toFixed(1)}）${a.queries} 個查詢，送出 ${out.length} 則 ${bytes} 位元組　${tag || ""}`);      // 找哪個 callback 重：CB_TOP=50 node e2e.mjs …
    for (const l of a.logs || []) { H.logs.push(l); say("[server] " + l); } while (H.logs.length > L.logLines) H.logs.shift(); if (bytes > L.outBytes) violation("OUT_OVER", `${out.length} 則 ${bytes} 位元組（${name}）`); if ((a.queries || 0) > DB_LIMITS.queries) violation("QUERIES", `${name}：${a.queries} 個`);
    if (a.err) { fault(a.kind || "THROW", `${name}: ${a.err}（${tag || ""}）`); if (a.kind === "BUDGET") overruns++; else overruns = 0; if (a.fatal || a.kind === "HOST" || overruns >= L.overruns) { H.serverState = "down"; toAll({ t: "server", state: "down" }); fault("DOWN", overruns >= L.overruns ? "連續三次超過時間" : a.err); } now = ""; return; }      // 出錯或超時：這個 callback 送的訊息都不算
    overruns = 0; now = ""; if (H.lose && H.lose.n > 0 && (msg ? msg.op : name) === H.lose.op) { H.lose.n--; H.lose.lost = msg || {}; return; } const big = out.find((m) => m.bytes > L.outMsg); if (big) { violation("OUT_TOO_LARGE", `${big.bytes} > ${L.outMsg}（${name}）`); return; }
    for (const m of out) { const data = JSON.parse(m.text); for (const p of H.players.values()) if (m.to === null ? !m.shard || m.shard === p.shard : m.to === p.id) deliver(p, { t: "message", from: null, data }, true); }
  }

  // ---- 往頁面送（可以模擬延遲和掉訊息） ----
  function deliver(p, msg, lossy = false) {
    if (!p.sink || p.closed) return;
    if (lossy && H.net.drop > 0 && Math.random() < H.net.drop) { H.stats.dropped++; return; }
    // rate：一秒幾個位元組（0＝不限）；rtt：來回幾毫秒；jitter：每一則多等 0 到幾毫秒。一條連線裡照順序到
    const now = Date.now(), net = H.net; while (p.line.length && p.line[0] <= now) p.line.shift();
    if (lossy && p.line.length >= L.queue) { H.stats.dropped++; fault("SEND", `${p.id} 的佇列滿了`); return; }
    H.stats.sent++; if (!net.rate && !net.rtt && !net.jitter && !p.queue.length) { p.sink(msg); return; }
    p.free = Math.max(now, p.free) + (net.rate ? (Buffer.byteLength(JSON.stringify(msg)) + 40) / net.rate * 1000 : 0); p.line.push(p.free); H.stats.maxQueue = Math.max(H.stats.maxQueue, p.line.length);
    const at = Math.max(p.free + net.rtt / 2 + Math.random() * net.jitter, p.lastAt || 0); p.lastAt = at;
    p.queue.push(msg);
    setTimeout(() => { const m = p.queue.shift(); if (m && p.sink && !p.closed) p.sink(m); }, Math.max(0, at - Date.now()));
  }
  const toAll = (msg, except) => { for (const p of H.players.values()) if (p !== except) deliver(p, msg); };
  const publicOf = (p) => { const o = { id: p.id, name: p.name, color: p.color, operator: p.operator }; if (p.test) o.test = true; return o; };
  const serverOf = (p) => ({ ...publicOf(p), shard: p.shard, away: false }), group = () => { const G = new Map(); for (const p of H.players.values()) G.set(p.shard, (G.get(p.shard) || 0) + 1); let k = 1; while ((G.get(k) || 0) >= L.group) k++; return k; };

  function enter(p) {
    if (idleTimer) { clearTimeout(idleTimer); idleTimer = null; }
    ensureProgram(false); p.shard = group();
    H.players.set(p.id, p); const near = (x) => x !== p && x.shard === p.shard;
    deliver(p, { t: "welcome", me: publicOf(p), max: L.group, players: [...H.players.values()].filter(near).map(publicOf), pages: {}, away: false, shard: p.shard, total: H.players.size, maxTotal: L.max });
    if (H.serverState === "down") deliver(p, { t: "server", state: "down" });
    for (const x of H.players.values()) if (near(x)) deliver(x, { t: "join", player: publicOf(p) });
    toAll({ t: "count", total: H.players.size }, p);
    call("onPlayerJoin", serverOf(p));
  }
  function exit(p, tellPage) {
    if (!H.players.has(p.id)) return;
    H.players.delete(p.id);
    if (tellPage) deliver(p, tellPage);
    toAll({ t: "leave", id: p.id });
    toAll({ t: "count", total: H.players.size });
    const bye = () => call("onPlayerLeave", serverOf(p)); if (H.held) H.held.push(bye); else bye();
    if (!H.players.size && !idleTimer) idleTimer = setTimeout(() => { idleTimer = null; H.stopProgram(); }, opts.idleStop == null ? L.idleStop : opts.idleStop);
  }

  // ---- 對外 ----
  // 一個頁面（或一個假的訪客）接上來：sink(msg) 是送到那個頁面的管道
  H.connect = (id, info = {}, sink) => {
    const old = H.players.get(id);
    if (old) exit(old, null);
    const n = [...id].reduce((a, c) => a + c.charCodeAt(0), 0);
    return { id, name: info.name || "訪客", color: info.color || COLORS[n % COLORS.length], operator: info.operator === true, test: !!info.test, sink, closed: false, queue: [], line: [], free: 0, lastAt: 0, inAt: 0 };
  };
  // 頁面送來的（SDK 在通道上說的話）
  H.fromPage = (p, m) => {
    if (!m || typeof m !== "object" || p.closed) return;
    if (m.t === "hello") { if (H.players.size >= L.max && !H.players.has(p.id)) { deliver(p, { t: "bye", reason: "FULL" }); return; } enter(p); return; }
    if (m.t === "leave") { exit(p, null); return; }
    if (m.t !== "send" || !H.players.has(p.id)) return;
    const net = H.net, at = Math.max(Date.now() + net.rtt / 2 + Math.random() * net.jitter, p.inAt); p.inAt = at;
    if (at > Date.now()) setTimeout(() => { if (!p.closed && H.players.get(p.id) === p) arrive(p, m); }, at - Date.now()); else arrive(p, m);
  };
  const arrive = (p, m) => {
    const data = m.raw ? new Raw(m.raw) : m.data === undefined ? null : m.data, bytes = Buffer.byteLength(m.raw || JSON.stringify(data));
    const now = Date.now() + H.ahead, win = (rate.get(p.id) || []).filter((t) => now - t < L.inWindow);
    win.push(now); rate.set(p.id, win);
    H.stats.maxInBytes = Math.max(H.stats.maxInBytes, bytes); H.stats.maxInWindow = Math.max(H.stats.maxInWindow, win.length);   // 頁面離上限多遠（上限 4096 位元組、20 則）
    if (bytes > L.inMsg) { violation("TOO_LARGE", `${p.id} 送了 ${bytes} 位元組`); H.kick(p, "TOO_LARGE"); return; }
    if (win.length > L.inCount) { violation("RATE", `${p.id} 在 5 秒內送了 ${win.length} 則（幾毫秒以前：${win.map((t) => now - t).join(" ")}）`); H.kick(p, "RATE"); return; }
    H.stats.received++;
    if (H.net.dropIn > 0 && Math.random() < H.net.dropIn) { H.stats.droppedIn++; return; }
    if (!H.players.has(p.id)) return; if (waiting >= L.wait) { H.stats.lost++; fault("QUEUE", `${p.id} 的一則沒有人收：已經有 ${waiting} 則在等`); return; } H.stats.maxWaiting = Math.max(H.stats.maxWaiting, ++waiting); call("onMessage", serverOf(p), data, (m.raw || JSON.stringify(data)).slice(0, 120));      // 伺服器沒在跑的話，輪到的時候就沒人收
  };
  H.disconnect = (p) => { exit(p, null); p.closed = true; p.sink = null; };
  // 斷線一下再回來（頁面會先收到 close、reconnecting: true）
  H.blip = (p, ms = 800) => { exit(p, { t: "status", state: "closed", reason: "NETWORK", reconnecting: true }); setTimeout(() => { if (!p.closed && p.sink) enter(p); }, ms); };
  H.kick = (p, reason = "CLOSED") => { const sink = p.sink; exit(p, null); p.closed = true; if (sink) sink({ t: "status", state: "closed", reason, reconnecting: false }); };      // 直接送出去：不排在模擬的線路後面
  H.setServer = (state) => { H.serverState = state === "down" ? "down" : "up"; toAll({ t: "server", state }); };
  // 空了 60 秒：程式停掉，記憶體沒了
  H.stopProgram = () => { chain = chain.then(async () => { await E.stop(); H.serverState = "none"; }); return chain; };
  // 放了新版本：同一個資料庫，程式重跑，裡面的人重新 onPlayerJoin
  H.restart = (dir) => {
    if (dir) H.dir = dir;
    H.version++;
    ensureProgram(true);
    for (const p of H.players.values()) call("onPlayerJoin", serverOf(p));
    H.onHost({ version: H.version });
    toAll({ t: "updated" });
    return chain;
  };
  H.idle = () => chain;   // 等排隊中的 callback 都跑完
  H.cut = (n = 1) => E.cut(n);      // 測試用：下一個 callback 做完第 n 次 batch 就被停掉
  H.sql = (sql, ...args) => look().query(sql, ...args);
  H.summary = () => ({ version: H.version, server: H.serverState, players: [...H.players.keys()], stats: { ...H.stats, maxMs: +H.stats.maxMs.toFixed(2), maxWork: +H.stats.maxWork.toFixed(1) }, faults: H.faults, violations: H.violations, logs: H.logs.slice(-20), dbBytes: look().size() });
  H.close = async () => { closed = true; if (idleTimer) clearTimeout(idleTimer); await chain.catch(() => {}); if (d1) d1.close(); await E.close(); if (tmp) fs.rmSync(tmp, { recursive: true, force: true }); };
  return H;
}

// 假的訪客：不經瀏覽器，直接照 SDK 在通道上說的話對房間說話（測協定用）
export function createBot(H, id, info) {
  const inbox = [], waiters = [];
  const p = H.connect(id, info, (m) => {
    inbox.push(m);
    for (let i = waiters.length - 1; i >= 0; i--) { const w = waiters[i]; const hit = inbox.find(w.test); if (hit) { waiters.splice(i, 1); clearTimeout(w.timer); w.resolve(hit); } }
  });
  return {
    p, inbox,
    hello() { H.fromPage(p, { t: "hello" }); },
    send(data) { H.fromPage(p, { t: "send", data }); },
    raw(text) { H.fromPage(p, { t: "send", raw: text }); },
    leave() { H.disconnect(p); },
    // 伺服器送來的訊息（只看 data）
    msgs(type) { return inbox.filter((m) => m.t === "message" && (!type || (m.data && m.data.t === type))).map((m) => m.data); },
    clear() { inbox.length = 0; },
    // 等一則符合條件的訊息
    wait(test, ms = 3000) {
      const hit = inbox.find(test);
      if (hit) return Promise.resolve(hit);
      return new Promise((resolve, reject) => { const w = { test, resolve }; w.timer = setTimeout(() => { waiters.splice(waiters.indexOf(w), 1); reject(new Error("等不到訊息")); }, ms); waiters.push(w); });
    },
  };
}
