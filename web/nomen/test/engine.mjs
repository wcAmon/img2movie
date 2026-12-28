// 跑 server.js 的那一邊：自己一個行程，一行一個 JSON 進來、一行一個 JSON 回去。
//   node --jitless --expose-gc --max-semi-space-size=64 engine.mjs 資料庫檔 倍數 [old]
// 平台跑 server.js 的引擎（QuickJS 編成 WASM）沒有即時編譯，永遠是第一次的速度。一般的 Node 會把常跑的部分編譯成機器碼，快幾百倍，在這裡量到的時間完全不能信。
// 所以這裡用 --jitless（也是一步一步解讀），再照量過的比例換算（2026-12-27 在 Apple M4 Pro 上，同一份 server.js、同樣的訊息，和平台的引擎各跑一次，十五種訊息都差不多；
// 只有一長串整數運算會低估三倍，例如在 server.js 裡算雜湊）：
//   程式本身：平台的引擎是這裡的 LIKE 倍；資料庫差不多；平台的核心每送一則，都要數它有幾個位元組：先看有沒有英數字以外的字，看一個字要 LOOK 毫秒；有的話，再用三次正規表示式數，一個字要 COUNT 毫秒。
//   （2026-12-28 10:21 平台改成這樣，60 KB 的英數字從 29.6 毫秒變 8.6 毫秒。以前不管有沒有，都用正規表示式數：第三個參數寫 old，就照以前的算。）
//   平台的 JSON.stringify 每深一層，都要把上面每一層再看一遍（怕有繞回來的）：一千九百層的陣列在平台上要 70 毫秒，當成訊息送出去要 150。Node 沒有這一步，照層數的平方另外加（DEEP）。
//   平台的機器再慢 SCALE 倍：同一則訊息在那台電腦的平台引擎上 32 毫秒，在平台上是 100 毫秒上下。
//   每個 callback 之前先跑一小段固定的程式，看這台電腦現在多快（那時候是 REF 毫秒）：電腦忙、換到省電的核心、或換一台電腦，量到的都換算成同一把尺。
// 回答的 us 已經換算成「平台的引擎在那台電腦上要多久」；100 毫秒的上限再乘上倍數。
// 程式看到的 Date.now 不是量的，是照它做了幾件事估的（clock）：電腦忙的時候量到的會多一兩倍，程式以為時間不夠就提早收工，同一項測試這次一則送九列、下次送三列。
//   GUESS：查一次、拿回一列、進出資料庫一個字、送一則、送一個字，各要幾毫秒；2026-12-27 拿三十四種訊息量出來再配的，大多差不到一毫秒。資料庫自己的那一份很小，照量的。
//   只跑迴圈、不查也不送的程式，這個時鐘看不到；但 100 毫秒的上限是用量的，一樣擋得下來。
import vm from "node:vm"; import readline from "node:readline"; import { openD1, cpuNow } from "./d1.mjs";
export const SCALE = 3.1; const LIKE = 13, COUNT = 0.45e-3, LOOK = 0.13e-3, DEEP = 6e-6, REF = 0.085;
export const GUESS = { query: 0.117, row: 0.024, read: 7.7e-6, out: 0.256, sent: 2.4e-6 };
export const LIMIT = { work: 100, queries: 50, out: 288, bytes: 65536, log: 4096 }, NAMES = ["onStart", "onPlayerJoin", "onPlayerLeave", "onMessage", "onPlayerPage", "onPlayerAway", "onPlayerBack"];
export const KERNEL = `(() => {
  const { parse, stringify } = JSON, exec = RegExp.prototype.exec, S = { live: false, old: false, out: [], bytes: 2, chars: 0, look: 0, deep: 0, bad: "", logs: [], size: 0 };
  const steep = (v, k) => { let n = 0; for (; v && typeof v === "object" && n < 5000; n++) v = Object.values(v).pop(); S.deep += k * n * n; }; JSON.stringify = (v, ...a) => { steep(v, 1); return stringify(v, ...a); };
  const count = (s) => { if (RegExp.prototype.exec === exec) { const i = S.old ? 0 : s.search(/[^\\x00-\\x7f]/); if (!S.old) S.look += i < 0 ? s.length : i + 1; if (i >= 0) S.chars += s.length; } return S.wide(s); };      // 程式換掉 exec 的話，平台那一步就不花時間（數錯了主機還會再數一次）
  const post = (head, msg) => { if (!S.live) throw new Error("room: not available here"); steep(msg, 2.2); const m = stringify(msg === undefined ? null : msg, (k, v) => v); if (typeof m !== "string") { S.bad = "the message is not JSON"; return; } S.bytes += count("{" + head + ',"msg":' + m + "}") + 1; S.out.push([head, m]); if (S.out.length > ${LIMIT.out}) S.bad = "more than ${LIMIT.out} commands in one callback"; if (S.bytes > ${LIMIT.bytes}) S.bad = "the commands are more than ${LIMIT.bytes} bytes of JSON"; };
  const room = Object.freeze({ sendTo(id, msg) { if (typeof id !== "string" || !id) throw new TypeError("room.sendTo: the player id must be a non-empty string"); post('"op":"sendTo","to":' + stringify(id), msg); }, broadcast(msg, o) { const to = o && o.to === "all" ? ',"scope":"all"' : o && Number.isInteger(o.shard) ? ',"scope":"shard","shard":' + o.shard : ""; post('"op":"broadcast"' + to, msg); } });
  const console = Object.freeze({ log(...a) { const line = a.map((x) => typeof x === "string" ? x : (() => { try { return stringify(x); } catch { return String(x); } })()).join(" "); if ((S.size += line.length + 1) <= ${LIMIT.log}) S.logs.push(line); } });
  Date.now = () => S.now(); return { S, room, console, parse };
})()`;
// server.js 是一個模組；這裡把它包成一個函式，回傳它匯出的那幾個 callback
export const bare = () => { const c = vm.createContext({}); vm.runInContext("delete globalThis.WebAssembly; delete globalThis.Intl; delete globalThis.SharedArrayBuffer; delete globalThis.Atomics;", c); return c; };
export const script = (src) => new vm.Script(`(function () { "use strict";\n${src.replace(/^export\s+(?=(?:async\s+)?function\b|const\b|let\b|var\b|class\b)/gm, "")}\nreturn { ${NAMES.map((n) => `${n}: typeof ${n} === "function" ? ${n} : undefined`).join(", ")} };\n})()`, { filename: "server.js" });
const gc = globalThis.gc || (() => {}); let t0 = 0, wall = 0, scale = SCALE, pace = 1, cut = 0, stopped = null, old = false;      // cut：測試用，下一個 callback 做完第幾次 batch 就停在那裡（平台中途停掉就是這樣：資料庫已經寫了，程式沒有下文）
const spent = (ms = cpuNow() - t0) => { const db = d1.use.ms; return ((Math.max(0, ms - db) * LIKE + db) * REF) / pace + (K ? K.S.chars * COUNT + K.S.look * LOOK + K.S.deep * DEEP : 0); };      // 這個 callback 到現在，平台的引擎在這台電腦上要多久
export const guess = (u, S) => u.queries * GUESS.query + u.rows * GUESS.row + u.chars * GUESS.read + S.out.length * GUESS.out + S.bytes * GUESS.sent + S.chars * COUNT + S.look * LOOK + S.deep * DEEP;
const clock = () => guess(d1.use, K.S) + d1.use.ms * REF / pace;
const words = Array.from({ length: 40 }, (_, i) => `word-${i}`), probe = () => { const t = cpuNow(); let n = 0; for (let k = 0; k < 12; k++) for (const w of words) { const o = { w, k, s: w + k }; n += o.s.charCodeAt(o.s.length - 1) + JSON.stringify(o).length; } return n > 0 ? cpuNow() - t : 0; };
const again = () => { const t = cpuNow(); pace = Math.max(pace, Math.min(probe(), probe())); t0 += cpuNow() - t; };      // 說它超時之前，再看一次這台電腦多忙：做到一半才忙起來的，開頭那一次看不出來
const over = () => { if (K === null || !K.S.live || spent() * scale <= LIMIT.work) return false; again(); return spent() * scale > LIMIT.work; };
const begin = () => { pace = Math.max(0.02, Math.min(probe(), probe())); d1.reset(); K.S.chars = K.S.look = K.S.deep = 0; wall = Date.now(); t0 = cpuNow(); };
let program = null, K = null, d1 = null;
function load(src) {
  program = K = null; if (/^\s*import[\s{*"']/m.test(src)) return { err: "server.js 不能 import", kind: "COMPILE" };
  const context = bare();
  const db = Object.freeze({ ...d1.db, batch: async (l) => { const r = await d1.db.batch(l); if (cut && !--cut) { stopped(); await new Promise(() => {}); } return r; } });
  K = vm.runInContext(KERNEL, context); K.S.old = old; K.S.now = () => Math.floor(wall + clock() * scale); K.S.wide = (s) => Buffer.byteLength(s); Object.assign(context, { room: K.room, console: K.console, db }); d1.use.enabled = false;      // 模組本體不能用 room 和 db
  begin(); try { program = script(src).runInContext(context, { timeout: 3000 }); } catch (e) { return { err: String((e && e.stack) || e).split("\n").slice(0, 3).join(" | "), kind: "COMPILE" }; } finally { d1.use.enabled = true; } return { us: spent() * 1000 };
}
async function call(name, player, msg) {
  if (!program) return { err: "no program", kind: "HOST" }; if (typeof program[name] !== "function") return { us: 0 }; const S = K.S; Object.assign(S, { live: true, out: [], bytes: 2, bad: "", logs: [], size: 0 });
  begin(); const args = name === "onStart" ? [] : [K.parse(player)]; if (name === "onMessage") args.push(K.parse(msg)); let bad = null; const end = new Promise((ok) => { stopped = () => ok("cut"); }); try { if (await Promise.race([program[name](...args), end]) === "cut") return { us: LIMIT.work / scale * 1000, queries: d1.use.queries, kind: "BUDGET", err: `${name} 做到一半被停掉（測試）` }; } catch (e) { bad = e; } finally { S.live = false; } const cpu = cpuNow() - t0; let ms = spent(cpu); if (ms * scale > LIMIT.work) { again(); ms = spent(cpu); }
  const r = { us: ms * 1000, db: d1.use.ms * 1000, queries: d1.use.queries, logs: S.logs, commands: null }; if (ms * scale > LIMIT.work) return { ...r, kind: "BUDGET", err: `${name} ran ${(ms * scale).toFixed(1)}ms against its ${LIMIT.work}ms budget` };
  if (bad) return { ...r, kind: "EXCEPTION", err: String((bad && bad.message) || bad) }; if (S.bad) return { ...r, kind: "OUTPUT", err: S.bad }; return { ...r, commands: S.out.map(([h, m]) => JSON.parse(`{${h},"msg":${m}}`)) };
}
if (process.argv[1] && process.argv[1].endsWith("engine.mjs")) {
  scale = Number(process.argv[3]) || SCALE; old = process.argv[4] === "old"; d1 = openD1(process.argv[2], { over });
  for await (const line of readline.createInterface({ input: process.stdin, crlfDelay: Infinity })) { const q = JSON.parse(line); let a; if (q.op === "load") a = load(q.src); else if (q.op === "call") a = await call(q.cb, JSON.stringify(q.player), q.text || JSON.stringify(q.msg)); else { if (q.op === "stop") program = null; if (q.op === "scale") scale = q.scale; if (q.op === "cut") cut = q.n; a = {}; } process.stdout.write(JSON.stringify(a) + "\n"); gc({ type: "minor" }); }      // 垃圾回收在兩則之間做：不要算到哪一則頭上
}
