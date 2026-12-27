// 給人用的頁面：看影片、暫停、走進去、擺鏡頭、存鏡頭。畫圖全在引擎（engine.mjs），這裡只管鏡頭在哪、時間多少、按鈕
//   open({ base, from, files, store, again, keep, save })：場景從哪裡拿、鏡頭和圖片存到哪裡、怎麼重新載入都可以換掉，同一頁就能放進別的網站
import { boot, lookAt, fromWeb } from "./engine.mjs"; import { DEG, sub, add, len } from "./math.mjs";

const $ = (s) => document.querySelector(s), show = (s, on) => { $(s).hidden = !on; }, clamp = (x, a, b) => Math.min(b, Math.max(a, x)), mix = (a, b, k) => a + (b - a) * k, soft = (dt, per) => 1 - Math.exp(-dt * per), turnTo = (a, b) => { const d = (b - a) % (2 * Math.PI); return d > Math.PI ? d - 2 * Math.PI : d < -Math.PI ? d + 2 * Math.PI : d; };
const mmOf = (fov) => 12 / Math.tan(fov * DEG / 2), fovOf = (mm) => 2 * Math.atan(12 / mm) / DEG, radius = (mm, stop) => stop ? mm / 2000 / stop : 0, stopOf = (c) => c.lens > 1e-6 ? mmOf(c.fov) / 2000 / c.lens : 0;      // 焦距（底片高 24 公釐）、光圈值 ↔ 視角、光圈半徑（公尺；0＝全部清楚）
const logs = (a, b) => ({ to: (v) => Math.log(v / a) / Math.log(b / a) * 100, of: (x) => a * (b / a) ** (x / 100) }), MM = logs(14, 200), STOP = logs(22, 1.2), FOCUS = logs(0.3, 60);      // 拉桿是對數的：每拉一段放大同樣的倍數
const MODES = { film: "影片鏡頭", walk: "走路", fly: "自由飛", orbit: "繞著看", follow: "跟著走" }, SPEEDS = [1, 0.5, 0.25, 0.1], EYE = 1.6, FREE = { mm: 28, stop: 0, focus: null, ev: 0 };
const touch = matchMedia("(pointer: coarse)").matches, calmly = matchMedia("(prefers-reduced-motion: reduce)").matches;
const HINT = touch ? { film: "", walk: "左邊的搖桿走路，右邊拖曳轉頭", fly: "左邊的搖桿飛，右邊拖曳轉頭，箭頭上下", orbit: "拖曳繞著轉，兩指拉近拉遠", follow: "會一直跟著，拖曳換角度，兩指拉近拉遠" } : { film: "", walk: "拖曳轉頭，WASD 走路，按住 Shift 跑", fly: "拖曳轉頭，WASD 飛，E 上升、Q 下降，按住 Shift 加速", orbit: "拖曳繞著轉，滾輪拉近拉遠", follow: "會一直跟著，拖曳換角度，滾輪拉近拉遠" };
const ICON = { play: '<svg viewBox="0 0 20 20"><path d="M5 3v14l12-7z"/></svg>', pause: '<svg viewBox="0 0 20 20"><path d="M4 3h4v14H4zM12 3h4v14h-4z"/></svg>' };

// 存好的鏡頭連成一段路：和 engine/scene/film.cpp 的 Film::camera 同一條曲線
const spline = (a, b, c, d, u) => 0.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - d) * u * u + (3 * b - a - 3 * c + d) * u * u * u);
export function along(K, t) {
  const n = K.length; let i = 0, u = 0; if (n > 1) { while (i + 2 < n && t > K[i + 1].t) i++; u = clamp((t - K[i].t) / Math.max(1e-4, K[i + 1].t - K[i].t), 0, 1); }
  const q = [Math.max(0, i - 1), i, Math.min(i + 1, n - 1), Math.min(i + 2, n - 1)].map((k) => K[k]), v = (f) => [0, 1, 2].map((a) => spline(q[0][f][a], q[1][f][a], q[2][f][a], q[3][f][a], u)), m = (f) => mix(q[1][f], q[2][f], u); return { ...lookAt(v("at"), v("look"), m("fov"), m("exposure")), lens: m("lens"), focus: m("focus"), shot: 0 };
}
// 本機預覽（img2movie walk）會回答 cameras：鏡頭存進影片旁邊的資料夾，可以直接算成影片
export async function folder(url = "cameras") {
  try {
    const r = await fetch(url); if (!r.ok || !(r.headers.get("content-type") || "").includes("json")) return null; await r.json();
    return { label: "存到影片資料夾", save: async (name, shots) => { const a = await fetch(url, { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify({ name, shots }) }), o = await a.json(); if (!a.ok) throw new Error(o.error || `存不了（${a.status}）`); return `存好了：${o.saved}。算成影片：img2movie render 影片.json --shots cameras/${name}.json`; } };
  } catch { return null; }
}

