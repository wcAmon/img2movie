// 近處的影子和遠處的房子，五個小場景，每一個都是以前瀏覽器裡看起來不對、影片裡是對的：
//   藤：牆上爬著藤，十公尺外又有幾根桿子。葉子離牆才幾公分，影子要清楚；以前和桿子的距離混在一起平均，葉子的影子就糊到看不見，藤像畫在牆上的。
//   柱：牆前面三十公分一根柱子，十公尺外一排桿子。影子圖一格只記得最靠近太陽的那一層，
//       桿子蓋住柱子的地方看不到柱子；柱子的影子還是要從頭到尾一樣暗，不能裂開。
//   燈：七盞四面八方的燈，每一盞前面一塊板子。每一塊板子在牆上都要有影子；以前只有前四盞有（手機只有兩盞；現在手機四盞）。
//   車：一塊懸空十五公分的大板子（會動的東西）。底下深處照不到光，要很暗；以前當成有衣服在反光，車子看起來浮著。
//   遠：三百公尺外的三棟樓（後面還有一道更遠的牆）要看得到，邊走邊看也不能閃；以前一百六十公尺外就切掉了。
//   node web/live/test/shade.mjs img2movie執行檔 [chromium|webkit …]      沒寫就是兩種瀏覽器都試，每一種都看高、省兩種畫質
// 需要 Playwright（npm i playwright && npx playwright install chromium webkit）；裝在別的資料夾就用環境變數 PLAYWRIGHT_DIR 指過去。截圖放 SHOTS 指的資料夾（沒設就不存）。
import { execFileSync } from "node:child_process"; import { createRequire } from "node:module"; import http from "node:http"; import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import { pathToFileURL } from "node:url";
const [exe, ...named] = process.argv.slice(2); if (!exe) { console.log("用法：node web/live/test/shade.mjs img2movie執行檔 [chromium|webkit …]"); process.exit(2); }
const PW = createRequire(pathToFileURL(path.join(process.env.PLAYWRIGHT_DIR || process.cwd(), "x.js")))("playwright"), browsers = named.length ? named : ["chromium", "webkit"], SHOTS = process.env.SHOTS, W = 1280, H = 720;
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "i2m-shade-")), TYPE = { ".html": "text/html; charset=utf-8", ".mjs": "text/javascript", ".json": "application/json" }; let bad = 0;
const srv = http.createServer((q, r) => { const p = decodeURIComponent(new URL(q.url, "http://x").pathname), f = path.join(dir, p); if (p.includes("..") || !fs.existsSync(f) || fs.statSync(f).isDirectory()) return r.writeHead(404).end(); r.writeHead(200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); fs.createReadStream(f).pipe(r); }); await new Promise((r) => srv.listen(0, "127.0.0.1", r));
const mid = (a) => [...a].sort((x, y) => x - y)[a.length >> 1], avg = (a) => a.reduce((x, y) => x + y, 0) / a.length, paint = (color) => ({ from: "paint", color, rough: 0.9 }), solid = (material, ...parts) => ({ make: "shape", material, parts }), box = (size, at) => ({ box: size, at, round: 0 });
const base = { size: [W, H], fps: 24, duration: 1, sky: { azimuth: 205, elevation: 35 }, ground: { size: 90, noise: 0, hillHeight: 0, material: "concrete" } }, shot = (at, look, fov) => [{ name: "a", from: 0, to: 1, at, look, fov, exposure: 1 }], sun = [-0.346, 0.574, 0.742], corners = [[-32, -32], [32, -32], [-32, 32], [32, 32]].map(([x, z]) => ({ model: "樁", at: [x, 0, z] }));      // 四個角落的樁把影子圖撐到六十幾公尺寬，和大場景一樣一格快兩公分
const XS = [-4.5, -3, -1.5, 0, 1.5, 3, 4.5], ring = []; for (let i = 0; i < 12; i++) { const a = i * Math.PI / 6; ring.push([0.195 * Math.cos(a), 0.195 * Math.sin(a)]); }
const worlds = [
  { id: "藤", film: { ...base, materials: { 牆面: paint("#cfcac2"), 葉: { from: "ivy", color: "#48702f", color2: "#7c9c48" } }, models: { 牆: solid("牆面", box([6, 3, 0.3], [0, 1.5, 0])), 樁: solid("牆面", box([0.2, 0.6, 0.2], [0, 0.3, 0])), 桿: solid("牆面", ...[-5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5].map((k) => box([7, 0.05, 0.05], [0, k * 0.4, 0]))) },
      place: [{ id: "牆", model: "牆", at: [0, 0, 0] }, ...corners, { model: "桿", at: sun.map((v, i) => v * 10 + [0, 1.4, 0.15][i]) }, { model: { make: "ivy", on: ["牆"], seed: 11, leafSize: 0.08, density: 1, leaf: "葉", strands: [{ at: [0, 0.2, 0.16], box: [2.5, 0.1, 0.02], count: 16, length: 2.4, toward: [0, 1, 0], wander: 0.6 }] } }], explore: { area: [-3, 0.6, 3, 5] }, shots: shot([0.4, 1.5, 1.8], [0, 1.4, 0], 45) },
    judge(px) { const wall = []; for (let k = 0; k < px.length; k += 4) if (px[k + 1] < px[k] * 1.12) wall.push(0.2126 * px[k] + 0.7152 * px[k + 1] + 0.0722 * px[k + 2]); const lit = mid(wall), n = wall.filter((x) => x < lit * 0.65).length / wall.length; return [n < 0.03 ? "藤葉在牆上沒有影子" : "", `牆的亮度 ${lit.toFixed(0)}，有 ${(n * 100).toFixed(1)} % 在葉子的影子裡`]; } },
  { id: "柱", film: { ...base, materials: { 牆面: paint("#cfcac2") },
      models: { 牆: solid("牆面", box([6, 3, 0.3], [0, 1.5, 0])), 樁: solid("牆面", box([0.2, 0.6, 0.2], [0, 0.3, 0])), 柱子: solid("牆面", box([0.12, 2.6, 0.12], [0, 1.3, 0])),
        桿: solid("牆面", ...[-5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5].map((k) => box([7, 0.05, 0.05], [0, k * 0.4, 0]))) },
      place: [{ model: "牆", at: [0, 0, 0] }, { model: "柱子", at: [0, 0, 0.45] }, ...corners, { model: "桿", at: sun.map((v, i) => v * 10 + [0, 1.4, 0.15][i]) }],
      explore: { area: [-3, 0.6, 3, 5] }, shots: shot([1.2, 1.4, 2.2], [0.14, 1.2, 0.15], 50) },
    pts: [...Array.from({ length: 81 }, (_, i) => [0.14, 0.5 + i * 0.0175, 0.15]), ...[0.8, 1.2, 1.6].map((y) => [0.6, y, 0.15])],
    judge(v) { const lit = avg(v.slice(81)), a = v.slice(0, 81), dark = mid(a), leak = (Math.max(...a) - dark) / (lit - dark); return [leak > 0.12 ? "柱子的影子裂開了" : lit < dark * 1.4 ? "柱子沒有影子" : "", `旁邊曬到太陽的牆 ${lit.toFixed(0)}，影子 ${dark.toFixed(0)}，裡面最亮的地方漏了 ${(leak * 100).toFixed(0)} % 的光`]; } },
  { id: "燈", film: { ...base, sky: { azimuth: 180, elevation: 20, sunPower: 0, skyPower: 0.02 }, materials: { 牆面: paint("#cfcac2") }, models: { 牆: solid("牆面", box([14, 4, 0.3], [0, 2, -0.15])), 板: solid("牆面", box([0.25, 0.25, 0.02], [0, 0, 0])) }, lights: XS.map((x) => ({ at: [x, 1.5, 1], color: "#ffe6c0", power: 4, radius: 0.03 })), place: [{ model: "牆", at: [0, 0, 0] }, ...XS.map((x) => ({ model: "板", at: [x, 1.5, 0.5] }))], explore: { area: [-4, 2, 4, 8] }, shots: shot([0, 1.5, 8], [0, 1.5, 0], 50) },
    pts: XS.flatMap((x) => [...ring.map(([a, b]) => [x + a, 1.5 + b, 0]), ...ring.map(([a, b]) => [x + a * 1.9, 1.5 + b * 1.9, 0])]), judge(v, q) { const r = XS.map((_, i) => avg(v.slice(i * 24, i * 24 + 12)) / avg(v.slice(i * 24 + 12, i * 24 + 24))), n = r.filter((x) => x < 0.9).length; return [n < (q === "low" ? 4 : 7) ? "有燈沒有影子" : "", `七盞燈，板子後面的牆是旁邊的 ${r.map((x) => (x * 100).toFixed(0)).join("、")} %`]; } },
  { id: "車", film: { ...base, materials: { 車漆: paint("#4a90c8"), 路: paint("#b8a890") }, models: { 車身: solid("車漆", box([3, 0.5, 6], [0, 0.4, 0])), 路面: solid("路", box([20, 0.1, 20], [0, -0.03, 0])) }, place: [{ model: "路面", at: [0, 0, 0] }], actors: [{ id: "車", make: "prop", model: "車身", at: [0, 0.02, 0] }], explore: { area: [-5, -5, 5, 5] }, shots: shot([4.5, 0.32, 0], [0, 0.05, 0], 40) },
    pts: [-0.3, -0.1, 0.1, 0.3].flatMap((x) => [-0.6, -0.2, 0.2, 0.6].map((z) => [x, 0.02, z])).concat([2.6, 2.8].flatMap((x) => [-0.6, -0.2, 0.2, 0.6].map((z) => [x, 0.02, z]))), judge(v) { const a = avg(v.slice(0, 16)), b = avg(v.slice(16)); return [b < 60 ? "畫面不對" : a > b * 0.05 ? "車底不夠暗" : "", `車底 ${a.toFixed(0)}、曬到太陽的路 ${b.toFixed(0)}`]; } },
  { id: "遠", film: { ...base, materials: { 紅: paint("#d02020"), 灰: paint("#8a8a8a") }, models: { 紅樓: solid("紅", box([8, 8, 8], [0, 16, 0])), 灰牆: solid("灰", box([120, 40, 1], [0, 20, 0])) }, place: [{ model: "灰牆", at: [0, 0, -420] }, ...[-20, 0, 20].map((x) => ({ model: "紅樓", at: [x, 0, -300] }))], explore: { area: [-3, -3, 3, 3] }, shots: [{ name: "a", from: 0, to: 1, fov: 12, exposure: 1, keys: [{ t: 0, at: [-0.6, 1.6, 0], look: [-0.6, 16, -300] }, { t: 1, at: [0.6, 1.6, 0], look: [0.6, 16, -300] }] }] }, rgb: true, move: true, pts: [[-20, 16, -296], [0, 16, -296], [20, 16, -296]], judge(v, q, on) { const n = v.filter((e) => e[0] > e[2] * 1.3).length, m = on.filter((e) => e[0] > e[2] * 1.3).length; return [n < 3 ? "三百公尺外的樓不見了" : m < on.length ? "邊走邊看，遠處的樓會閃" : "", `三棟紅樓看得到 ${n} 棟（${v[0].join("、")}）；走動的 ${on.length} 格裡 ${m} 格看得到`]; } }];
