// 房間的替身（平台那一側）：誰在房間裡、把 server.js 跑起來、訊息怎麼進出，並且照平台的限制擋。
// 這裡沒有 HTTP：room.mjs 把它接到瀏覽器；測試也可以不經瀏覽器，直接用「假的訪客」對它說話（send.mjs）。
// （從「電影院」那個專案的 tools/ 搬來，加上：限速照「到達的時間」算、每個人 64 則的佇列、頻寬和來回時間）
//
// 照著做的規則（來自 build/living-room 和 build/living-room/backend 兩份說明）：
//   server.js 在第一個人進來時啟動（模組本體 → onStart），空了 60 秒後停掉；記憶體沒了，資料庫留著。callback 一次跑一個。
//   一個 callback：工作 100 毫秒（這台機器量到的時間乘上 cpuScale）、時鐘 500 毫秒、50 個查詢；出錯或超過，這個 callback 送的訊息全部不算。
//   伺服器送出：一則 12 KiB（JSON）、一個 callback 288 則／64 KiB。console.log 一個 callback 4 KiB，只留最近 50 行。
//   頁面送來：一則 4 KiB、任何 5 秒內最多 20 則（照帳號算，重新載入不會歸零），超過就永久斷線（RATE／TOO_LARGE）。算的是到達的時間：網路卡一下，幾則會擠在一起到。
//   送給一個人的訊息排成一列，最多 64 則還沒送出去；滿了，後面的就丟掉，記一筆 SEND。
//   換版本：同一個資料庫上重跑 onStart，再對裡面每個人跑 onPlayerJoin；頁面收到 updated。

import vm from "node:vm";
import fs from "node:fs";
import path from "node:path";
import { openD1, DB_LIMITS, cpuNow } from "./d1.mjs";

export const ROOM_LIMITS = {
  serverJs: 262144, inMsg: 4096, inCount: 20, inWindow: 5000, outMsg: 12288, outCount: 288, outBytes: 65536, envelope: 64,
  queue: 64, logBytes: 4096, logLines: 50, work: 100, clock: 500, overruns: 3, idleStop: 60000, max: 16,
};
const CALLBACKS = ["onStart", "onPlayerJoin", "onPlayerLeave", "onMessage", "onPlayerPage", "onPlayerAway", "onPlayerBack"];
const COLORS = ["#e8b04a", "#6fb7e8", "#e87a6f", "#8fd694", "#c79be8", "#e8d36f"];

