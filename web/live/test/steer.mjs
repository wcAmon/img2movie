// 走、飛、繞著看、跟著走，用編好的引擎檔（web/live/engine.wasm.gz，就是送給訪客的那一個）做一遍。不開瀏覽器、不用顯示卡：畫圖的函式都是空的，時間自己往前撥，一個場景幾秒到一分鐘
//   node web/live/test/steer.mjs 場景.i2m …      （export scene 寫出來的檔）　WASM=別的引擎檔
// tests/engine.cpp 查的是原生編的程式；編成 WASM 的時候編譯器會做別的最佳化，錯過一次：飛的方向少了兩個軸，按 W 會往上飛
import fs from "node:fs"; import { fileURLToPath } from "node:url"; const files = process.argv.slice(2); if (!files.length) { console.log("用法：node web/live/test/steer.mjs 場景.i2m …"); process.exit(2); }
const wasm = fs.readFileSync(process.env.WASM || fileURLToPath(new URL("../engine.wasm.gz", import.meta.url))), K = { UNSIGNED_BYTE: 0x1401, BYTE: 0x1400, HALF_FLOAT: 0x140b, UNSIGNED_SHORT: 0x1403, SHORT: 0x1402, FLOAT: 0x1406, ALREADY_SIGNALED: 0x911a, CONDITION_SATISFIED: 0x911c, INVALID_INDEX: 0xffffffff };
const some = { getExtension: (n) => n === "WEBGL_provoking_vertex" ? null : ({}), getParameter: () => 16384, checkFramebufferStatus: () => 0x8cd5, getProgramParameter: () => true, getShaderParameter: () => true, getUniformBlockIndex: () => 0, getUniformLocation: () => ({}), clientWaitSync: () => 0x911a, getShaderInfoLog: () => "", getProgramInfoLog: () => "" };      // 假的 WebGL：什麼都不畫，問什麼都說好了
const gl = new Proxy(some, { get: (o, k) => k in o ? o[k] : k in K ? K[k] : /^(create|fence)/.test(k) ? () => ({}) : /^[A-Z0-9_]+$/.test(k) ? 1 : () => {} }), canvas = { getContext: () => gl }, warn = console.warn; globalThis.window = globalThis; globalThis.requestAnimationFrame = (f) => setTimeout(() => f(performance.now()), 0); console.warn = (e) => { if (!/Worker/.test(String(e))) warn(e); };      // Node 沒有網頁的背景執行緒，引擎會改在原地解壓
const { boot } = await import("../engine.mjs"), WALK = 1, FLY = 2, ORBIT = 3, FORTH = 1, UP = 16, DOWN = 32, FAST = 64, FX = 0, FY = 1, FZ = 2, YAW = 9, PITCH = 10, DIST = 11, TURN = 12, PULL = 17;      // engine/web/player.h 的 GO_、HK_ 和 Me 的次序
// 訪客站過的地方。STAND：從第幾秒開始播、站在哪裡、看幾秒，什麼鍵都不按。FOYER：影片停在門關著的那一秒，從門裡面的這幾個位置往外推（電影院的兩扇門只有左邊那扇會開）
const STAND = { ruins: [[17.5, 2.2, -1.2, 13], [17.5, 2, -1.8, 13]], street: [[0, 0.27, -3, 8], [0, 0.5, -3, 8], [0, -5.2, -9.2, 6], [0, -10.8, -23.9, 7], [0, -10, -23.7, 7]] }, FOYER = { cinema: [2, -0.68, -0.3, -0.05, 0.32, 0.7], restaurant: [2, -0.35, 0.15, 0.53] };
let bad = 0; for (const file of files) {
  const b = fs.readFileSync(file), n = b.readUInt32LE(4), A = JSON.parse(b.subarray(8, 8 + n)), where = new Map(), wrong = new Set(), no = (s) => wrong.add(s); let at = 8 + n; for (const [h, size] of A.pieces) { where.set(h, [at, size]); at += size; }
  const { X, P, M, done } = await boot(canvas, { files: { engine: () => wasm }, from: { list: async () => typeof A.list === "string" ? JSON.parse(A.list) : A.list, piece: async (p) => { const [o, size] = where.get(p[3]); return b.buffer.slice(b.byteOffset + o, b.byteOffset + o + size); } } }); await done;
  let t = 1000; const nums = (p, n) => Array.from(new Float64Array(X.memory.buffer, p, n)), me = () => nums(X.me(), 21), eye = () => nums(X.here(), 7).slice(1), run = (n, f) => { for (let i = 0; i < n; i++) { t += 1000 / 60; X.frame(t); if (f) f(i); } }, hold = (k, n, f) => { X.key(k, 1); run(n, f); X.key(k, 0); run(15, f); };      // eye：鏡頭在哪、看著哪
  X.layout(1280, 720, 1, 800); X.start(0, 0, 0); run(3); let folk = 0; while (X.actor(folk) >= 0) folk++;

  // 走十六段，一半停著、一半播放著，每一段轉個方向
  X.go(WALK); run(2); let far = 0, step = 0, bob = 0; for (let k = 0; k < 16; k++) {
    X.play(k & 1); if (k % 4 === 0) { X.go(0); run(2); X.go(WALK); run(2); } const from = me(); let last = from, y = eye()[1]; if (k % 3 === 0) X.key(FAST, 1);
    hold(FORTH, 150, () => { const m = me(), c = eye(); if (![...m, ...c].every(Number.isFinite)) no("走路的數字壞掉"); step = Math.max(step, Math.hypot(m[FX] - last[FX], m[FZ] - last[FZ])); bob = Math.max(bob, Math.abs(c[1] - y)); if (c[1] - m[FY] < 0.9 || c[1] - m[FY] > 2.3) no(`眼睛離腳 ${(c[1] - m[FY]).toFixed(2)} 公尺`); last = m; y = c[1]; });
    X.key(FAST, 0); const m = me(); far = Math.max(far, Math.hypot(m[FX] - from[FX], m[FZ] - from[FZ])); X.look(380, 0, 1); run(6);
  } if (far < 1) no("四面八方都走不動"); if (step > 0.13) no(`走路時一格跳了 ${step.toFixed(2)} 公尺`); if (bob > 0.15) no(`走路時眼睛一格上下跳了 ${bob.toFixed(2)} 公尺`);

  // 站著不動，看他們走過來（並肩的兩個人、牽著馬的人、馬車）：往旁邊讓開一步，不會一路被推著倒退，身體不會穿過鏡頭，視線也不會被轉動。關在門廳裡：站在哪裡往外推，碰到門以後一秒多就出得去；從外面推照樣擋住
  const put = (x, z, yaw, t) => { X.play(0); X.seek(t); X.go(0); run(2); X.go(WALK); run(2); const m = new Float64Array(X.memory.buffer, X.me(), 21); m[FX] = x; m[FZ] = z; m[6] = m[8] = m[PITCH] = 0; m[YAW] = yaw; run(1); }, body = M.actors ? M.actors.map((a) => a.make === "human" || a.make === "horse" || /車$/.test(a.id || "")) : [], told = [];
  for (const [t0, x, z, sec] of STAND[A.id] || []) {
    put(x, z, 0.6, t0); const from = me(); let last = from, hop = 0, a = -1, b = 0, inside = 0; X.play(1); run(sec * 60, (i) => { const m = me(), d = Math.hypot(m[FX] - last[FX], m[FZ] - last[FZ]); hop = Math.max(hop, d); if (d > 1e-3) { if (a < 0) a = i; b = i; } last = m; const w = X.inside ? X.inside() : 0; if (body.some((is, k) => is && Math.floor(w / 2 ** k) % 2)) inside++; }); X.play(0);
    const away = Math.hypot(last[FX] - from[FX], last[FZ] - from[FZ]); told.push(`(${x}, ${z}) 讓了 ${away.toFixed(2)} 公尺、${a < 0 ? 0 : ((b - a + 1) / 60).toFixed(1)} 秒`); if (a < 0) no(`站在 (${x}, ${z})：沒有人走過來，場景改了？`); if (away > 1.5) no(`站在 (${x}, ${z}) 不動，被推了 ${away.toFixed(1)} 公尺`); if (hop > 0.09) no(`站在 (${x}, ${z})：一格被推了 ${hop.toFixed(2)} 公尺`); if (inside) no(`站在 (${x}, ${z})：身體穿過鏡頭 ${inside} 格`); if (last[YAW] !== from[YAW]) no("視線被轉動了");
  }
  if (FOYER[A.id]) { const [t0, ...xs] = FOYER[A.id], took = []; for (const x of xs) {
    put(x, -1.65, Math.PI, t0); let touch = -1, out = -1, last = me()[FZ]; X.key(FORTH, 1); run(360, (i) => { const z = me()[FZ]; if (touch < 0 && i > 15 && z - last < 0.005) touch = i; if (out < 0 && z > 0.35) out = i; last = z; }); X.key(FORTH, 0); run(5); const s = (out - touch) / 60; took.push(out < 0 ? "出不去" : s.toFixed(1)); if (out < 0) no(`門廳裡站在 x = ${x} 往外推，六秒還出不去`); else if (s > 1.7) no(`門廳裡站在 x = ${x}，推了 ${s.toFixed(1)} 秒才出去`);
    put(x, 1.98, 0, t0); X.key(FORTH, 1); run(300); X.key(FORTH, 0); run(5); if (me()[FZ] < 0.1) no(`從外面（x = ${x}）推關著的門，走進去了`); } told.push(`門廳裡往外推，${took.join("、")} 秒出去`); }

  // 平平地往前飛一秒：要往看的方向走，高度不變；再上升、下降到地面
  X.play(0); X.go(0); run(2); X.go(FLY); run(2); new Float64Array(X.memory.buffer, X.me(), 21)[PITCH] = 0; run(1); const a = eye(), yaw = me()[YAW]; hold(FORTH, 60); const c = eye(); hold(UP, 40); const u = eye(); hold(DOWN, 600); const d = eye(), dx = c[0] - a[0], dz = c[2] - a[2], went = Math.hypot(dx, dz);
  if (went < 1.5 || Math.abs(dx / went + Math.sin(yaw)) + Math.abs(dz / went + Math.cos(yaw)) > 0.05) no(`按 W 沒有往看的方向飛（往前 ${went.toFixed(2)} 公尺，上下 ${(c[1] - a[1]).toFixed(2)}）`); if (c[1] < a[1] - 0.05) no("平平地飛卻往下掉"); if (u[1] - c[1] < 1) no("上升沒有作用"); if (d[1] > u[1] - 1) no("下降沒有作用");

  // 繞著看、跟著走：每個人、從四個時刻、用力往同一邊拖。要轉得滿一圈；鏡頭的遠近、高低一格不能變太多（往旁邊是手在轉，不算）
  const black = () => { if (!X.shown) return false; const [cut, lit] = new Float64Array(X.memory.buffer, X.shown(), 3); if (cut && lit > 0.05) no("換鏡頭的那一格沒有先暗下去"); return cut > 0; };
  const wall = (a, b, k) => X.wall(a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k); let walled = 0, steps = 0; const cross = (a, b) => { if (!X.wall) return; const n = Math.ceil(Math.hypot(b[0] - a[0], b[1] - a[1], b[2] - a[2]) / 0.01) || 1; let out = false; steps++; for (let i = 0; i <= n; i++) { const hit = wall(a, b, i / n); if (hit && (out || i === n)) { walled++; return; } out ||= !hit; } };      // 相鄰兩格之間每公分看一次：不能穿過牆和玻璃，也不能停在裡面（換鏡頭的那一格不算）
  let turned = 999, jump = 0, zoom = 0; for (const mode of [ORBIT, ORBIT + 1]) for (let w = 0; w < folk; w++) for (let q = 0; q < 4; q++) {
    X.play(0); X.seek(M.seconds * q / 4); X.go(mode); X.pick(w); run(20); X.play(q & 1); run(120); let from = eye(), all = 0, was = P.t, near = me()[DIST] * me()[PULL]; const ahead = (r) => { const x = r[3] - r[0], z = r[5] - r[2], l = Math.hypot(x, z) || 1; return [x / l, z / l]; };
    for (let i = 0; i < 190; i++) { if (i < 160) X.look(-13.3, 0, 1); run(1); const e = eye(), f = ahead(from), g = ahead(e), l = Math.hypot(f[0] + g[0], f[1] + g[1]) || 1, deep = ((e[0] - from[0]) * (f[0] + g[0]) + (e[2] - from[2]) * (f[1] + g[1])) / l; if (!e.every(Number.isFinite)) no("繞著看的數字壞掉"); all += Math.atan2(f[0] * g[1] - f[1] * g[0], f[0] * g[0] + f[1] * g[1]); const cut = black(); if (!cut) cross(from, e); if (P.t >= was && !cut) jump = Math.max(jump, Math.hypot(deep, e[1] - from[1])); const d = me()[DIST] * me()[PULL]; if (P.t >= was && !cut) zoom = Math.max(zoom, Math.abs(Math.log(d / near))); near = d; was = P.t; from = e; }      // 影片從頭再播的那一格，每個人都回到原來的地方，鏡頭直接換過去
    turned = Math.min(turned, Math.abs(all) * 180 / Math.PI);
  } if (folk && turned < 360) no(`拖了一圈多，只轉 ${turned.toFixed(0)} 度`); if (zoom > 0.3) no(`繞著看時人的大小一格變了 ${((Math.exp(zoom) - 1) * 100).toFixed(0)}%`); if (jump > 0.55) no(`繞著看時鏡頭一格跳了 ${jump.toFixed(2)} 公尺`);

  // 拉遠了繞一圈、拉遠了看影片繞回開頭：鏡頭一格最多移半公尺，他自己走的另外算（換鏡頭那一格不算，而且要是黑的），也不能衝到他或別人的面前
  let slid = 0, close = 99; for (let w = 0; w < folk; w++) {
    const spot = (t, far, turn) => { X.play(0); X.go(0); run(1); X.seek(t); X.go(ORBIT); X.pick(w); run(2); const m = new Float64Array(X.memory.buffer, X.me(), 21); m[DIST] = far; if (turn !== undefined) m[TURN] = turn; run(50); }, track = (n, px) => { let from = eye(); for (let i = 0; i < n; i++) { if (px) X.look(px, 0, 1); run(1); const e = eye(); if (!black()) { slid = Math.max(slid, Math.hypot(e[0] - from[0], e[1] - from[1], e[2] - from[2])); cross(from, e); } from = e; close = Math.min(close, me()[DIST] * me()[PULL]); } };
    spot(1, 9); track(150, -7); for (const deg of [-135, 45]) { spot(M.seconds - 0.3, 14, deg * Math.PI / 180); X.play(1); track(45); }
  } if (slid > 0.6) no(`拉遠了繞著看，鏡頭一格跳了 ${slid.toFixed(2)} 公尺`);

  // 像訪客一樣按著一直拖，慢的（一格 2、5 點）、快的（13 點），近中遠、左右兩邊各一整圈：鏡頭最多停半秒，不然就要換到另一邊。一半的圈每格多讀一次鏡頭（檢查工具都這樣讀）：讀了不能影響它。只算鏡頭、不畫
  let laps = 0, held = 0, leap = 0, turnAt = ""; const think = (n) => { for (let i = 0; i < n; i++) { t += 16.7; if (X.think) X.think(t); else X.frame(t); } }, set = (k, v) => { new Float64Array(X.memory.buffer, X.me(), 21)[k] = v; }, NEAR = [0, 6, 9, 11]; for (let w = 0; w < folk; w++) for (const mode of [ORBIT, ORBIT + 1]) {
    X.play(0); X.go(0); X.seek(Math.min(1, M.seconds / 2)); run(2); for (const far of mode === ORBIT ? NEAR : [8]) for (const dir of [1, -1]) for (const px of mode === ORBIT ? [2, 5, 13] : [5]) {
      X.go(0); think(1); X.go(mode); X.pick(w); think(30); if (far) set(DIST, far); think(30); let x = 0, down = false, still = 0, from = eye(); const id = 100 + laps++;
      for (let i = 0, n = Math.ceil(385 / 180 * Math.PI / 0.006 / px); i < n; i++) { if (!down) { x = dir > 0 ? 1000 : 250; X.down(id, x, 300, 1, 0, 0, 0); down = true; } x -= px * dir; X.drag(id, x, 300); if (x < 250 || x > 1000) { X.up(id, 0, 0, 0); down = false; } think(1); if (laps & 1) X.camera(0); const e = eye(), d = Math.hypot(e[0] - from[0], e[1] - from[1], e[2] - from[2]); if (black()) still = 0; else { still = d < 1e-3 ? still + 1 : 0; leap = Math.max(leap, d); cross(from, e); } if (still > held) { held = still; turnAt = `第 ${w + 1} 個人、${far || "原本的"} 公尺、往${dir > 0 ? "左" : "右"}、一格 ${px} 點`; } from = e; } if (down) X.up(id, 0, 0, 0);
    }
  } if (held > 30) no(`手一直在拖，鏡頭停了 ${held} 格（${turnAt}）`); if (leap > 0.46) no(`拖著繞，鏡頭一格跳了 ${leap.toFixed(2)} 公尺`); if (walled) no(`繞著看時鏡頭有 ${walled} 格穿過牆（一共 ${steps} 格）`); if (laps) told.push(`按著拖 ${laps} 圈，最長停 ${held} 格，一格最多移 ${leap.toFixed(2)}`);

  // 播著的時候每半秒按一次暫停：鏡頭停在那一刻，一公分都不動（正暗下去、要換到牆另一邊的，先換完）；重新整理回來也站在同一個地方。以前會自己滑到「停著的時候最好」的位置，街口最多滑六公尺
  let stops = 0, crept = 0, off = 0; for (const mode of [ORBIT, ORBIT + 1]) for (let w = 0; w < folk; w++) {
    X.play(0); X.go(0); X.seek(0); think(2); X.go(mode); X.pick(w); think(2); X.play(1); for (let i = 0; i < Math.min(M.seconds, 14) * 2; i++) { think(30); X.play(0); let a = eye(); const gap = () => { const e = eye(); return Math.hypot(e[0] - a[0], e[1] - a[1], e[2] - a[2]); }; let d = 0; for (let k = 0; k < 60; k++) { think(1); if (k < 30 && black()) { if (d > 0.1) no(`按了暫停，暗下去之前鏡頭又移了 ${d.toFixed(2)} 公尺`); a = eye(); d = 0; } else d = Math.max(d, gap()); } crept = Math.max(crept, d); stops++; if (i % 8 === 5) { const m = nums(X.me(), 24); X.go(0); think(5); X.go(mode); X.pick(w); new Float64Array(X.memory.buffer, X.me(), 24).set(m); think(10); off = Math.max(off, gap()); } X.play(1); }
  } if (crept > 1e-6) no(`按了暫停，鏡頭自己又移了 ${crept.toFixed(2)} 公尺`); if (off > 1e-6) no(`重新整理回來差 ${off.toFixed(2)} 公尺`); if (stops) told.push(`暫停 ${stops} 次，鏡頭都沒有動`);

  if (wrong.size) bad++; console.log(`${wrong.size ? "✗" : "✓"} ${A.title || A.id}：走最遠 ${far.toFixed(1)} 公尺，一格最多 ${step.toFixed(3)}，眼睛一格最多上下 ${bob.toFixed(3)}；飛一秒 ${went.toFixed(1)}，上升到 ${u[1].toFixed(1)}，下降到 ${d[1].toFixed(2)}${folk ? `；${folk} 個人，拖一圈多最少轉 ${turned.toFixed(0)} 度，遠近高低一格最多變 ${jump.toFixed(2)} 公尺，人的大小一格最多變 ${((Math.exp(zoom) - 1) * 100).toFixed(0)}%，拉到 9、14 公尺一格最多移 ${slid.toFixed(2)}、最近 ${close.toFixed(1)}` : ""}${told.length ? "；" + told.join("；") : ""}${wrong.size ? "　" + [...wrong].join("；") : ""}`);
} console.log(bad ? `${bad} 個場景有問題` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
