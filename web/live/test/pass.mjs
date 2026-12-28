// 一格怎麼送給顯示卡：做錯了畫面照樣對，只是白白慢掉，所以用數的。
//   一、會整張蓋過去的畫布，畫之前要先清掉。沒有清，手機和 Apple 的顯示卡會先把舊的整張讀回來。
//   二、人物和植物、石頭要分成兩道（只有 Apple 的顯示卡）：混在同一道，要等幾百萬個頂點都算完，人物才開始上色。
//   三、平塗的數值照三角形的第一個頂點（瀏覽器給選的話；照最後一個，瀏覽器每一格都要重排索引）：送上去的索引要跟著轉一格，平塗的數值才和以前同一個。
//   node web/live/test/pass.mjs img2movie執行檔 [chromium|webkit …]      沒寫就是兩種瀏覽器都試
// 需要 Playwright（npm i playwright && npx playwright install chromium webkit）；裝在別的資料夾就用環境變數 PLAYWRIGHT_DIR 指過去。
import { execFileSync } from "node:child_process"; import { createRequire } from "node:module"; import http from "node:http"; import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import { pathToFileURL } from "node:url";
const [exe, ...named] = process.argv.slice(2); if (!exe) { console.log("用法：node web/live/test/pass.mjs img2movie執行檔 [chromium|webkit …]"); process.exit(2); }
const PW = createRequire(pathToFileURL(path.join(process.env.PLAYWRIGHT_DIR || process.cwd(), "x.js")))("playwright"), browsers = named.length ? named : ["chromium", "webkit"], W = 960, H = 540;
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "i2m-pass-")), TYPE = { ".html": "text/html; charset=utf-8", ".mjs": "text/javascript", ".json": "application/json" }; let bad = 0;
const srv = http.createServer((q, r) => { const p = decodeURIComponent(new URL(q.url, "http://x").pathname), f = path.join(dir, p); if (p.includes("..") || !fs.existsSync(f) || fs.statSync(f).isDirectory()) return r.writeHead(404).end(); r.writeHead(200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); fs.createReadStream(f).pipe(r); }); await new Promise((r) => srv.listen(0, "127.0.0.1", r));
// 一尊會動的雕像（紅藍相間：跨在兩種顏色中間的三角形，要看照哪一個頂點）、一顆長滿藤的石球；鏡頭有景深，每一道都會用到
const film = path.join(dir, "f.json"), box = (size, at, material) => ({ box: size, at, material });
fs.writeFileSync(film, JSON.stringify({ title: "一格", size: [W, H], fps: 24, duration: 2, sky: { azimuth: 160, elevation: 45 }, ground: { size: 24, noise: 0, hillHeight: 0, material: "concrete" }, materials: { 葉: { from: "ivy", color: "#48702f", color2: "#a4c46c" }, 紅: { from: "paint", color: "#b04030" }, 藍: { from: "paint", color: "#3050a0" } },
  models: { 球: { make: "shape", material: "stone", parts: [{ ellipsoid: [0.7, 0.7, 0.7], at: [0, 0, 0] }] }, 像: { make: "shape", parts: [...Array.from({ length: 8 }, (_, i) => box([0.5, 0.17, 0.3], [0, 0.08 + i * 0.15, 0], i & 1 ? "藍" : "紅")), { ellipsoid: [0.2, 0.2, 0.2], at: [0, 1.36, 0], material: "stone" }] } },
  place: [{ id: "底", model: "球", at: [-0.8, 1, 0] }, { id: "藤", model: { make: "ivy", on: ["底"], seed: 11, leafSize: 0.05, leafShape: 0, density: 4, hang: 0, leaf: "葉", strands: [{ at: [-0.8, 1, 0], box: [0.75, 0.75, 0.75], count: 500, length: 0.8, toward: [0, 0.2, 0], wander: 1.2 }] } }],
  actors: [{ id: "雕像", name: "雕像", make: "prop", model: "像", at: [0.8, 0, 0] }], explore: { area: [-4, -4, 4, 4] }, shots: [{ name: "a", from: 0, to: 2, at: [0, 1.3, 4.6], look: [0, 0.9, 0], fov: 36, exposure: 1, fstop: 1.4 }] }));
