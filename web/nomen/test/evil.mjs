// 找麻煩的訪客。房間的網頁誰都能進，訊息也可以不經過網頁、自己寫程式送：什麼內容都可能來。
// 平台的規矩是連續三次超過 100 毫秒，整個房間的程式就停掉，所以「一個人能不能害到大家」要一項一項試過。e2e.mjs 會把這裡的項目一起跑（--only 惡意）。
import { rowsOf, sizeOf, wideOf } from "../code.mjs";
const layers = (n, wrap = (x) => [x]) => { let x = 1; for (let i = 0; i < n; i++) x = wrap(x); return x; };
export const hex = (n) => (n * 2654435761 >>> 0).toString(16).padStart(8, "0") + (n * 40503 + 7 >>> 0).toString(16).padStart(8, "0") + n.toString(16).padStart(8, "0");
// 每一個欄位都換成這些試一遍
export const ODD = (h) => ({ null: null, true: true, 負數: -1, 小數: 0.5, 很大: 1e308, 整數放不下: 9007199254740993, 空字: "", 長字: "x".repeat(3600), 中文: "中".repeat(1150), 都要跳脫: "\"\\".repeat(900), 零字元: "\u0000", 陣列: [], 物件: {}, 變不成字: { toString: 1 }, 變不成數: { toString: 1, valueOf: 1 }, 原型: JSON.parse('{"__proto__":{"toString":1}}'), 很多層: layers(1800), 很多層的物件: layers(600, (a) => ({ a })), "__proto__": "__proto__", constructor: "constructor", 包在陣列裡: [h], 假的長度: { length: 1e9 } });

// 內容最多的房間：40 個場景（標題、說明都寫滿中文，各有封面）、最大的一個 800 包、四份 800 包的傳到一半，共 10,900 列。回傳最大那個場景的包
export function crowded(H, { scenes = 40, jobs = 4 } = {}) {
  const text = "0123456789".repeat(400), about = "這是一個很長的說明，寫滿一百六十個字。".repeat(9), title = "很長的標題寫滿八十個字".repeat(8).slice(0, 80), all = (list) => { H.sql("BEGIN"); for (const x of list) H.sql(...x); H.sql("COMMIT"); };
  const put = (h, n, k = rowsOf(n)) => Array.from({ length: k }, (_, s) => ["INSERT OR IGNORE INTO piece(hash, seq, data) VALUES(?, ?, ?)", h, s, text.slice(0, wideOf(sizeOf(n, s)))]);
  const scene = (id, P, first, i) => { const cover = hex(90000 + i), list = JSON.stringify({ format: 2, seconds: 30, first, pieces: P.map(([h, n], j) => [0, j, j * 3, h, n]), shots: Array.from({ length: 60 }, (_, j) => ({ name: "shot " + j, from: j, to: j + 1 })) }); all([...put(cover, 25000), ...P.flatMap(([h, n]) => put(h, n)), ["INSERT INTO scene(id, title, list, meta, bytes, ord, at) VALUES(?, ?, ?, ?, ?, ?, ?)", id, title, list, JSON.stringify({ about, cover, x_cover: 25000, x_sec: 30, x_key: hex(5000 + i) }), 1e6, i, 1.7e12 + i], ...[...P, [cover]].map(([h]) => ["INSERT OR IGNORE INTO uses(scene, hash) VALUES(?, ?)", id, h])]); };
  const big = Array.from({ length: 800 }, (_, i) => [hex(i + 1), 28000]); scene("big", big, 48, 0); for (let i = 1; i < scenes; i++) scene("s" + i, [[hex(2000 + i), 60000]], 1, i);
  for (let j = 0; j < jobs; j++) { const P = Array.from({ length: 800 }, (_, i) => [hex(20000 + j * 1000 + i), 3000 + (i % 7) * 900]); all([["INSERT INTO x_job(id, k, title, list, meta, pieces, bytes, at) VALUES(?, ?, ?, '{}', '{}', ?, 7, ?)", "job" + j, hex(700 + j), title, JSON.stringify(P), Date.now()], ...P.slice(0, 400).flatMap(([h, n]) => put(h, n, 1))]); } return big;
}