for (const w of worlds) { const f = path.join(dir, "f.json"); fs.writeFileSync(f, JSON.stringify({ title: w.id, actors: [], ...w.film })); execFileSync(exe, ["pack", f, "--quick", "--out", path.join(dir, w.id)], { stdio: ["ignore", "ignore", "pipe"] }); }
for (const kind of browsers) for (const q of ["high", "low"]) {
  const b = await PW[kind].launch(kind === "chromium" ? { args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] } : {});
  for (const w of worlds) {
    const p = await b.newPage({ viewport: { width: W, height: H } }), noise = []; p.on("pageerror", (e) => noise.push(String(e.message).slice(0, 300)));
    try {
      await p.goto(`http://127.0.0.1:${srv.address().port}/${encodeURIComponent(w.id)}/index.html?play=0&q=${q}`); await p.waitForFunction("window.scene||!document.querySelector('#fail').hidden", null, { timeout: 60000 }); if (await p.evaluate("!window.scene")) throw new Error("打不開：" + (await p.textContent("#fail")).trim().slice(0, 200)); await p.evaluate("scene.E.done");
      const v = await p.evaluate(async (pts) => {      // 沒有給點就是整張畫面；給了就是世界裡的那幾點現在的顏色
        const { E, S } = scene, gl = E.gl, w = gl.drawingBufferWidth, h = gl.drawingBufferHeight, a = new Uint8Array(w * h * 4); S.play = false; scene.seek(0); await new Promise((r) => setTimeout(r, 2200)); E.X.again(); gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, a); if (!pts) return Array.from(a);
        const c = E.camera(0), dot = (p, q) => p[0] * q[0] + p[1] * q[1] + p[2] * q[2], K = Math.tan(c.fov * Math.PI / 360); return pts.map((q) => { const e = q.map((v, i) => v - c.pos[i]), z = dot(e, c.F) * K, x = 0.5 + dot(e, c.R) / z / (w / h) / 2, y = 0.5 + dot(e, c.U) / z / 2; if (!(x > 0 && x < 1 && y > 0 && y < 1)) return null; const k = (Math.floor(y * h) * w + Math.floor(x * w)) * 4; return [a[k], a[k + 1], a[k + 2]]; }); }, w.pts || null);
      const on = !w.move ? null : await p.evaluate(async () => {      // 播放時連續三十格，看正中間那一點
        const { E, S } = scene, gl = E.gl, a = new Uint8Array(4), out = []; S.play = true; for (let i = 0; i < 36; i++) { await new Promise((r) => requestAnimationFrame(r)); E.X.again(); gl.readPixels(gl.drawingBufferWidth >> 1, gl.drawingBufferHeight >> 1, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, a); if (i > 5) out.push([a[0], a[1], a[2]]); } S.play = false; return out; });
      if (SHOTS) await p.screenshot({ path: path.join(SHOTS, `shade-${w.id}-${kind}-${q}.png`) }); if (noise.length) throw new Error(noise.join("；")); if (w.pts && v.some((e) => !e)) throw new Error("要量的點不在畫面裡");
      const [wrong, say] = w.judge(!w.pts || w.rgb ? v : v.map((e) => 0.2126 * e[0] + 0.7152 * e[1] + 0.0722 * e[2]), q, on); if (wrong) throw new Error(`${wrong}：${say}`); console.log(`✓ ${w.id} ${kind} ${q}：${say}`);
    } catch (e) { bad++; console.log(`✗ ${w.id} ${kind} ${q}：${e.message}`); }
    await p.close();
  }
  await b.close();
}
srv.close(); fs.rmSync(dir, { recursive: true, force: true }); console.log(bad ? `${bad} 項失敗` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