export function createRoomHost(opts = {}) {
  const L = ROOM_LIMITS, cpuScale = opts.cpuScale == null ? 9 : opts.cpuScale, dbScale = opts.dbScale == null ? 2 : opts.dbScale;
  const d1 = openD1(opts.dbFile || ":memory:");
  const H = {
    dir: opts.dir, version: 1, players: new Map(), faults: [], violations: [], logs: [], calls: [],
    net: { drop: 0, dropIn: 0, rtt: 0, jitter: 0, rate: 0 }, serverState: "none", d1,
    ahead: 0,   // 測試用：限速看的時鐘往前撥幾毫秒，不必真的等 5 秒
    stats: { callbacks: 0, maxMs: 0, maxWork: 0, maxQueries: 0, maxOutBytes: 0, maxOutCount: 0, maxMsgBytes: 0, maxInBytes: 0, maxInWindow: 0, maxQueue: 0, sent: 0, dropped: 0, droppedIn: 0, received: 0, starts: 0 },
    onHost: opts.onHost || (() => {}),   // 給主機頁的指示（換版本了、重新載入）
  };
  const say = opts.log || (() => {});
  let program = null, context = null, vmParse = null, inCallback = false, cb = null, chain = Promise.resolve(), overruns = 0, idleTimer = null, closed = false;
  const rate = new Map();   // 訪客 id → 最近送來的時間（照帳號算：重新連線也不歸零）

  const fault = (code, detail) => { H.faults.push({ at: Date.now(), code, detail: String(detail || "").slice(0, 400), callback: cb ? cb.name : null }); say(`[fault] ${code} ${detail || ""}`); };
  const violation = (code, detail) => { H.violations.push({ at: Date.now(), code, detail: String(detail || "").slice(0, 400) }); say(`[違反限制] ${code} ${detail || ""}`); };

  // ---- 給 server.js 的 room 和 console ----
  function post(to, msg) {
    if (!inCallback) throw new Error("room: not available here");
    let text;
    try { text = JSON.stringify(msg); } catch { text = undefined; }
    if (typeof text !== "string") throw new Error("room: the message is not JSON");
    const bytes = Buffer.byteLength(text);
    H.stats.maxMsgBytes = Math.max(H.stats.maxMsgBytes, bytes);
    if (bytes > L.outMsg) { violation("OUT_TOO_LARGE", `${bytes} > ${L.outMsg}（${cb.name}）`); throw new Error(`room: the message is too large (${bytes} > ${L.outMsg})`); }
    cb.outCount++; cb.outBytes += bytes + L.envelope;
    if (cb.outCount > L.outCount || cb.outBytes > L.outBytes) { violation("OUT_OVER", `${cb.outCount} 則 ${cb.outBytes} 位元組（${cb.name}）`); throw new Error("room: too many messages in one callback"); }
    cb.out.push({ to, text });
  }
  const roomApi = {
    sendTo(id, msg) { if (typeof id !== "string") throw new Error("room: sendTo needs a player id"); post(id, msg); },
    broadcast(msg) { post(null, msg); },
  };
  const consoleApi = {
    log(...a) {
      const line = a.map((x) => (typeof x === "string" ? x : (() => { try { return JSON.stringify(x); } catch { return String(x); } })())).join(" ");
      if (cb) { cb.logBytes += Buffer.byteLength(line) + 1; if (cb.logBytes > L.logBytes) return; }
      H.logs.push(line); if (H.logs.length > L.logLines) H.logs.shift();
      say("[server] " + line);
    },
  };

  // ---- 把 server.js 跑起來 ----
  function loadProgram() {
    program = null; context = null;
    const file = path.join(H.dir, "server.js");
    if (!fs.existsSync(file)) { H.serverState = "none"; return; }
    const src = fs.readFileSync(file, "utf8");
    if (Buffer.byteLength(src) > L.serverJs) { fault("SERVER_JS_TOO_LARGE", Buffer.byteLength(src)); H.serverState = "down"; return; }
    if (/^\s*import[\s{*"']/m.test(src)) { fault("SERVER_JS_COMPILE", "server.js 不能 import"); H.serverState = "down"; return; }
    const body = src.replace(/^export\s+(?=(?:async\s+)?function\b|const\b|let\b|var\b|class\b)/gm, "");
    const code = `(function () { "use strict";\n${body}\nreturn { ${CALLBACKS.map((n) => `${n}: typeof ${n} === "function" ? ${n} : undefined`).join(", ")} };\n})()`;
    context = vm.createContext({ room: roomApi, db: d1.db, console: consoleApi, atob, btoa });
    vm.runInContext("delete globalThis.WebAssembly; delete globalThis.Intl; delete globalThis.SharedArrayBuffer; delete globalThis.Atomics;", context);
    vmParse = vm.runInContext("(s) => JSON.parse(s)", context);
    d1.use.enabled = false;   // 模組本體不能用 room 和 db
    try { program = new vm.Script(code, { filename: "server.js" }).runInContext(context, { timeout: 3000 }); H.serverState = "up"; H.stats.starts++; }
    catch (e) { fault("SERVER_JS_COMPILE", e && e.stack ? e.stack.split("\n").slice(0, 3).join(" | ") : e); program = null; H.serverState = "down"; }
    finally { d1.use.enabled = true; }
    overruns = 0;
  }

  // 一次跑一個 callback
  function call(name, makeArgs) {
    chain = chain.then(() => run(name, makeArgs)).catch((e) => { inCallback = false; cb = null; fault("HOST", e && e.stack ? e.stack : e); });
    return chain;
  }
  // 程式還沒跑就跑起來（模組本體 → onStart）；排在隊伍裡，所以不會和別的 callback 交錯
  function ensureProgram(fresh) {
    chain = chain.then(async () => {
      if (closed) return;
      if (fresh) { program = null; context = null; H.serverState = "none"; }
      if (program || H.serverState === "down") return;
      loadProgram();
      if (program) await run("onStart", () => []);
    }).catch((e) => { inCallback = false; cb = null; fault("HOST", e && e.stack ? e.stack : e); });
    return chain;
  }
  async function run(name, makeArgs) {
    {
      if (closed || !program || typeof program[name] !== "function" || H.serverState !== "up") return;
      cb = { name, out: [], outCount: 0, outBytes: 0, logBytes: 0 };
      d1.reset(); inCallback = true;
      const t0 = cpuNow();
      let failed = null;
      try { await program[name](...makeArgs()); } catch (e) { failed = e; }
      inCallback = false;
      const ms = cpuNow() - t0, dbMs = d1.use.ms, work = Math.max(0, ms - dbMs) * cpuScale + dbMs * dbScale;
      const S = H.stats;
      S.callbacks++; S.maxMs = Math.max(S.maxMs, ms); S.maxWork = Math.max(S.maxWork, work); S.maxQueries = Math.max(S.maxQueries, d1.use.queries);
      S.maxOutBytes = Math.max(S.maxOutBytes, cb.outBytes); S.maxOutCount = Math.max(S.maxOutCount, cb.outCount);
      H.calls.push({ name, ms: +ms.toFixed(2), dbMs: +dbMs.toFixed(2), work: +work.toFixed(1), queries: d1.use.queries, out: cb.outCount, outBytes: cb.outBytes, failed: !!failed });
      // 找哪個 callback 重：CB_TOP=50 node e2e.mjs … 會把換算後超過 50 毫秒的都印出來（連同是哪一則訊息）
      if (process.env.CB_TOP && work > Number(process.env.CB_TOP)) console.error(`[callback] ${name} 工作 ${work.toFixed(0)}（這台 ${ms.toFixed(1)}，資料庫 ${dbMs.toFixed(1)}）${d1.use.queries} 個查詢，送出 ${cb.outCount} 則 ${cb.outBytes} 位元組　${makeArgs.tag || ""}`);
      if (H.calls.length > 400) H.calls.shift();
      let bad = false;
      if (failed) { bad = true; fault(/^db: too many queries/.test(failed.message || "") ? "QUERIES" : "THROW", `${name}: ${failed && failed.message ? failed.message : failed}`); }
      if (d1.use.slow) violation("SLOW_QUERY", `${name}：有 ${d1.use.slow} 句超過 ${DB_LIMITS.queryMs} 毫秒`);
      if (work > L.work || ms > L.clock) {
        bad = true; fault("BUDGET", `${name}: 工作 ${work.toFixed(0)} 毫秒（這台 ${ms.toFixed(1)} 毫秒，其中資料庫 ${dbMs.toFixed(1)}）`);
        if (++overruns >= L.overruns) { H.serverState = "down"; toAll({ t: "server", state: "down" }); fault("DOWN", "連續三次超過時間"); }
      } else overruns = 0;
      const out = cb.out; cb = null;
      if (bad) return;   // 出錯或超時：這個 callback 送的訊息都不算
      for (const m of out) {
        const data = JSON.parse(m.text);
        for (const p of H.players.values()) if (m.to === null || m.to === p.id) deliver(p, { t: "message", from: null, data }, true);
      }
    }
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
  const serverOf = (p) => ({ ...publicOf(p), shard: 1, away: false });
  const vmPlayer = (p) => () => [vmParse(JSON.stringify(serverOf(p)))];

  function enter(p) {
    if (idleTimer) { clearTimeout(idleTimer); idleTimer = null; }
    ensureProgram(false);
    H.players.set(p.id, p);
    deliver(p, { t: "welcome", me: publicOf(p), max: L.max, players: [...H.players.values()].filter((x) => x !== p).map(publicOf), pages: {}, away: false, shard: 1, total: H.players.size, maxTotal: 256 });
    if (H.serverState === "down") deliver(p, { t: "server", state: "down" });
    toAll({ t: "join", player: publicOf(p) }, p);
    toAll({ t: "count", total: H.players.size }, p);
    call("onPlayerJoin", vmPlayer(p));
  }
  function exit(p, tellPage) {
    if (!H.players.has(p.id)) return;
    H.players.delete(p.id);
    if (tellPage) deliver(p, tellPage);
    toAll({ t: "leave", id: p.id });
    toAll({ t: "count", total: H.players.size });
    call("onPlayerLeave", vmPlayer(p));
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
    const bytes = Buffer.byteLength(JSON.stringify(m.data === undefined ? null : m.data));
    const now = Date.now() + H.ahead, win = (rate.get(p.id) || []).filter((t) => now - t < L.inWindow);
    win.push(now); rate.set(p.id, win);
    H.stats.maxInBytes = Math.max(H.stats.maxInBytes, bytes); H.stats.maxInWindow = Math.max(H.stats.maxInWindow, win.length);   // 頁面離上限多遠（上限 4096 位元組、20 則）
    if (bytes > L.inMsg) { violation("TOO_LARGE", `${p.id} 送了 ${bytes} 位元組`); exit(p, { t: "status", state: "closed", reason: "TOO_LARGE", reconnecting: false }); p.closed = true; return; }
    if (win.length > L.inCount) { violation("RATE", `${p.id} 在 5 秒內送了 ${win.length} 則`); exit(p, { t: "status", state: "closed", reason: "RATE", reconnecting: false }); p.closed = true; return; }
    H.stats.received++;
    if (H.net.dropIn > 0 && Math.random() < H.net.dropIn) { H.stats.droppedIn++; return; }
    if (!program || H.serverState !== "up") return;   // 伺服器沒在跑：訊息沒人收
    const text = JSON.stringify(m.data);
    if (H.players.has(p.id)) call("onMessage", Object.assign(() => [vmParse(JSON.stringify(serverOf(p))), vmParse(text)], { tag: text.slice(0, 120) }));
  };
  H.disconnect = (p) => { exit(p, null); p.closed = true; p.sink = null; };
  // 斷線一下再回來（頁面會先收到 close、reconnecting: true）
  H.blip = (p, ms = 800) => { exit(p, { t: "status", state: "closed", reason: "NETWORK", reconnecting: true }); setTimeout(() => { if (!p.closed && p.sink) enter(p); }, ms); };
  H.kick = (p, reason = "CLOSED") => { exit(p, { t: "status", state: "closed", reason, reconnecting: false }); p.closed = true; };
  H.setServer = (state) => { H.serverState = state === "down" ? "down" : program ? "up" : "none"; toAll({ t: "server", state }); };
  // 空了 60 秒：程式停掉，記憶體沒了
  H.stopProgram = () => { chain = chain.then(() => { program = null; context = null; H.serverState = "none"; }); return chain; };
  // 放了新版本：同一個資料庫，程式重跑，裡面的人重新 onPlayerJoin
  H.restart = (dir) => {
    if (dir) H.dir = dir;
    H.version++;
    ensureProgram(true);
    for (const p of H.players.values()) call("onPlayerJoin", vmPlayer(p));
    H.onHost({ version: H.version });
    toAll({ t: "updated" });
    return chain;
  };
  H.idle = () => chain;   // 等排隊中的 callback 都跑完
  H.sql = (sql, ...args) => d1.query(sql, ...args);
  H.summary = () => ({ version: H.version, server: H.serverState, players: [...H.players.keys()], stats: { ...H.stats, maxMs: +H.stats.maxMs.toFixed(2), maxWork: +H.stats.maxWork.toFixed(1) }, faults: H.faults, violations: H.violations, logs: H.logs.slice(-20), dbBytes: d1.size() });
  H.close = async () => { closed = true; if (idleTimer) clearTimeout(idleTimer); await chain.catch(() => {}); d1.close(); };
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
