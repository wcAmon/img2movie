// 量測與拍照用的頁面（無頭瀏覽器開它）：?w&h&s&q=high|low&view=
import { boot, breath as wait } from "./engine.mjs"; import { peek } from "./peek.mjs";
const q = new URLSearchParams(location.search), cv = document.querySelector("canvas"), hud = document.querySelector("#hud"), engine = document.querySelector("script[data-engine]").dataset.engine;
const VIEWS = { arch: [[-5.55, 0.95, -10.2], [-7.1, 1.65, -20.5], 30, 1.7], arcade: [[0.4, 1.5, -4.6], [3.4, 1.5, -10.5], 42, 1.4], road: [[0.2, 0.55, -2.6], [-1.2, 0.1, -6.0], 40, 1.4], temple: [[-5.2, 1.6, -6.2], [-1.0, 2.2, -11.8], 48, 1.4], ref: [[0, 1.26, 0], [0, 1.135, -10], 34.8, 1.4], up: [[1, 6, 2], [-3, 1, -12], 50, 1.2] };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], norm = (a) => { const l = Math.hypot(...a) || 1; return a.map((x) => x / l); }, lookAt = (pos, at, fov, exposure) => { const F = norm(at.map((x, i) => x - pos[i])), R = norm(cross(F, [0, 1, 0])); return { pos, F, R, U: cross(R, F), fov, exposure }; };
async function start() {
  const w = +(q.get("w") || 1280), h = +(q.get("h") || 720), s = +(q.get("s") || 1); cv.width = w; cv.height = h; const E = peek(await boot(cv, { files: { engine: () => fetch(q.get("engine") || engine) }, quality: q.get("q") || "high", debug: +(q.get("dbg") || 0), nobody: q.get("nobody") === "1", on: (m) => { hud.textContent = m; } })), { R, gl } = E; R.resize(Math.round(w * s), Math.round(h * s));
  if (q.get("early") !== "1") await E.done;                                   // early=1：看第一眼的樣子（粗的石頭、還沒有人）
  const camOf = E.camOf = (n) => { const f = typeof n === "string" && /^f([\d.]+)$/.exec(n); E.t = f ? +f[1] : 0; return f ? E.camera(E.t) : lookAt(...(typeof n === "string" ? VIEWS[n] : n)); }; E.cam = camOf(q.get("view") || "arch"); if (q.get("under") === "0") R.under = 0; window.E = E;      // f15.5：電影在第 15.5 秒的鏡頭
  E.sync = () => { const p = new Uint8Array(4); gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, p); return p; };      // 用讀一個像素逼顯示卡做完
  E.still = async (cam, n = 32, t = E.t) => { for (let i = 0; i < 6; i++) { R.render(cam, t, w, h); E.sync(); await wait(); } R.age = 0; const fine = q.get("fine") !== "0"; for (let i = 0; i < n; i++) { R.render(cam, t, w, h, fine); await wait(); } E.sync(); E.fine = fine; };
  E.bench = async (cam, n = 40) => { await E.still(cam, 6); const a = performance.now(); for (let i = 0; i < n; i++) R.render({ ...cam, pos: [cam.pos[0] + 0.01 * Math.sin(i * 0.3), cam.pos[1], cam.pos[2]] }, E.t + i / 30, w, h); E.sync(); return { ms: (performance.now() - a) / n, ...R.stats, count: R.view.count(), T: E.T }; };
  E.png = () => new Promise((r) => { R.render(E.cam, E.t, w, h, E.fine); cv.toBlob((b) => { const f = new FileReader(); f.onload = () => r(f.result); f.readAsDataURL(b); }, "image/png"); });
  window.ready = true;
}
start().catch((e) => { window.failed = e.stack || String(e); hud.textContent = String(e); console.error(e); });
