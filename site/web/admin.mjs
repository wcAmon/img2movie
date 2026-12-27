// 管理頁：登入、上傳（只傳缺的、斷了接著傳）、改名稱和說明、排順序、換封面、下架、刪除
import { openParcel, hashOf } from "./parcel.mjs";
const $ = (s) => document.querySelector(s), rest = (ms) => new Promise((r) => setTimeout(r, ms)), el = (tag, props = {}, ...kids) => { const e = document.createElement(tag); for (const [k, v] of Object.entries(props)) if (k.startsWith("on")) e.addEventListener(k.slice(2), v); else if (k in e && k !== "list") e[k] = v; else e.setAttribute(k, v); e.append(...kids.filter((x) => x !== null)); return e; };
const size = (n) => n < 999500 ? `${Math.round(n / 1e3)} KB` : n < 1e9 ? `${(n / 1e6).toFixed(1)} MB` : `${(n / 1e9).toFixed(1)} GB`, long = (s) => `${Math.floor((s + 0.5) / 60)}:${String(Math.floor(s + 0.5) % 60).padStart(2, "0")}`, day = (t) => new Date(t * 1000).toLocaleString("zh-TW", { month: "numeric", day: "numeric", hour: "2-digit", minute: "2-digit", hour12: false });
class Refused extends Error { constructor(why, status, wait) { super(why); this.status = status; this.wait = wait; } }      // 伺服器說不行；網路斷掉是別種錯誤
// 組網址一律用 at`edit/${代號}`：放進去的字不管是什麼，都只會是網址裡的一格，不會變成別的路徑
const at = (parts, ...v) => parts.reduce((a, p, i) => a + encodeURIComponent(v[i - 1]) + p), call = async (path, body, type = "application/json") => {
  const r = await fetch("/api/" + path, body === undefined ? {} : { method: "POST", headers: { "x-i2m": "1", "content-type": type }, body: type === "application/json" ? JSON.stringify(body) : body }), o = await r.json().catch(() => null) || {};
  if (!r.ok && !o.error && r.status >= 502 && r.status <= 504) throw new Error("連不到伺服器");      // 沒有說明的這幾種是前面的代理說的：後面的網站沒有回應。伺服器自己說的都有一句原因，照著顯示
  if (!r.ok) throw new Refused(o.error || `伺服器說不行（${r.status}）`, r.status, +r.headers.get("retry-after")); return o;
};
const toast = (s, bad = false) => { const t = $("#toast"); t.textContent = s; t.className = "on" + (bad ? " bad" : ""); clearTimeout(toast.t); toast.t = setTimeout(() => { t.className = ""; }, bad ? 7000 : 3000); };

// ── 登入 ──
const form = $("#login"); if (form && location.search === "?again") $("#bad").textContent = "登入過期了，請重新登入。傳到一半的檔案，登入以後再選一次就會接著傳"; if (form) form.addEventListener("submit", async (e) => {
  e.preventDefault(); const b = form.querySelector("button"), p = $("#pass"); b.disabled = true; $("#bad").textContent = "";
  try { await call("login", p.value, "text/plain"); location.replace("/admin"); } catch (x) { $("#bad").textContent = x.message; p.select(); p.focus(); } b.disabled = false;
});
if ($("#admin")) start();

