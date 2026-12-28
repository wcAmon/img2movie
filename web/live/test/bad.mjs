// 讀到壞掉的場景，網頁要講得出理由，不能整頁停住：拿好的 .i2m 隨便改壞，走一遍真的開場（web/live/engine.mjs 的 boot ＋ engine.wasm），不必開瀏覽器。
//   node web/live/test/bad.mjs [-n 每個檔幾次] [-s 種子] [-o 只做第幾次] a.i2m [b.i2m …]
// 顯示卡是假的：什麼都不畫，只檢查要搬過去的資料有沒有超出範圍。先看好的開得起來、幾種存心寫錯的目錄，再隨便改壞：改一包的位元組、截斷、把個數改很大、換成別的包，或改目錄；
// 最後把整個檔改壞，看 web/live/parcel.mjs 收不收。最小的場景檔：SMALL_I2M=small.i2m img2movie-tests 壞掉的檔
// 不可以：引擎當掉（unreachable、out of bounds）、看不懂的錯誤訊息、等很久（二十秒，或是好的那一份的十倍）還沒有結果、背景執行緒沒收掉
import fs from "node:fs"; import { resolveObjectURL } from "node:buffer"; import { Worker as Thread } from "node:worker_threads"; import path from "node:path"; import { gunzipSync } from "node:zlib"; import { fileURLToPath } from "node:url";
const arg = process.argv.slice(2), num = (k, d) => { const i = arg.indexOf(k); return i < 0 ? d : +arg.splice(i, 2)[1]; }, N = num("-n", 40), SEED = num("-s", 1), ONLY = num("-o", -1); let slow = 20; if (!arg.length) { console.log("用法：node web/live/test/bad.mjs [-n 每個檔幾次] a.i2m …"); process.exit(2); }
const here = path.dirname(fileURLToPath(import.meta.url)), wasm = gunzipSync(fs.readFileSync(path.join(here, "../engine.wasm.gz")));
// 背景執行緒：真的另開一條，收送訊息和瀏覽器一樣。threads：還有幾條沒收掉
let threads = 0, extra = ""; const said = [];
const FULL = "const real = WebAssembly.instantiate; WebAssembly.instantiate = async (...a) => { const X = (await real(...a)).exports; return { exports: { ...X, pk_build(way) { for (let n = 2 ** 30; n > 99; n /= 2) while (X.alloc(n)); return X.pk_build(way); } } }; };";      // 排成一整塊之前先把記憶體要光（只是要，沒有寫，不會真的佔用），當作場景太大
const NONE = "const real = WebAssembly.instantiate; WebAssembly.instantiate = async (...a) => ({ exports: { ...(await real(...a)).exports, pk_size: () => 0 } });";      // 擺的東西太多，引擎什麼都不交（crate.cpp 的 build）
globalThis.Worker = class {
  constructor(url) { threads++; this.wait = []; resolveObjectURL(url).text().then((src) => { if (this.over) return; const t = this.t = new Thread(`const { parentPort: q } = require("node:worker_threads"); globalThis.postMessage = (m, move) => q.postMessage(m, move); console.error = (e) => q.postMessage({ said: String(e && e.stack || e) }); let onmessage; q.on("message", (data) => onmessage({ data })); ${extra}\n${src}`, { eval: true }); t.on("message", (data) => { if (data.said) said.push(data.said); else this.onmessage({ data }); }); t.on("error", (e) => this.onerror(e)); for (const m of this.wait) t.postMessage(...m); }); }
  postMessage(m, move) { if (this.t) this.t.postMessage(m, move); else this.wait.push([m, move]); } terminate() { if (!this.over) threads--; this.over = true; if (this.t) this.t.terminate(); }
};
globalThis.window = globalThis; globalThis.requestAnimationFrame = (f) => setImmediate(() => f(performance.now())); const { boot } = await import("../engine.mjs"), { openParcel } = await import("../parcel.mjs");

