// 本機房間的主機頁：扮演 Nomen Land 網站那一側。
// 把房間的頁面放進沙箱 iframe，照 SDK 的握手把一條 MessageChannel 交給它，再把通道上的話轉給本機的房間程式（roomhost.mjs）。
//   ?n=2      開兩個訪客（左右並排）      ?test=1   當成測試訪客（player.test === true）      ?id=abc   訪客 id 的開頭
//   ?to=…    從分享連結來的（https://nomen.land/b/…?to=…）：只告訴這次造訪的第一份文件（site.arrival），重新載入之後不再說
//   ?op=1     當成屋主（player.operator === true）：大廳會出現「場景管理」，可以上傳、刪除場景
(() => {
  const q = new URLSearchParams(location.search), n = Math.max(1, Math.min(4, Number(q.get("n")) || 1));
  const NAMES = ["阿光", "小映", "放映師", "夜貓"], wrap = document.getElementById("frames"), info = document.getElementById("info"), cover = document.getElementById("cover");
  const frames = [], ctxStats = (window.__ctx = { calls: 0, refused: 0, peek: () => frames.map((f) => Object.fromEntries(f.ctx)) });   // 測試看的：site.context 被叫了幾次、擋了幾次
  // site.share：記下頁面要分享什麼。outcome 是要回答的結果、fail 是要拒絕的代碼、gap 是兩次之間最少幾毫秒（測試會改這三個）
  const TO = /^[A-Za-z0-9._~-]{1,64}$/, shares = (window.__share = { list: [], outcome: "copied", fail: "", gap: 1000, last: -1e9 });
  const saved = (window.__saved = []); let version = 1;
  // 一則一則照順序送（各自 fetch 的話先後會亂）
  const post = (f, m) => { f.q = f.q.then(() => fetch(`/__room/in?p=${encodeURIComponent(f.pid)}`, { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify(m) }).catch(() => {})); };
  function load(f) {
    if (f.port) { try { f.port.close(); } catch { /* 已經關了 */ } f.port = null; post(f, { t: "gone" }); }
    f.docs++; f.el.src = `/r/lr-local/${version}/index.html`;
  }
  for (let i = 0; i < n; i++) {
    const el = document.createElement("iframe");
    el.setAttribute("sandbox", "allow-scripts allow-pointer-lock");
    el.setAttribute("allow", "autoplay");
    const f = { pid: (q.get("id") || "u-local") + "-" + (i + 1), el, port: null, ctx: new Map(), docs: 0, ctxAt: [], portAt: 0, started: false, q: Promise.resolve() };
    frames.push(f); wrap.appendChild(el);
    const es = new EventSource(`/__room/out?p=${encodeURIComponent(f.pid)}&name=${encodeURIComponent(q.get("name") || NAMES[i])}${q.get("test") ? "&test=1" : ""}${q.get("op") ? "&op=1" : ""}`);
    es.onmessage = (e) => { const m = JSON.parse(e.data); if (m.__host) { if (m.__host.version) version = m.__host.version; info.textContent = `本機房間 lr-local · 第 ${version} 版 · ${frames.map((x) => x.pid).join("、")}`; return; } if (f.port) f.port.postMessage(m); if (m.t === "status" && m.state === "closed" && !m.reconnecting) es.close(); };      // 不會再連上的：不要讓瀏覽器自己重連
    es.onopen = () => { if (!f.started) { f.started = true; load(f); } };
  }
  window.addEventListener("message", (ev) => {
    const f = frames.find((x) => x.el.contentWindow === ev.source), d = ev.data;
    if (!f || !d || typeof d !== "object") return;
    if (d.nomen === "room-hello" && d.v === 1) {
      if (f.port) {
        // 已經有通道了還來打招呼：頁面自己載入了第二份文件（location.reload、連到別頁）。在平台上房間會被關掉
        if (performance.now() - f.portAt > 2600 && cover.style.display !== "grid") { post(f, { t: "violation", what: "頁面自己載入了第二份文件" }); cover.style.display = "grid"; cover.textContent = "頁面自己載入了第二份文件。\n在 Nomen Land 上房間會被關掉：要重新載入請用 site.reload()。"; }
        return;
      }
      const ch = new MessageChannel();
      f.port = ch.port1; f.portAt = performance.now();
      f.port.onmessage = (m) => post(f, m.data);
      ev.source.postMessage({ nomen: "room-port", v: 1 }, "*", [ch.port2]);
      post(f, { t: "hello" });
    } else if (d.nomen === "site-reload") load(f);
    else if (d.nomen === "site-arrival") ev.source.postMessage({ nomen: "site-arrival-result", id: d.id, share: true, ...(f.docs === 1 && TO.test(q.get("to") || "") ? { to: q.get("to") } : {}) }, "*");
    else if (d.nomen === "site-share") {
      const now = performance.now(), no = (code) => ev.source.postMessage({ nomen: "site-share-result", id: d.id, ok: false, code }, "*");
      if (d.to !== undefined && !(typeof d.to === "string" && TO.test(d.to))) return no("ARGUMENT");
      if (now - shares.last < shares.gap) return no("RATE");
      if (shares.fail) return no(shares.fail);
      shares.last = now;
      const outcome = navigator.userActivation && !navigator.userActivation.isActive ? "shown" : shares.outcome;   // 沒有人點就只會秀出網址
      shares.list.push({ to: d.to, outcome });
      ev.source.postMessage({ nomen: "site-share-result", id: d.id, ok: true, value: { outcome, url: "https://nomen.land/b/zj-27/lr-local" + (d.to ? "?to=" + d.to : "") } }, "*");
    }
    else if (d.nomen === "stub-record") { saved.push({ name: d.name, type: d.blob.type, size: d.blob.size }); ev.source.postMessage({ nomen: "stub-record-done", id: d.id, name: d.name }, "*"); }      // record.js 的替身：記下頁面存了什麼
    else if (d.nomen === "site-ctx") {
      // 網站一秒只收 20 個要求，多的回 RATE（頁面那邊的 promise 會被拒絕）
      const now = performance.now();
      f.ctxAt = f.ctxAt.filter((t) => now - t < 1000); ctxStats.calls++;
      if (f.ctxAt.length >= 20) { ctxStats.refused++; ev.source.postMessage({ nomen: "site-ctx-result", id: d.id, ok: false, code: "RATE" }, "*"); return; }
      f.ctxAt.push(now);
      let value;
      if (d.op === "get") value = f.ctx.get(d.key);
      else if (d.op === "set") f.ctx.set(d.key, d.value);
      else if (d.op === "delete") f.ctx.delete(d.key);
      else if (d.op === "all") value = Object.fromEntries(f.ctx);
      ev.source.postMessage({ nomen: "site-ctx-result", id: d.id, ok: true, value }, "*");
    }
  });
})();
