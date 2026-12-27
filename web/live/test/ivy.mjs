// 長在東西上的葉子不讓路：葉子離鏡頭不到六十公分會縮小，免得貼在眼前；修成圓球的盆栽、爬在牆上的藤跟著縮的話，就露出裡面那顆黑綠色的球。
// 一顆球上面爬滿常春藤：影片的鏡頭、貼近看、繞著旁邊的雕像看，三種都數畫面上黑的（藤底下曬不到光的球）佔幾成。
//   node web/live/test/ivy.mjs img2movie執行檔 [chromium|webkit …]      沒寫就是兩種瀏覽器都試
// 需要 Playwright（npm i playwright && npx playwright install chromium webkit）；裝在別的資料夾就用環境變數 PLAYWRIGHT_DIR 指過去。截圖放 SHOTS 指的資料夾（沒設就不存）。
import { execFileSync } from "node:child_process"; import { createRequire } from "node:module"; import http from "node:http"; import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import { pathToFileURL } from "node:url";
const [exe, ...named] = process.argv.slice(2); if (!exe) { console.log("用法：node web/live/test/ivy.mjs img2movie執行檔 [chromium|webkit …]"); process.exit(2); }
const PW = createRequire(pathToFileURL(path.join(process.env.PLAYWRIGHT_DIR || process.cwd(), "x.js")))("playwright"), browsers = named.length ? named : ["chromium", "webkit"], SHOTS = process.env.SHOTS, W = 1280, H = 720;
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "i2m-ivy-")), TYPE = { ".html": "text/html; charset=utf-8", ".mjs": "text/javascript", ".json": "application/json" }; let bad = 0;
const srv = http.createServer((q, r) => { const p = decodeURIComponent(new URL(q.url, "http://x").pathname), f = path.join(dir, p); if (p.includes("..") || !fs.existsSync(f) || fs.statSync(f).isDirectory()) return r.writeHead(404).end(); r.writeHead(200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); fs.createReadStream(f).pipe(r); }); await new Promise((r) => srv.listen(0, "127.0.0.1", r));
const film = path.join(dir, "f.json"); fs.writeFileSync(film, JSON.stringify({ title: "修剪的球", size: [W, H], fps: 24, duration: 1, sky: { azimuth: 160, elevation: 45 }, ground: { size: 24, noise: 0, hillHeight: 0, material: "concrete" }, materials: { 紅: { from: "paint", color: "#e01010", rough: 0.8 }, 葉: { from: "ivy", color: "#48702f", color2: "#7c9c48" } },
  models: { 球: { make: "shape", material: "紅", parts: [{ ellipsoid: [0.38, 0.38, 0.38], at: [0, 0, 0] }] }, 像: { make: "shape", material: "stone", parts: [{ box: [0.4, 1.2, 0.3], at: [0, 0, 0] }] } },
  place: [{ id: "底", model: "球", at: [0, 1.4, 0] }, { id: "藤", model: { make: "ivy", on: ["底"], seed: 11, leafSize: 0.08, leafShape: 0, density: 2, hang: 0, leaf: "葉", strands: [{ at: [0, 1.4, 0], box: [0.4, 0.4, 0.4], count: 300, length: 0.6, toward: [0, 0.2, 0], wander: 1.2 }] } }], actors: [{ id: "雕像", name: "雕像", make: "prop", model: "像", at: [0, 1.4, -0.9] }],
  explore: { area: [-4, -4, 4, 4] }, shots: [{ name: "a", from: 0, to: 1, at: [0, 1.45, 0.85], look: [0, 1.4, 0], fov: 40, exposure: 1 }] }));
execFileSync(exe, ["pack", film, "--quick", "--out", path.join(dir, "w")], { stdio: ["ignore", "ignore", "pipe"] });
for (const kind of browsers) {
  const b = await PW[kind].launch(kind === "chromium" ? { args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] } : {}), p = await b.newPage({ viewport: { width: W, height: H } }), noise = []; p.on("pageerror", (e) => noise.push(String(e.message).slice(0, 300)));
  try {
    await p.goto(`http://127.0.0.1:${srv.address().port}/w/index.html?play=0`); await p.waitForFunction("window.scene||!document.querySelector('#fail').hidden", null, { timeout: 60000 }); if (await p.evaluate("!window.scene")) throw new Error("打不開：" + (await p.textContent("#fail")).trim().slice(0, 200)); await p.evaluate("scene.E.done"); await p.waitForTimeout(600);
    // 整張畫面有幾成是黑的（亮度 10 以下，0..255）
    const dark = async (name) => { await p.waitForTimeout(1200); if (SHOTS) await p.screenshot({ path: path.join(SHOTS, `ivy-${kind}-${name}.png`) }); return await p.evaluate(() => { const { E } = scene, gl = E.gl, w = gl.drawingBufferWidth, h = gl.drawingBufferHeight; E.X.again(); const a = new Uint8Array(w * h * 4); gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, a); let n = 0; for (let k = 0; k < a.length; k += 4) if (0.2126 * a[k] + 0.7152 * a[k + 1] + 0.0722 * a[k + 2] < 10) n++; return n / (w * h); }); };
    const film = await dark("film"); await p.evaluate(() => { scene.go("fly"); scene.me.x = 0; scene.me.y = 1.4; scene.me.z = 0.8; scene.me.yaw = 0; scene.me.pitch = 0; }); const fly = await dark("fly"); await p.mouse.move(640, 300); await p.keyboard.press("4"); await p.waitForTimeout(400); await p.evaluate(() => { scene.me.turn = 0; scene.me.dist = 2.2; }); const orbit = await dark("orbit");
    if (noise.length) throw new Error(noise.join("；")); const pc = (x) => (x * 100).toFixed(0) + "%", say = `黑的佔：影片 ${pc(film)}、貼近看 ${pc(fly)}、繞著後面的雕像看 ${pc(orbit)}`; if (Math.max(film, fly, orbit) > 0.05) throw new Error(`葉子不見了：${say}`); console.log(`✓ ${kind}：${say}`);
  } catch (e) { bad++; console.log(`✗ ${kind}：${e.message}`); }
  await b.close();
}
srv.close(); fs.rmSync(dir, { recursive: true, force: true }); console.log(bad ? `${bad} 項失敗` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
