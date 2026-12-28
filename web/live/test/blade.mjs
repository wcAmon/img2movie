// 貼著鏡頭的草是半透明的：很糊的細東西，後面的光從旁邊繞過來，看得到後面。以前播放時的景深把它自己佔的那幾格當成不透明的，細細一根草變成又粗又黑的一條。
// 對焦在三公尺外一面淺色的牆，前面五十公分直直立著幾根三公釐粗的黑桿子。同一個鏡頭先照播放的樣子畫，再停下來疊 256 張（每一張從光圈上不同的地方看，那才是對的），比每一根把牆遮暗了幾成、暗的地方多寬。
//   node web/live/test/blade.mjs img2movie執行檔 [chromium|webkit …]      沒寫就是兩種瀏覽器都試，每一種都看高、省兩種畫質
// 需要 Playwright（npm i playwright && npx playwright install chromium webkit）；裝在別的資料夾就用環境變數 PLAYWRIGHT_DIR 指過去。量的那兩張圖放 SHOTS 指的資料夾（沒設就不存）。
import { execFileSync } from "node:child_process"; import { createRequire } from "node:module"; import http from "node:http"; import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import { pathToFileURL } from "node:url";
const [exe, ...named] = process.argv.slice(2); if (!exe) { console.log("用法：node web/live/test/blade.mjs img2movie執行檔 [chromium|webkit …]"); process.exit(2); }
const PW = createRequire(pathToFileURL(path.join(process.env.PLAYWRIGHT_DIR || process.cwd(), "x.js")))("playwright"), browsers = named.length ? named : ["chromium", "webkit"], SHOTS = process.env.SHOTS, W = 1280, H = 720;
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "i2m-blade-")), TYPE = { ".html": "text/html; charset=utf-8", ".mjs": "text/javascript", ".json": "application/json" }; let bad = 0;
const srv = http.createServer((q, r) => { const p = decodeURIComponent(new URL(q.url, "http://x").pathname), f = path.join(dir, p); if (p.includes("..") || !fs.existsSync(f) || fs.statSync(f).isDirectory()) return r.writeHead(404).end(); r.writeHead(200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); fs.createReadStream(f).pipe(r); }); await new Promise((r) => srv.listen(0, "127.0.0.1", r));
const film = path.join(dir, "f.json"); fs.writeFileSync(film, JSON.stringify({ title: "貼著鏡頭的草", size: [W, H], fps: 24, duration: 1, sky: { azimuth: 160, elevation: 40 }, grade: { exposure: 0.6, grain: 0, bloom: 0, vignette: 0 }, ground: { size: 24, noise: 0, hillHeight: 0, material: "concrete" }, materials: { 白: { from: "paint", color: "#b8b4ac", rough: 0.9, x1: 0, bump: 0 }, 黑: { from: "paint", color: "#101010", rough: 0.9, x1: 0, bump: 0 } },
  models: { 牆: { make: "shape", material: "白", parts: [{ box: [9, 6, 0.1], at: [0, 0, 0], round: 0 }] }, 桿: { make: "shape", material: "黑", parts: [{ box: [0.003, 1.2, 0.003], at: [0, 0, 0], round: 0 }] } },
  place: [{ model: "牆", at: [0, 3, -3] }, ...[-0.12, -0.04, 0.05, 0.13].map((x) => ({ model: "桿", at: [x, 3, -0.5] }))],
  explore: { area: [-1, -1, 1, 1] }, shots: [{ name: "a", from: 0, to: 1, at: [0, 3, 0], look: [0, 3, -3], fov: 40, fstop: 1.4, focus: 3 }] }));
