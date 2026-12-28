// 閉著的嘴裡沒有光（glsl/cast.frag.glsl）：這條規則只能用在長著嘴的那一塊表面。掛在臉上的東西（眼鏡、口罩）離嘴巴也不到六公分，一起算的話，鏡框下緣會黑一段。
// 用編好的引擎檔做一遍，不開瀏覽器、不用顯示卡：畫圖的函式都是空的，只記下每一次畫人的時候告訴著色器「嘴巴在哪裡」
//   node web/live/test/mouth.mjs 場景.i2m …      （export scene 寫出來的檔，要有人）　WASM=別的引擎檔
import fs from "node:fs"; import { fileURLToPath } from "node:url"; const files = process.argv.slice(2); if (!files.length) { console.log("用法：node web/live/test/mouth.mjs 場景.i2m …"); process.exit(2); }
const wasm = fs.readFileSync(process.env.WASM || fileURLToPath(new URL("../engine.wasm.gz", import.meta.url))), K = { UNSIGNED_BYTE: 0x1401, BYTE: 0x1400, HALF_FLOAT: 0x140b, UNSIGNED_SHORT: 0x1403, SHORT: 0x1402, FLOAT: 0x1406, ALREADY_SIGNALED: 0x911a, CONDITION_SATISFIED: 0x911c, INVALID_INDEX: 0xffffffff }; let drawn = null, on = null;
const some = { getExtension: (n) => n === "WEBGL_provoking_vertex" ? null : ({}), getParameter: () => 16384, checkFramebufferStatus: () => 0x8cd5, getProgramParameter: () => true, getShaderParameter: () => true, getUniformBlockIndex: () => 0, clientWaitSync: () => 0x911a, getShaderInfoLog: () => "", getProgramInfoLog: () => "", getUniformLocation: (p, name) => ({ name }),
  // 每支程式記得自己的設定（引擎不重送一樣的），真的會用這條規則的才記
  createShader: () => ({}), createProgram: () => ({ src: "", now: {} }), shaderSource: (h, src) => { h.src = src; }, attachShader: (p, h) => { p.src += h.src; p.asks = /uMouth\.w *< *1\.0/.test(p.src) && /#define KIND [06]\b/.test(p.src); }, useProgram: (p) => { on = p; },
  uniform4f: (l, ...v) => { on.now[l.name] = v; }, drawElements: () => { if (drawn && on.asks) drawn.push([on.now.uPart[0], ...on.now.uMouth]); } };      // uPart 的第一個數：這一塊的頂點從第幾個開始
const gl = new Proxy(some, { get: (o, k) => k in o ? o[k] : k in K ? K[k] : /^(create|fence)/.test(k) ? () => ({}) : /^[A-Z0-9_]+$/.test(k) ? 1 : () => {} }), canvas = { getContext: () => gl }, warn = console.warn; globalThis.window = globalThis; globalThis.requestAnimationFrame = (f) => setTimeout(() => f(performance.now()), 0); console.warn = (e) => { if (!/Worker/.test(String(e))) warn(e); };
const { boot } = await import("../engine.mjs"); let bad = 0;
for (const file of files) {
  const b = fs.readFileSync(file), n = b.readUInt32LE(4), A = JSON.parse(b.subarray(8, 8 + n)), where = new Map(); let at = 8 + n; for (const [h, size] of A.pieces) { where.set(h, [at, size]); at += size; } const M = typeof A.list === "string" ? JSON.parse(A.list) : A.list;
  const { X, done } = await boot(canvas, { files: { engine: () => wasm }, from: { list: async () => M, piece: async (p) => { const [o, size] = where.get(p[3]); return b.buffer.slice(b.byteOffset + o, b.byteOffset + o + size); } } }); await done;
  X.layout(1280, 720, 1, 800); X.start(0, 0, 0); let t = 1000; const run = (k) => { for (let i = 0; i < k; i++) X.frame(t += 1000 / 60); }; run(3); drawn = []; X.play(0); for (let q = 0; q < 6; q++) { X.seek(M.seconds * q / 6); run(3); } const all = drawn; drawn = null;
  const mouths = new Map(), parts = new Set(); for (const [part, x, y, z, open] of all) { parts.add(part); if (open < 1.5) { const k = [x, y, z].map((v) => v.toFixed(5)).join(); mouths.set(k, (mouths.get(k) || new Set()).add(part)); } }
  const most = Math.max(0, ...[...mouths.values()].map((s) => s.size)), ok = mouths.size > 0 && most === 1; if (!ok) bad++; console.log(`${ok ? "✓" : "✗"} ${A.title || A.id}：${parts.size} 塊表面會問嘴巴在哪，看到 ${mouths.size} 個位置的嘴，一張嘴最多用在 ${most} 塊上${mouths.size ? most > 1 ? "（只能有長著嘴的那一塊）" : "" : "（這個場景要有人）"}`);
}
console.log(bad ? `${bad} 個場景不對` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
