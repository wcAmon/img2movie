// 大廳：場景清單；屋主（和屋主這邊的測試訪客）另外有「場景管理」
import { N, ask, on } from "./net.mjs"; import { piece } from "./pieces.mjs"; import * as up from "./up.mjs"; import { ROW } from "./code.mjs";
const $ = (s) => document.querySelector(s), el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
export const long = (s) => s < 60 ? `${Math.max(1, Math.round(s))} 秒` : `${Math.floor(s / 60)} 分${Math.round(s % 60) ? ` ${Math.round(s % 60)} 秒` : ""}`, size = (b) => b < 1e6 ? `${Math.max(1, Math.round(b / 1e3))} KB` : `${(b / 1e6).toFixed(1)} MB`;
const pics = new Map(); export const picture = (s) => { if (!s.cover) return Promise.resolve(""); if (!pics.has(s.cover)) { const p = piece(s.cover, s.size, 2).then((b) => URL.createObjectURL(new Blob([b]))); p.catch(() => pics.delete(s.cover)); pics.set(s.cover, p); } return pics.get(s.cover); };

export function lobby(enter, peek) {
  const cards = new Map(); let open = false, sure = null;
  function list(S) {
    $("#none-yet").hidden = S.length > 0; $("#none-yet").textContent = N.up ? "還沒有場景。按「場景管理」放第一個進來。" : "還沒有場景，晚一點再來看看。"; const keep = new Set(S.map((s) => s.id)); for (const [id, c] of cards) if (!keep.has(id)) { c.b.remove(); cards.delete(id); }
    S.forEach((s, i) => {
      let c = cards.get(s.id); if (!c) { const b = el("button", "card"), pic = el("span", "pic"), img = el("img"), t = el("span", "name"), l = el("span", "long"), a = el("span", "about"); img.alt = ""; img.draggable = false; pic.append(img, l); b.append(pic, t, a); c = { b, pic, img, t, l, a, cover: null, s }; b.addEventListener("click", () => enter(c.s)); b.addEventListener("pointerdown", () => peek(c.s));      // 按下去到放開大約十分之一秒：先去要目錄
 cards.set(s.id, c); }
      c.s = s; c.t.textContent = s.title; c.l.textContent = long(s.sec); c.a.textContent = s.about; if (c.cover !== s.cover) { c.cover = s.cover; c.pic.classList.toggle("bare", !s.cover); c.img.hidden = true; picture(s).then((u) => { if (u && c.cover === s.cover) { c.img.src = u; c.img.hidden = false; } }, () => {}); } if ($("#cards").children[i] !== c.b) $("#cards").insertBefore(c.b, $("#cards").children[i] || null);
    });
  }
  // ── 場景管理 ──
  const room = (rows, most) => { $("#room").textContent = `用了 ${size(rows * ROW)}，還放得下 ${size(Math.max(0, most - rows) * ROW)}`; };
  function manage() {
    $("#manage").hidden = !N.up; $("#admin").hidden = !(N.up && open); $("#manage").setAttribute("aria-expanded", open); if (!N.up || !open) return; if (N.hi) room(N.hi.rows, N.hi.most);
    const J = (N.hi.jobs || []).filter((j) => !up.files.some((f) => f.k === j.k)); $("#half").replaceChildren(...J.map((j) => { const l = el("li"), t = el("div", "what"), x = el("button", "", "放棄"); t.append(el("b", "", j.title), el("small", "", `${j.all ? `傳到 ${Math.floor((1 - j.left / j.all) * 100)}%。` : "傳到一半。"}再選一次同一個檔，就從這裡接著傳`)); x.addEventListener("click", () => twice(x, "再按一次放棄", () => ask({ op: "drop", k: j.k }).then(again))); l.append(t, x); return l; }));
    $("#have").replaceChildren(...(N.scenes || []).map((s, i) => { const l = el("li"), t = el("div", "what"), f = el("button", "", "排到最前"), x = el("button", "", "刪掉"); t.append(el("b", "", s.title), el("small", "", `${size(s.bytes)}・${new Date(s.at).toLocaleDateString("zh-TW")}`)); f.disabled = i === 0; f.addEventListener("click", () => ask({ op: "top", id: s.id })); x.addEventListener("click", () => twice(x, "再按一次刪掉", () => ask({ op: "del", id: s.id }).then(again))); l.append(t, f, x); return l; }));
  }
  const twice = (b, words, go) => { if (sure === b) { sure = null; b.disabled = true; go(); return; } if (sure) sure.textContent = sure.dataset.was; sure = b; b.dataset.was = b.textContent; b.textContent = words; b.classList.add("sure"); setTimeout(() => { if (sure === b) { sure = null; b.textContent = b.dataset.was; b.classList.remove("sure"); } }, 4000); };      // 刪除要按兩次：房間裡不能跳出確認視窗
  const again = async () => { for (let k = 0; k < 30; k++) { const a = await ask({ op: "room" }).catch(() => null); if (!a || a.t !== "ok") break; Object.assign(N.hi, { rows: a.rows, jobs: a.jobs }); manage(); if (!a.tidy) break; } };      // 沒有人用的包，伺服器一次刪一些：問到刪完為止
  function sending() {
    const F = up.files.filter((f) => !f.hidden); $("#sending").replaceChildren(...F.map((f) => {
      const l = el("li", f.step), t = el("div", "what"), done = f.all ? 1 - f.left / f.all : 0, bar = el("div", "bar"), i = el("i"); i.style.transform = `scaleX(${Math.max(0.01, done)})`; bar.append(i);
      const say = { read: "檢查檔案", wait: "等前面的傳完", done: f.same ? "房間裡已經是這一份了" : "放好了，大廳看得到了", fail: f.why, send: !N.online ? "連線斷了，接上就會繼續" : f.left ? `${Math.floor(done * 100)}%，大約還要 ${long(f.secs ?? f.left / 3.8)}` : "核對內容" }[f.step];
      t.append(el("b", "", f.title), el("small", "", say)); if (f.step === "send") t.append(bar); l.append(t); if (f.step === "send" || f.step === "wait") { const x = el("button", "", "取消"); x.addEventListener("click", () => { up.stop(f); setTimeout(again, 300); }); l.append(x); } else if (f.step !== "read") { const x = el("button", "", "收起來"); x.addEventListener("click", () => { up.files.splice(up.files.indexOf(f), 1); sending(); }); l.append(x); } return l;
    })); $("#stay").hidden = !up.busy(); $("#manage").textContent = up.busy() && !open ? `場景管理（上傳中 ${(() => { const f = F.find((x) => x.step === "send"); return f && f.all ? Math.floor((1 - f.left / f.all) * 100) : 0; })()}%）` : "場景管理";
  }
  let was = 0; up.onUpload(() => { sending(); const d = up.files.filter((f) => f.step === "done").length; if (d > was && open) again(); was = d; if (open && !sure) manage(); });
  $("#manage").addEventListener("click", () => { open = !open; manage(); sending(); if (open) again(); }); const pick = (F) => { for (const f of F) up.add(f); }; $("#file").addEventListener("change", (e) => { pick(e.target.files); e.target.value = ""; }); $("#pick").addEventListener("click", () => $("#file").click());
  for (const e of ["dragover", "drop"]) $("#lobby").addEventListener(e, (x) => { if (!N.up) return; x.preventDefault(); if (e === "drop" && x.dataTransfer) { if (!open) $("#manage").click(); pick(x.dataTransfer.files); } });
  on("scenes", (S) => { list(S); if (!sure) manage(); }); on("hi", () => { manage(); sending(); }); on("state", sending); if (N.scenes) list(N.scenes); manage();
}