execFileSync(exe, ["pack", film, "--quick", "--out", path.join(dir, "w")], { stdio: ["ignore", "ignore", "pipe"] });
for (const kind of browsers) {
  const b = await PW[kind].launch(kind === "chromium" ? { args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] } : {}), kept = []; let first = false;
  try {
    for (const mode of ["給選", "不給選"]) {
      const p = await b.newPage({ viewport: { width: W, height: H } }), noise = []; p.on("pageerror", (e) => noise.push(String(e.message).slice(0, 300)));
      await p.addInitScript((hide) => {                                          // 記下送上去的每一塊索引，照送的先後
        const P = WebGL2RenderingContext.prototype, get = P.getExtension, E = 0x8893, own = new WeakMap(), now = (gl) => own.get(gl.getParameter(gl.ELEMENT_ARRAY_BUFFER_BINDING)); window.index = []; if (hide) P.getExtension = function (n) { return n === "WEBGL_provoking_vertex" ? null : get.call(this, n); };
        const bytes = (v, at = 0, n = 0) => { const k = v.BYTES_PER_ELEMENT || 1; return new Uint8Array(v.buffer || v, (v.byteOffset || 0) + at * k, n ? n * k : v.byteLength - at * k); }, all = P.bufferData, part = P.bufferSubData;
        P.bufferData = function (t, v, u, at, n) { if (t === E) { const b = { d: typeof v === "number" || !v ? new Uint8Array(v || 0) : bytes(v, at, n).slice() }; own.set(this.getParameter(this.ELEMENT_ARRAY_BUFFER_BINDING), b); index.push(b); } return all.apply(this, arguments); };
        P.bufferSubData = function (t, to, v, at, n) { if (t === E) now(this).d.set(bytes(v, at, n), to); return part.apply(this, arguments); };
        for (const k of ["drawElements", "drawElementsInstanced"]) { const g = P[k]; P[k] = function (m, n, type) { const b = now(this); if (b) b.type = type; return g.apply(this, arguments); }; }
      }, mode === "不給選");
      await p.goto(`http://127.0.0.1:${srv.address().port}/w/index.html?play=0&q=high`); await p.waitForFunction("window.scene||!document.querySelector('#fail').hidden", null, { timeout: 60000 }); if (await p.evaluate("!window.scene")) throw new Error("打不開：" + (await p.textContent("#fail")).trim().slice(0, 200)); await p.evaluate("scene.E.done");
      const o = await p.evaluate(() => {
        const { E } = scene, gl = E.gl, w = gl.drawingBufferWidth, h = gl.drawingBufferHeight, c = E.camera(0), late = {}, was = [], apple = (() => { const d = gl.getExtension("WEBGL_debug_renderer_info"); return /Apple/.test(d ? gl.getParameter(d.UNMASKED_RENDERER_WEBGL) : ""); })(); let t = 0; const draw = (fine) => E.R.render(c, fine ? t : (t += 1 / 24), w, h, fine); for (let i = 0; i < 12; i++) draw(false);
        // 記下這一格每一道：現在畫在哪、清過了沒有、同一道裡已經畫過人物了沒有
        let fbo = null, clean = false, body = false, full = 0, cast = 0, mixed = 0; const on = (k, f) => { const g = gl[k]; was.push(k); gl[k] = function (...x) { f(...x); return g.apply(gl, x); }; };
        on("bindFramebuffer", (g, x) => { if (g !== gl.READ_FRAMEBUFFER) { fbo = x; clean = body = false; } }); on("clear", (m) => { clean ||= (m & gl.COLOR_BUFFER_BIT) !== 0; }); on("flush", () => { body = false; });
        on("drawArrays", (m, i, n) => { if (!fbo || m !== gl.TRIANGLES || n !== 3 || gl.isEnabled(gl.BLEND)) return; full++; if (!clean) { const v = gl.getParameter(gl.VIEWPORT); late[`${v[2]}×${v[3]}`] = (late[`${v[2]}×${v[3]}`] || 0) + 1; } });
        const many = () => fbo && gl.getParameter(gl.DRAW_BUFFER1) === gl.COLOR_ATTACHMENT1; on("drawElements", () => { if (many()) { body = true; cast++; } }); on("drawElementsInstanced", () => { if (body && many()) mixed++; });
        for (let i = 0; i < 3; i++) draw(false); for (let i = 0; i < 2; i++) draw(true); for (const k of was) delete gl[k]; return { late, full, cast, mixed, apple, first: !!gl.getExtension("WEBGL_provoking_vertex"), index: index.map(({ d, type }) => { let s = ""; for (let i = 0; i < d.length; i += 32768) s += String.fromCharCode(...d.subarray(i, i + 32768)); return [type || 0, btoa(s)]; }) };
      });
      if (noise.length) throw new Error(noise.join("；")); kept.push(o.index.map(([type, x]) => ({ type, b: Buffer.from(x, "base64") }))); first ||= o.first; await p.close(); const what = mode;
      if (o.full < 30 || !o.cast) throw new Error(`${what}：沒有量到東西（整張的 ${o.full} 道、人物 ${o.cast} 筆）`); const n = Object.values(o.late).reduce((x, y) => x + y, 0); if (n) throw new Error(`${what}：五格裡有 ${n} 道會整張蓋過去的沒有先清掉（${Object.entries(o.late).map(([k, v]) => `${k} ${v} 道`).join("、")}）`); if (o.apple && o.mixed) throw new Error(`${what}：人物和植物、石頭畫在同一道`);
      console.log(`✓ ${kind} ${what}${mode === "給選" && !o.first ? "（這個瀏覽器本來就沒有）" : ""}：整張蓋過去的 ${o.full} 道都先清掉了${o.apple ? "，人物自己一道" : ""}`);
    }
    // 照第一個頂點時，人物和石頭（四個位元組的索引）每個三角形要從原本最後一個頂點開始，平塗的數值才會和以前同一個。葉子（兩個位元組）整片同一個數值，不必動
    const [A, B] = kept; if (A.length !== B.length) throw new Error(`兩次送上去的索引不一樣多：${A.length}、${B.length}`); let n = 0; A.forEach(({ type, b }, i) => {
      const x = new Uint32Array(new Uint8Array(b).buffer, 0, b.length >> 2), y = new Uint32Array(new Uint8Array(B[i].b).buffer, 0, B[i].b.length >> 2), same = b.equals(B[i].b); if (type !== 0x1405 || !first) { if (type && !same) throw new Error(`第 ${i} 塊索引不該動`); return; }
      for (let k = 0; k + 2 < x.length; k += 3) if (x[k] !== y[k + 2] || x[k + 1] !== y[k] || x[k + 2] !== y[k + 1]) throw new Error(`第 ${i} 塊索引的第 ${k / 3} 個三角形不是剛好轉一格`); n += x.length / 3; });
    if (first && !n) throw new Error("沒有看到人物和石頭的索引"); console.log(`✓ ${kind}：${first ? `${n} 個三角形都從原本最後一個頂點開始，平塗的數值照舊` : "這個瀏覽器不給選，索引都沒有動"}`);
  } catch (e) { bad++; console.log(`✗ ${kind}：${e.message}`); }
  await b.close();
}
srv.close(); fs.rmSync(dir, { recursive: true, force: true }); console.log(bad ? `${bad} 項失敗` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
