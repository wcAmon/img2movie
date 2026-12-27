// 人還沒到就先動手：網路慢的時候，第一眼的畫面先出來，人物晚一點才到。這中間自己選的看法、拖到的時間，人到了以後都要留著。
// 伺服器把第一眼以後的資料扣住，等手按完了才放行，所以每次都剛好按在人物到之前。
//   node web/live/test/early.mjs img2movie執行檔 [chromium|webkit …]      沒寫就是兩種瀏覽器都試
// 需要 Playwright（npm i playwright && npx playwright install chromium webkit）；裝在別的資料夾就用環境變數 PLAYWRIGHT_DIR 指過去。
import { execFileSync } from "node:child_process"; import { createRequire } from "node:module"; import http from "node:http"; import fs from "node:fs"; import os from "node:os"; import path from "node:path"; import { pathToFileURL } from "node:url";
const [exe, ...named] = process.argv.slice(2); if (!exe) { console.log("用法：node web/live/test/early.mjs img2movie執行檔 [chromium|webkit …]"); process.exit(2); }
const PW = createRequire(pathToFileURL(path.join(process.env.PLAYWRIGHT_DIR || process.cwd(), "x.js")))("playwright"), browsers = named.length ? named : ["chromium", "webkit"], W = 800, H = 450, SECONDS = 4, FIRST = [0, 1.4, 5], SECOND = [2, 1.8, 4];
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "i2m-early-")), TYPE = { ".html": "text/html; charset=utf-8", ".mjs": "text/javascript", ".json": "application/json" }; let bad = 0;
const film = path.join(dir, "f.json"); fs.writeFileSync(film, JSON.stringify({ title: "晚到的雕像", size: [W, H], fps: 24, duration: SECONDS, sky: { azimuth: 160, elevation: 45 }, ground: { size: 24, noise: 0, hillHeight: 0, material: "concrete" }, models: { 像: { make: "shape", material: "stone", parts: [{ box: [0.4, 1.6, 0.3], at: [0, 0.8, 0] }] } },
  actors: [{ id: "雕像", name: "雕像", make: "prop", model: "像", at: [0, 0, 0] }], explore: { area: [-8, -8, 8, 8] }, shots: [{ name: "前面", from: 0, to: 2, at: FIRST, look: [0, 1, 0], fov: 40, exposure: 1 }, { name: "旁邊", from: 2, to: SECONDS, at: SECOND, look: [0, 1, 0], fov: 40, exposure: 1 }] }));
execFileSync(exe, ["pack", film, "--quick", "--out", path.join(dir, "w")], { stdio: ["ignore", "ignore", "pipe"] });

// 網址的第一段是這一頁自己的名字：每一頁各扣各的
const M = JSON.parse(fs.readFileSync(path.join(dir, "w/data/scene.json"), "utf8")), late = new Set(M.pieces.slice(M.first).map((p) => p[3])), held = new Map(), let_go = (name) => { for (const go of held.get(name) || []) go(); held.set(name, null); };
const srv = http.createServer((q, r) => {
  const [, name, ...rest] = decodeURIComponent(new URL(q.url, "http://x").pathname).split("/"), f = path.join(dir, "w", ...rest); if (rest.includes("..") || !fs.existsSync(f) || fs.statSync(f).isDirectory()) return r.writeHead(404).end();
  const send = () => { r.writeHead(200, { "content-type": TYPE[path.extname(f)] || "application/octet-stream" }); fs.createReadStream(f).pipe(r); }, wait = held.get(name); if (wait && late.has(path.basename(f, ".bin"))) wait.push(send); else send();
}); await new Promise((r) => srv.listen(0, "127.0.0.1", r));