// ── 假的顯示卡 ──
const K = { NONE: 0, BYTE: 0x1400, UNSIGNED_BYTE: 0x1401, SHORT: 0x1402, UNSIGNED_SHORT: 0x1403, FLOAT: 0x1406, HALF_FLOAT: 0x140b, TEXTURE_2D: 0xde1, FRAMEBUFFER: 0x8d40, COLOR_ATTACHMENT0: 0x8ce0, LINK_STATUS: 0x8b82, COMPILE_STATUS: 0x8b81, ACTIVE_UNIFORMS: 0x8b86, ALREADY_SIGNALED: 0x911a, CONDITION_SATISFIED: 0x911c, RGBA: 0x1908, RGBA_INTEGER: 0x8d99, RGB: 0x1907, RG: 0x8227 };
let over = ""; const room = (what, a, at, n) => { if (!(at >= 0 && n >= 0 && at + n <= a.length)) over ||= `${what}：從 ${at} 搬 ${n} 個，只有 ${a.length} 個`; }, per = (f, t) => t === 0x8368 || t === 0x8c3e ? 1 : f === K.RGBA || f === K.RGBA_INTEGER ? 4 : f === K.RGB ? 3 : f === K.RG ? 2 : 1;
const own = {
  getExtension: (n) => /color_buffer_float|float_linear/.test(n) ? {} : null, getParameter: () => 16384, getProgramParameter: (p, k) => k === K.ACTIVE_UNIFORMS ? 0 : true, getShaderParameter: () => true, getUniformBlockIndex: () => 0, getUniformLocation: () => ({}), checkFramebufferStatus: () => 0x8cd5, clientWaitSync: () => K.ALREADY_SIGNALED,
  texStorage2D: (g, m, f, w, h) => { if (!(w >= 1 && h >= 1 && w <= 16384 && h <= 16384)) over ||= `貼圖 ${w}×${h}`; }, texStorage3D: (g, m, f, w, h, d) => { if (!(w >= 1 && h >= 1 && d >= 1 && w <= 2048 && h <= 2048 && d <= 2048)) over ||= `立體貼圖 ${w}×${h}×${d}`; },
  texSubImage2D: (g, l, x, y, w, h, f, t, a, at) => room(`貼圖 ${w}×${h}`, a, at, w * h * per(f, t)), texSubImage3D: (g, l, x, y, z, w, h, d, f, t, a, at) => room(`立體貼圖 ${w}×${h}×${d}`, a, at, w * h * d * per(f, t)), bufferData: (g, a, u, p, n) => { if (typeof a === "object") room("頂點", a, p, n); }, bufferSubData: (g, o, a, p, n) => room("頂點", a, p, n),
};
const card = () => new Proxy(own, { get: (o, k) => k in o ? o[k] : k in K ? K[k] : typeof k === "string" && /^[A-Z0-9_]+$/.test(k) ? 1 : typeof k === "string" && k.startsWith("create") || k === "fenceSync" ? () => ({}) : () => 0 }), canvas = () => ({ getContext: card });

// ── 隨便改 ──
const rng = (s) => { s = Math.imul(s, 2654435761) | 0; return (n) => { s = s + 0x6d2b79f5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) % n; }; };
const ODD = [0, 1, 2, 0x7f, 0xff, 0x7fff, 0xffff, 0x10000, 0xfffff, 0xffffff, 0x1000000, 0x7fffffff, 0x80000000, 0xffffffff, 0x7fc00000, 0x7f800000, 0xff800000, 0x7149f2ca, 0x3f800000];
function twist(b, other, r) {
  let q = Buffer.from(b); for (let n = 1 + r(3); n--;) {
    const L = q.length; if (!L) break; const a = r(3) ? r(Math.min(L, 80)) : r(L), len = 1 + r(r(2) ? 8 : 200); switch (r(8)) {
      case 0: q[a] ^= 1 << r(8); break; case 1: q[a] = r(256); break; case 2: q = q.subarray(0, r(4) ? r(L) : a); break; case 3: q = Buffer.concat([q, Buffer.from(Array.from({ length: len }, () => r(256)))]); break;
      case 4: case 5: { const v = ODD[r(ODD.length)]; if (a + 4 <= L) { if (r(2)) q.writeUInt32LE(v >>> 0, a); else q.writeUInt16LE(v & 0xffff, a); } break; } case 6: q.fill(r(2) ? 255 : 0, a, Math.min(L, a + len)); break; default: q = Buffer.concat([q.subarray(0, a), other.subarray(Math.min(a, other.length))]);
    } } return q;
}
const WILD = [null, true, -1, 0, 1.5, 1e300, 4294967296, "", "x", [], {}, [[]], [null], [1e9, -1]], wild = (M, r) => { const m = JSON.parse(JSON.stringify(M)), v = WILD[r(WILD.length)], ks = Object.keys(m); switch (r(4)) { case 0: m[ks[r(ks.length)]] = v; break; case 1: { const p = m.pieces[r(m.pieces.length)]; p[r(3)] = v; break; } case 2: if (m.uses) { const u = Object.keys(m.uses); m.uses[u[r(u.length)]] = v; } break; default: m.first = [0, 1, 9999, -3, m.pieces.length][r(5)]; } return m; };