execFileSync(exe, ["pack", film, "--quick", "--out", path.join(dir, "w")], { stdio: ["ignore", "ignore", "pipe"] });
for (const kind of browsers) for (const q of ["high", "low"]) {
  const b = await PW[kind].launch(kind === "chromium" ? { args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] } : {}), p = await b.newPage({ viewport: { width: W, height: H } }), noise = []; p.on("pageerror", (e) => noise.push(String(e.message).slice(0, 300)));
  try {
    await p.goto(`http://127.0.0.1:${srv.address().port}/w/index.html?play=0&q=${q}`); await p.waitForFunction("window.scene||!document.querySelector('#fail').hidden", null, { timeout: 60000 }); if (await p.evaluate("!window.scene")) throw new Error("打不開：" + (await p.textContent("#fail")).trim().slice(0, 200)); await p.evaluate("scene.E.done");
    // 中間那幾列平均起來，一欄一個亮度；每一根附近：最暗的地方比牆暗幾成、總共少了多少光（幾欄寬的全黑）
    const v = await p.evaluate(async (keep) => { const { E } = scene, { R, gl } = E, w = gl.drawingBufferWidth, h = gl.drawingBufferHeight, c = E.camera(0), pics = [], nap = () => new Promise((r) => setTimeout(r, 0)); R.resize(w, h); R.sharp = 0;
      const look = async (fine) => { R.lens = 1; R.age = 0; for (let i = 0; i < 40 + fine; i++) { R.render(c, 0, w, h, i >= 40); if (i % 16 === 15) await nap(); } R.render(c, 0, w, h, fine > 0); const a = new Uint8Array(w * h * 4); gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null); gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, a); if (keep) pics.push(a);
        const lin = (x) => Math.pow(x / 255, 2.2), o = new Float32Array(w); for (let x = 0; x < w; x++) { let s = 0, k = 0; for (let y = h * 0.35 | 0; y < h * 0.65; y++, k++) s += lin(a[(y * w + x) * 4 + 1]); o[x] = s / k; } return o; };
      const f = h / (2 * Math.tan(20 * Math.PI / 180)), one = (o) => [-0.12, -0.04, 0.05, 0.13].map((x) => { const m = w / 2 + x / 0.5 * f, r = 0.03 / 0.5 * f; let wall = 0, low = 9, sum = 0; for (let i = m - r | 0; i <= m + r; i++) wall = Math.max(wall, o[i]); for (let i = m - r | 0; i <= m + r; i++) { low = Math.min(low, o[i]); sum += 1 - o[i] / wall; } return [1 - low / wall, sum]; }), avg = (l, k) => l.reduce((s, x) => s + x[k], 0) / l.length;
      const play = one(await look(0)), still = one(await look(256)), png = (a) => { const s = document.createElement("canvas"), t = s.getContext("2d"); s.width = w; s.height = h; const m = t.createImageData(w, h); for (let y = 0; y < h; y++) m.data.set(a.subarray((h - 1 - y) * w * 4, (h - y) * w * 4), y * w * 4); t.putImageData(m, 0, 0); return s.toDataURL().split(",")[1]; };
      return { play: [avg(play, 0), avg(play, 1)], still: [avg(still, 0), avg(still, 1)], pics: pics.map(png) }; }, !!SHOTS);
    v.pics.forEach((a, i) => fs.writeFileSync(path.join(SHOTS, `blade-${kind}-${q}-${["play", "fine256"][i]}.png`), Buffer.from(a, "base64"))); if (noise.length) throw new Error(noise.join("；"));
    const say = `播放中最暗的地方遮掉 ${(v.play[0] * 100).toFixed(0)}% 的光、一共少了 ${v.play[1].toFixed(1)} 欄；疊好的（對的）${(v.still[0] * 100).toFixed(0)}%、${v.still[1].toFixed(1)} 欄`; if (!(v.still[0] > 0.05 && v.still[0] < 0.6)) throw new Error(`桿子沒有糊開，量不出來：${say}`); if (v.play[0] > v.still[0] * 1.5 + 0.03 || v.play[1] > v.still[1] * 1.5) throw new Error(`糊掉的細桿子太黑、太粗：${say}`); if (v.play[1] < v.still[1] * 0.5) throw new Error(`糊掉的細桿子不見了：${say}`); console.log(`✓ ${kind} ${q}：${say}`);
  } catch (e) { bad++; console.log(`✗ ${kind} ${q}：${e.message}`); }
  await b.close();
}
srv.close(); fs.rmSync(dir, { recursive: true, force: true }); console.log(bad ? `${bad} 項失敗` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
