// 牆角的窗子照到的是旁邊那面牆，不是牆後面的天空：貼著這面牆斜斜照出去的光，走不到一公尺就碰到另一面牆。以前沿著環境圖找的時候一步就跨過牆角，或是找到了又以為接不起來，窗子上就出現一條一條像百葉窗的天空。
// 用《老街上的招牌》（examples/signs）影片第二秒的鏡頭，看右邊牆角旁的那扇窗；要完整打包（快速打包的環境圖站在別的地方，看不出這個錯）。量玻璃上每一點多亮：照到的是牆，就不會比那面牆還亮；天空漏進來的地方會。
//   node web/live/test/nook.mjs img2movie執行檔 [chromium|webkit …]      沒寫就是兩種瀏覽器都試，每一種都看高、省兩種畫質
// 需要 Playwright（npm i playwright && npx playwright install chromium webkit）；裝在別的資料夾就用環境變數 PLAYWRIGHT_DIR 指過去。截圖放 SHOTS 指的資料夾（沒設就不存）。WORLD=資料夾 直接用打包好的《老街上的招牌》，不重新打包（換上別的引擎比較時用）。
import { execFileSync } from "node:child_process"; import { createRequire } from "node:module"; import http from "node:http"; import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import { fileURLToPath, pathToFileURL } from "node:url";
const [exe, ...named] = process.argv.slice(2); if (!exe) { console.log("用法：node web/live/test/nook.mjs img2movie執行檔 [chromium|webkit …]"); process.exit(2); }
const PW = createRequire(pathToFileURL(path.join(process.env.PLAYWRIGHT_DIR || process.cwd(), "x.js")))("playwright"), browsers = named.length ? named : ["chromium", "webkit"], SHOTS = process.env.SHOTS, W = 1280, H = 720;
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "i2m-nook-")), TYPE = { ".html": "text/html; charset=utf-8", ".mjs": "text/javascript", ".json": "application/json" }; let bad = 0;
const srv = http.createServer((q, r) => { const p = decodeURIComponent(new URL(q.url, "http://x").pathname), f = path.join(dir, p); if (p.includes("..") || !fs.existsSync(f) || fs.statSync(f).isDirectory()) return r.writeHead(404).end(); r.writeHead(200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); fs.createReadStream(f).pipe(r); }); await new Promise((r) => srv.listen(0, "127.0.0.1", r));
if (process.env.WORLD) fs.cpSync(process.env.WORLD, path.join(dir, "w"), { recursive: true }); else execFileSync(exe, ["pack", fileURLToPath(new URL("../../../examples/signs/film.json", import.meta.url)), "--out", path.join(dir, "w")], { stdio: ["ignore", "ignore", "pipe"] });
const glass = []; for (const x0 of [8.89, 9.43]) for (let i = 0; i <= 8; i++) for (let j = 0; j <= 40; j++) glass.push([x0 + 0.06 + i * 0.045, 4.05 + j * 0.0275, 0.075]);      // 玻璃上的點：兩片，x 8.89 到 9.37、9.43 到 9.91，y 3.95 到 5.25，往外凸 0.075 公尺
const wall = []; for (let i = 0; i <= 8; i++) for (let j = 0; j <= 8; j++) wall.push([10.5, 4.2 + j * 0.1, 0.05 + i * 0.02]);      // 旁邊那面牆，貼著牆角的一塊：玻璃照到的就是它，不會比它亮
for (const kind of browsers) for (const q of ["high", "low"]) {
  const b = await PW[kind].launch(kind === "chromium" ? { args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] } : {}), p = await b.newPage({ viewport: { width: W, height: H } }), noise = []; p.on("pageerror", (e) => noise.push(String(e.message).slice(0, 300)));
  try {
    await p.goto(`http://127.0.0.1:${srv.address().port}/w/index.html?play=0&q=${q}`); await p.waitForFunction("window.scene||!document.querySelector('#fail').hidden", null, { timeout: 60000 }); if (await p.evaluate("!window.scene")) throw new Error("打不開：" + (await p.textContent("#fail")).trim().slice(0, 200)); await p.evaluate("scene.E.done"); await p.waitForTimeout(600);
    const v = await p.evaluate(async (pts) => {      // 世界裡的一點在畫面上哪裡：用畫面現在的鏡頭算
      const { E, S } = scene, { G: { gl } } = E; S.play = false; scene.go("film"); scene.seek(2); S.dirty = true; await new Promise((r) => setTimeout(r, 3000)); const w = gl.drawingBufferWidth, h = gl.drawingBufferHeight, a = new Uint8Array(w * h * 4), c = E.camera(2), dot = (p, q) => p[0] * q[0] + p[1] * q[1] + p[2] * q[2], K = Math.tan(c.fov * Math.PI / 360);
      E.X.again(); gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, a); return pts.map((q) => { const e = q.map((v, i) => v - c.pos[i]), z = dot(e, c.F) * K, x = 0.5 + dot(e, c.R) / z / (w / h) / 2, y = 0.5 + dot(e, c.U) / z / 2, k = (Math.floor(y * h) * w + Math.floor(x * w)) * 4; return [x, y, 0.2126 * a[k] + 0.7152 * a[k + 1] + 0.0722 * a[k + 2]]; }); }, [...glass, ...wall]);
    if (SHOTS) { await p.screenshot({ path: path.join(SHOTS, `nook-${kind}-${q}.png`) }); fs.writeFileSync(path.join(SHOTS, `nook-${kind}-${q}.json`), JSON.stringify(v)); } if (noise.length) throw new Error(noise.join("；")); if (v.some((e) => !(e[0] > 0 && e[0] < 1 && e[1] > 0 && e[1] < 1))) throw new Error("窗子不在畫面裡");
    const L = v.map((e) => e[2]), avg = (a) => a.reduce((x, y) => x + y, 0) / a.length, g = L.slice(0, glass.length), m = avg(L.slice(glass.length)), n = g.filter((x) => x > m).length / g.length, say = `玻璃平均 ${avg(g).toFixed(1)}、旁邊的牆 ${m.toFixed(1)}，比牆亮的玻璃 ${(n * 100).toFixed(1)} %`; if (avg(g) < 4 || m < 8) throw new Error(`沒有對到窗子或牆，或是畫面是黑的：${say}`); if (n > 0.02) throw new Error(`窗子照到牆後面的天空：${say}`); console.log(`✓ ${kind} ${q}：${say}`);
  } catch (e) { bad++; console.log(`✗ ${kind} ${q}：${e.message}`); }
  await b.close();
}
srv.close(); fs.rmSync(dir, { recursive: true, force: true }); console.log(bad ? `${bad} 項失敗` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
