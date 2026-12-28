// 房間的頁面：大廳和放映在同一頁，點了場景不必換頁。從場景回大廳用 site.reload()：整頁換新，顯示卡和記憶體清得最乾淨。
//   （nomen/record 一定要在頁面的第一個模組裡直接 import，平台才會認）
import { site } from "nomen/site"; import { record } from "nomen/record";
import { N, on, connect, sent, seed } from "./net.mjs"; import { openScene, fromRoom, forget } from "./pieces.mjs"; import { files, walk, warm } from "./engine.mjs"; import { lobby, picture } from "./lobby.mjs"; import { keeper } from "./keep.mjs"; import * as up from "./up.mjs";

const $ = (s) => document.querySelector(s); for (const [id, text] of [["share", "分享"], ["cover", "設成封面"]]) { const b = document.createElement("button"); b.id = id; b.textContent = text; b.hidden = true; if (id === "cover") b.className = "wide"; $("#tools").append(b); }
const lists = new Map(), marks = window.marks = {}, mark = (k) => { marks[k] ??= Math.round(performance.now()); }; mark("page");      // marks：開這一頁之後幾毫秒做到哪一步（量速度用）。page 頁面的程式都到了、room 連上房間、hi 伺服器回答了、in 看到大廳、enter 點了場景、list 目錄到了、data 第一眼的內容都到了、first 第一張畫面、all 全部
let now = null, scene = null, grab = null, sure = 0; const listOf = (id) => { if (!lists.has(id)) { const p = openScene(id); p.catch(() => lists.delete(id)); lists.set(id, p); } return lists.get(id); };

// ── 一句話的提醒 ──
let hush = 0; const note = (text, ms = 4500, button = null) => { clearTimeout(hush); $("#note span").textContent = text; const b = $("#note button"); b.hidden = !button; if (button) { b.textContent = button[0]; b.onclick = button[1]; } $("#note").hidden = !text; if (text && ms) hush = setTimeout(() => { $("#note").hidden = true; }, ms); };

// ── 到哪裡去：這次造訪裡自己記的（重新載入之後回到同一個地方），或分享連結帶來的 ──
const readTo = (to) => { const m = /^([a-z0-9][a-z0-9-]{0,39})(?:~(\d{1,5}(?:\.\d{1,2})?))?$/.exec(to || ""); return m ? { id: m[1], at: m[2] ? +m[2] : null } : null; }, here = () => now ? now.id + (scene ? `~${scene.S.t.toFixed(1)}` : "") : "";
const go = async (to) => { try { await site.context.set("go", { to, sent: sent() }); } catch {} site.reload(); };
const asked = (async () => { try { const [g, h] = await Promise.all(["go", "here"].map((k) => site.context.get(k))); if (g) seed(g.sent); if (g && typeof g.to === "string") return { ...readTo(g.to), spot: h, link: false }; } catch {} return { ...readTo((await site.arrival()).to), link: true }; })();      // spot：重新載入之前停在哪裡（時間、看法、鏡頭）

// 人多的時候，第一眼要排隊（server.js「人多的時候」）：要等 1.5 秒以上才說。估的時間會差個幾秒，所以五秒五秒地說；輪到了、斷線了（重新連上就直接拿）、打不開了就收起來
let turn = 0, told = ""; const mine = () => { turn = 0; $("#note").classList.remove("turn"); if (told && now) note(""); told = ""; }, inLine = () => { if (!$("#fail").hidden) return mine(); if (!turn || !now || scene) return; const ms = turn - performance.now(); if (ms < 1500 && !told) return; const s = ms < 1500 ? "現在很多人在看，快輪到你了" : `現在很多人在看，大約再等 ${Math.ceil(ms / 5000) * 5} 秒就輪到你`; if (s !== told) { $("#note").classList.add("turn"); note(told = s, 0); } setTimeout(inLine, 500); };
on("turn", (ms) => { turn = performance.now() + ms; if (!told) inLine(); }); on("go", (m) => { if (!m.o) mine(); }); on("state", (s) => { if (s) mine(); });

