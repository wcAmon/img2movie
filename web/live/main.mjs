// 量測與拍照用的頁面（無頭瀏覽器開它）：?w&h&s&q=high|low&view=
import { boot, lookAt, wait } from "./engine.mjs";
const q = new URLSearchParams(location.search), cv = document.querySelector("canvas"), hud = document.querySelector("#hud");
const VIEWS = { arch: [[-5.55, 0.95, -10.2], [-7.1, 1.65, -20.5], 30, 1.7], arcade: [[0.4, 1.5, -4.6], [3.4, 1.5, -10.5], 42, 1.4], road: [[0.2, 0.55, -2.6], [-1.2, 0.1, -6.0], 40, 1.4], temple: [[-5.2, 1.6, -6.2], [-1.0, 2.2, -11.8], 48, 1.4], ref: [[0, 1.26, 0], [0, 1.135, -10], 34.8, 1.4], up: [[1, 6, 2], [-3, 1, -12], 50, 1.2] };
async function start() {
  const w = +(q.get("w") || 1280), h = +(q.get("h") || 720), s = +(q.get("s") || 1); cv.width = w; cv.height = h; const E = await boot(cv, { base: q.get("base") || "app/", scene: q.get("scene") || "data/scene.pak.bin", quality: q.get("q") || "high", debug: +(q.get("dbg") || 0), on: (m) => { hud.textContent = m; } }), { R, gl } = E; R.resize(Math.round(w * s), Math.round(h * s));
  const camOf = E.camOf = (n) => lookAt(...(typeof n === "string" ? VIEWS[n] : n)); E.cam = camOf(q.get("view") || "arch"); window.E = E;
  E.sync = () => { const p = new Uint8Array(4); gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, p); return p; };      // 用讀一個像素逼顯示卡做完
  E.still = async (cam, n = 32, t = 0) => { for (let i = 0; i < 6; i++) { R.render(cam, t, w, h); E.sync(); await wait(); } R.age = 0; for (let i = 0; i < n; i++) { R.render(cam, t, w, h); await wait(); } E.sync(); };
  E.bench = async (cam, n = 40) => { await E.still(cam, 6); const a = performance.now(); for (let i = 0; i < n; i++) R.render({ ...cam, pos: [cam.pos[0] + 0.01 * Math.sin(i * 0.3), cam.pos[1], cam.pos[2]] }, i / 30, w, h); E.sync(); return { ms: (performance.now() - a) / n, ...R.stats, count: R.view.count(), T: E.T }; };
  E.png = () => new Promise((r) => { R.render(E.cam, 0, w, h); cv.toBlob((b) => { const f = new FileReader(); f.onload = () => r(f.result); f.readAsDataURL(b); }, "image/png"); });
  window.ready = true;
}
start().catch((e) => { window.failed = e.stack || String(e); hud.textContent = String(e); console.error(e); });
