// 走進場景的頁面：載入 → 自動測速 → 自己走走看
import { boot, lookAt, wait, QUALITY } from "./engine.mjs"; import { DEG } from "./math.mjs";
const $ = (s) => document.querySelector(s), cv = $("canvas"), phone = matchMedia("(pointer: coarse)").matches, show = (s, on) => { $(s).hidden = !on; }, clamp = (x, a, b) => Math.min(b, Math.max(a, x));
const PLACES = { 拱門: [[-5.55, 0.95, -10.2], [-7.1, 1.65, -20.5], 30, 1.7], 拱廊: [[0.4, 1.5, -4.6], [3.4, 1.5, -10.5], 42, 1.4], 石板路: [[0.2, 0.55, -2.6], [-1.2, 0.1, -6.0], 40, 1.4], 神殿: [[-5.2, 1.6, -6.2], [-1.0, 2.2, -11.8], 48, 1.4], 大樹下: [[0, 1.26, 0], [0, 1.135, -10], 34.8, 1.4] };
let E, R, gl, walk, busy = false, area = phone ? 0.45e6 : 1.0e6;
const me = { x: 0, z: 0, y: 1.6, yaw: 0, pitch: 0, vx: 0, vz: 0, fov: 50, ev: 1.4 }, keys = new Set(), hold = { look: null, move: null, mx: 0, my: 0, lx: 0, ly: 0, ox: 0, oy: 0 };

// ── 畫多大：螢幕多大是一回事，裡面算多大是另一回事（跑不動就算小一點）──
function fit(w, h, a) { const s = Math.min(1, Math.sqrt(a / (w * h))); R.resize(Math.max(64, Math.round(w * s / 2) * 2), Math.max(64, Math.round(h * s / 2) * 2)); }
function layout() { const d = Math.min(2, devicePixelRatio || 1), w = innerWidth, h = innerHeight, s = Math.min(d, Math.sqrt(1.7e6 / (w * h))); cv.width = Math.round(w * s); cv.height = Math.round(h * s); fit(cv.width, cv.height, area); }
const sync = () => { const p = new Uint8Array(4); gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, p); };

// ── 地面多高：用光點那張格子的地形 ──
function ground(x, z) { const g = E.D.scene.vol[0], f = E.D.floor, u = clamp((x - g.lo[0]) / g.step, 0, g.n[0] - 1.01), v = clamp((z - g.lo[1]) / g.step, 0, g.n[2] - 1.01), i = Math.floor(u), k = Math.floor(v), a = u - i, b = v - k, F = (q, r) => f[r * g.n[0] + q]; return (F(i, k) * (1 - a) + F(i + 1, k) * a) * (1 - b) + (F(i, k + 1) * (1 - a) + F(i + 1, k + 1) * a) * b; }
function camera() { const c = Math.cos(me.pitch), p = [me.x, me.y, me.z]; return lookAt(p, [p[0] - Math.sin(me.yaw) * c, p[1] + Math.sin(me.pitch), p[2] - Math.cos(me.yaw) * c], cv.height > cv.width ? me.fov * 1.35 : me.fov, me.ev); }
function jump(v) { const c = lookAt(...v); me.x = v[0][0]; me.z = v[0][2]; me.y = v[0][1]; me.eye = v[0][1] - ground(me.x, me.z); me.yaw = Math.atan2(-c.F[0], -c.F[2]); me.pitch = Math.asin(c.F[1]); me.ev = v[3]; R.age = 0; }

