// 給人用的頁面：看影片、暫停、走進去、擺鏡頭、存鏡頭。這裡只有按鈕、文字和手的動作：動作交給引擎，再照引擎說的改畫面上的字。
// 鏡頭在哪、時間多少、怎麼畫都在 WASM 裡（engine/web/player.cpp、render.cpp）
//   open({ files, from, at, store, again, keep, save, place })：引擎檔和場景從哪裡拿、鏡頭和圖片存到哪裡、怎麼重新載入都可以換掉，同一頁就能放進別的網站；at：從第幾秒開始（人物收齊的時候也回到這一秒）
//   place：{ get(), put(v) }，這一頁停在哪裡（時間、看法、鏡頭）記在哪裡。重新整理、畫面被系統收走之後回到同一個地方；get 回傳 null 就從頭開始
//   early：{ engine, list, file }，網頁一打開就先去拿的那兩個 fetch，和引擎檔的名字（walk.html）。不用 <link rel="preload">：WebKit 會再抓一次
import { boot, fromWeb } from "./engine.mjs"; import { peek } from "./peek.mjs";

const $ = (s) => document.querySelector(s), show = (s, on) => { $(s).hidden = !on; }, make = (tag, more = {}) => Object.assign(document.createElement(tag), more), touch = matchMedia("(pointer: coarse)").matches, calmly = matchMedia("(prefers-reduced-motion: reduce)").matches;
const MODES = ["影片鏡頭", "走路", "自由飛", "繞著看", "跟著走"], ASK = ["film", "walk", "fly", "orbit", "follow"];      // 次序和 engine/web/player.h 的 Mode 一樣；下面的 SAY 照那裡的 Say
const SAY = ["", ...(touch ? ["左邊的搖桿走路，右邊拖曳轉頭", "左邊的搖桿飛，右邊拖曳轉頭，箭頭上下", "拖曳繞著轉，兩指拉近拉遠", "會一直跟著，拖曳換角度，兩指拉近拉遠"] : ["拖曳轉頭，WASD 走路，按住 Shift 跑", "拖曳轉頭，WASD 飛，E 上升、Q 下降，按住 Shift 加速", "拖曳繞著轉，滾輪拉近拉遠", "會一直跟著，拖曳換角度，滾輪拉近拉遠"]), "鏡頭現在在你手上。要回去就按「影片鏡頭」", "存好了，在「存好的」裡面", "這是你的鏡頭。要回去就按「影片鏡頭」", "很久沒有人碰，先暫停。按播放就繼續"], SAVED = 6;
const KEYS = { w: 1, arrowup: 1, s: 2, arrowdown: 2, a: 4, arrowleft: 4, d: 8, arrowright: 8, e: 16, q: 32, shift: 64 };      // 按住的鍵（player.h 的 Held）
const ICON = { play: '<svg viewBox="0 0 20 20"><path d="M5 3v14l12-7z"/></svg>', pause: '<svg viewBox="0 0 20 20"><path d="M4 3h4v14H4zM12 3h4v14h-4z"/></svg>' };
const stamp = (t) => `${Math.floor(t / 60)}:${(t % 60).toFixed(1).padStart(4, "0")}`, mmOf = (fov) => 12 / Math.tan(fov * Math.PI / 360);

