// 很多人同時來（server.js「人多的時候」）。名字都是「人多」開頭；用法和 e2e.mjs 一樣，--only 人多 只跑這些。
//   等多久、丟幾則、有沒有人被斷線：用假的時鐘算（crowd.mjs，另外開一個行程）。說好的順序和格式：對本機的房間說話。畫面上的字：真的瀏覽器。
import fs from "node:fs"; import path from "node:path"; import { spawn } from "node:child_process"; import { fileURLToPath } from "node:url"; import { createBot } from "./roomhost.mjs"; import { rowsOf } from "../code.mjs";

export default ({ add, ok, wait, until, inRoom, inBrowser, talker, temp, clean, scene, sendScene, text, card, playing, DIR }) => {
  const simulate = (dir, db, ...a) => new Promise((yes, no) => { const c = spawn(process.execPath, ["--no-warnings", "--experimental-vm-modules", fileURLToPath(new URL("./crowd.mjs", import.meta.url)), dir, "--page", DIR, "--db", db, "--json", ...a], { stdio: ["ignore", "pipe", "inherit"] }); let s = ""; c.stdout.on("data", (d) => { s += d; }); c.on("exit", (e) => e ? no(new Error("crowd.mjs 沒有跑完")) : yes(JSON.parse(s))); });
  const crowded = (name, a, f, dir = () => DIR) => add(`人多：${name}`, async () => { const db = temp("crowd.db", ""), at = dir(); try { await inRoom((H) => sendScene(H, scene("ruins"), { fast: true }), { dbFile: db }); await f(await simulate(at, db, "--scene", "ruins", ...a)); } finally { if (at !== DIR) fs.rmSync(at, { recursive: true, force: true }); for (const x of ["", "-wal", "-shm"]) fs.rmSync(db + x, { force: true }); } }), sec = (ms) => (ms / 1000).toFixed(1) + " 秒";
  const fine = (r) => { ok(!r.errors.length, `有人看到錯誤：${r.errors[0]}`); ok(!r.states.length, `有人被斷線：${r.states}`); ok(!r.T.faults.length, `房間的程式出錯：${r.T.faults[0]}`); };

  // 平台不讓換掉它數字數的那一步（server.js 的 send）：每一則貴好幾倍，但是一樣要裝滿。以前跑到 35 毫秒就先送前面的，後面的下一則再要，名額就不夠用了
  crowded("平台數字數變慢了，一個人的第一眼也只多半秒", ["--n", "1"], (r) => { fine(r); ok(r.first[1] < 2000 && r.all[1] < 18000, `第一眼 ${sec(r.first[1])}、全部 ${sec(r.all[1])}`); }, () => { const d = temp("plain", ""); fs.rmSync(d); fs.mkdirSync(d); const s = fs.readFileSync(path.join(DIR, "server.js"), "utf8"), cut = s.replace("RegExp.prototype.exec = none; RegExp.prototype.exec = exec; return true;", "return false;"); ok(cut !== s, "server.js 裡找不到那一步"); fs.writeFileSync(path.join(d, "server.js"), cut); return d; });
  crowded("一個人看，不必排隊", ["--n", "1"], (r) => { fine(r); ok(r.first[1] < 1500 && r.all[1] < 17500, `第一眼 ${sec(r.first[1])}、全部 ${sec(r.all[1])}`); ok(!r.off.length, "一個人也要排隊"); });
  crowded("五十個人十秒內進來看同一個場景，第一眼不超過三秒，沒有一則被丟掉", ["--n", "50", "--limit", "24", "--seed", "1"], (r) => { fine(r); ok(!r.noFirst && r.first[1] < 3000, `第一眼最慢 ${sec(r.first[1])}，還有 ${r.noFirst} 個人沒看到`); ok(!r.T.lost, `丟了 ${r.T.lost} 則`); });
  // 手機切到背景、那一刻斷線：房間不會知道，只是再也沒有聲音。以前他們佔著位子三秒，房裡又沒有別的訊息推著隊伍走，後面的人要等到自己的期限（五秒多）
  for (const [n, k, most] of [[12, 5, 3000], [30, 8, 5000]]) crowded(`${n} 個人同時點，其中 ${k} 個點完就不見，其他人的第一眼不超過 ${most / 1000} 秒`, ["--n", String(n), "--freeze", String(k), "--span", "0.8", "--think", "0.6", "--limit", "14", "--seed", "3"], (r) => { fine(r); ok(!r.noFirst && r.first[1] < most, `第一眼最慢 ${sec(r.first[1])}，還有 ${r.noFirst} 個人沒看到`); });
  crowded("一百二十個人有看有走、斷線、換場景，沒有人因為送太快被關掉", ["--n", "120", "--how", "mixed", "--limit", "40"], (r) => { fine(r); ok(!r.T.rate, `${r.T.rate} 個人送太快被斷線`); ok(r.lobby[1] < 3500, `大廳最慢 ${sec(r.lobby[1])}`); });

  // 《遺跡》的目錄，和收一則最大的
  const opened = (a) => a.find((m) => m.t === "end"), listOf = (a) => JSON.parse(a.filter((m) => m.t === "list").map((m) => m.d).join("")), some = (L, k) => L.pieces.slice(k, k + 6).map((p) => [p[3], 0, Math.min(40, rowsOf(p[4]))]);
  add("人多：同一份內容第二個人要，不再讀資料庫；換了內容就重讀", () => inRoom(async (H) => {
    await sendScene(H, scene("ruins"), { fast: true }); const a = talker(H, "a", {}), b = talker(H, "b", {}); for (let i = 0; i < 6; i++) await a.say({ op: "hi" }); const L = listOf(await a.say({ op: "open", id: "ruins" })), R = some(L, 0), one = await a.say({ op: "get", r: R }), q1 = H.calls.at(-1).queries, two = await b.say({ op: "get", r: R }), q2 = H.calls.at(-1).queries;
    ok(q1 > 0 && q2 === 0, `第一個人查了 ${q1} 次，第二個人又查了 ${q2} 次`); const flat = (x) => x.flatMap((m) => m.d || "").join(""); ok(flat(one).length > 3e4 && flat(one) === flat(two), `兩個人拿到的不一樣：${flat(one).length}、${flat(two).length} 個字`); const o = talker(H, "owner", { operator: true }); await o.say({ op: "del", id: "ruins" }); ok(!flat(await b.say({ op: "get", r: R })), "刪掉的場景還拿得到"); clean(H);
  }));
  add("人多：第一眼像看診叫號，先來的先叫，走掉的跳過；以前的頁面照樣馬上有", () => inRoom(async (H) => {
    await sendScene(H, scene("ruins"), { fast: true }); const T = Array.from({ length: 9 }, (_, i) => talker(H, "p" + i, {})), E = []; await H.idle(); for (const t of T) E.push(opened(await t.say({ op: "open", id: "ruins", p: 1 }))); const first = E.findIndex((e) => e.w > 0); ok(first > 2 && first < 7 && E.slice(first).every((e) => e.w > 0), "排隊的不對：" + E.map((e) => e.w || 0)); ok(E.slice(first).every((e, i, A) => !i || e.w > A[i - 1].w), "後來的人說的時間沒有比較久：" + E.map((e) => e.w || 0));
    const called = () => T.map((t, i) => t.b.msgs("go").some((m) => !m.o) ? i : -1).filter((i) => i >= first), calm = (a) => a.w === undefined && a.m === undefined && a.o === undefined, old = talker(H, "old", {}), o = await old.say({ op: "open", id: "ruins" }), L = listOf(o); ok(calm(opened(o)), "以前的頁面看不懂這幾格：" + JSON.stringify(opened(o)));
    T[first + 1].b.leave(); for (let i = 0; i < first; i++) { T[i].b.leave(); const g = await old.say({ op: "get", r: some(L, 40) }); ok(g.at(-1).e === 1 && calm(g.at(-1)) && g.some((m) => m.r && m.r.length), "以前的頁面沒有馬上拿到"); } const C = called(); ok(C.length > 1 && C[0] === first && C[1] === first + 2 && C.every((x, i) => !i || x > C[i - 1]), `叫的順序不對：${C}（從第 ${first} 個開始排，第 ${first + 1} 個走了）`);
    const last = T.at(-1), g = await last.say({ op: "get", p: 1, r: some(L, 0) }); ok(g.some((m) => m.r && m.r.length), "還沒叫到就自己來的，也要給"); clean(H);
  }));
  add("人多：叫到了不來的人，位子讓給下一個；等得比說的久就來問，還沒輪到只說再等多久", () => inRoom(async (H) => {
    await sendScene(H, scene("ruins"), { fast: true }); const T = Array.from({ length: 9 }, (_, i) => talker(H, "p" + i, {})), E = []; let L = null; await H.idle(); for (const t of T) { const a = await t.say({ op: "open", id: "ruins", p: 1 }); L = L || listOf(a); E.push(opened(a)); } const first = E.findIndex((e) => e.w > 0), last = T.at(-1), full = (a) => a.some((m) => m.r && m.r.length), called = () => T.map((t, i) => t.b.msgs("go").some((m) => !m.o) ? i : -1).filter((i) => i >= first);
    for (let i = 0; i < first; i++) ok(full(await T[i].say({ op: "get", p: 1, r: some(L, 0) })), "輪到的人沒有拿到"); const no = await last.say({ op: "get", p: 1, w: 1, r: some(L, 0) }); ok(!full(no) && opened(no).w > 0 && !called().length, `前面的人正在收，還沒輪到就來問，要說再等多久：${JSON.stringify(opened(no))}，叫了 ${called()}`);
    await wait(1200); const yes = await last.say({ op: "get", p: 1, w: 1, r: some(L, 0) }); await H.idle(); ok(full(yes), "前面的人都沒有聲音了、房裡又安靜，來問的人還是拿不到"); ok(called().length > 1 && called()[0] === first, `前面的人一秒沒有聲音，位子還是沒有讓出來：只叫了 ${called()}`); clean(H);
  }));
  // 一直切換場景的人、壞掉的頁面：每次打開都坐下，還沒叫到就來拿。以前三秒每次重新算起，五個人就佔住全部的位子
  add("人多：有人一直重新打開，三秒以後就不算他佔位子，後來的人不必等", () => inRoom(async (H) => {
    await sendScene(H, scene("ruins"), { fast: true }); const T = [], again = async (t) => { const e = opened(await t.say({ op: "open", id: "ruins", p: 1 })); await t.say({ op: "get", p: 1, r: [] }); return e; }; let full = false; await H.idle(); const t0 = Date.now(); while (!full && T.length < 9) { T.push(talker(H, "p" + T.length, {})); full = (await again(T.at(-1))).w > 0; } ok(full && T.length > 3, `坐了 ${T.length} 個人，位子還沒有滿`);
    while (Date.now() - t0 < 3600) { await wait(150); for (const t of T) await again(t); } const e = opened(await talker(H, "new", {}).say({ op: "open", id: "ruins", p: 1 })); ok(!e.w, `${T.length} 個人一直重新打開，後來的人要排隊：${JSON.stringify(e)}`); clean(H);
  }));
  add("人多：同一個人開第二個分頁，舊的那一頁晚一點才離開，新的那一頁的號碼還在", () => inRoom(async (H) => {
    await sendScene(H, scene("ruins"), { fast: true }); const T = Array.from({ length: 6 }, (_, i) => talker(H, "p" + i, {})); await H.idle(); for (const t of T) await t.say({ op: "open", id: "ruins", p: 1 }); const old = talker(H, "me", {}); await H.idle(); H.held = []; const mine = talker(H, "me", {}); await H.idle(); ok(H.held.length === 1, "舊的那一頁沒有被換掉"); ok(opened(await mine.say({ op: "open", id: "ruins", p: 1 })).w > 0, "應該要排隊");
    for (const f of H.held) f(); H.held = null; await H.idle(); for (const t of T) t.b.leave(); await H.idle(); ok(mine.b.msgs("go").some((m) => !m.o), "舊的那一頁離開，新的那一頁排的號碼就不見了，沒有人叫他"); ok(!old.b.msgs("go").length, "叫到舊的那一頁去了"); clean(H);
  }));
  add("人多：其餘的內容慢慢來，叫人的那一則不會讓回答超過 64 KiB", () => inRoom(async (H) => {
    await sendScene(H, scene("ruins"), { fast: true }); const T = Array.from({ length: 40 }, (_, i) => talker(H, "p" + i, {})), L = listOf(await T[0].say({ op: "open", id: "ruins" })), slow = []; for (let k = 0; k < 2; k++) for (const [i, t] of T.entries()) { const a = (await t.say({ op: "get", p: 3, r: some(L, 40 + (i % 5) * 6) })).at(-1); ok(a.e === 1, "沒有回答"); if (k && a.m) slow.push(a); } ok(slow.length > 30 && slow.every((a) => a.m >= 1 && a.m <= 8), `四十個人在收，還是叫大家一口氣要：${JSON.stringify(slow.slice(0, 3))}`);
    for (const t of T.slice(0, 20)) await t.say({ op: "open", id: "ruins", p: 1 }); for (let i = 0; i < 20; i++) { if (i % 2) T[i].b.leave(); await T[20 + i].say({ op: "get", p: 3, r: L.pieces.slice(40 + i, 56 + i).map((p) => [p[3], 0, 40]) }); } ok(!H.violations.length, JSON.stringify(H.violations.slice(0, 2))); clean(H);
  }));
  add("人多：同時來的訊息太多，平台會丟掉；丟了再問一次就有", () => inRoom(async (H) => {      // 測的是本機的房間照不照平台的規則（房間的程式不會知道有這幾則）
    await sendScene(H, scene("blender"), { fast: true }); const B = Array.from({ length: 6 }, (_, i) => createBot(H, "b" + i, {})); for (const b of B) b.hello(); await H.idle(); for (let i = 0; i < 18; i++) for (const b of B) b.send({ op: "hi", q: i + 1 }); await H.idle(); const lost = H.stats.lost; ok(lost > 20 && lost <= 6 * 18 - 64 && H.faults.filter((f) => f.code === "QUEUE").length === lost, `丟了 ${lost} 則`); H.ahead += 6000; B[5].clear(); B[5].send({ op: "hi", q: 99 }); await H.idle(); ok(B[5].msgs("hi").length === 1, "再問也沒有");
  }));

  inBrowser("人多：手指在大廳捲過卡片，不會替他排一個號碼；真的點下去才去要", ["ruins", "blender"], async ({ H, visit }) => {      // 排了不來的號碼會佔住位子。大廳安靜的時候沒有別的訊息推著隊伍走，後面真的要看的人就白等
    const opens = () => [...new Set(H.calls.flatMap((c) => (/"op":"open","id":"([\w-]+)"/.exec(c.tag || "") || []).slice(1)))].join("、"), p = await visit("", { w: 390, h: 844, touch: true }), r = p.room(); await r.waitForSelector(".card img:not([hidden])");
    await r.evaluate(() => { for (const c of document.querySelectorAll(".card")) for (const t of ["pointerdown", "pointercancel"]) c.dispatchEvent(new PointerEvent(t, { pointerType: "touch", isPrimary: true, bubbles: true })); }); await wait(700); await H.idle(); ok(!opens(), `捲了一下就去要了 ${opens()}`); await r.tap('.card:has(.name:text-is("Blender 來回"))'); await playing(r); ok(opens() === "blender", `點了一個，要了 ${opens()}`); clean(H);
  });
  inBrowser("人多：還在排隊就打不開的話，不再說快輪到你了", ["ruins"], async ({ H, visit }) => {      // 例如瀏覽器開不了 WebGL 2。以前兩句話一起留在畫面上，會以為等一下就好
    H.real = false; const B = Array.from({ length: 45 }, (_, i) => createBot(H, "b" + i, {})); for (const b of B) { b.hello(); b.send({ op: "open", id: "ruins", p: 1 }); await H.idle(); } H.real = true;
    const p = await visit(); await p.context().addInitScript(() => { const get = HTMLCanvasElement.prototype.getContext; HTMLCanvasElement.prototype.getContext = function (k, ...a) { return k === "webgl2" ? null : get.call(this, k, ...a); }; }); await p.reload(); const r = await until(() => p.room(), "重新進來"); await r.waitForSelector(".card img:not([hidden])"); await card(r, "遺跡裡的早晨"); await until(() => r.evaluate(() => marks.list && !document.querySelector("#fail").hidden), "說打不開"); await wait(1300); const s = await text(r, "#note span"); ok(!s, `打不開了，還說「${s}」`); p.errs = []; clean(H, ["QUEUE"]);
  });
  inBrowser("人多的時候，說大約要等幾秒；輪到了就開始", ["ruins"], async ({ H, visit }) => {
    H.real = false; const B = Array.from({ length: 45 }, (_, i) => createBot(H, "b" + i, {})); for (const b of B) { b.hello(); b.send({ op: "open", id: "ruins", p: 1 }); await H.idle(); } H.real = true;      // 四十五個人點了就不動：排在前面的
    const sizes = [["手機直", 390, 844], ["手機橫", 844, 390], ["", 1280, 800]]; for (const [n, w, h] of sizes) {
      const p = await visit("", { w, h, touch: !!n }), r = p.room(); await r.waitForSelector(".card img:not([hidden])"); await card(r, "遺跡裡的早晨"); await until(async () => /大約再等 \d+ 秒/.test(await text(r, "#note span")), n + "說要等幾秒", 6000); await p.shot("人多" + n); ok(!(await r.evaluate(() => window.scene)), "還在排隊就開始了");
      const over = await r.evaluate(() => { const box = (e) => { const g = document.createRange(); g.selectNodeContents(e); return g.getBoundingClientRect(); }, a = document.querySelector("#note").getBoundingClientRect(); return ["#big", "#load .bar", "#load p", "#load progress", "#home"].filter((q) => { const e = document.querySelector(q); if (!e) return false; const b = box(e); return b.width && a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom; }).join("、"); }); ok(!over, `${n}：蓋住 ${over}`); if (n) { await p.context().close(); continue; }
      for (const b of B) b.leave(); await playing(r); await until(async () => !(await text(r, "#note span")), "輪到了就收起來"); ok(await r.evaluate(() => marks.first > 0), "沒有第一眼");
    } clean(H, ["QUEUE"]);
  });
};
