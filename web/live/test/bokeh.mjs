// 糊掉的前景旁邊，不可以有細細的深色框線。播放時的景深是一格一格算的（16×16 個像素），附近有糊掉的前景才算；沒算的格子是空的（黑色）。以前放大回整張的時候把那個黑色混進交界，素色的裙子、袖子、木板上就有兩圈一個像素寬的暗線，糊掉的草邊緣也有黑點。
// 一面斜斜的素色牆，從比焦點近到比焦點遠都有；前面三顆貼近鏡頭的白球是糊的。模糊只是把附近的顏色平均起來，不可能比附近原本最暗的還暗：同一個鏡頭先關掉景深畫一張，再照播放的樣子畫一張，數比較暗的點。
// 停下來修細 10 次的也量：按暫停以後，播放時的最後一張留著當底，修細的第 8 到 24 次才慢慢蓋上去，所以前十次看到的還是播放時的那一張；修細到最後才量的話，新舊都沒有線，分不出來。
//   node web/live/test/bokeh.mjs img2movie執行檔 [chromium|webkit …]      沒寫就是兩種瀏覽器都試，每一種都看高、省兩種畫質
// 需要 Playwright（npm i playwright && npx playwright install chromium webkit）；裝在別的資料夾就用環境變數 PLAYWRIGHT_DIR 指過去。量的那三張圖放 SHOTS 指的資料夾（沒設就不存）。
import { execFileSync } from "node:child_process"; import { createRequire } from "node:module"; import http from "node:http"; import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import { pathToFileURL } from "node:url";
const [exe, ...named] = process.argv.slice(2); if (!exe) { console.log("用法：node web/live/test/bokeh.mjs img2movie執行檔 [chromium|webkit …]"); process.exit(2); }
const PW = createRequire(pathToFileURL(path.join(process.env.PLAYWRIGHT_DIR || process.cwd(), "x.js")))("playwright"), browsers = named.length ? named : ["chromium", "webkit"], SHOTS = process.env.SHOTS, W = 640, H = 360;
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "i2m-bokeh-")), TYPE = { ".html": "text/html; charset=utf-8", ".mjs": "text/javascript", ".json": "application/json" }; let bad = 0;
const srv = http.createServer((q, r) => { const p = decodeURIComponent(new URL(q.url, "http://x").pathname), f = path.join(dir, p); if (p.includes("..") || !fs.existsSync(f) || fs.statSync(f).isDirectory()) return r.writeHead(404).end(); r.writeHead(200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); fs.createReadStream(f).pipe(r); }); await new Promise((r) => srv.listen(0, "127.0.0.1", r));
// 對焦在三公尺，牆從左邊的兩公尺斜到右邊的五公尺多；球在六、七十公分
const film = path.join(dir, "f.json"); fs.writeFileSync(film, JSON.stringify({ title: "糊掉的球", size: [W, H], fps: 24, duration: 1, sky: { azimuth: 135, elevation: 40 }, grade: { exposure: 0.6, grain: 0, bloom: 0, vignette: 0 }, ground: { size: 24, noise: 0, hillHeight: 0, material: "concrete" }, materials: { 灰: { from: "paint", color: "#6a6a6a", rough: 0.9, x1: 0, bump: 0 }, 白: { from: "paint", color: "#e8e4dc", rough: 0.9, x1: 0, bump: 0 } },
  models: { 牆: { make: "shape", material: "灰", parts: [{ box: [9, 5, 0.1], at: [0, 2.5, 0], round: 0 }] }, 球: { make: "shape", material: "白", parts: [{ ball: 0.02, at: [0, 0, 0] }] } },
  place: [{ model: "牆", at: [0.9, 0.5, -3.9], turn: 45 }, { model: "球", at: [-0.18, 3.05, -0.62] }, { model: "球", at: [-0.05, 2.93, -0.7] }, { model: "球", at: [0.1, 3.04, -0.62] }],
  explore: { area: [-1, -1, 1, 1] }, shots: [{ name: "a", from: 0, to: 1, at: [0, 3, 0], look: [0, 3, -3], fov: 30, fstop: 1.4, focus: 3 }] }));
