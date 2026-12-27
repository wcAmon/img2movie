// 「繞著看」真的不會鑽進牆裡：C++ 的測試只管鏡頭怎麼躲，牆在哪裡是背景執行緒量好送過來的，要在瀏覽器裡走一遍才知道有沒有送到。
// 一座雕像背後是牆，牆上有一扇玻璃門；按 4、按住滑鼠往兩邊各拖一整圈，每一步都看鏡頭在哪裡。走完再在影片裡跳來跳去，看瀏覽器有沒有一直警告。
//   node web/live/test/orbit.mjs img2movie執行檔 [chromium|webkit …]      沒寫就是兩種瀏覽器都試
// 需要 Playwright（npm i playwright && npx playwright install chromium webkit）；裝在別的資料夾就用環境變數 PLAYWRIGHT_DIR 指過去。截圖放 SHOTS 指的資料夾（沒設就不存）。
import { execFileSync } from "node:child_process"; import { createRequire } from "node:module"; import http from "node:http"; import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import { pathToFileURL } from "node:url";
const [exe, ...named] = process.argv.slice(2); if (!exe) { console.log("用法：node web/live/test/orbit.mjs img2movie執行檔 [chromium|webkit …]"); process.exit(2); }
const PW = createRequire(pathToFileURL(path.join(process.env.PLAYWRIGHT_DIR || process.cwd(), "x.js")))("playwright"), browsers = named.length ? named : ["chromium", "webkit"], SHOTS = process.env.SHOTS, FACE = -0.5;      // FACE：牆的正面在 z = -0.5，雕像在原點
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "i2m-orbit-")), TYPE = { ".html": "text/html; charset=utf-8", ".mjs": "text/javascript", ".json": "application/json" }; let bad = 0;
const srv = http.createServer((q, r) => { const p = decodeURIComponent(new URL(q.url, "http://x").pathname), f = path.join(dir, p); if (p.includes("..") || !fs.existsSync(f) || fs.statSync(f).isDirectory()) return r.writeHead(404).end(); r.writeHead(200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); fs.createReadStream(f).pipe(r); }); await new Promise((r) => srv.listen(0, "127.0.0.1", r));
const film = path.join(dir, "f.json"), wall = (w, x, h = 3, y = 1.5) => ({ box: [w, h, 0.2], at: [x, y, FACE - 0.1], round: 0 }); fs.writeFileSync(film, JSON.stringify({ title: "牆邊的雕像", size: [1280, 720], fps: 24, duration: 2, sky: {}, ground: { size: 24, noise: 0, hillHeight: 0, material: "concrete" },
  models: { 牆: { make: "shape", material: "plaster", parts: [wall(7.2, -3), wall(6, 4.8), wall(1.2, 1.2, 0.9, 2.55), { box: [1.2, 2.1, 0.03], at: [1.2, 1.05, FACE - 0.1], material: "glass", round: 0 }] }, 像: { make: "shape", material: "stone", parts: [{ box: [0.5, 1, 0.3], at: [0, -0.7, 0] }, { ellipsoid: [0.13, 0.17, 0.13], at: [0, 0.1, 0] }] } },
  place: [{ model: "牆", at: [0, 0, 0] }], actors: [{ id: "雕像", name: "雕像", make: "prop", model: "像", at: [0, 1.2, 0] }], explore: { area: [-5, -5, 5, 5] }, shots: [{ name: "a", from: 0, to: 2, at: [0.5, 1.6, 4], look: [0, 1, 0], fov: 40 }] }));
execFileSync(exe, ["pack", film, "--quick", "--out", path.join(dir, "w")], { stdio: ["ignore", "ignore", "pipe"] });
for (const kind of browsers) {
  const b = await PW[kind].launch(kind === "chromium" ? { args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] } : {}), p = await b.newPage({ viewport: { width: 1280, height: 720 } }), noise = []; let slow = 0; p.on("pageerror", (e) => noise.push(String(e.message).slice(0, 300))); p.on("console", (m) => { if (/READ-usage/.test(m.text())) slow++; });
  try {
    await p.goto(`http://127.0.0.1:${srv.address().port}/w/index.html?play=0`); await p.waitForFunction("window.scene||!document.querySelector('#fail').hidden", null, { timeout: 60000 }); if (await p.evaluate("!window.scene")) throw new Error("打不開：" + (await p.textContent("#fail")).trim().slice(0, 200)); await p.evaluate("scene.E.done"); await p.waitForTimeout(500);
    const here = () => p.evaluate(() => { const v = new Float64Array(scene.E.X.memory.buffer, scene.E.X.here(), 11); return [v[1], v[2], v[3]]; }); await p.mouse.move(640, 300); await p.keyboard.press("4"); await p.waitForTimeout(400); const o = await here(); if (Math.hypot(o[0], o[1] - 1.2, o[2]) < 2.5) throw new Error(`一開始就貼著雕像：${o.map((x) => x.toFixed(2))}`);
    for (const way of [1, -1]) {
      let deep = 9, near = 9, most = 0; for (let lap = 0; lap < 2; lap++) { const x0 = way > 0 ? 340 : 940; await p.mouse.move(x0, 330); await p.mouse.down(); for (let i = 1; i <= 30; i++) { await p.mouse.move(x0 + way * i * 20, 330); await p.waitForTimeout(34); const [x, , z] = await here(); deep = Math.min(deep, z); near = Math.min(near, Math.hypot(x, z)); most = Math.max(most, Math.abs(Math.atan2(x, z)) * 180 / Math.PI); } await p.mouse.up(); }
      if (SHOTS) await p.screenshot({ path: path.join(SHOTS, `orbit-${kind}-${way > 0 ? "right" : "left"}.png`) }); if (deep < FACE + 0.05) throw new Error(`往${way > 0 ? "右" : "左"}拖，鏡頭跑進牆裡：z = ${deep.toFixed(2)}，牆的正面是 ${FACE}`); if (most < 80 || near < 0.4) throw new Error(`往${way > 0 ? "右" : "左"}拖，只轉到 ${most.toFixed(0)} 度、最近 ${near.toFixed(2)} 公尺`); console.log(`✓ ${kind} 往${way > 0 ? "右" : "左"}拖一圈多：最靠牆的時候 z = ${deep.toFixed(2)}（牆 ${FACE}），轉到 ${most.toFixed(0)} 度，最近 ${near.toFixed(2)} 公尺`);
    }
    // 在影片裡跳來跳去：每跳一次，還沒讀回來的深度就丟掉。丟掉的要重新配置再用，不然 Chrome 一直警告「還沒讀就又寫了」，滿 256 次以後連真正的錯都不再回報
    await p.keyboard.press("1"); for (let i = 0; i < 40; i++) { await p.evaluate((t) => scene.seek(t), i % 2 ? 0.2 : 1.7); await p.waitForTimeout(50); } if (slow > 6) throw new Error(`瀏覽器警告了 ${slow} 次「還沒讀就又寫了」`); if (noise.length) throw new Error(noise.join("；"));
  } catch (e) { bad++; console.log(`✗ ${kind}：${e.message}`); }
  await b.close();
}
srv.close(); fs.rmSync(dir, { recursive: true, force: true }); console.log(bad ? `${bad} 項失敗` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