export default ({ add, ok, wait, until, inRoom, inBrowser, talker, tiny, temp, clean, scene, sendScene, text, card, playing }) => {
  const calm = (H) => { ok(H.serverState === "up", "房間的程式被停掉了"); clean(H); }, first = (H) => H.sql("SELECT hash FROM uses ORDER BY hash LIMIT 1")[0].hash;

  add("惡意：一個人連送二十則很多層的，房間不會停", () => inRoom(async (H) => {      // 平台把一千九百層的陣列變成文字要一百多毫秒：以前連送三則整個房間就停了
    await sendScene(H, scene("blender"), { fast: true }); const { b } = talker(H, "bad", {}), h = first(H), D = layers(1900); await H.idle(); const kinds = [{ op: "get", r: [[h, 0, 1]], q: D }, { op: "x", q: D }, { op: D }, { op: "cam", id: "blender", k: "a", d: D }, { op: "cam", id: "blender", k: "b", d: { a: layers(1800) } }, { op: "open", id: D }, { op: "get", r: D }, { op: "get", r: [[layers(600), layers(600), layers(600)]] }, { op: "cams", id: "blender", from: D }, D];
    for (const m of kinds) { for (let i = 0; i < 20; i++) b.send(m); await H.idle(); H.ahead += 5100; } calm(H); ok(!H.sql("SELECT 1 FROM x_cam").length, "很多層的鏡頭也存了"); const g = talker(H, "good", {}); ok((await g.say({ op: "open", id: "blender" })).some((m) => m.t === "end"), "別人打不開場景");
  }));

  add("惡意：每一個欄位都換成奇怪的東西，不會出錯，也不會拖累別人", () => inRoom(async (H) => {      // 以前送一則就會讓伺服器以為自己壞了：把記得的東西丟掉、接下來十二則都只做最少的，別人一次只收得到一列
    await sendScene(H, scene("blender"), { fast: true }); const h = first(H), O = ODD(h), { b } = talker(H, "bad", {}), g = talker(H, "good", {}), rows = Math.min(5, H.sql("SELECT COUNT(*) AS n FROM piece WHERE hash = ?", h)[0].n), wrong = []; await H.idle();
    const base = { open: { id: "blender", from: 0 }, get: { r: [[h, 0, 5]] }, cams: { id: "blender", from: 0 }, cam: { id: "blender", k: "c1", d: { a: 1 } }, uncam: { id: "blender", k: "c1" }, up: { k: h, c: [h, 1] }, dir: { k: h, i: 0, of: 1, d: "{}" }, put: { k: h, r: [[0, 0, "x"]] }, more: { k: h }, drop: { k: h }, del: { id: "blender" }, top: { id: "blender" }, room: {} };
    let k = 0; const send = async (what, m) => { b.clear(); if (typeof m === "string" && m[0] === "!") b.raw(m.slice(1)); else b.send(m); H.ahead += 400; await H.idle(); const f = H.faults.length + H.logs.length; if (f > k) { k = f; wrong.push(`${what}：${(H.faults.at(-1) || {}).detail || H.logs.at(-1)}`); } if (b.msgs().some((x) => x.q !== undefined && !Number.isSafeInteger(x.q))) wrong.push(`${what}：編號原樣送回來`); const n = (await g.say({ op: "get", r: [[h, 0, 5]] })).reduce((a, x) => a + (x.r || []).length, 0); if (n < rows) wrong.push(`${what}：別人只收到 ${n} 列`); };
    for (const [n, v] of Object.entries(O)) { await send("整則是" + n, v); await send("op 是" + n, { op: v }); await send("q 是" + n, { op: "open", id: "blender", q: v }); } for (const [op, B] of Object.entries(base)) for (const f of Object.keys(B)) { for (const [n, v] of Object.entries(O)) await send(`${op} 的 ${f} 是${n}`, { op, ...B, [f]: v }); const c = { op, ...B }; delete c[f]; await send(`${op} 沒有 ${f}`, c); } for (const i of [0, 1, 2]) for (const [n, v] of Object.entries(O)) { const r = [h, 0, 5]; r[i] = v; await send(`get 第 ${i} 格是${n}`, { op: "get", r: [r] }); }
    for (const t of ['{"op":"get","r":[["' + h + '",1e999,-1e999]],"q":1e999}', '{"op":"open","id":"blender","from":1e999,"q":3}', '{"op":"cam","id":"blender","k":"z","d":{"t":1e999},"q":4}', '{"op":"get","op":"del","id":"blender","q":5}', "[]", "0", '""']) await send(t, "!" + t);      // 瀏覽器寫不出來的 JSON：無限大、同一個欄位寫兩次
    ok(!wrong.length, `${wrong.length} 種有問題：${wrong.slice(0, 6).join("；")}`); ok(H.sql("SELECT 1 FROM scene WHERE id = 'blender'").length === 1, "場景不見了"); calm(H);
  }));

  add("惡意：存鏡頭不能把別人的擠掉，也不能一直寫大", () => inRoom(async (H) => {      // 以前隨便一個場景代號都能存：換著代號一直存，五分鐘就能把所有人存的鏡頭都擠掉
    await sendScene(H, scene("blender"), { fast: true }); const good = talker(H, "good", {}), bad = talker(H, "bad", {}), save = async (g, id, k) => (await g.say({ op: "cam", id, k, d: { name: k, pic: "x".repeat(3000) } })).at(-1), mine = (who) => H.sql("SELECT COUNT(*) AS n FROM x_cam WHERE who = ?", who)[0].n; for (const k of ["a1", "a2", "a3"]) ok((await save(good, "blender", k)).t === "ok", "存不了鏡頭");
    for (let i = 0; i < 30; i++) ok((await save(bad, "nowhere" + i, "b" + i)).t === "no", "不存在的場景也存得進去"); ok(!mine("bad"), "資料庫裡有不存在的場景的鏡頭"); H.sql("BEGIN"); for (let i = 0; i < 1300; i++) H.sql("INSERT INTO x_cam(who, scene, k, data, at) VALUES(?, ?, ?, '{}', ?)", i < 1100 ? "bad" : "u" + i % 40, i < 60 ? "gone" + i : "blender", "o" + i, Date.now() + i); H.sql("COMMIT");      // 以前的版本已經讓一個人存了很多
    for (let i = 0; i < 12; i++) { ok((await save(bad, "blender", "n" + i)).t === "no" && (await save(good, "blender", "a" + (4 + i))).t === "ok", "滿了以後，別人存不進去"); } const n = H.sql("SELECT COUNT(*) AS n FROM x_cam")[0].n; ok(n <= 1200, `鏡頭一共 ${n} 個，超過 1200`); ok(mine("good") === 15, `別人的鏡頭被擠掉了，只剩 ${mine("good")} 個`); ok(!H.sql("SELECT 1 FROM x_cam WHERE scene LIKE 'gone%'").length, "滿了應該先丟已經沒有場景的"); ok((await good.say({ op: "cams", id: "blender" })).filter((m) => m.t === "cam").length === 15, "讀回來的鏡頭少了");
    H.sql("DELETE FROM x_cam WHERE who = 'bad'"); H.sql("BEGIN"); for (let i = 0; i < 260; i++) H.sql("INSERT INTO x_cam(who, scene, k, data, at) VALUES('bad', ?, ?, '{}', ?)", "s" + i, "p" + i, i); H.sql("COMMIT"); ok((await save(bad, "blender", "last")).t === "ok" && mine("bad") <= 200, `一個人存了 ${mine("bad")} 個`); calm(H);
  }));

  add("惡意：四十個場景，標題和說明都寫滿，一樣進得了大廳", () => inRoom(async (H) => {      // 平台一次最多送 64 KiB，超過就整次不算：以前清單有 75 KB，誰都進不來，也沒有人知道為什麼
    { const b = talker(H, "first", {}); await H.idle(); b.b.leave(); await H.idle(); } crowded(H, { jobs: 0 }); await H.restart(); const see = async (g) => { const M = g.b.msgs().filter((m) => m.t === "cat"); ok(M.length && M.length === M[0].of, "沒有收到完整的清單"); return M.flatMap((m) => JSON.parse(m.j)); };
    for (let i = 0; i < 14; i++) { const b = talker(H, "warm" + i, {}); await H.idle(); b.b.leave(); await H.idle(); } const g = talker(H, "v", {}); await H.idle(); ok(g.b.msgs()[0]?.t === "hi", "進不了場"); const L = await see(g); ok(L.length === 40, `清單只有 ${L.length} 個`); ok(L.every((s) => s.title.length === 80 && s.about.length > 30), "標題或說明被切掉太多"); ok(g.b.msgs().some((m) => m.f), "沒有順便送封面");
    const o = talker(H, "owner", { operator: true }); await H.idle(); g.b.clear(); ok((await o.say({ op: "top", id: "s7" })).some((m) => m.t === "ok"), "排不到前面"); await o.say({ op: "room" }); ok((await see(g))[0].id === "s7", "別人沒有收到新的清單"); calm(H);
  }));

  add("惡意：清單換了，剛好有人在收場景，兩邊都收得到", () => inRoom(async (H) => {      // 收場景一次就是 64 KiB，再加上告訴大家的清單就超過了：兩樣都不見
    { const b = talker(H, "first", {}); await H.idle(); b.b.leave(); await H.idle(); } const big = crowded(H, { scenes: 20, jobs: 0 }); await H.restart(); const w = talker(H, "w", {}), g = talker(H, "v", {}), G = []; await H.idle();      // 清單的卡片一次只補幾張：前面幾次都還沒補完，補完了要告訴大家
    for (let i = 0; i < 12; i++) G.push((await g.say({ op: "get", r: big.slice(20 + i * 5, 25 + i * 5).map(([h]) => [h, 0, 9]) })).reduce((a, m) => a + (m.r || []).length, 0)); ok(G.every((n) => n >= 8), "收場景的人沒收到：" + G); await g.say({ op: "get", r: [[big[0][0], 0, 1]] });
    const M = w.b.msgs().filter((m) => m.t === "cat"), last = M.slice(M.findLastIndex((m) => !m.k)); ok(last.length === last[0].of && last.flatMap((m) => JSON.parse(m.j)).length === 20, "在大廳的人沒有收到補齊的清單"); calm(H);
  }));

  add("協定：以前的版本放的大目錄，連開很多次也不會超時", () => inRoom(async (H) => {      // 以前的版本沒有先把中文寫成 \\u：每打開一次就要從頭看過十幾萬個字，平台上兩百毫秒，有人連點三下房間就停了
    await sendScene(H, scene("blender"), { fast: true }); const L = JSON.parse(H.sql("SELECT list FROM scene")[0].list), big = JSON.stringify({ ...L, shots: Array.from({ length: 3600 }, (_, i) => ({ name: `鏡頭「${i}」\"😀`, from: i, to: i + 1 })) }); ok(big.length > 1e5 && Buffer.byteLength(big) > big.length + 1e4, "目錄不夠大"); H.sql("INSERT INTO scene(id, title, list, meta, bytes, ord, at) SELECT 'old', '以前放的', ?, meta, bytes, 9, at FROM scene WHERE id = 'blender'", big); H.sql("INSERT INTO uses(scene, hash) SELECT 'old', hash FROM uses WHERE scene = 'blender'"); await H.restart();
    const g = talker(H, "v", {}), n0 = H.calls.length; for (let r = 0; r < 4; r++) { const parts = []; for (let from = 0, of = 1; from < of;) { const M = await g.say({ op: "open", id: "old", from }), P = M.filter((m) => m.t === "list"); ok(P.length && P[0].k === from, "目錄接不下去"); for (const m of P) { parts[m.k] = m.d; of = m.of; from = m.k + 1; } } ok(JSON.stringify(JSON.parse(parts.join(""))) === big, "拿到的目錄不一樣"); } calm(H); const w = Math.max(...H.calls.slice(n0).map((c) => c.work)); ok(w < 70, `最慢的一則 ${w} 毫秒`);
  }));
  add("協定：資料庫快滿了，放不下的一開始就說，滿了也一樣進得來、刪得掉", () => inRoom(async (H) => {      // 以前只數場景的列，不算目錄和鏡頭：收到一半資料庫就滿了，之後每一則都出錯，頁面一直重試
    await sendScene(H, scene("blender"), { fast: true }); const text = "0123456789".repeat(400), put = (n, sql, f) => { H.sql("BEGIN"); for (let i = 0; i < n; i++) H.sql(sql, ...f(i)); H.sql("COMMIT"); }, pages = () => H.sql("SELECT page_count - freelist_count AS n FROM pragma_page_count(), pragma_freelist_count()")[0].n;
    put(30, "INSERT INTO scene(id, title, list, meta, bytes, ord, at) VALUES(?, 'x', ?, '{}', 1, ?, ?)", (i) => ["s" + i, JSON.stringify({ x: text.repeat(29) }), i + 1, i]); put(1200, "INSERT INTO x_cam(who, scene, k, data, at) VALUES('u' || ?, 'blender', 'c', ?, ?)", (i) => [i, JSON.stringify({ x: text.slice(0, 3800) }), i]); const n = Math.max(0, 12640 - pages()); put(n, "INSERT INTO piece(hash, seq, data) VALUES('f00000000000000000000000', ?, ?)", (i) => [i, text]); H.sql("INSERT INTO uses(scene, hash) VALUES('s1', 'f00000000000000000000000')"); await H.restart(); ok(H.sql("SELECT COUNT(*) AS n FROM piece")[0].n < 10600, "這一項要列數還沒滿、資料庫先滿"); const F = temp("full.i2m", tiny("full", "放不下的", [960000]));
    let why = ""; await sendScene(H, F, { fast: true }).catch((e) => { why = e.message; }); ok(why === "FULL", "放不下的也開始收：" + why); clean(H);
    H.sql("DELETE FROM x_card"); try { for (let i = 0; ; i++) H.sql("INSERT INTO piece(hash, seq, data) VALUES('f00000000000000000000000', ?, ?)", 20000 + i, text.slice(0, i % 2 ? 4000 : 10)); } catch { /* 真的滿了 */ } await H.restart(); const g = talker(H, "v", {}), o = talker(H, "owner", { operator: true }); await H.idle(); ok(g.b.msgs()[0]?.t === "hi", "滿了就進不來"); ok((await g.say({ op: "open", id: "blender" })).some((m) => m.t === "d"), "滿了就打不開場景");
    H.logs.length = 0; ok((await o.say({ op: "del", id: "s1" })).at(-1).t === "ok", "滿了就刪不掉"); for (let i = 0; i < 400 && (await o.say({ op: "room" })).at(-1).tidy; i++); await sendScene(H, F, { fast: true }); clean(H);
  }));
  add("惡意：進場的那一則掉了，再問一次就有", () => inRoom(async (H) => {
    await sendScene(H, scene("blender"), { fast: true }); const { b } = talker(H, "v", {}); await H.idle(); b.clear(); b.send({ op: "hi" }); await H.idle(); const M = b.msgs(); ok(M[0]?.t === "hi" && M[0].sent.length === 1 && M.some((m) => m.t === "cat" && JSON.parse(m.j)[0].id === "blender"), "問了沒有回答：" + JSON.stringify(M).slice(0, 200)); ok(!M[0].jobs, "一般訪客看到了上傳的事"); calm(H);
  }));
  inBrowser("惡意：進場的那一則掉了，不會一直停在「正在進場」", ["blender"], async ({ H, visit }) => {      // 房間的程式剛好那一次被平台停掉：以前這一頁永遠進不了大廳，也不會說為什麼
    H.lose = { op: "onPlayerJoin", n: 1 }; const p = await visit(), r = p.room(); await until(() => r.evaluate(() => document.querySelectorAll(".card").length === 1), "進了大廳", 40000); H.lose = null; await card(r, "Blender 來回"); await playing(r); calm(H);
  });
};