function start() {
  let now = null; const ups = new Map();
  let bye = false; const out = () => { bye = true; location.replace("/admin?again"); };      // 登入過期：回登入頁，那裡會說原因（傳到一半的也不必問要不要離開，留著也傳不上去）
  const run = async (what, done) => { try { await what(); if (done) toast(done); } catch (e) { if (e.status === 401) return out(); toast(e.message, true); } await load(); };
  const load = async () => { try { now = await call("state"); draw(); } catch (e) { if (e.status === 401) return out(); toast(e.message, true); } };
  $("#out").addEventListener("click", async () => { try { await call("logout", {}); } catch (e) { if (e.status !== 401) return toast(e.status ? e.message : `登出沒有成功（${e.message}），你還是登入的狀態`, true); } location.replace("/admin"); });      // 沒有真的登出就要說，不能裝作好了

  // ── 場景 ──
  function draw() {
    const on = document.activeElement, back = on && on.dataset.k && on.closest("li") ? [on.closest("li").dataset.id, on.dataset.k] : null, L = $("#list"), S = now.scenes; $("#none").hidden = S.length > 0; if (!(on && on.matches("#list input, #list textarea"))) L.replaceChildren(...S.map(row));      // 正在打字的時候不要重畫
    if (back) { const li = [...L.children].find((x) => x.dataset.id === back[0]), b = li && (li.querySelector(`[data-k="${back[1]}"]:not(:disabled)`) || li.querySelector("[data-k]:not(:disabled)")); if (b) b.focus(); }
    const P = now.space, most = P.limit || P.scenes + P.free; $("#meter i").style.transform = `scaleX(${Math.max(0.004, Math.min(1, P.scenes / most))})`; $("#space").textContent = `場景一共 ${size(P.scenes)}，` + (P.limit ? `上限 ${size(P.limit)}。` : `磁碟還有 ${size(P.free)}。`) + `資料庫檔 ${size(P.file)}。`; $("#meter").setAttribute("aria-label", $("#space").textContent);
    const title = (id) => (S.find((s) => s.id === id) || { title: id }).title; $("#s-cams").hidden = !now.cams.length; $("#cams").replaceChildren(...now.cams.map((c) => el("li", {}, el("span", {}, c.name, " ", el("small", {}, title(c.scene) + "・", el("span", { className: "one" }, day(c.at)))), el("a", { href: at`/api/cams/${c.scene}?name=${c.name}`, download: "" }, "下載"), sure("刪掉", () => run(() => call(at`dropcam/${c.scene}`, { name: c.name }), "刪掉了")))));
    const f = $("#site"); if (!f.contains(on)) { f.elements.name.value = now.name; f.elements.about.value = now.about; } left();
  }
  // 刪除要再按一次：第一次變成紅色的「再按一次」，四秒沒按就算了
  const sure = (text, go, k) => { const b = el("button", { type: "button" }, text); if (k) b.dataset.k = k; let t = 0; b.addEventListener("click", () => { if (t) { clearTimeout(t); t = 0; b.disabled = true; return go(); } b.textContent = `再按一次就${text}`; b.classList.add("sure"); t = setTimeout(() => { t = 0; b.textContent = text; b.classList.remove("sure"); }, 4000); }); return b; };
  function row(s, i) {
    const n = now.scenes.length, move = (d) => { const ids = now.scenes.map((x) => x.id); ids.splice(i, 1); ids.splice(i + d, 0, s.id); run(() => call("order", { ids })); }, title = el("input", { value: s.title, maxLength: 80, "aria-label": "名稱" }), about = el("textarea", { value: s.about, maxLength: 600, rows: 2, placeholder: "寫一兩句說明，會出現在首頁和分享的預覽裡", "aria-label": "說明" });
    title.addEventListener("change", () => title.value.trim() ? run(() => call(at`edit/${s.id}`, { title: title.value.trim() }), "名稱改好了") : (title.value = s.title)); title.addEventListener("keydown", (e) => { if (e.key === "Enter" && !e.isComposing) title.blur(); }); about.addEventListener("change", () => run(() => call(at`edit/${s.id}`, { about: about.value.trim() }), "說明改好了"));
    const pick = el("input", { type: "file", accept: "image/*", hidden: true, onchange: () => pick.files[0] && run(() => cover(s.id, pick.files[0]), "封面換好了") });
    return el("li", { "data-id": s.id, className: s.hidden ? "off" : "" }, el("a", { className: "shot", href: at`/s/${s.id}`, "aria-label": "打開" + s.title }, s.cover ? el("img", { src: at`/cover/${s.cover}`, alt: "" }) : el("span", {}, "沒有封面")),
      title, about, el("p", { className: "facts" }, el("span", { className: "state" }, s.hidden ? "已下架・" : ""), ...[s.id, long(s.seconds), size(s.bytes), day(s.at)].flatMap((x, k) => [k ? "・" : "", el("span", { className: "one" }, x)])), el("div", { className: "acts" }, el("button", { type: "button", "data-k": "up", disabled: !i, "aria-label": "往前移", onclick: () => move(-1) }, "↑"), el("button", { type: "button", "data-k": "down", disabled: i === n - 1, "aria-label": "往後移", onclick: () => move(1) }, "↓"), el("button", { type: "button", "data-k": "cover", onclick: () => pick.click() }, "換封面"), pick,
        el("button", { type: "button", "data-k": "hide", onclick: () => run(() => call(at`edit/${s.id}`, { hidden: !s.hidden }), s.hidden ? "放回首頁了" : "下架了，只有你看得到") }, s.hidden ? "放回首頁" : "下架"), sure("刪除", () => run(() => call(at`delete/${s.id}`, {}), "刪掉了"), "del")));
  }
  // 封面在瀏覽器裡先裁成 16:9、縮成 1200×675：手機拍的照片不必整張傳
  async function cover(id, file) { let im; try { im = await createImageBitmap(file); } catch { throw new Error("這個檔案不是看得懂的圖片"); } const k = Math.min(im.width / 16, im.height / 9), w = k * 16, h = k * 9, c = el("canvas", { width: 1200, height: 675 }); c.getContext("2d").drawImage(im, (im.width - w) / 2, (im.height - h) / 2, w, h, 0, 0, 1200, 675); await call(at`cover/${id}`, await new Promise((r) => c.toBlob(r, "image/jpeg", 0.86)), "image/jpeg"); }

  // ── 上傳 ──
  const drop = $("#drop"), pick = $("#pick"); pick.addEventListener("change", () => { for (const f of pick.files) upload(f); pick.value = ""; });
  for (const t of ["dragenter", "dragover"]) document.addEventListener(t, (e) => { e.preventDefault(); drop.classList.add("over"); }); for (const t of ["dragleave", "drop"]) document.addEventListener(t, (e) => { e.preventDefault(); if (t === "drop" || !e.relatedTarget) drop.classList.remove("over"); }); document.addEventListener("drop", (e) => { for (const f of e.dataTransfer.files) upload(f); });
  // 上次沒傳完的（換了網頁、關了瀏覽器）：檔案要自己再選一次，已經傳到的不會重傳
  function left() { const U = $("#ups"); for (const x of [...U.querySelectorAll("[data-left]")]) x.remove(); for (const u of now.uploads) if (![...ups.values()].some((x) => x.id === u.id)) U.append(el("li", { "data-left": u.id }, el("strong", {}, u.title), el("p", {}, `上次沒有傳完，還差 ${size(u.leftBytes)}。再選一次同一個檔就會接著傳。`), sure("不要了", () => run(() => call(at`cancel/${u.id}`, {}), "清掉了")))); }
  async function upload(file) {
    const key = {}, name = el("strong", {}, file.name), text = el("p", {}, "讀檔案"), bar = el("progress", { max: 1, value: 0 }), stop = el("button", { type: "button" }, "停"), li = el("li", {}, name, stop, text, bar), U = { id: null, off: false }; ups.set(key, U); $("#ups").prepend(li); stop.addEventListener("click", () => { if (U.over) { li.remove(); ups.delete(key); left(); } else U.off = true; });
    const end = (s, bad) => { U.over = true; U.id = null; text.textContent = s; text.className = bad ? "bad" : ""; stop.textContent = "關掉"; bar.hidden = true; };
    try {
      const P = await openParcel(file); U.id = P.dir.id; name.textContent = P.dir.title; const bytes = new Map(P.dir.pieces); let fails = 0;
      for (;;) {                                                              // 一輪：問缺哪幾包、三包三包送。斷線就等一下、重新問、接著送
        try {
          const { id, need, update } = await call("upload", P.raw, "application/octet-stream"), all = P.dir.pieces.reduce((a, p) => a + p[1], 0); let gone = all - need.reduce((a, h) => a + bytes.get(h), 0), i = 0; const show = () => { bar.value = gone / all; text.textContent = `${update ? "更新" : "上傳"}：${size(gone)} / ${size(all)}`; }; show();
          const line = async () => { while (i < need.length && !U.off) { const h = need[i++], data = await P.blob(h).arrayBuffer(); try { await call(at`piece/${h}`, data, "application/octet-stream"); } catch (e) { if (e.status === 422 && await hashOf(data) !== h) throw new Refused("這個檔案壞了，請重新匯出一次", 400); throw e; } gone += data.byteLength; fails = 0; show(); } };
          const r = await Promise.allSettled([line(), line(), line()]), bad = r.find((x) => x.status === "rejected"); if (U.off) return end("停下來了。再選一次同一個檔就會接著傳。"); if (bad) throw bad.reason; await call(at`finish/${id}`, {}); end(update ? "更新好了" : "放好了"); return load();
        } catch (e) {
          if (e instanceof Refused && ![409, 422, 429, 503].includes(e.status)) throw e; if (++fails > (e instanceof Refused ? 3 : 12)) throw e;
          const wait = Math.min(15, 2 ** fails / 2); for (let t = wait; t > 0 && !U.off; t -= 0.5) { text.textContent = `${e instanceof Refused ? e.message : "網路斷了"}，${Math.ceil(t)} 秒後接著傳`; await rest(500); } if (U.off) return end("停下來了。再選一次同一個檔就會接著傳。");
        }
      }
    } catch (e) { end(e.message, true); if (e.status === 401) return out(); load(); }
  }
  addEventListener("beforeunload", (e) => { if (!bye && [...ups.values()].some((u) => !u.over)) e.preventDefault(); });

  $("#site").addEventListener("submit", (e) => { e.preventDefault(); const f = e.target.elements; if (document.activeElement) document.activeElement.blur(); run(() => call("site", { name: f.name.value.trim(), about: f.about.value.trim() }), "存好了"); });
  load();
}
