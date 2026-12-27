// 按下暫停以後，畫面要慢慢變細，不可以忽然跳一下：每一格換一個角度、全部平均，剛開始只疊了幾張，細的東西（髮絲、遠的葉子）會先炸開再變細。
// 一片小葉子：照播放時的樣子畫 40 張，再一張一張疊到 256 張，看相鄰兩張差最多的那一次差多少；疊滿的和播放時的也要真的不一樣，不然等於沒有量到。
// （2026-12-27 以前的引擎在第 4 張跳 1.3%；現在播放時的最後一張留著當底，疊好的慢慢淡入，最多 0.00%）
//   node web/live/test/still.mjs img2movie執行檔 [chromium|webkit …]      沒寫就是兩種瀏覽器都試
// 需要 Playwright（npm i playwright && npx playwright install chromium webkit）；裝在別的資料夾就用環境變數 PLAYWRIGHT_DIR 指過去。
import { execFileSync } from "node:child_process"; import { createRequire } from "node:module"; import http from "node:http"; import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import { pathToFileURL } from "node:url";
const [exe, ...named] = process.argv.slice(2); if (!exe) { console.log("用法：node web/live/test/still.mjs img2movie執行檔 [chromium|webkit …]"); process.exit(2); }
const PW = createRequire(pathToFileURL(path.join(process.env.PLAYWRIGHT_DIR || process.cwd(), "x.js")))("playwright"), browsers = named.length ? named : ["chromium", "webkit"], W = 960, H = 540;
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "i2m-still-")), TYPE = { ".html": "text/html; charset=utf-8", ".mjs": "text/javascript", ".json": "application/json" }; let bad = 0;
const srv = http.createServer((q, r) => { const p = decodeURIComponent(new URL(q.url, "http://x").pathname), f = path.join(dir, p); if (p.includes("..") || !fs.existsSync(f) || fs.statSync(f).isDirectory()) return r.writeHead(404).end(); r.writeHead(200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); fs.createReadStream(f).pipe(r); }); await new Promise((r) => srv.listen(0, "127.0.0.1", r));
const film = path.join(dir, "f.json"); fs.writeFileSync(film, JSON.stringify({ title: "小葉子", size: [W, H], fps: 24, duration: 1, sky: { azimuth: 160, elevation: 45 }, ground: { size: 24, noise: 0, hillHeight: 0, material: "concrete" }, materials: { 葉: { from: "ivy", color: "#48702f", color2: "#a4c46c" } },
  models: { 球: { make: "shape", material: "stone", parts: [{ ellipsoid: [0.7, 0.7, 0.7], at: [0, 0, 0] }] } }, place: [{ id: "底", model: "球", at: [0, 1, 0] }, { id: "藤", model: { make: "ivy", on: ["底"], seed: 11, leafSize: 0.014, leafShape: 0, density: 6, hang: 0, leaf: "葉", strands: [{ at: [0, 1, 0], box: [0.75, 0.75, 0.75], count: 1600, length: 0.8, toward: [0, 0.2, 0], wander: 1.2 }] } }],
  explore: { area: [-4, -4, 4, 4] }, shots: [{ name: "a", from: 0, to: 1, at: [0, 1.3, 4.6], look: [0, 1, 0], fov: 26, exposure: 1 }] }));
execFileSync(exe, ["pack", film, "--quick", "--out", path.join(dir, "w")], { stdio: ["ignore", "ignore", "pipe"] });
for (const kind of browsers) {
  const b = await PW[kind].launch(kind === "chromium" ? { args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] } : {}), p = await b.newPage({ viewport: { width: W, height: H } }), noise = []; p.on("pageerror", (e) => noise.push(String(e.message).slice(0, 300)));
  try {
    await p.goto(`http://127.0.0.1:${srv.address().port}/w/index.html?play=0&q=high`); await p.waitForFunction("window.scene||!document.querySelector('#fail').hidden", null, { timeout: 60000 }); if (await p.evaluate("!window.scene")) throw new Error("打不開：" + (await p.textContent("#fail")).trim().slice(0, 200)); await p.evaluate("scene.E.done");
    // 相鄰兩張：差超過 16（滿分 255）的點佔幾成
    const [jump, at, all] = await p.evaluate(() => { const { E } = scene, gl = E.gl, w = gl.drawingBufferWidth, h = gl.drawingBufferHeight, c = E.camera(0), look = () => { const a = new Uint8Array(w * h * 4); gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null); gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, a); return a; }, apart = (a, b) => { let n = 0; for (let k = 1; k < a.length; k += 4) n += Math.abs(a[k] - b[k]) > 16; return n / (w * h); };
      for (let i = 0; i < 40; i++) E.R.render(c, 0, w, h); const play = look(); let was = play, most = 0, at = 0; for (let i = 1; i <= 256; i++) { E.R.render(c, 0, w, h, true); if (i > 40) continue; const a = look(), d = apart(a, was); if (d > most) { most = d; at = i; } was = a; } return [most, at, apart(look(), play)]; });
    if (noise.length) throw new Error(noise.join("；")); const pc = (x) => (x * 100).toFixed(2) + "%", say = `相鄰兩張最多差 ${pc(jump)}（第 ${at} 張），播放時和疊滿的差 ${pc(all)}`; if (all < 5e-4) throw new Error("畫面太簡單，量不出來：" + say); if (jump > 0.002) throw new Error("停下來會跳一下：" + say); console.log(`✓ ${kind}：${say}`);
  } catch (e) { bad++; console.log(`✗ ${kind}：${e.message}`); }
  await b.close();
}
srv.close(); fs.rmSync(dir, { recursive: true, force: true }); console.log(bad ? `${bad} 項失敗` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