// ── 量一個鏡頭：連續畫好幾格不等螢幕，最後讀一個像素逼它做完 ──
async function cost(cam, w, h, skip = [], frames = 8) {
  if (R.tex.A.w !== w) R.resize(w, h); R.skip = new Set(skip); for (let i = 0; i < 5; i++) { R.render(cam, 0, 16, 9); sync(); await wait(); }
  const ms = []; for (let b = 0; b < 4; b++) { const t = performance.now(); for (let i = 0; i < frames; i++) R.render({ ...cam, pos: [cam.pos[0] + 0.01 * Math.sin(i), cam.pos[1], cam.pos[2]] }, 0, 16, 9); sync(); ms.push((performance.now() - t) / frames); await wait(); } R.skip = null; ms.sort((a, b) => a - b);
  return { ms: +ms[1].toFixed(2), tri: +(R.stats.tris / 1e6).toFixed(2), draws: R.stats.draws, cull: +R.stats.cull.toFixed(2) };
}
async function bench() {
  busy = true; document.body.classList.add("test"); for (const s of ["#go", "#stick", "#top"]) show(s, false); show("#out", true); $("#ttl").textContent = "正在測速"; $("#big").textContent = ""; $("#rows").replaceChildren(); $(".act").hidden = true; cv.width = 1280; cv.height = 720;
  const rows = [], add = (name, r, max) => { rows.push({ name, ...r }); const d = document.createElement("div"); d.className = "row"; const a = document.createElement("span"), b = document.createElement("b"), c = document.createElement("em"); a.textContent = name; b.style.width = clamp(r.ms / max * 100, 2, 100) + "%"; c.textContent = r.ms.toFixed(1) + " 毫秒"; d.append(a, b, c); $("#rows").append(d); }, say = (t) => { $("#note").textContent = t; };
  let worst = null; for (const [n, v] of Object.entries(PLACES)) { say(`固定鏡頭：${n}`); const c = lookAt(...v), r = await cost(c, 960, 540); add(n, r, 50); if (!worst || r.ms > worst.ms) worst = { ms: r.ms, n, c }; }
  say("同一個鏡頭，畫小一點和大一點"); add(worst.n + "・小", await cost(worst.c, 640, 360), 50); add(worst.n + "・大", await cost(worst.c, 1280, 720), 50);
  if (phone) { const Q = R.Q, keep = { ...Q }; Object.assign(Q, { ...QUALITY.high, shadow: Q.shadow, fogDiv: Q.fogDiv, fogN: Q.fogN }); add(worst.n + "・細", await cost(worst.c, 960, 540), 50); Object.assign(Q, keep); }
  say("把東西輪流關掉，看時間花在哪裡"); for (const [n, k] of [["不畫遠葉", ["leaf1", "leaf2"]], ["不畫莖", ["stem"]], ["不畫草", ["blade1", "blade2", "blade4"]], ["不畫石頭地面", ["solid"]], ["全部不畫", ["solid", "leaf7", "leaf13", "pinna", "leaf2", "leaf1", "stem", "blade1", "blade2", "blade4", "fuzz"]]]) add(n, await cost(worst.c, 960, 540, k), 50);
  say("真的動起來：沿著石板路走六秒"); R.resize(960, 540); const dt = []; await new Promise((done) => { let t0 = 0, last = 0; const step = (t) => { if (!t0) t0 = last = t; const k = (t - t0) / 6000; if (t > last) dt.push(t - last); last = t; if (k >= 1) return done(); const a = [-5.2 + 6.2 * k, 1.5, -12.5 + 11 * k], f = Math.sin(k * 6) * 0.9 - 0.5; R.render(lookAt(a, [a[0] + Math.sin(f) * 4, 1.4, a[2] - Math.cos(f) * 4], 45, 1.4), t / 1000, 16, 9); requestAnimationFrame(step); }; requestAnimationFrame(step); });
  dt.shift(); const avg = dt.reduce((a, b) => a + b, 0) / dt.length, slow = [...dt].sort((a, b) => b - a)[Math.floor(dt.length * 0.05)] || avg, run = { at: new Date().toISOString(), device: navigator.userAgent, gpu: E.G.name, screen: [screen.width, screen.height, devicePixelRatio], load: E.T, quality: phone ? "low" : "high", rows, walk: { fps: +(1000 / avg).toFixed(1), slow: +slow.toFixed(1), n: dt.length }, shadowTris: +(R.stats.shadowTris / 1e6).toFixed(1) };
  $("#ttl").textContent = "走動時每秒"; $("#big").textContent = `${Math.round(1000 / avg)} 格`; $(".act").hidden = false; say("正在把結果存起來…"); let ok = false; try { const db = window.claude && await Promise.race([window.claude.use("db"), new Promise((r) => setTimeout(() => r(null), 10000))]); if (db) { await db.doc("runs/" + run.at.replace(/[^0-9]/g, "")).set(run); ok = true; } } catch (e) { console.warn(e); }
  say(`最慢的時候一格 ${slow.toFixed(0)} 毫秒。載入花了 ${(E.T.影子 / 1000).toFixed(1)} 秒。` + (ok ? "結果已經存好，不用抄。" : "結果沒有存成功，請把這個畫面截圖。")); window.result = run; busy = false; document.body.classList.remove("test"); layout(); jump(PLACES.大樹下); R.age = 0; requestAnimationFrame(loop);
}