// 本機預覽（img2movie walk）會回答 cameras：鏡頭存進影片旁邊的資料夾，可以直接算成影片
export async function folder(url = "cameras") {
  try {
    const r = await fetch(url); if (!r.ok || !(r.headers.get("content-type") || "").includes("json")) return null; await r.json();
    return { label: "存到影片資料夾", save: async (name, shots) => { const a = await fetch(url, { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify({ name, shots }) }), o = await a.json(); if (!a.ok) throw new Error(o.error || `存不了（${a.status}）`); return `存好了：${o.saved}。算成影片：img2movie render 影片.json --shots cameras/${name}.json`; } };
  } catch { return null; }
}
// 記在這個分頁裡；從別的網頁點進來的是新的一次，不算
const inTab = () => { const K = "i2m:here:" + location.pathname, how = (performance.getEntriesByType("navigation")[0] || {}).type; return { get: () => { try { return how === "reload" || how === "back_forward" ? JSON.parse(sessionStorage.getItem(K)) : null; } catch { return null; } }, put: (v) => { try { sessionStorage.setItem(K, JSON.stringify(v)); } catch {} } }; };
const first = (a, b) => { let n = 0; return () => n++ ? b() : a(); };      // 第一次用已經在路上的那一個；斷網以後再來就重新拿
const download = (blob, name) => { const a = make("a", { href: URL.createObjectURL(blob), download: name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 5000); };

export async function open({ early = {}, files = { engine: first(() => early.engine, () => fetch(early.file)) }, from = { ...fromWeb("data/"), list: first(fromWeb("data/", early.list).list, fromWeb("data/").list) }, at: at0 = 0, store = undefined, again = () => location.reload(), keep = null, save = download, place = inTab() } = {}) {
  const cv = $("canvas"), opt = new URLSearchParams(location.search), was = place.get(), back = was && was.key ? was : null; let E = null, lost = false, began = false, rejoin = null, last = "", hurt = was && was.lost || [];
  const fail = (why, more) => { show("#fail", true); $("#why").textContent = why; $("#more").textContent = more; lost = true; }; $("#again").addEventListener("click", again);
  const nums = (at, n) => new Float64Array(E.X.memory.buffer, at, n), VIEW = 11, BODY = 21;      // 引擎裡的兩排數字：現在的鏡頭（player.h 的 Key）、自己走的時候的樣子（Me）
  const stay = () => { const P = E && E.P, v = { ...(began && !rejoin ? { t: P.t, play: P.play, back: P.back, speed: P.speed, mode: P.mode, who: P.who, key: [...nums(E.X.here(), VIEW)], me: [...nums(E.X.me(), BODY)] } : was), lost: hurt }, s = JSON.stringify(v); if (s !== last) { last = s; place.put(v); } };
  // 系統把顯示卡的畫面收走（手機切到別的程式、顯示卡重開）：記好現在的地方，自己重新載入。三分鐘裡第三次就停下來，讓人決定
  cv.addEventListener("webglcontextlost", (e) => {
    e.preventDefault(); const t = Date.now(), tired = (hurt = [...hurt.filter((x) => t - x < 180000), t]).length > 2; stay(); fail("畫面被系統收走了", tired ? "顯示卡太忙或記憶體不夠。把其他分頁和程式關掉一些，再按下面的按鈕，會回到同一個地方。" : "正在重新載入，會回到同一個地方。"); if (tired) return;
    const go = () => { if (document.visibilityState === "visible") again(); }; setTimeout(go, 700); document.addEventListener("visibilitychange", go);
  });
  // 網路斷了就等，接上自己繼續（引擎自己只試四次，三秒就放棄）。別的錯照樣往外丟
  const cutOff = (e) => /failed to fetch|load failed|network ?error|connection was lost|internet connection/i.test(String(e && e.message || e)); let line = null; const online = () => line ||= new Promise((r) => addEventListener("online", () => { line = null; r(); }, { once: true }));
  const wait = (get) => async (...a) => { for (let k = 0; ; k++) try { return await get(...a); } catch (e) { if (!cutOff(e) && navigator.onLine) throw e; if (k) $(E ? "#net" : "#say").textContent = "網路斷了，接上就會自己繼續"; await Promise.race([online(), new Promise((r) => setTimeout(r, Math.min(6000, 400 << k)))]); } };
  // 打不開的原因講成人話，也說可以怎麼辦
  const plain = (e) => {
    const s = String(e && e.message || e); if (cutOff(e)) return ["網路斷了", "接上就會自己重新載入。"];
    if (/WebGL ?2/.test(s)) return ["這個瀏覽器畫不出立體畫面", "這一頁要用顯示卡畫圖（WebGL 2）。先把瀏覽器更新到最新版；已經是最新版的話，到瀏覽器的設定裡打開「使用硬體加速」（也叫「圖形加速」）再試。還是不行，就換一個瀏覽器或換一台裝置。"];
    if (/浮點貼圖/.test(s)) return ["這台裝置的顯示晶片太舊", "請換一台比較新的手機或電腦。"];
    if (/WebAssembly|DecompressionStream|CompileError|LinkError/.test(s + (e && e.name))) return ["這個瀏覽器太舊了", "請更新到最新版再打開。iPhone 和 iPad 是更新系統（iOS 16.4 以後）；也可以換一個瀏覽器或換一台裝置。"];
    return ["打不開這個場景", /[\u4e00-\u9fff]/.test(s) ? s : "重新載入再試一次。一直這樣的話，請把這一行告訴網站的主人：" + s];
  };
  try {
    show("#slow", !isSecureContext && /AppleWebKit/.test(navigator.userAgent) && !/Chrom|Android/.test(navigator.userAgent)); const list = async () => { const m = await wait(from.list)(); document.title = m.title || "走進場景"; for (const s of ["#title", "#big"]) $(s).textContent = document.title; return m; };
    E = await boot(cv, { files: { engine: wait(files.engine) }, from: { list, piece: wait(from.piece) }, quality: opt.get("q") || (touch ? "low" : "high"), touch, still: calmly || opt.get("play") === "0", on: (what, k) => { $("#say").textContent = `${what}　${Math.round((k || 0) * 100)}%`; $(".bar i").style.transform = `scaleX(${Math.max(0.03, k || 0)})`; } });
  } catch (e) { console.error(e); if (!lost) fail(...plain(e)); if (cutOff(e)) { await new Promise((r) => setTimeout(r, 1500)); await wait(files.engine)(); again(); } throw e; }
  const { X, P, M } = E, people = []; for (let i = 0, a; (a = X.actor(i)) >= 0; i++) people.push(M.actors[a].name);

  // ── 引擎說哪些東西變了，就改哪些（player.h 的 Paint）──
  const bar = $("#time"), pin = $("#pin"), knob = $("#stick i"), shots = M.shots || [], clock = make("b"); let ours = 0, asked = false, picked = -1; const tell = (s, ms = 4000) => { clearTimeout(ours); ours = s ? setTimeout(() => { ours = 0; $("#hint").classList.add("off"); }, ms) : 0; if (s) $("#hint").textContent = s; $("#hint").classList.toggle("off", !s); };      // 引擎的 SAY 以外、頁面自己要說的一句話
  const dial = (id, at, text, mine) => { const i = $("#i-" + id); if (document.activeElement !== i || !i.matches(":active")) i.value = at; $("#o-" + id).textContent = text; i.parentElement.classList.toggle("own", mine); };
  const paint = (b) => {
    if (b & 8) pin.style.left = P.pin * 100 + "%"; if (b & 64) knob.style.transform = `translate(${P.stickX}px,${P.stickY}px)`;
    if (b & 4) { document.body.classList.toggle("quiet", !!P.quiet); if (touch || asked) tell(P.quiet ? (asked ? "按鈕收起來了，再按一次 H 就回來" : "按鈕收起來了，再點一下畫面就回來") : ""); asked = false; }
    if (b & 1) {
      const m = P.mode; for (const e of $("#modes").children) e.setAttribute("aria-pressed", +e.dataset.mode === m); show("#who", m > 2 && people.length > 1); for (const e of $("#who").children) e.setAttribute("aria-pressed", +e.dataset.who === P.who); if (m > 2 && picked !== P.who) { picked = P.who; const w = $("#who"), e = w.children[picked]; if (e) w.scrollLeft = Math.min(Math.max(w.scrollLeft, e.offsetLeft + e.offsetWidth + 6 - w.clientWidth), e.offsetLeft - 6); } show("#stick", touch && (m === 1 || m === 2)); show("#lift", touch && m === 2);
      $("#go").innerHTML = P.play ? ICON.pause : ICON.play; $("#go").setAttribute("aria-label", P.play ? "暫停" : "播放"); $("#speed").textContent = P.speed + "×"; $("#back").setAttribute("aria-pressed", !!P.back); $("#reset").textContent = m ? "回到預設" : "回到影片的設定";
    }
    if (b & 2) { const s = SAY[P.say]; if (s) { tell(""); $("#hint").textContent = s; } if (s || !ours) $("#hint").classList.toggle("off", !s); }
    if (b & 16) { const s = clock.textContent = stamp(P.clock / 10); bar.setAttribute("aria-valuenow", P.t.toFixed(1)); bar.setAttribute("aria-valuetext", `${s}，共 ${stamp(M.seconds)}`); for (let i = 0; i < shots.length; i++) $("#cuts").children[i].classList.toggle("on", i === P.shot); }
    if (b & 256) { [["#lens", "#b-lens"], ["#list", "#b-list"]].forEach(([k, e], i) => { show(k, P.sheet === i + 1); $(e).setAttribute("aria-expanded", P.sheet === i + 1); }); document.body.classList.toggle("sheeted", P.sheet > 0); }
    if (b & 32) { const st = P.stop, f = P.focus, o = P.own; dial("mm", P.atMm, `${Math.round(P.mm)} mm`, o & 1); dial("stop", P.atStop, st ? "f/" + (st < 10 ? st.toFixed(1) : Math.round(st)) : "全部清楚", o & 2); dial("focus", P.atFocus, (o & 4 ? "" : P.mode ? "自動 " : "照影片 ") + (f ? f.toFixed(f < 10 ? 2 : 0) + " 公尺" : ""), o & 4); dial("ev", P.ev, (P.ev > 0 ? "+" : "") + P.ev.toFixed(1), o & 8); }
    if (b & 128) { const g = $("#ring"); if (g) g.remove(); const n = make("div", { id: "ring" }); n.style.left = P.ringX + "px"; n.style.top = P.ringY + "px"; document.body.append(n); setTimeout(() => n.remove(), 1200); }
  };

  // ── 手 ──
  const layout = () => { X.layout(innerWidth, innerHeight, devicePixelRatio || 1, bar.clientWidth); cv.width = P.w; cv.height = P.h; };
  cv.addEventListener("pointerdown", (e) => { try { cv.setPointerCapture(e.pointerId); } catch {} const s = $("#stick"), r = s.hidden ? null : s.getBoundingClientRect(); X.down(e.pointerId, e.clientX, e.clientY, e.pointerType === "mouse" ? 1 : 0, r ? r.left + r.width / 2 : 0, r ? r.top + r.height / 2 : 0, r ? r.width : 0); });
  cv.addEventListener("pointermove", (e) => X.drag(e.pointerId, e.clientX, e.clientY)); for (const t of ["pointerup", "pointercancel"]) cv.addEventListener(t, (e) => { const r = cv.getBoundingClientRect(); X.up(e.pointerId, t === "pointerup" ? 1 : 0, (e.clientX - r.left) / r.width, 1 - (e.clientY - r.top) / r.height); });
  cv.addEventListener("wheel", (e) => { e.preventDefault(); X.wheel(e.deltaY); }, { passive: false }); cv.addEventListener("contextmenu", (e) => e.preventDefault());
  const keyOf = (e) => { const k = (e.key || "").toLowerCase(), c = e.code || ""; return /^([ -~]|arrow.*|shift|escape|enter)$/.test(k) ? k : /^(Key|Digit|Numpad)\w$/.test(c) ? c.slice(-1).toLowerCase() : { Space: " ", Comma: ",", Period: "." }[c] || k; };      // 開著注音之類的輸入法，key 是「ㄊ」或 Process：改看按的是鍵盤上哪一顆
  addEventListener("click", (e) => { const b = e.detail && e.target.closest && e.target.closest("button, #time"); if (b && !touch && document.activeElement === b) cv.focus({ preventScroll: true }); });      // 滑鼠按過按鈕、拖過時間軸，鍵盤就還給畫面：不然空白鍵會再按一次那個按鈕，方向鍵會去調時間。用 Tab 走過去按的（detail 是 0）不動
  addEventListener("keydown", (e) => {
    if (e.ctrlKey || e.metaKey || e.altKey) return; const on = e.target, typing = /^(INPUT|TEXTAREA)$/.test(on.tagName) && !/^(range|checkbox)$/.test(on.type), k = keyOf(e); if (typing && k === "enter" && on.tagName === "INPUT" && !e.isComposing && e.keyCode !== 229) cv.focus({ preventScroll: true }); if (typing || (k.startsWith("arrow") && (on.type === "range" || on.id === "time"))) return; X.wake(); if (KEYS[k]) X.key(KEYS[k], 1); if (e.repeat) { if (k === " ") e.preventDefault(); return; }
    if (k === " ") { if (on.tagName === "BUTTON" || on.type === "checkbox") return; e.preventDefault(); X.toggle(); } else if (k >= "1" && k <= "5") { rejoin = null; X.go(+k - 1); } else if (k === ",") X.step(-1); else if (k === ".") X.step(1); else if (k === "r") X.turnBack(); else if (k === "c") X.sheet(1); else if (k === "h") { asked = true; X.show(P.quiet ? 1 : 0); } else if (k === "escape") { X.sheet(0); X.show(1); }
  });
  addEventListener("keyup", (e) => { const k = KEYS[keyOf(e)]; if (k) X.key(k, 0); }); addEventListener("blur", () => X.letGo()); addEventListener("resize", layout); addEventListener("pointermove", (e) => { if (e.pointerType === "mouse") X.wake(); }, { passive: true }); addEventListener("pointerdown", () => X.wake(), { passive: true, capture: true }); document.addEventListener("visibilitychange", () => X.wake());
  for (const b of document.querySelectorAll("[data-lift]")) { b.addEventListener("pointerdown", (e) => { b.setPointerCapture(e.pointerId); X.lift(+b.dataset.lift); }); for (const t of ["pointerup", "pointercancel"]) b.addEventListener(t, () => X.lift(0)); }

  // ── 時間軸、按鈕、旋鈕 ──
  bar.setAttribute("aria-valuemax", M.seconds.toFixed(1)); $("#clock").append(clock, ` / ${stamp(M.seconds)}`); for (const s of shots) { const n = shots.length > 1 || !/^\d+$/.test(s.name) ? s.name : "", q = make("span", { textContent: n, title: n });      // 只有一個、又沒有取名字的鏡頭：寫「1」沒有意思
    q.style.flexGrow = Math.max(0.1, s.to - s.from); $("#cuts").append(q); }
  const at = (e) => { const r = bar.getBoundingClientRect(); return (e.clientX - r.left) / r.width; }; bar.addEventListener("pointerdown", (e) => { bar.setPointerCapture(e.pointerId); X.scrub(0, at(e)); }); bar.addEventListener("pointermove", (e) => X.scrub(1, at(e))); for (const t of ["pointerup", "pointercancel"]) bar.addEventListener(t, () => X.scrub(2, 0));
  bar.addEventListener("keydown", (e) => { const d = { ArrowRight: 1, ArrowLeft: -1, PageUp: 5, PageDown: -5 }[e.key]; if (d) { e.preventDefault(); X.seek(P.t + d); } else if (e.key === "Home") X.seek(0); else if (e.key === "End") X.seek(M.seconds); });
  MODES.forEach((n, i) => { if (i > 2 && !people.length) return; const b = make("button", { textContent: n }); b.dataset.mode = i; if (!touch) b.title = `${n}（按 ${i + 1}）`; b.addEventListener("click", () => { rejoin = null; X.go(i); }); $("#modes").append(b); }); people.forEach((n, i) => { const b = make("button", { textContent: n }); b.dataset.who = i; b.title = n; b.addEventListener("click", () => X.pick(i)); $("#who").append(b); });
  $("#who").addEventListener("wheel", (e) => { if (!e.deltaX) $("#who").scrollLeft += e.deltaY * (e.deltaMode ? 16 : 1); }, { passive: true });      // 視窗窄、名字捲在外面的時候，滑鼠的滾輪也捲得到
  for (const [s, f] of [["#go", () => X.toggle()], ["#prev", () => X.step(-1)], ["#next", () => X.step(1)], ["#speed", () => X.nextSpeed()], ["#back", () => X.turnBack()], ["#reset", () => X.reset()], ["#b-lens", () => X.sheet(1)], ["#b-list", () => X.sheet(2)]]) $(s).addEventListener("click", f); if (!touch) for (const [s, t] of [["#go", "播放或暫停（空白鍵）"], ["#prev", "退一格（逗號）"], ["#next", "進一格（句號）"], ["#back", "倒轉（R）"], ["#b-lens", "鏡頭設定（C）"]]) $(s).title = t;
  ["mm", "stop", "focus", "ev"].forEach((k, i) => $("#i-" + k).addEventListener("input", (e) => X.dial(i, +e.target.value)));

  // ── 存好的鏡頭 ──
  const KEY = "i2m:" + (M.title || location.pathname), db = keep || { get: () => { try { return JSON.parse(localStorage.getItem(KEY)) || []; } catch { return []; } }, put: (v) => { try { localStorage.setItem(KEY, JSON.stringify(v)); } catch {} } }, cams = db.get(); if (store === undefined) { store = null; folder().then((d) => { if (d) { store = d; listing(); } }); }      // 不等它：網路慢的時候，這個請求要排在場景的包後面
  const picture = () => { const w = 208, h = 120, p = make("canvas", { width: w, height: h }), k = Math.max(w / cv.width, h / cv.height); X.again(); p.getContext("2d").drawImage(cv, (w - cv.width * k) / 2, (h - cv.height * k) / 2, cv.width * k, cv.height * k); return p.toDataURL("image/jpeg", 0.8); };
  const track = () => { const m = new Map(); for (const c of [...cams].sort((a, b) => a.t - b.t)) m.set(c.t.toFixed(3), c); return [...m.values()].map(({ t, at, look, fov, lens, focus, exposure }) => ({ t, at, look, fov, lens, focus, exposure })); }, give = (K) => { const v = new Float64Array(X.memory.buffer, X.keysOf(K.length), K.length * 11); K.forEach((c, i) => v.set([c.t, ...c.at, ...c.look, c.fov, c.lens, c.focus, c.exposure], i * 11)); };
  const listing = () => {
    const n = cams.length, few = track().length < 2; $("#many").textContent = n ? " " + n : ""; show("#none", !n); show("#made", n > 0); $("#keep").textContent = store ? store.label : "複製鏡頭資料"; $("#run").disabled = few; $("#how").textContent = few ? "把時間拖到別的地方再存一個，就能連成會動的鏡頭。" : "照時間先後連成一段會動的鏡頭。";
    $("#cams").replaceChildren(...cams.map((c, i) => { const l = make("li"), b = make("button", { className: "go" }), d = make("div"), t = make("input", { value: c.name, maxLength: 30 }), x = make("button", { textContent: "刪掉" }); b.setAttribute("aria-label", "回到" + c.name); b.append(make("img", { src: c.pic, alt: "" })); b.addEventListener("click", () => { give([c]); X.recall(); }); t.setAttribute("aria-label", "鏡頭的名字"); t.addEventListener("change", () => { c.name = t.value; db.put(cams); }); d.append(t, make("small", { textContent: `${stamp(c.t)}・${Math.round(mmOf(c.fov))} mm` })); x.addEventListener("click", () => { cams.splice(i, 1); db.put(cams); listing(); }); l.append(b, d, x); return l; }));
  };
  $("#save").addEventListener("click", () => { const v = [...new Float64Array(X.memory.buffer, X.here(), 11)], n = (i, d) => +v[i].toFixed(d); cams.push({ name: `鏡頭 ${cams.length + 1}`, t: n(0, 3), at: [1, 2, 3].map((i) => n(i, 4)), look: [4, 5, 6].map((i) => n(i, 4)), fov: n(7, 3), lens: n(8, 6), focus: n(9, 4), exposure: n(10, 4), pic: picture() }); db.put(cams); listing(); X.tell(SAVED); });
  $("#run").addEventListener("click", () => { give(track()); X.run(); });
  $("#keep").addEventListener("click", async () => { const K = track(), name = $("#name").value.trim() || "我的鏡頭", list = [{ name, from: K[0].t, to: Math.max(K[K.length - 1].t, K[0].t + 2), keys: K }]; try { if (store) $("#kept").textContent = await store.save(name, list); else { const s = JSON.stringify({ shots: list }); $("#text").value = s; show("#text", true); $("#text").select(); let ok = false; try { await navigator.clipboard.writeText(s); ok = true; } catch {} $("#kept").textContent = ok ? "複製好了。貼成檔案（例如 cameras/我的鏡頭.json），就能用 render --shots 算成影片。" : "瀏覽器不准自動複製，請從下面選取。"; } } catch (e) { $("#kept").textContent = String(e.message || e); } });
  $("#shot").addEventListener("click", () => { X.again(); const name = `${M.title || "場景"} ${stamp(P.t).replace(":", "分")}秒.png`; cv.toBlob((b) => save(b, name), "image/png"); });

  // ── 開場：第一眼的畫面已經可以看；人物和細的石頭在背後繼續收 ──
  const net = (n, all) => { if (!E.broken) $("#net").textContent = n < all ? `細節還在路上 ${Math.round(n / all * 100)}%` : ""; }, sorry = (e) => { $("#net").textContent = `有些東西沒有載到，重新整理再試一次（${e.message || e}）`; }; net(E.got, E.all); E.more = net; E.fail = sorry; if (E.broken) sorry(E.broken); E.done.then(() => { $("#net").textContent = ""; });
  // 走路時一直往前推、卻走不動：碰到牆、碰到關著的門，或走到場景的邊（那裡什麼都看不到，會以為壞了）。說一句可以怎麼過去；最多說兩次，不要一直唸
  let shove = 0, foot = [0, 0], past = 0, told = 0; const blocked = (t) => {
    const m = E.me, dt = t - past, went = Math.hypot(m.footX - foot[0], m.footZ - foot[1]), want = Math.hypot(m.vx, m.vz) * dt / 1000; past = t; foot = [m.footX, m.footZ]; shove = P.mode === 1 && dt < 250 && want > dt / 1000 && went < want / 4 ? shove + dt : 0;
    if (shove > 900 && told < 2) { told++; shove = -8000; const fly = touch ? "換成「自由飛」飛過去" : "按 3 用飛的"; tell(X.held() ? (P.play ? `被門或車擋住了，等它開了、走了再過去，或${fly}` : `被門或車擋住了。影片停著它不會動：按播放，或${fly}`) : touch ? "這裡走不過去。換成「自由飛」就可以飛過去" : "這裡走不過去。按 3 可以改成用飛的"); }
  };
  let soon = 0; const more = () => { soon = lost || document.hidden || !X.more() ? 0 : setTimeout(more, 2); };      // 停下來慢慢變細的時候：兩格中間也去問上一張畫完了沒有
  const frame = (t) => { if (lost) return; requestAnimationFrame(frame); if (rejoin) rejoin(); const b = X.frame(t); began = true; if (b) paint(b); if (P.fine && !soon) soon = setTimeout(more, 2); if (told < 2) blocked(t); };
  layout(); listing(); X.start(Math.min(back ? back.t : +opt.get("t") || at0, Math.max(0, M.seconds - 0.05)), +(opt.get("rest") ?? 10) * 60, back ? 0 : Math.max(0, ASK.indexOf(opt.get("m"))));      // ?rest=幾分鐘：沒有人碰就自己暫停；0：不停
  if (back) {                                                                  // 回到剛才的地方。繞著人看要等人物到了才行：先把鏡頭擺在一樣的位置，到了再接上去
    const go = () => { X.go(back.mode); X.pick(back.who); nums(X.me(), BODY).set(back.me); X.play(back.play); }; if (back.back) X.turnBack(); for (let i = [1, 0.5, 0.25, 0.1].indexOf(back.speed); i > 0; i--) X.nextSpeed(); X.play(back.play);
    if (back.mode) { nums(X.keysOf(1), VIEW).set(back.key); X.recall(); X.seek(back.t); if (!back.key[8]) X.dial(2, 0); if (back.mode < 3 || !people.length) go(); else rejoin = () => { if (X.folk()) { rejoin = null; go(); } }; }
  }
  setInterval(() => { if (!lost && !document.hidden) stay(); }, 3000); for (const [o, k] of [[window, "pagehide"], [document, "visibilitychange"]]) o.addEventListener(k, () => { if (!lost && (o === window || document.hidden)) stay(); });
  document.body.classList.remove("busy"); $("#load").classList.add("off"); requestAnimationFrame(frame);
  peek(E); return { E, S: E.S, me: E.me, go: E.go, seek: E.seek, camera: E.now };
}
