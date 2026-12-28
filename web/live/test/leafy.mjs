// 全場景的葉子一起算的遮蔽（engine/live/live.cpp 的 leafField）：每一個有樹的場景，全部收齊之後都要有，沒有人物的也要；第一眼不等它。一邊不超過 256 格（顯示卡只保證這麼多）
// 用編好的引擎檔做一遍，不開瀏覽器、不用顯示卡：畫圖的函式都是空的，只記下送給顯示卡的那一塊有多大、最暗到哪裡
//   node web/live/test/leafy.mjs 場景.i2m …      （export scene 寫出來的檔，要有樹或矮樹叢）　WASM=別的引擎檔
import fs from "node:fs"; import { fileURLToPath } from "node:url"; const files = process.argv.slice(2); if (!files.length) { console.log("用法：node web/live/test/leafy.mjs 場景.i2m …"); process.exit(2); }
const wasm = fs.readFileSync(process.env.WASM || fileURLToPath(new URL("../engine.wasm.gz", import.meta.url))), R8 = 0x8229, D3 = 0x806f, K = { UNSIGNED_BYTE: 0x1401, BYTE: 0x1400, HALF_FLOAT: 0x140b, UNSIGNED_SHORT: 0x1403, SHORT: 0x1402, FLOAT: 0x1406, ALREADY_SIGNALED: 0x911a, CONDITION_SATISFIED: 0x911c, INVALID_INDEX: 0xffffffff, TEXTURE_3D: D3 }; let on = null, sent = [];
const some = { getExtension: (n) => n === "WEBGL_provoking_vertex" ? null : ({}), getParameter: () => 16384, checkFramebufferStatus: () => 0x8cd5, getProgramParameter: () => true, getShaderParameter: () => true, getUniformBlockIndex: () => 0, clientWaitSync: () => 0x911a, getShaderInfoLog: () => "", getProgramInfoLog: () => "", getUniformLocation: () => ({}),
  bindTexture: (g, t) => { if (g === D3) on = t; }, texStorage3D: (g, m, f, w, h, d) => { if (g === D3 && on) on.is = f === R8 ? [w, h, d] : null; },      // 只有這一塊是一格一個位元組的 3D 貼圖
  texSubImage3D: (g, l, x, y, z, w, h, d, f, t, a, at) => { if (g !== D3 || !on || !on.is) return; if (a.BYTES_PER_ELEMENT !== 1) throw new Error("一格一個位元組的貼圖，拿到的是 " + a.constructor.name); let least = 255;      // 型別的常數沒給對的話，讀到的是別的數字，最暗永遠是 0，看起來都過
    for (let i = 0; i < w * h * d; i++) least = Math.min(least, a[(at || 0) + i]); sent.push({ n: on.is, least }); } };
const gl = new Proxy(some, { get: (o, k) => k in o ? o[k] : k in K ? K[k] : /^(create|fence)/.test(k) ? () => ({}) : /^[A-Z0-9_]+$/.test(k) ? 1 : () => {} }), canvas = { getContext: () => gl }, warn = console.warn; globalThis.window = globalThis; globalThis.requestAnimationFrame = (f) => setTimeout(() => f(performance.now()), 0); console.warn = (e) => { if (!/Worker/.test(String(e))) warn(e); };
const { boot } = await import("../engine.mjs"); let bad = 0;
for (const file of files) {
  const b = fs.readFileSync(file), n = b.readUInt32LE(4), A = JSON.parse(b.subarray(8, 8 + n)), where = new Map(); let at = 8 + n; for (const [h, size] of A.pieces) { where.set(h, [at, size]); at += size; } const M = typeof A.list === "string" ? JSON.parse(A.list) : A.list; sent = [];
  const { done } = await boot(canvas, { files: { engine: () => wasm }, from: { list: async () => M, piece: async (p) => { const [o, size] = where.get(p[3]); return b.buffer.slice(b.byteOffset + o, b.byteOffset + o + size); } } }); await done;
  const last = sent.at(-1) || { n: [0, 0, 0], least: 255 }, cells = last.n[0] * last.n[1] * last.n[2], ok = cells > 1000 && last.least > 0 && last.least < 200 && Math.max(...last.n) <= 256 && (sent.length < 2 || sent[0].n.every((x) => x === 1)); if (!ok) bad++;
  console.log(`${ok ? "✓" : "✗"} ${A.title || A.id}：${M.pieces.some((p) => p[0] === 7) ? "有" : "沒有"}人物；送了 ${sent.length} 次，最後 ${last.n.join("×")} 格、最暗 ${last.least}／255${cells > 1 ? "" : "（沒有算）"}`);
}
console.log(bad ? `${bad} 個場景不對` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