// ── 走動 ──
let last = 0, acc = 0, cnt = 0, calm = 0;
function loop(t) {
  if (busy) return; const dt = Math.min(0.1, (t - last) / 1000 || 0.016); last = t; const run = keys.has("shift") ? 2.4 : 1; let f = (keys.has("w") || keys.has("arrowup") ? 1 : 0) - (keys.has("s") || keys.has("arrowdown") ? 1 : 0) - hold.my, s = (keys.has("d") || keys.has("arrowright") ? 1 : 0) - (keys.has("a") || keys.has("arrowleft") ? 1 : 0) + hold.mx; const l = Math.hypot(f, s); if (l > 1) { f /= l; s /= l; }
  const v = 1.7 * run, tx = (-Math.sin(me.yaw) * f + Math.cos(me.yaw) * s) * v, tz = (-Math.cos(me.yaw) * f - Math.sin(me.yaw) * s) * v, k = 1 - Math.exp(-dt * 9); me.vx += (tx - me.vx) * k; me.vz += (tz - me.vz) * k; const g = E.D.scene.vol[0]; me.x = clamp(me.x + me.vx * dt, g.lo[0] + 1, g.lo[0] + (g.n[0] - 3) * g.step); me.z = clamp(me.z + me.vz * dt, g.lo[1] + 1, g.lo[1] + (g.n[2] - 3) * g.step);
  if (l > 0.05) me.eye += (1.6 - me.eye) * k * 0.3; me.y += (ground(me.x, me.z) + me.eye - me.y) * (1 - Math.exp(-dt * 12)); R.render(camera(), t / 1000, cv.width, cv.height);
  acc += dt; cnt++; calm += dt; if (acc > 0.5) { const ms = acc / cnt * 1000; $("#fps").textContent = `每秒 ${Math.round(1000 / ms)} 格・${R.tex.A.w}×${R.tex.A.h}`; if (calm > 1.5) { const a = ms > 36 ? Math.max(0.2e6, area * 0.8) : ms < 19 ? Math.min(phone ? 0.9e6 : 2.1e6, area * 1.15) : area; if (Math.abs(a - area) > 1e4) { area = a; fit(cv.width, cv.height, area); } calm = 0; } acc = cnt = 0; } requestAnimationFrame(loop);
}
function controls() {
  const stick = (dx, dy) => { const r = 44, l = Math.hypot(dx, dy) || 1, k = Math.min(1, r / l); $("#stick i").style.transform = `translate(${dx * k}px,${dy * k}px)`; hold.mx = dx * k / r; hold.my = dy * k / r; };
  cv.addEventListener("pointerdown", (e) => { if (busy) return; cv.setPointerCapture(e.pointerId); if (e.pointerType !== "mouse" && hold.move === null && e.clientX < innerWidth * 0.42 && e.clientY > innerHeight * 0.45) { hold.move = e.pointerId; const b = $("#stick").getBoundingClientRect(); hold.ox = b.left + b.width / 2; hold.oy = b.top + b.height / 2; stick(e.clientX - hold.ox, e.clientY - hold.oy); } else if (hold.look === null) { hold.look = e.pointerId; hold.lx = e.clientX; hold.ly = e.clientY; } });
  cv.addEventListener("pointermove", (e) => { if (e.pointerId === hold.move) stick(e.clientX - hold.ox, e.clientY - hold.oy); else if (e.pointerId === hold.look) { const k = me.fov * DEG / innerHeight * 1.6; me.yaw += (e.clientX - hold.lx) * k; me.pitch = clamp(me.pitch + (e.clientY - hold.ly) * k, -1.3, 1.3); hold.lx = e.clientX; hold.ly = e.clientY; } });
  const up = (e) => { if (e.pointerId === hold.move) { hold.move = null; stick(0, 0); } else if (e.pointerId === hold.look) hold.look = null; }; cv.addEventListener("pointerup", up); cv.addEventListener("pointercancel", up);
  addEventListener("keydown", (e) => { keys.add(e.key.toLowerCase()); }); addEventListener("keyup", (e) => { keys.delete(e.key.toLowerCase()); }); addEventListener("blur", () => keys.clear()); addEventListener("resize", () => { if (!busy) layout(); });
  for (const [n, v] of Object.entries(PLACES)) { const b = document.createElement("button"); b.textContent = n; b.addEventListener("click", () => jump(v)); $("#go").append(b); }
  walk = () => { show("#out", false); show("#top", true); show("#go", true); show("#stick", phone); }; $("#walk").addEventListener("click", walk); $("#redo").addEventListener("click", () => bench()); $("#again").addEventListener("click", () => bench());
  cv.addEventListener("webglcontextlost", (e) => { e.preventDefault(); busy = true; show("#out", true); $("#ttl").textContent = "畫面被系統收走了"; $("#big").textContent = ""; $("#note").textContent = "顯示卡太忙或記憶體不夠。請重新整理頁面；如果每次都這樣，請告訴我是哪一支手機。"; $(".act").hidden = true; });
}
(async () => {
  cv.width = 1280; cv.height = 720; E = await boot(cv, { base: "app/", scene: $("script[data-scene]").dataset.scene, bytes: +$("script[data-scene]").dataset.bytes, quality: phone ? "low" : "high", on: (m, k, n) => { $("#say").textContent = n ? `${m}　${(n / 1e6).toFixed(1)} MB` : `${m}　${Math.round(k * 100)}%`; $(".bar i").style.width = (k ? k * 100 : 4) + "%"; } }); window.E = E; ({ R, gl } = E); R.resize(960, 540); R.render(lookAt(...PLACES.大樹下), 0, 16, 9); controls(); $("#load").classList.add("off"); const way = location.hash.slice(1);
  if (way === "still") { layout(); jump(PLACES.大樹下); for (let i = 0; i < 24; i++) { R.render(camera(), 0, cv.width, cv.height); await new Promise((r) => requestAnimationFrame(r)); } return; }      // 只畫一張（檢查頁面打不打得開）
  if (way === "walk") { busy = false; layout(); jump(PLACES.大樹下); walk(); requestAnimationFrame(loop); return; }                       // 不測速，直接走
  await bench();
})().catch((e) => { console.error(e); window.failed = e.stack || String(e); $("#load").classList.remove("off"); $("#say").textContent = "打不開：" + (e.message || e); });