const download = (blob, name) => { const a = document.createElement("a"); a.href = URL.createObjectURL(blob); a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 5000); };
export async function open({ base = "./app/", from = fromWeb("data/"), files = null, store = undefined, again = () => location.reload(), keep = null, save = download } = {}) {
  const cv = $("canvas"), opt = new URLSearchParams(location.search), S = { mode: "film", t: +opt.get("t") || 0, play: !calmly && opt.get("play") !== "0", back: false, speed: 0, who: 0, own: {}, free: { ...FREE }, track: null, cams: [], touched: false, cut: true, fine: false, shown: 1 }, me = { foot: [0, 0, 0], p: [0, EYE, 0], v: [0, 0, 0], yaw: 0, pitch: 0, dist: 4, turn: 0, tilt: 0.15, head: 0, af: 4, pull: 1, ex: 1, lit: null, eye: 0 };
  let E, R, M, base0 = 1, now = null, lost = false, area = touch ? 0.45e6 : 1.2e6;
  const fail = (why, more) => { show("#fail", true); $("#why").textContent = why; $("#more").textContent = more; lost = true; }; $("#again").addEventListener("click", again);
  cv.addEventListener("webglcontextlost", (e) => { e.preventDefault(); fail("畫面被系統收走了", "顯示卡太忙或記憶體不夠。按下面的按鈕再開一次；如果每次都這樣，把其他分頁關掉再試。"); });
  try {
    show("#slow", !isSecureContext && /AppleWebKit/.test(navigator.userAgent) && !/Chrom|Android/.test(navigator.userAgent)); M = await from.list(); document.title = M.title || "走進場景"; for (const s of ["#title", "#big"]) $(s).textContent = document.title;
    E = await boot(cv, { base, files, from: { ...from, list: async () => M }, quality: opt.get("q") || (touch ? "low" : "high"), on: (what, k) => { $("#say").textContent = `${what}　${Math.round((k || 0) * 100)}%`; $(".bar i").style.transform = `scaleX(${Math.max(0.03, k || 0)})`; } });
  } catch (e) { console.error(e); fail("打不開這個場景", String(e && e.message || e)); throw e; }
  R = E.R; base0 = E.first.exposure; const T1 = M.seconds, asp0 = M.size ? M.size[0] / M.size[1] : 16 / 9, people = (M.actors || []).map((a, i) => ({ ...a, i })).filter((a) => a.name).sort((a, b) => (b.make === "human") - (a.make === "human"));

  // ── 畫多大：畫布跟著螢幕；裡面算多大看跑不跑得動，停下來的時候算到最大 ──
  const size = (a) => { const w = cv.width, h = cv.height, s = Math.min(1, Math.sqrt(a / (w * h))); R.resize(Math.max(64, Math.round(w * s / 2) * 2), Math.max(64, Math.round(h * s / 2) * 2)); }, full = touch ? 1.3e6 : 3.7e6;
  const layout = () => { const d = Math.min(2, devicePixelRatio || 1), w = innerWidth, h = innerHeight, s = Math.min(d, Math.sqrt((touch ? 1.8e6 : 3.7e6) / (w * h))); cv.width = Math.round(w * s); cv.height = Math.round(h * s); size(area); S.fine = false; calm = 0; };
  let calm = 0, spent = 0, count = 0, since = 0, hold = 0; const pace = (dt) => { spent += dt; count++; since += dt; hold -= dt; if (spent < 0.5) return; const ms = spent / count * 1000; S.ms = ms; spent = count = 0; if (since < 1.5) return; since = 0; const a = ms > 36 ? Math.max(0.18e6, area * 0.78) : ms < 19 && hold <= 0 ? Math.min(full, area * 1.18) : area; if (ms > 36) hold = 12; if (Math.abs(a - area) > 1e4 && a < cv.width * cv.height * 1.3) { area = a; size(area); } };

  // ── 鏡頭 ──
  const G0 = () => E.D.scene.vol[0], ground = (x, z) => { const g = G0(), f = E.D.floor, u = clamp((x - g.lo[0]) / g.step, 0, g.n[0] - 1.01), v = clamp((z - g.lo[1]) / g.step, 0, g.n[2] - 1.01), i = Math.floor(u), k = Math.floor(v), a = u - i, b = v - k, F = (q, r) => f[r * g.n[0] + q]; return (F(i, k) * (1 - a) + F(i + 1, k) * a) * (1 - b) + (F(i, k + 1) * (1 - a) + F(i + 1, k + 1) * a) * b; };
  const aimed = (yaw, pitch) => { const c = Math.cos(pitch); return [-Math.sin(yaw) * c, Math.sin(pitch), -Math.cos(yaw) * c]; }, fit = (fov, want) => { const asp = cv.width / cv.height; return asp >= want ? fov : Math.min(Math.max(78, fov), 2 * Math.atan(Math.tan(fov * DEG / 2) * want / asp) / DEG); };      // 螢幕比較窄：左右盡量留住，但上下最多張到 78 度
  const target = () => { const k = R.K && R.K.where(people[S.who].i); return k ? { at: [k.at[0], mix(k.at[1], k.head[1], 0.62), k.at[2]], foot: k.at, yaw: k.yaw } : { at: add(E.first.pos, E.first.F, 4), foot: null, yaw: 0 }; };
  // 這附近的天空光和反彈光多亮（空間光點，live.mjs 的同一份資料）：走到暗處曝光慢慢跟上，像眼睛一樣
  const dim = (p) => { const D = E.D, V = D.scene.vol; let a = 0, f = 0, o = 0; for (const g of V) { const [nx, ny, nz] = g.n, u = (p[0] - g.lo[0]) / g.step, v = (p[2] - g.lo[1]) / g.step; if (g === V[V.length - 1] || (u >= 0 && v >= 0 && u <= nx - 1 && v <= nz - 1)) { const i = clamp(Math.round(u), 0, nx - 1), k = clamp(Math.round(v), 0, nz - 1), y = clamp(Math.round(Math.log2(Math.max((p[1] - D.floor[f + k * nx + i] - g.up[2]) / g.up[0] + 1, 1e-3)) / Math.log2(g.up[1])), 0, ny - 1); o = a + ((k * ny + y) * nx + i) * 12; break; } a += nx * ny * nz * 12; f += nx * nz; } const d = D.vol; return Math.max(1e-5, 0.2126 * d[o] + 0.7152 * d[o + 4] + 0.0722 * d[o + 8]); };
  const lit = (c) => { let s = 0; for (const d of [0.4, 1.5, 3.5, 7]) s += Math.log(dim(add(c.pos, c.F, d))); return s / 4; };
  function camera(dt) {
    let c; const L = S.free, m = S.mode;
    if (m === "film") {
      const o = S.own; c = { ...(S.track ? along(S.track, S.t) : E.camera(S.t)) }; const stop = o.stop ?? stopOf(c); if (o.mm) c.fov = fovOf(o.mm); if (o.mm || o.stop !== undefined) c.lens = radius(mmOf(c.fov), stop); if (o.focus) c.focus = o.focus; if (o.ev) c.exposure *= 2 ** o.ev;
    } else {
      if (m === "walk" || m === "fly") { const p = m === "walk" ? [me.foot[0], me.p[1], me.foot[2]] : me.p, F = aimed(me.yaw, me.pitch); c = lookAt(p, add(p, F), 0, 0); c.focus = L.focus || me.af; } else {
        const g = target(); if (m === "follow") me.head += S.cut || !S.play ? turnTo(me.head, g.yaw) : turnTo(me.head, g.yaw) * soft(dt, 2.5); const a = me.turn + (m === "follow" ? me.head : 0), h = Math.cos(me.tilt), d = [Math.sin(a) * h, Math.sin(me.tilt), Math.cos(a) * h]; let p = add(g.at, d, me.dist); if (g.foot) { const k = p[1] < ground(p[0], p[2]) + 2.6 ? Math.max(0.2, Math.min(1, E.open(g.foot, p) + 0.04)) : 1; me.pull = S.cut || k < me.pull ? k : Math.abs(k - me.pull) < 2e-3 ? k : me.pull + (k - me.pull) * soft(dt, 1.6); p = add(g.at, d, Math.max(Math.min(me.dist, 0.7), me.dist * me.pull)); } for (const q of people) if (q.i !== people[S.who].i) { const o = R.K.where(q.i), x = p[0] - o.at[0], z = p[2] - o.at[2], l = Math.hypot(x, z) || 1e-3, r = q.make === "horse" ? 1.15 : 0.6; if (l < r && p[1] < Math.max(o.head[1], o.at[1] + 1) + 0.3) p = [o.at[0] + x * r / l, p[1], o.at[2] + z * r / l]; } p[1] = Math.max(p[1], ground(p[0], p[2]) + 0.25); c = lookAt(p, g.at, 0, 0);      // 不要鑽進旁邊的人或馬裡
        c.focus = L.focus || len(sub(g.at, p)); c.room = [...g.at, 0.85]; }
      c.fov = fovOf(L.mm); c.lens = radius(L.mm, L.stop); const e = me.lit === null ? 0 : clamp((me.lit - lit(c)) * 0.7, -0.7, 1.7); me.eye = S.cut || Math.abs(e - me.eye) < 4e-3 ? e : me.eye + (e - me.eye) * soft(dt, 1.3); c.exposure = me.ex * Math.exp(me.eye) * 2 ** L.ev; c.shot = -1;
    }
    c.fov0 = c.fov; c.fov = fit(c.fov, m === "film" ? asp0 : 1); return c;
  }
  // 換一種看法：從現在看到的地方接過去
  function go(m, hint = true) {
    const c = now || camera(0); S.touched = true; if (m === "film") { S.track = null; } else {
      me.yaw = Math.atan2(-c.F[0], -c.F[2]); me.pitch = clamp(Math.asin(clamp(c.F[1], -1, 1)), -1.35, 1.35); me.v = [0, 0, 0]; me.ex = c.exposure / (S.mode === "film" ? 1 : 2 ** S.free.ev); me.lit = lit(c); me.eye = 0; if (S.mode === "film") S.free = { ...FREE, mm: m === "fly" ? clamp(mmOf(c.fov0), 14, 200) : FREE.mm };
      if (m === "walk") { const f = E.walk ? E.near([c.pos[0], c.pos[1] - EYE, c.pos[2]]) : [c.pos[0], ground(c.pos[0], c.pos[2]), c.pos[2]]; me.foot = f; me.p = [f[0], Math.abs(c.pos[1] - f[1] - EYE) < 1.2 ? c.pos[1] : f[1] + EYE, f[2]]; } else if (m === "fly") { me.p = [...c.pos]; if (S.mode === "film") { S.free.stop = stopOf(c); S.free.focus = c.focus; } } else { const g = target(), d = sub(c.pos, g.at), l = len(d); me.dist = clamp(l, 2.2, 5.5); me.tilt = clamp(Math.asin(clamp(d[1] / (l || 1), -1, 1)), 0.05, 0.9); me.head = g.yaw; me.turn = Math.atan2(d[0], d[2]) - (m === "follow" ? g.yaw : 0); if (m === "follow" && S.mode !== "follow") { const r = turnTo(0, me.turn); me.turn = Math.abs(r) < 1 ? r : Math.sign(r) * 0.55; me.tilt = clamp(me.tilt, 0.12, 0.4); me.dist = clamp(me.dist, 3, 4.6); } }
    }
    if (m !== "fly" || S.mode !== "film") S.cut = true; S.mode = m; knobs(); if (hint) tell(HINT[m]);
  }
  let toldAt = 0; const tell = (s) => { if (s) $("#hint").textContent = s; $("#hint").classList.toggle("off", !s); toldAt = performance.now(); };

  // ── 手 ──
  const keys = new Set(), stick = { x: 0, y: 0, id: null, ox: 0, oy: 0 }, lift = { v: 0 }, fingers = new Map(); let wide = 0;
  const look = (dx, dy, k) => { if (S.mode === "film") { go("fly", false); tell("鏡頭現在在你手上。要回去就按「影片鏡頭」"); } const a = fit(fovOf(S.free.mm), 1) * DEG / innerHeight * k; if (S.mode === "walk" || S.mode === "fly") { me.yaw += dx * a; me.pitch = clamp(me.pitch + dy * a, -1.4, 1.4); } else { me.turn -= dx * 0.006 * k; me.tilt = clamp(me.tilt + dy * 0.005 * k, -0.35, 1.45); } }, closer = (k) => { if (S.mode === "orbit" || S.mode === "follow") me.dist = clamp(me.dist * k, 0.45, 14); else if (S.mode !== "film") S.free.mm = clamp(S.free.mm / k, 14, 200); };
  const push = (x, y) => { const r = 42, dx = x - stick.ox, dy = y - stick.oy, l = Math.hypot(dx, dy) || 1, k = Math.min(1, r / l); $("#stick i").style.transform = `translate(${dx * k}px,${dy * k}px)`; stick.x = dx * k / r; stick.y = dy * k / r; };
  cv.addEventListener("pointerdown", (e) => {
    wake(); try { cv.setPointerCapture(e.pointerId); } catch {} const b = $("#stick").getBoundingClientRect(); if (e.pointerType !== "mouse" && !$("#stick").hidden && stick.id === null && Math.hypot(e.clientX - b.left - b.width / 2, e.clientY - b.top - b.height / 2) < b.width * 0.95) { stick.id = e.pointerId; stick.ox = b.left + b.width / 2; stick.oy = b.top + b.height / 2; push(e.clientX, e.clientY); return; }
    fingers.set(e.pointerId, { x: e.clientX, y: e.clientY, far: 0, at: performance.now(), n: fingers.size }); wide = 0;
  });
  cv.addEventListener("pointermove", (e) => {
    if (e.pointerId === stick.id) return push(e.clientX, e.clientY); const f = fingers.get(e.pointerId); if (!f) return; const dx = e.clientX - f.x, dy = e.clientY - f.y; f.far += Math.hypot(dx, dy); f.x = e.clientX; f.y = e.clientY;
    if (fingers.size > 1) { const [a, b] = [...fingers.values()], d = Math.hypot(a.x - b.x, a.y - b.y); if (wide) closer(wide / d); wide = d; return; } if (f.far > 6) look(dx, dy, e.pointerType === "mouse" ? 1.05 : 1.5);
  });
  const up = (e) => { if (e.pointerId === stick.id) { stick.id = null; stick.ox = stick.oy = 0; push(0, 0); return; } const f = fingers.get(e.pointerId); fingers.delete(e.pointerId); wide = 0; if (f && e.type === "pointerup" && f.far <= 6 && f.n === 0 && performance.now() - f.at < 400) tap(e.clientX, e.clientY, e.pointerType !== "mouse"); }; cv.addEventListener("pointerup", up); cv.addEventListener("pointercancel", up);
  cv.addEventListener("wheel", (e) => { e.preventDefault(); wake(); closer(Math.exp(clamp(e.deltaY, -120, 120) * 0.0015)); }, { passive: false }); cv.addEventListener("contextmenu", (e) => e.preventDefault());
  const tap = async (x, y, finger) => { if (!$("#lens").hidden) { const r = cv.getBoundingClientRect(), z = await R.probe((x - r.left) / r.width, 1 - (y - r.top) / r.height); if (z === undefined) return; own().focus = clamp(z ?? 100, 0.2, 100); let g = $("#ring"); if (g) g.remove(); g = document.createElement("div"); g.id = "ring"; g.style.left = x + "px"; g.style.top = y + "px"; document.body.append(g); setTimeout(() => g.remove(), 1200); return; } if (!$("#list").hidden) { sheet(null); return; } if (finger) { S.shown = document.body.classList.contains("quiet") ? 1 : 0; } else if (S.mode === "film") toggle(); };
  addEventListener("keydown", (e) => {
    if (e.ctrlKey || e.metaKey || e.altKey) return; const on = e.target, typing = /^(INPUT|TEXTAREA)$/.test(on.tagName) && on.type !== "range", k = e.key.toLowerCase(); if (typing || (k.startsWith("arrow") && (on.type === "range" || on.id === "time"))) return; wake(); keys.add(k); if (e.repeat) { if (k === " ") e.preventDefault(); return; }
    if (k === " ") { if (on.tagName === "BUTTON") return; e.preventDefault(); toggle(); } else if (k >= "1" && k <= "5") { const m = Object.keys(MODES)[+k - 1]; if (people.length || +k < 4) go(m); } else if (k === ",") step(-1); else if (k === ".") step(1); else if (k === "r") $("#back").click(); else if (k === "c") $("#b-lens").click(); else if (k === "h") S.shown = S.shown ? 0 : 1; else if (k === "escape") { sheet(null); S.shown = 1; }
  });
  addEventListener("keyup", (e) => keys.delete(e.key.toLowerCase())); addEventListener("blur", () => { keys.clear(); lift.v = 0; }); addEventListener("resize", layout); addEventListener("pointermove", (e) => { if (e.pointerType === "mouse") wake(); }, { passive: true }); addEventListener("pointerdown", () => wake(), { passive: true, capture: true }); document.addEventListener("visibilitychange", () => wake());
  for (const b of document.querySelectorAll("[data-lift]")) { b.addEventListener("pointerdown", (e) => { b.setPointerCapture(e.pointerId); lift.v = +b.dataset.lift; }); for (const t of ["pointerup", "pointercancel"]) b.addEventListener(t, () => { lift.v = 0; }); }
  const held = (...k) => k.some((x) => keys.has(x)) ? 1 : 0;
  function move(dt) {
    if (S.mode !== "walk" && S.mode !== "fly") return; let f = held("w", "arrowup") - held("s", "arrowdown") - stick.y, s = held("d", "arrowright") - held("a", "arrowleft") + stick.x; const l = Math.hypot(f, s), fly = S.mode === "fly"; if (l > 1) { f /= l; s /= l; } const h = fly ? held("e") - held("q") + lift.v : 0, v = (fly ? 2.4 : 1.55) * (keys.has("shift") ? 2.6 : 1), F = aimed(me.yaw, fly ? me.pitch : 0), Rt = [Math.cos(me.yaw), 0, -Math.sin(me.yaw)], k = soft(dt, 9);
    for (let i = 0; i < 3; i++) { me.v[i] += ((F[i] * f + Rt[i] * s + (i === 1 ? h : 0)) * v - me.v[i]) * k; if (Math.abs(me.v[i]) < 1e-4) me.v[i] = 0; } const [x, y, z] = me.v;
    if (fly) { const g = G0(), m = 6; me.p = [clamp(me.p[0] + x * dt, g.lo[0] - m, g.lo[0] + (g.n[0] - 1) * g.step + m), me.p[1] + y * dt, clamp(me.p[2] + z * dt, g.lo[1] - m, g.lo[1] + (g.n[2] - 1) * g.step + m)]; const e = ground(me.p[0], me.p[2]); me.p[1] = clamp(me.p[1], e + 0.15, e + 24); return; }
    if (x || z) me.foot = E.walk ? E.move(me.foot, x * dt, z * dt) : [me.foot[0] + x * dt, ground(me.foot[0], me.foot[2]), me.foot[2] + z * dt]; const e = me.foot[1] + EYE - me.p[1]; me.p[1] = Math.abs(e) < 5e-4 ? me.foot[1] + EYE : me.p[1] + e * soft(dt, 11);
  }
  // 沒有指定對焦：看畫面中間的東西有多遠，慢慢對過去
  let asked = 0; const focusing = (dt, t) => { if (S.free.focus || !S.free.stop || (S.mode !== "walk" && S.mode !== "fly")) return; if (t - asked > 120) { asked = t; R.probe(0.5, 0.5).then((z) => { if (z !== undefined) me.to = clamp(z ?? 40, 0.3, 40); }); } if (me.to) { const k = Math.log(me.to / me.af); me.af = Math.abs(k) < 0.01 ? me.af : me.af * Math.exp(k * soft(dt, 5)); } };

  // ── 時間 ──
  const span = () => S.track ? [S.track[0].t, S.track[S.track.length - 1].t] : [0, T1];
  const toggle = () => { S.play = !S.play; knobs(); }, seek = (t) => { const [a, b] = span(); S.t = clamp(t, a, b); }, step = (n) => { S.play = false; const f = M.fps || 24; seek((Math.round(S.t * f) + n) / f); knobs(); };
  const bar = $("#time"); let drag = null; bar.setAttribute("aria-valuemax", T1.toFixed(1)); for (const s of M.shots || []) { const q = document.createElement("span"); q.textContent = s.name; q.title = s.name; q.style.flexGrow = Math.max(0.1, s.to - s.from); $("#cuts").append(q); }
  const at = (e) => { const r = bar.getBoundingClientRect(); S.track = null; seek(clamp((e.clientX - r.left) / r.width, 0, 1) * T1); S.touched = true; }; bar.addEventListener("pointerdown", (e) => { bar.setPointerCapture(e.pointerId); drag = S.play; S.play = false; at(e); }); bar.addEventListener("pointermove", (e) => { if (drag !== null) at(e); }); for (const t of ["pointerup", "pointercancel"]) bar.addEventListener(t, () => { if (drag !== null) { S.play = drag; drag = null; knobs(); } });
  bar.addEventListener("keydown", (e) => { const d = { ArrowRight: 1, ArrowLeft: -1, PageUp: 5, PageDown: -5 }[e.key]; if (d) { e.preventDefault(); seek(S.t + d); } else if (e.key === "Home") seek(0); else if (e.key === "End") seek(T1); });
  const pass = (dt) => { if (!S.play) return; const [a, b] = span(); S.t += dt * SPEEDS[S.speed] * (S.back ? -1 : 1); if (S.t >= b) S.t = a; else if (S.t < a) S.t = b - 1e-3; };

  // ── 按鈕和面板 ──
  for (const [m, n] of Object.entries(MODES)) { if ((m === "orbit" || m === "follow") && !people.length) continue; const b = document.createElement("button"); b.textContent = n; b.dataset.mode = m; b.addEventListener("click", () => go(m)); $("#modes").append(b); }
  people.forEach((p, i) => { const b = document.createElement("button"); b.textContent = p.name; b.dataset.who = i; b.addEventListener("click", () => { S.who = i; me.head = target().yaw; S.cut = true; knobs(); }); $("#who").append(b); });
  const own = () => S.mode === "film" ? S.own : S.free, sheet = (id) => { for (const [k, b] of [["lens", "#b-lens"], ["list", "#b-list"]]) { const on = k === id; show("#" + k, on); $(b).setAttribute("aria-expanded", on); } document.body.classList.toggle("sheeted", !!id); }; $("#b-lens").addEventListener("click", () => sheet($("#lens").hidden ? "lens" : null)); $("#b-list").addEventListener("click", () => sheet($("#list").hidden ? "list" : null));
  $("#go").addEventListener("click", toggle); $("#prev").addEventListener("click", () => step(-1)); $("#next").addEventListener("click", () => step(1)); $("#speed").addEventListener("click", () => { S.speed = (S.speed + 1) % SPEEDS.length; knobs(); }); $("#back").addEventListener("click", () => { S.back = !S.back; S.play = true; knobs(); });
  $("#i-mm").addEventListener("input", (e) => { own().mm = MM.of(+e.target.value); }); $("#i-stop").addEventListener("input", (e) => { const v = +e.target.value; own().stop = v ? STOP.of(v) : 0; }); $("#i-focus").addEventListener("input", (e) => { const v = +e.target.value; own().focus = v ? FOCUS.of(v) : null; }); $("#i-ev").addEventListener("input", (e) => { own().ev = +e.target.value; }); $("#reset").addEventListener("click", () => { if (S.mode === "film") S.own = {}; else S.free = { ...FREE }; });
  function knobs() {
    for (const b of $("#modes").children) b.setAttribute("aria-pressed", b.dataset.mode === S.mode); const w = S.mode === "orbit" || S.mode === "follow"; show("#who", w && people.length > 1); for (const b of $("#who").children) b.setAttribute("aria-pressed", +b.dataset.who === S.who); show("#stick", touch && (S.mode === "walk" || S.mode === "fly")); show("#lift", touch && S.mode === "fly");
    $("#go").innerHTML = S.play ? ICON.pause : ICON.play; $("#go").setAttribute("aria-label", S.play ? "暫停" : "播放"); $("#speed").textContent = SPEEDS[S.speed] + "×"; $("#back").setAttribute("aria-pressed", S.back); $("#reset").textContent = S.mode === "film" ? "回到影片的設定" : "回到預設";
  }
  const put = (id, v, text, mine) => { const i = $("#i-" + id), o = $("#o-" + id); if (document.activeElement !== i || !i.matches(":active")) i.value = v; if (o.textContent !== text) o.textContent = text; i.parentElement.classList.toggle("own", mine); };
  const dials = (c) => { const film = S.mode === "film", o = own(), mm = mmOf(c.fov0), st = stopOf({ fov: c.fov0, lens: c.lens }); put("mm", MM.to(clamp(mm, 14, 200)), `${Math.round(mm)} mm`, film && !!o.mm); put("stop", st ? clamp(STOP.to(st), 1, 100) : 0, st ? "f/" + (st < 10 ? st.toFixed(1) : Math.round(st)) : "全部清楚", film && o.stop !== undefined); put("focus", o.focus ? FOCUS.to(clamp(o.focus, 0.3, 60)) : 0, (o.focus ? "" : film ? "照影片 " : "自動 ") + (c.lens ? c.focus.toFixed(c.focus < 10 ? 2 : 0) + " 公尺" : ""), !!o.focus); put("ev", o.ev || 0, (o.ev > 0 ? "+" : "") + (o.ev || 0).toFixed(1), film && !!o.ev); };

  // ── 存好的鏡頭 ──
  const KEY = "i2m:" + (M.title || location.pathname), db = keep || { get: () => { try { return JSON.parse(localStorage.getItem(KEY)) || []; } catch { return []; } }, put: (v) => { try { localStorage.setItem(KEY, JSON.stringify(v)); } catch {} } }, r4 = (a) => a.map((x) => +x.toFixed(4)); S.cams = db.get(); if (store === undefined) { store = null; folder().then((d) => { if (d) { store = d; listing(); } }); }      // 不等它：網路慢的時候，這個請求要排在場景的包後面
  const picture = () => { const c = now, w = 208, h = 120, p = document.createElement("canvas"), k = Math.max(w / cv.width, h / cv.height); p.width = w; p.height = h; R.render(c, S.t, cv.width, cv.height, S.fine); p.getContext("2d").drawImage(cv, (w - cv.width * k) / 2, (h - cv.height * k) / 2, cv.width * k, cv.height * k); return p.toDataURL("image/jpeg", 0.8); };
  const keysOf = () => { const m = new Map(); for (const c of [...S.cams].sort((a, b) => a.t - b.t)) m.set(c.t.toFixed(3), c); return [...m.values()].map(({ t, at, look, fov, lens, focus, exposure }) => ({ t, at, look, fov, lens, focus, exposure })); };
  function listing() {
    const n = S.cams.length; $("#many").textContent = n ? " " + n : ""; show("#none", !n); show("#made", n > 0); $("#keep").textContent = store ? store.label : "複製鏡頭資料"; $("#run").disabled = keysOf().length < 2; $("#how").textContent = keysOf().length < 2 ? "把時間拖到別的地方再存一個，就能連成會動的鏡頭。" : "照時間先後連成一段會動的鏡頭。"; const u = $("#cams"); u.replaceChildren();
    S.cams.forEach((c, i) => { const l = document.createElement("li"), b = document.createElement("button"), g = document.createElement("img"), d = document.createElement("div"), t = document.createElement("input"), s = document.createElement("small"), x = document.createElement("button"); b.className = "go"; b.setAttribute("aria-label", "回到" + c.name); g.src = c.pic; g.alt = ""; b.append(g); b.addEventListener("click", () => recall(c)); t.value = c.name; t.maxLength = 30; t.setAttribute("aria-label", "鏡頭的名字"); t.addEventListener("change", () => { c.name = t.value; db.put(S.cams); }); s.textContent = `${stamp(c.t)}・${Math.round(mmOf(c.fov))} mm`; d.append(t, s); x.textContent = "刪掉"; x.addEventListener("click", () => { S.cams.splice(i, 1); db.put(S.cams); listing(); }); l.append(b, d, x); u.append(l); });
  }
  const stamp = (t) => `${Math.floor(t / 60)}:${(t % 60).toFixed(1).padStart(4, "0")}`;
  $("#save").addEventListener("click", () => { const c = now, f = c.lens ? c.focus : 3; S.cams.push({ name: `鏡頭 ${S.cams.length + 1}`, t: +S.t.toFixed(3), at: r4(c.pos), look: r4(add(c.pos, c.F, f)), fov: +c.fov0.toFixed(3), lens: +c.lens.toFixed(6), focus: +f.toFixed(4), exposure: +c.exposure.toFixed(4), pic: picture() }); db.put(S.cams); listing(); tell("存好了，在「存好的」裡面"); });
  const recall = (c) => { const d = lookAt(c.at, c.look, c.fov, c.exposure); S.mode = "fly"; S.track = null; S.touched = S.cut = true; S.play = false; S.t = c.t; me.p = [...c.at]; me.v = [0, 0, 0]; me.yaw = Math.atan2(-d.F[0], -d.F[2]); me.pitch = Math.asin(clamp(d.F[1], -1, 1)); S.free = { mm: mmOf(c.fov), stop: stopOf(c), focus: c.focus, ev: 0 }; me.ex = c.exposure; me.lit = lit({ pos: c.at, F: d.F }); me.eye = 0; knobs(); };
  $("#run").addEventListener("click", () => { S.track = keysOf(); S.mode = "film"; S.own = {}; S.touched = S.cut = S.play = true; S.back = false; S.t = S.track[0].t; sheet(null); knobs(); tell("這是你的鏡頭。要回去就按「影片鏡頭」"); });
  $("#keep").addEventListener("click", async () => { const K = keysOf(), name = $("#name").value.trim() || "我的鏡頭", shots = [{ name, from: K[0].t, to: Math.max(K[K.length - 1].t, K[0].t + 2), keys: K }]; try { if (store) $("#kept").textContent = await store.save(name, shots); else { const s = JSON.stringify({ shots }); $("#text").value = s; show("#text", true); $("#text").select(); let ok = false; try { await navigator.clipboard.writeText(s); ok = true; } catch {} $("#kept").textContent = ok ? "複製好了。貼成檔案（例如 cameras/我的鏡頭.json），就能用 render --shots 算成影片。" : "瀏覽器不准自動複製，請從下面選取。"; } } catch (e) { $("#kept").textContent = String(e.message || e); } });
  $("#shot").addEventListener("click", () => { R.render(now, S.t, cv.width, cv.height, S.fine); const name = `${M.title || "場景"} ${stamp(S.t).replace(":", "分")}秒.png`; cv.toBlob((b) => save(b, name), "image/png"); });

  // ── 每一格 ──
  let last = 0, woke = 0, shot = -2, drawn = null; const REST = +(opt.get("rest") ?? 10) * 6e4;      // 幾分鐘沒有人碰就自己暫停：播放時顯示卡幾乎滿載，忘在一旁的分頁會一直吃電（網址加 ?rest=0：不停）
  const wake = () => { woke = performance.now(); }, same = (a, b) => a && b && a.t === b.t && ["fov", "lens", "focus", "exposure"].every((k) => a[k] === b[k]) && ["pos", "F", "U"].every((k) => a[k].every((x, i) => x === b[k][i])); wake();
  function frame(t) {
    if (lost) return; requestAnimationFrame(frame); const dt = clamp((t - last) / 1000, 0, 0.1); last = t; pass(dt); move(dt); R.probeStep(); focusing(dt, t); const c = camera(dt); c.t = S.t; c.cut = S.cut || c.shot !== shot; shot = c.shot; S.cut = false; now = c;
    const quiet = same(c, drawn) && !S.dirty; drawn = c; S.dirty = false; if (!quiet) calm = 0; else calm += dt;
    if (calm > 0.3) { let n = 1; if (!S.fine) { S.fine = true; n = 4; if (R.tex.A.w * R.tex.A.h < Math.min(full, cv.width * cv.height) * 0.95) size(full); } if (R.fine < 256) while (n--) R.render(c, S.t, cv.width, cv.height, true); }
    else { if (S.fine) { S.fine = false; size(area); } R.render(c, S.t, cv.width, cv.height); pace(dt); }
    if (S.play && REST && t - woke > REST) { S.play = false; S.rest = true; knobs(); tell("很久沒有人碰，先暫停。按播放就繼續"); toldAt = 0; } else if (S.rest && t - woke < 1000) { S.rest = false; toldAt = t; }      // 這句話留到有人回來
    // 按鈕：看影片的時候沒有動，幾秒後自己收起來
    const idle = S.mode === "film" && S.play && t - woke > 3500 && $("#lens").hidden && $("#list").hidden && !touch, hide = !S.shown || idle; document.body.classList.toggle("quiet", hide); if (toldAt && t - toldAt > 4500) { tell(""); toldAt = 0; }
    if (!hide) { $("#pin").style.left = S.t / T1 * 100 + "%"; const s = stamp(S.t); if (S.said !== s) { S.said = s; $("#clock").innerHTML = "<b></b>"; $("#clock b").textContent = s; $("#clock").append(` / ${stamp(T1)}`); bar.setAttribute("aria-valuenow", S.t.toFixed(1)); bar.setAttribute("aria-valuetext", `${s}，共 ${stamp(T1)}`); (M.shots || []).forEach((q, i) => $("#cuts").children[i].classList.toggle("on", S.t >= q.from && S.t < q.to)); } if (!$("#lens").hidden) dials(c); }
  }
  // ── 開場：第一眼的畫面已經可以看；人物和細的石頭在背後繼續收 ──
  const net = (n, all) => { $("#net").textContent = n < all ? `細節還在路上 ${Math.round(n / all * 100)}%` : ""; }; if (E.got) net(...E.got); E.onmore = net; E.oncast = () => { S.dirty = true; if (!S.touched) { S.t = +opt.get("t") || 0; S.cut = true; } }; E.done.then(() => { S.dirty = true; $("#net").textContent = ""; }); E.onfail = (e) => { $("#net").textContent = "有些東西沒有載到：" + (e.message || e); };
  layout(); listing(); knobs(); if (MODES[opt.get("m")] && opt.get("m") !== "film") { if (!R.K && people.length && /orbit|follow/.test(opt.get("m"))) await new Promise((r) => { const f = E.oncast; E.oncast = () => { f(); r(); }; }); go(opt.get("m")); } document.body.classList.remove("busy"); $("#load").classList.add("off"); requestAnimationFrame((t) => { last = t; frame(t); }); return { E, S, me, go, seek, camera, along };
}