execFileSync(exe, ["pack", film, "--quick", "--out", path.join(dir, "w")], { stdio: ["ignore", "ignore", "pipe"] });
for (const kind of browsers) for (const q of ["high", "low"]) {
  const b = await PW[kind].launch(kind === "chromium" ? { args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] } : {}), p = await b.newPage({ viewport: { width: W, height: H } }), noise = []; p.on("pageerror", (e) => noise.push(String(e.message).slice(0, 300)));
  try {
    await p.goto(`http://127.0.0.1:${srv.address().port}/w/index.html?play=0&q=${q}`); await p.waitForFunction("window.scene||!document.querySelector('#fail').hidden", null, { timeout: 60000 }); if (await p.evaluate("!window.scene")) throw new Error("打不開：" + (await p.textContent("#fail")).trim().slice(0, 200)); await p.evaluate("scene.E.done");
    // 播放中、修細 10 次，各有幾點比附近（二十四個像素內）原本最暗的還暗 3 以上（滿分 255），最多暗多少；和沒開景深的差 16 以上的佔幾成（球真的有糊）
    const v = await p.evaluate((keep) => { const { E } = scene, { R, gl } = E, w = gl.drawingBufferWidth, h = gl.drawingBufferHeight, c = E.camera(0), pics = [], look = (lens, fine) => { R.lens = lens; R.age = 0; for (let i = 0; i < 40 + fine; i++) R.render(c, 0, w, h, i >= 40); const a = new Uint8Array(w * h * 4), o = new Float32Array(w * h); gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null); gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, a); for (let i = 0; i < o.length; i++) o[i] = 0.2126 * a[i * 4] + 0.7152 * a[i * 4 + 1] + 0.0722 * a[i * 4 + 2]; if (keep) pics.push(a); return o; };
      const lowest = (a, n, m, one, row, r) => { const o = new Float32Array(a.length); for (let y = 0; y < m; y++) for (let x = 0; x < n; x++) { let k = 1e9; for (let i = Math.max(0, x - r); i <= Math.min(n - 1, x + r); i++) k = Math.min(k, a[y * row + i * one]); o[y * row + x * one] = k; } return o; }; R.resize(w, h); R.sharp = 0;
      const clear = look(0, 0), low = lowest(lowest(clear, w, h, 1, w, 24), h, w, w, 1, 24), n = low.length; let blur = 0; const lines = [0, 10].map((fine) => { const soft = look(1, fine); let dark = 0, most = 0; for (let i = 0; i < n; i++) { const d = low[i] - soft[i]; if (d > 3) dark++; if (d > most) most = d; if (!fine && Math.abs(soft[i] - clear[i]) > 16) blur++; } return [dark, most]; });
      const png = (a) => { const s = document.createElement("canvas"), t = s.getContext("2d"); s.width = w; s.height = h; const m = t.createImageData(w, h); for (let y = 0; y < h; y++) m.data.set(a.subarray((h - 1 - y) * w * 4, (h - y) * w * 4), y * w * 4); t.putImageData(m, 0, 0); return s.toDataURL().split(",")[1]; }; return { lines, blur: blur / n, pics: pics.map(png) }; }, !!SHOTS);
    v.pics.forEach((a, i) => fs.writeFileSync(path.join(SHOTS, `bokeh-${kind}-${q}-${["clear", "play", "fine10"][i]}.png`), Buffer.from(a, "base64"))); if (noise.length) throw new Error(noise.join("；"));
    const say = `比附近原本最暗的還暗的：${v.lines.map(([k, d], i) => `${i ? "修細 10 次" : "播放中"} ${k} 點（最多暗 ${d.toFixed(1)}）`).join("、")}；球糊開的地方佔 ${(v.blur * 100).toFixed(1)}%`; if (v.blur < 0.01) throw new Error(`球沒有糊掉，量不出來：${say}`); if (v.lines.some(([k]) => k > 0)) throw new Error(`糊掉的前景旁邊有深色的線：${say}`); console.log(`✓ ${kind} ${q}：${say}`);
  } catch (e) { bad++; console.log(`✗ ${kind} ${q}：${e.message}`); }
  await b.close();
}
srv.close(); fs.rmSync(dir, { recursive: true, force: true }); console.log(bad ? `${bad} 項失敗` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