async function go(M, bytes) {                                                  // 回傳 ""（開得起來）或講給人聽的理由
  over = ""; let E = null, t = 0; const late = new Promise((_, no) => { t = setTimeout(() => no(new Error(`等了 ${slow} 秒還沒有結果`)), slow * 1000); });
  try {
    E = await Promise.race([late, boot(canvas(), { files: { engine: async () => wasm }, from: { list: async () => M, piece: async (p) => { const b = bytes.get(p); return b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength); } } })]); const X = E.X; X.layout(1280, 720, 1, 0); X.start(0, 0, 0);
    await Promise.race([late, new Promise((ok, no) => { E.done.then(ok); E.fail = no; if (E.broken) no(E.broken); })]); for (let i = 0; i < 6; i++) { X.frame(performance.now()); X.seek(i * 0.7); if (i === 3) X.go(1); } return "";
  } catch (e) { return e instanceof WebAssembly.RuntimeError ? "當掉：" + e.message : String(e && e.message || e); } finally { clearTimeout(t); for (let i = 0; i < slow * 100 && (threads || !i); i++) await new Promise((r) => setTimeout(r, i ? 10 : 0)); }      // 背景那條可能還在開，開好了才收得掉：等它一下
}
console.error = (e) => said.push(String(e && e.stack || e)); console.warn = () => {};      // 引擎當掉時原來的訊息在這裡
const MUD = /unreachable|out of bounds|RuntimeError|undefined|not a function|not iterable|Cannot |Invalid |null|table index|當掉|還沒有結果|NaN/; let bad = 0, all = 0, files = 0; const why = new Map(), fail = (s) => { bad++; console.log("✗ " + s); };
for (const f of arg) {
  const file = new Blob([fs.readFileSync(f)]), P = await openParcel(file), M = P.dir.list, name = path.basename(f), good = new Map(); for (const p of M.pieces) good.set(p, Buffer.from(await P.blob(p[3]).arrayBuffer())); let worst = 0;
  if (ONLY < 0) { const t = performance.now(); slow = 200; const s = await go(M, good); slow = Math.max(20, Math.ceil((performance.now() - t) / 100)); if (s || over) fail(`${name}：好的也開不起來：${s || over}`); else console.log(`  ${name}：好的開得起來，${Math.round(performance.now() - t)} 毫秒`);
    // 存心寫錯的目錄：[什麼, 目錄, 應該說的話（空的：照樣開得起來）]
    const only = (...k) => ({ ...M, pieces: M.pieces.filter((p) => k.includes(p[0])), first: 1 }), hair = M.pieces.some((p) => p[0] === 8); for (const [what, m, want] of [["第一眼要九千包", { ...M, first: 9999 }, ""], ["第一眼要的包數不是數字", { ...M, first: "x" }, ""], ["只有人物、沒有場景", only(6, 7, 8), "這個檔裡沒有場景"], ["一包都沒有", { ...M, pieces: [] }, "這個檔裡沒有場景"], ["有一包不是一包", { ...M, pieces: [...M.pieces, 7] }, "場景的目錄寫壞了"], ...(hair ? [["目錄說沒有頭髮，其實有", { ...M, uses: { ...M.uses, hair: 0 } }, "場景的目錄和內容對不起來"]] : [])]) { const s = await go(m, new Map(m.pieces.map((p) => [p, good.get(p)]))); if (s !== want || over || threads) fail(`${name}，${what}：${over || s || "開得起來"}${threads ? `，${threads} 條背景執行緒沒收掉` : ""}`); }
    for (const [what, js] of [["記憶體放不下", FULL], ["擺的東西太多", NONE]]) { extra = js; const s = await go(M, good); extra = ""; if (s !== "這個場景太大，瀏覽器的記憶體放不下，或是內容壞了" || over || threads) fail(`${name}，${what}：${over || s || "開得起來"}${threads ? `，${threads} 條背景執行緒沒收掉` : ""}`); threads = 0; } }      // 以前引擎停在印那一行字的地方，永遠沒有結果
  for (let k = ONLY < 0 ? 0 : ONLY; k < (ONLY < 0 ? N : ONLY + 1); k++) {
    const r = rng(SEED * 100003 + k), dir = r(5) === 0, m = dir ? wild(M, r) : M, bytes = new Map(), i = r(M.pieces.length), j = r(M.pieces.length); if (Array.isArray(m.pieces)) m.pieces.forEach((p, q) => bytes.set(p, good.get(M.pieces[q]) || Buffer.alloc(9))); if (!dir) bytes.set(M.pieces[i], twist(good.get(M.pieces[i]), good.get(M.pieces[j]), r));
    said.length = 0; const t = performance.now(), s = await go(m, bytes), ms = performance.now() - t, trap = said.find((x) => /RuntimeError/.test(x)); worst = Math.max(worst, ms); all++; const w = s.replace(/\d+/g, "N"); why.set(w || "開得起來", (why.get(w || "開得起來") || 0) + 1);
    if (trap || over || threads || MUD.test(s)) fail(`${name} 第 ${k} 次（-s ${SEED} -o ${k}；${dir ? "改目錄" : `第 ${M.pieces[i][0]}-${M.pieces[i][1]} 包`}）：${over || s}${threads ? `，${threads} 條背景執行緒沒收掉` : ""}${trap ? "\n    " + trap.split("\n").slice(0, 6).join("\n    ") : ""}`);
    threads = 0;
  } console.log(`  ${name}：最久一次 ${Math.round(worst)} 毫秒`); if (ONLY >= 0) continue;
  // 整個檔改壞：不收就要講得出理由；收了的，每一包都要在檔案裡、大小對得上
  const raw = fs.readFileSync(f), n = raw.readUInt32LE(4); let yes = 0; for (let k = 0; k < N * 25; k++) {
    const r = rng(SEED * 7919 + k); let q; if (r(2)) { const d = JSON.parse(JSON.stringify(P.dir)); if (r(3)) d.list = wild(d.list, r); else Object.assign(d, { [Object.keys(d)[r(5)]]: WILD[r(WILD.length)] }); if (r(4) === 0) d.pieces = wild(d, r).pieces; const j = Buffer.from(JSON.stringify(d)), h = Buffer.from(raw.subarray(0, 8)); h.writeUInt32LE(j.length, 4); q = Buffer.concat([h, j, raw.subarray(8 + n)]); } else q = twist(raw, raw, r);
    try { const p = await openParcel(new Blob([q])), L = p.dir.list; yes++; files++; for (const x of L.pieces) if ((await p.from.piece(x)).byteLength !== x[4]) throw new Error("undefined：大小對不上"); if (!(L.first === undefined || L.first >= 0 && L.first <= L.pieces.length)) throw new Error("undefined：第一眼的包數"); } catch (e) { files++; if (!(e instanceof Error) || MUD.test(e.message)) fail(`${name} 整個檔第 ${k} 次（-s ${SEED}）：${e.message}`); }
  } console.log(`  ${name}：整個檔改壞 ${N * 25} 次，收下 ${yes} 次`);
}
for (const [w, n] of [...why].sort((a, b) => b[1] - a[1])) console.log(`  ${n} 次　${w}`); console.log(bad ? `${bad} 項失敗` : `✓ ${all} 份壞掉的場景、${files} 個壞掉的檔都講得出理由`); process.exit(bad ? 1 : 0);
