// 播放頁：把場景、引擎和存鏡頭的地方接到 web/live/walk.mjs 上。畫面和操作都在那裡，這裡只有網站自己的事
import { open } from "./walk.mjs";
const $ = (s) => document.querySelector(s), C = JSON.parse($("#i2m-site").textContent), M = { ...JSON.parse($("#i2m-list").textContent), title: C.title };
const get = async (url, what = "檔案") => { const r = await fetch(url); if (!r.ok) throw new Error(r.status === 404 ? `${what}換過了，請重新載入` : `下載失敗（${r.status}）`); return r; };
// 拿引擎：資料庫直接送的一個檔。engine 是以後的樣子（一個 WASM 全包），另外兩個是現在的；哪一個用得到由引擎決定
const engine = () => ({ engine: () => get(C.engine, "引擎"), wasm: () => get(C.engine, "引擎").then((r) => r.arrayBuffer()), shaders: () => get(C.app + "shaders.json", "引擎").then((r) => r.json()) });
const from = { list: async () => M, piece: (p) => get("/p/" + p[3], "這個場景").then((r) => r.arrayBuffer()) };

// 存好的鏡頭放在瀏覽器裡，用場景的代號分開；管理者另外可以存到網站
const KEY = "i2m:cams:" + C.id, keep = { get: () => { try { return JSON.parse(localStorage.getItem(KEY)) || []; } catch { return []; } }, put: (v) => { try { localStorage.setItem(KEY, JSON.stringify(v)); } catch {} } };
const post = async (path, body, type) => { const r = await fetch("/api/" + path, { method: "POST", headers: { "x-i2m": "1", "content-type": type }, body }), o = await r.json().catch(() => ({})); if (!r.ok) throw new Error(o.error || `存不了（${r.status}）`); return o; };
const store = C.admin ? { label: "存到網站", save: async (name, shots) => { await post("cams/" + C.id, JSON.stringify({ name, shots }), "application/json"); return "存好了。在管理頁可以下載，拿去算成影片。"; } } : null;

// 「設成封面」借用「存圖片」：同一張畫面，不下載，改成裁成 16:9 送回網站
let asCover = false; const say = (s) => { const h = $("#hint"); h.textContent = s; h.classList.remove("off"); clearTimeout(say.t); say.t = setTimeout(() => h.classList.add("off"), 4500); };
const down = (blob, name) => { const a = document.createElement("a"); a.href = URL.createObjectURL(blob); a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 5000); };
const save = async (blob, name) => {
  if (!asCover) return down(blob, name); asCover = false;
  try { const im = await createImageBitmap(blob), k = Math.min(im.width / 16, im.height / 9), w = k * 16, h = k * 9, c = document.createElement("canvas"); c.width = 1200; c.height = 675; c.getContext("2d").drawImage(im, (im.width - w) / 2, (im.height - h) / 2, w, h, 0, 0, 1200, 675); await post("cover/" + C.id, await new Promise((r) => c.toBlob(r, "image/jpeg", 0.86)), "image/jpeg"); say("封面換好了"); } catch (e) { say("封面沒有換成：" + e.message); }
};
if (C.admin) { document.body.classList.add("owner"); $("#cover").hidden = false; $("#cover").addEventListener("click", () => { asCover = true; $("#shot").click(); }); }

// 分享：連結可以帶時間
let S = null; const link = () => { const t = S ? S.t : +new URLSearchParams(location.search).get("t") || 0; $("#when").textContent = `${Math.floor(t / 60)}:${(t % 60).toFixed(1).padStart(4, "0")}`; $("#url").value = location.origin + "/s/" + C.id + ($("#from").checked && t >= 0.05 ? "?t=" + +t.toFixed(1) : ""); }, sheet = (on) => { $("#share").hidden = !on; $("#give").setAttribute("aria-expanded", on); $("#copied").textContent = ""; if (on) { document.body.classList.remove("quiet"); link(); } };
$("#give").addEventListener("click", () => { for (const b of ["#b-lens", "#b-list"]) if ($(b).getAttribute("aria-expanded") === "true") $(b).click(); sheet($("#share").hidden); }); $("#from").addEventListener("change", link); $("canvas").addEventListener("pointerdown", () => sheet(false)); addEventListener("keydown", (e) => { if (e.key === "Escape") sheet(false); }); for (const b of ["#b-lens", "#b-list"]) $(b).addEventListener("click", () => sheet(false));
$("#copy").addEventListener("click", async () => { const u = $("#url"); let ok = false; try { await navigator.clipboard.writeText(u.value); ok = true; } catch { u.focus(); u.select(); u.setSelectionRange(0, 999); try { ok = document.execCommand("copy"); } catch {} } $("#copied").textContent = ok ? "複製好了，可以貼給別人。" : "瀏覽器不准自動複製，請長按上面的連結複製。"; });      // 沒加密的網頁沒有 clipboard，用舊的方法
if (navigator.share) { $("#send").hidden = false; $("#send").addEventListener("click", () => navigator.share({ title: C.title, url: $("#url").value }).catch(() => {})); }

const scene = await open({ base: C.app, from, files: engine(), store, keep, save }); S = scene.S; window.scene = scene; if (C.hidden) say("這個場景已經下架，只有你看得到");
