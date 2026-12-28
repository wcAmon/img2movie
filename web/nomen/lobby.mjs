// 大廳：場景清單；屋主（和屋主這邊的測試訪客）另外有「場景管理」
import { N, ask, on } from "./net.mjs"; import { piece } from "./pieces.mjs"; import * as up from "./up.mjs"; import { ROW } from "./code.mjs";
const $ = (s) => document.querySelector(s), el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
export const long = (s) => s < 60 ? `${Math.max(1, Math.round(s))} 秒` : `${Math.floor(s / 60)} 分${Math.round(s % 60) ? ` ${Math.round(s % 60)} 秒` : ""}`, size = (b) => b < 999500 ? `${Math.max(1, Math.round(b / 1e3))} KB` : `${(b / 1e6).toFixed(1)} MB`;
const pics = new Map(); export const picture = (s) => { if (!s.cover) return Promise.resolve(""); if (!pics.has(s.cover)) { const p = piece(s.cover, s.size, 2).then((b) => URL.createObjectURL(new Blob([b]))); p.catch(() => pics.delete(s.cover)); pics.set(s.cover, p); } return pics.get(s.cover); };

export function lobby(enter, peek) {
  // 看得到的封面才去要：每一張都要用掉這個人的名額（pieces.mjs）
  const draw = (c) => { const h = c.cover; picture(c.s).then((u) => { if (u && c.cover === h) { c.img.src = u; c.img.hidden = false; } }, () => {}); }, eye = new IntersectionObserver((E) => { for (const e of E) if (e.isIntersecting) { eye.unobserve(e.target); for (const c of cards.values()) if (c.pic === e.target) draw(c); } }, { root: $("#lobby") });
  const cards = new Map(); let open = false, sure = null, stale = false, shown = "";      // sure：等著按第二下的按鈕；stale：那時候清單有新的，等一下再換；shown：現在畫出來的是哪一份清單
  const none = () => { $("#none-yet").textContent = !N.up ? "還沒有場景，晚一點再來看看。" : open ? "還沒有場景。按上面的「選場景檔」放第一個進來。" : "還沒有場景。按「場景管理」放第一個進來。"; };
  function list(S) {
    $("#none-yet").hidden = S.length > 0; none(); const keep = new Set(S.map((s) => s.id)); for (const [id, c] of cards) if (!keep.has(id)) { c.b.remove(); cards.delete(id); }
    S.forEach((s, i) => {
      let c = cards.get(s.id); if (!c) { const b = el("button", "card"), pic = el("span", "pic"), img = el("img"), t = el("span", "name"), l = el("span", "long"), a = el("span", "about"); img.alt = ""; img.draggable = false; pic.append(img, l); b.append(pic, t, a); c = { b, pic, img, t, l, a, cover: null, s }; b.addEventListener("click", () => enter(c.s)); b.addEventListener("pointerdown", (e) => { if (e.pointerType === "mouse" && !e.button) peek(c.s); });      // 按下去到放開大約十分之一秒：先去要目錄。手指按下去多半只是要捲：先去要的話，每捲一次就在房間那邊排一個不會來的號碼（server.js「人多的時候」），六個人捲一捲，下一個點進場景的人就要白等五秒
 cards.set(s.id, c); }
      c.s = s; c.t.textContent = s.title; c.l.textContent = long(s.sec); c.a.textContent = s.about; if (c.cover !== s.cover) { c.cover = s.cover; c.pic.classList.toggle("bare", !s.cover); c.img.hidden = true; eye.unobserve(c.pic); if (s.cover) eye.observe(c.pic); } if ($("#cards").children[i] !== c.b) $("#cards").insertBefore(c.b, $("#cards").children[i] || null);
    });
  }
  // ── 場景管理 ──
  const room = (rows, most) => { $("#room").textContent = `用了 ${size(rows * ROW)}，還放得下 ${size(Math.max(0, most - rows) * ROW)}`; };
  function manage() {
    $("#manage").hidden = !N.up; $("#admin").hidden = !(N.up && open); $("#manage").setAttribute("aria-expanded", open); if (N.scenes) none(); if (!N.up || !open) return; if (N.hi) room(N.hi.rows, N.hi.most); stale = !!sure; if (stale) return;      // 有按鈕在等第二下：先不要把整排換掉，等它結束再換
    const J = (N.hi.jobs || []).filter((j) => !up.files.some((f) => f.k === j.k)), key = JSON.stringify([J, N.scenes]); if (key === shown) return; shown = key;      // 內容沒有變就不換：理由一樣
    $("#half").replaceChildren(...J.map((j) => { const l = el("li"), t = el("div", "what"), x = el("button", "", "放棄"); t.append(el("b", "", j.title), el("small", "", `${j.all ? `傳到 ${Math.floor((1 - j.left / j.all) * 100)}%。` : "傳到一半。"}再選一次同一個檔，就從這裡接著傳`)); x.addEventListener("click", () => twice(x, "再按一次放棄", () => ask({ op: "drop", k: j.k }).then(again))); l.append(t, x); return l; }));
    $("#have").replaceChildren(...(N.scenes || []).map((s, i) => { const l = el("li"), t = el("div", "what"), f = el("button", "", "排到最前"), x = el("button", "", "刪掉"); t.append(el("b", "", s.title), el("small", "", `${size(s.bytes)}・${new Date(s.at).toLocaleDateString("zh-TW")}`)); f.disabled = i === 0; f.addEventListener("click", () => ask({ op: "top", id: s.id }).catch(() => {})); x.addEventListener("click", () => twice(x, "再按一次刪掉", () => ask({ op: "del", id: s.id }).then(again))); l.append(t, f, x); return l; }));
  }
  const calm = (b) => { b.textContent = b.dataset.was; b.classList.remove("sure"); };
  const twice = (b, words, go) => { if (sure === b) { sure = null; b.disabled = true; go().catch(() => {}).then(() => { shown = ""; manage(); }); return; } if (sure) calm(sure); sure = b; b.dataset.was = b.textContent; b.textContent = words; b.classList.add("sure"); setTimeout(() => { if (sure !== b) return; sure = null; calm(b); if (stale) manage(); }, 4000); };      // 刪除要按兩次：房間裡不能跳出確認視窗
  const again = async () => { for (let k = 0; k < 30; k++) { const a = await ask({ op: "room" }).catch(() => null); if (!a || a.t !== "ok") break; Object.assign(N.hi, { rows: a.rows, jobs: a.jobs }); manage(); if (!a.tidy) break; } };      // 沒有人用的包，伺服器一次刪一些：問到刪完為止
  const lines = new Map();                                                    // 每個檔一行，只建一次，之後只換字：進度一秒更新好幾次，按鈕要是跟著換新，按下去就會落空
  const put = (e, v) => { if (e.textContent !== v) e.textContent = v; };
  function sending() {
    const F = up.files.filter((f) => !f.hidden); for (const [f, L] of lines) if (!F.includes(f)) { L.l.remove(); lines.delete(f); }
    F.forEach((f, i) => {
      let L = lines.get(f); if (!L) {
        const l = el("li"), t = el("div", "what"), b = el("b"), say = el("small"), bar = el("div", "bar"), k = el("i"), x = el("button"); bar.append(k); t.append(b, say, bar); l.append(t, x); L = { l, b, say, bar, k, x }; lines.set(f, L);
        x.addEventListener("click", () => { if (f.step === "send" || f.step === "wait") { up.stop(f); setTimeout(again, 300); } else { up.files.splice(up.files.indexOf(f), 1); sending(); } });
      }
      const done = f.all ? 1 - f.left / f.all : 0; L.l.className = f.step; put(L.b, f.title); L.bar.hidden = f.step !== "send"; L.k.style.transform = `scaleX(${Math.max(0.01, done)})`; L.x.hidden = f.step === "read"; put(L.x, f.step === "send" || f.step === "wait" ? "取消" : "收起來");
      put(L.say, { read: "檢查檔案", wait: "等前面的傳完", done: f.same ? "房間裡已經是這一份了" : "放好了，大廳看得到了", fail: f.why, send: !N.online ? "連線斷了，接上就會繼續" : f.left ? `${Math.floor(done * 100)}%，大約還要 ${long(f.secs ?? f.left / 3.8)}` : "放上去" }[f.step]); if ($("#sending").children[i] !== L.l) $("#sending").insertBefore(L.l, $("#sending").children[i] || null);
    }); const now = F.find((f) => f.step === "send"); $("#stay").hidden = !up.busy(); put($("#manage"), up.busy() && !open ? `場景管理（上傳中 ${now && now.all ? Math.floor((1 - now.left / now.all) * 100) : 0}%）` : "場景管理");
  }
  let was = 0; up.onUpload(() => { sending(); const d = up.files.filter((f) => f.step === "done").length; if (d > was && open) again(); was = d; if (open) manage(); });
  $("#manage").addEventListener("click", () => { open = !open; manage(); sending(); if (open) again(); }); const pick = (F) => { for (const f of F) up.add(f); }; $("#file").addEventListener("change", (e) => { pick(e.target.files); e.target.value = ""; }); $("#pick").addEventListener("click", () => $("#file").click());
  for (const e of ["dragover", "drop"]) $("#lobby").addEventListener(e, (x) => { if (!N.up) return; x.preventDefault(); if (e === "drop" && x.dataTransfer) { if (!open) $("#manage").click(); pick(x.dataTransfer.files); } });
  on("scenes", (S) => { list(S); manage(); }); on("hi", () => { manage(); sending(); }); on("state", sending); if (N.scenes) list(N.scenes); manage();
}