async function enter(s, at = null, spot = null) {
  if (now) return; now = s; mark("enter"); forget(2, s.cover); $("#big").textContent = $("#title").textContent = document.title = s.title; $("#lobby").hidden = true; $("#home").hidden = false; document.body.classList.add("showing"); note(""); inLine();
  picture(s).then((u) => { if (u) { $("#load").style.setProperty("--pic", `url("${u}")`); $("#load").classList.add("pic"); } }, () => {}); site.context.set("go", { to: s.id }).catch(() => {}); let cams = null; const O = listOf(s.id).then((o) => { mark("list"); cams = keeper(s.id, o.cams, note); return { ...o.list, title: s.title }; });
  try {
    const { open } = await walk(); scene = window.scene = await open({ at: at || 0, from: fromRoom(O, () => mark("data")), files, store: null, again: () => go(here()), keep: { get: () => cams.get(), put: (v) => cams.put(v) }, save, place: { get: () => spot && spot.id === s.id ? spot.v : null, put: (v) => { site.context.set("here", { id: s.id, v }).catch(() => {}); } } }); mark("first"); mine();
    $("#share").hidden = false; $("#cover").hidden = !N.up; $("canvas").focus({ preventScroll: true }); scene.E.done.then(() => mark("all"));
  } catch (e) { console.error(e); if ($("#fail").hidden) { $("#fail").hidden = false; $("#why").textContent = "打不開這個場景"; $("#more").textContent = String(e && e.message || e); $("#again").addEventListener("click", () => go(s.id)); } }
}

// ── 放映時多的按鈕 ──
$("#home").addEventListener("click", () => { if (up.busy() && performance.now() - sure > 4000) { sure = performance.now(); note("檔案還在上傳。再按一次就先離開；之後選同一個檔會接著傳"); return; } go(""); });
$("#share").addEventListener("click", async () => {
  try { const r = await site.share({ to: here() }); if (r.outcome === "copied") note("連結複製好了。打開就是這個場景的這一秒"); else if (r.outcome === "shown" || r.outcome === "test") note(r.url, 15000); }
  catch (e) { note({ RATE: "按得太快了，等一秒再按", BUSY: "分享的視窗還開著", NO_ADDRESS: "這個房間還沒有可以分享的網址" }[e.code] || "現在分享不了，等一下再試"); }
});
async function save(blob, name) {
  if (grab) return grab(blob); try { await record.save(blob, name.replace(/\.png$/i, "").slice(0, 60)); note("圖片存好了"); } catch (e) { if (e.code !== "CANCELLED") note("圖片存不了，等一下再試"); }
}
$("#cover").addEventListener("click", async () => {
  const b = $("#cover"); if (b.disabled) return; b.disabled = true; try { const blob = await new Promise((ok) => { grab = ok; $("#shot").click(); }); grab = null; note("正在換封面", 0); await up.setCover(now, (await listOf(now.id)).list, blob); note("封面換好了"); } catch (e) { note("封面沒有換成：" + e.message); } grab = null; b.disabled = false;
});

// ── 連線的狀況 ──
const GONE = { RATE: "訊息送得太快，房間把這一頁關掉了。", TOO_LARGE: "有一則訊息太大，房間把這一頁關掉了。", FULL: "房間滿了，晚一點再來。", REPLACED: "你在另一個分頁打開了這個房間，這一頁就停下來了。", NOT_EMBEDDED: "請從 Nomen Land 的房間進來看。", DOWN: "房間的程式停了，屋主更新之後就會好。" }; let lost = 0;
on("state", (s) => { clearTimeout(lost); if (!s) { $("#line").hidden = true; return; } lost = setTimeout(() => { $("#line span").textContent = s === "lost" ? "連線斷了，正在重連" : `${GONE[s] || "和房間的連線結束了。"}${scene ? "已經收到的場景還可以繼續看。" : ""}`; $("#line button").hidden = s === "lost" || s === "NOT_EMBEDDED"; $("#line").hidden = false; }, s === "lost" ? 1500 : 0); });
$("#line button").addEventListener("click", () => go(here())); on("updated", () => note("房間更新了", 0, ["重新載入", () => go(here())]));

connect().then(() => mark("room")); on("hi", () => mark("hi")); const ready = new Promise((r) => { const off = on("scenes", (S) => { off(); r(S); }); }), to = await asked; if (to.id) { warm(); $("#lobby").hidden = true; $("#big").textContent = "　"; } const S = await ready; mark("in"); const s = to.id && S.find((x) => x.id === to.id);      // 從連結來的：不排大廳的封面，名額全部留給場景
if (s) enter(s, to.at, to.spot); else {
  $("#lobby").hidden = false; $("#lobby").classList.remove("wait"); on("scenes", () => lists.clear()); lobby((x) => enter(x), (x) => { listOf(x.id).catch(() => {}); }); if (to.id) note(to.link ? "連結裡的場景已經不在這裡了，看看別的" : "那個場景已經不在了"); setTimeout(warm, 300);
}