const canvas = async (p) => { await p.mouse.move(400, 200); await p.mouse.down(); await p.mouse.move(430, 205); await p.mouse.move(470, 210); await p.mouse.up(); }, line = (k) => async (p) => { const b = await p.locator("#time").boundingBox(), y = b.y + b.height / 2; await p.mouse.move(b.x + b.width * 0.1, y); await p.mouse.down(); await p.mouse.move(b.x + b.width * k, y); await p.mouse.up(); }, key = (k) => (p) => p.keyboard.press(k);
const CASES = [      // 名字、網址、人到之前做什麼、最後要是哪一種看法、第幾秒（沒寫就是一開始那一秒）、鏡頭在哪
  { say: "網址說要繞著看，什麼都沒按", q: "m=orbit&t=1", mode: "orbit", t: 1 }, { say: "網址說要繞著看，按 1 回影片", q: "m=orbit", acts: [key("1")], mode: "film", at: FIRST }, { say: "網址說要跟著走，按 3 自己飛", q: "m=follow", acts: [key("3")], mode: "fly" }, { say: "網址說要繞著看，拖了畫面", q: "m=orbit", acts: [canvas], mode: "fly" },
  { say: "網址說要繞著看，只拖了時間軸", q: "m=orbit", acts: [line(0.75)], mode: "orbit", t: 3 }, { say: "走路換回影片，再拖時間軸", q: "m=walk&t=1", acts: [key("1"), line(0.75)], mode: "film", t: 3, at: SECOND }, { say: "人還沒到就按 4", q: "", acts: [line(0.75), key("4")], mode: "orbit", t: 3 },
];
for (const kind of browsers) {
  const b = await PW[kind].launch(kind === "chromium" ? { args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] } : {});
  for (const [i, c] of CASES.entries()) {
    const name = kind + i, x = await b.newContext({ viewport: { width: W, height: H } }), p = await x.newPage(), wrong = []; held.set(name, []); p.on("pageerror", (e) => wrong.push(String(e.message).slice(0, 200)));
    try {
      await p.goto(`http://127.0.0.1:${srv.address().port}/${name}/index.html?play=0&${c.q}`); await p.waitForFunction("window.scene||!document.querySelector('#fail').hidden", null, { timeout: 60000 }); if (await p.evaluate("!window.scene")) throw new Error("打不開：" + (await p.textContent("#fail")).trim().slice(0, 200));
      if (await p.evaluate("scene.E.X.folk()")) throw new Error("還沒放行，人就到了：這個測試沒有測到東西"); for (const act of c.acts || []) await act(p); await p.waitForTimeout(100); let_go(name); await p.evaluate("scene.E.done.then(() => 1)"); await p.waitForTimeout(150);
      const s = await p.evaluate(() => ({ mode: scene.S.mode, t: scene.S.t, folk: scene.E.X.folk(), at: scene.camera().pos })); if (!s.folk) wrong.push("人沒有到"); if (s.mode !== c.mode) wrong.push(`看法變成 ${s.mode}，應該是 ${c.mode}`); if (Math.abs(s.t - (c.t || 0)) > 0.05) wrong.push(`時間在 ${s.t.toFixed(2)} 秒，應該是 ${(c.t || 0).toFixed(2)} 秒`);
      if (c.at && Math.hypot(...c.at.map((v, k) => v - s.at[k])) > 0.02) wrong.push(`鏡頭在 ${s.at.map((v) => v.toFixed(2))}，應該在 ${c.at}`); if (c.mode === "orbit" && Math.hypot(s.at[0], s.at[2]) > 6) wrong.push(`鏡頭離雕像 ${Math.hypot(s.at[0], s.at[2]).toFixed(1)} 公尺，沒有在看他`);
    } catch (e) { wrong.push(e.message.split("\n")[0]); }
    if (wrong.length) { bad++; console.log(`✗ ${kind} ${c.say}：${wrong.join("；")}`); } else console.log(`✓ ${kind} ${c.say}`); let_go(name); await x.close();
  }
  await b.close();
}
srv.close(); srv.closeAllConnections(); fs.rmSync(dir, { recursive: true, force: true }); console.log(bad ? `${bad} 項失敗` : "✓ 全部通過"); process.exit(bad ? 1 : 0);
