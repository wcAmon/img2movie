// 房間的程式（Nomen Land 跑的 server.js）：場景的內容全部存在房間的資料庫，訪客要看才一塊一塊送；屋主在大廳上傳新的場景，不必換版本。
//   平台的規矩：一次只跑一個 callback；一個 callback 工作 100 毫秒、50 個查詢、送出 288 則／64 KiB；頁面來的訊息一則 4 KiB、任何 5 秒內 20 則。
//   換版本、退回舊版本都在同一個資料庫上重跑 onStart：這裡只新增表，不改、不清。記憶體隨時會沒有，所以要緊的東西都在資料庫裡。
// @code ← 匯出時換成 code.mjs（文字編碼、雜湊）

const MOST = { rows: 11000, scenes: 40, pieces: 1200, piece: 2 << 20, list: 200000, jobs: 4, cams: 18, camsAll: 1200 };      // rows：資料庫上限 50 MB，一列大約 4.1 KB，留一點給鏡頭
const KEEP = 14 * 86400000, PART = 3900, LEND = 36, MARKS = 80;                                       // 傳到一半的留幾天；文字一段幾個字；一次分幾列去傳；一句 SQL 幾個參數
const SCHEMA = [
  "CREATE TABLE IF NOT EXISTS engine(hash TEXT PRIMARY KEY, bytes INTEGER, data TEXT, at INTEGER)",                              // 和自己架的網站同一套表；房間的引擎在套件裡，這張表是空的
  "CREATE TABLE IF NOT EXISTS scene(id TEXT PRIMARY KEY, title TEXT, list TEXT, meta TEXT, bytes INTEGER, ord INTEGER, at INTEGER)",
  "CREATE TABLE IF NOT EXISTS piece(hash TEXT, seq INTEGER, data TEXT, PRIMARY KEY(hash, seq))",
  "CREATE TABLE IF NOT EXISTS uses(scene TEXT, hash TEXT, PRIMARY KEY(scene, hash))",
  "CREATE INDEX IF NOT EXISTS uses_hash ON uses(hash)",
  "CREATE TABLE IF NOT EXISTS x_job(id TEXT PRIMARY KEY, k TEXT, title TEXT, list TEXT, meta TEXT, pieces TEXT, bytes INTEGER, at INTEGER)",      // 傳到一半的場景；內容已經在 piece 裡，但沒有人看得到
  "CREATE TABLE IF NOT EXISTS x_cam(who TEXT, scene TEXT, k TEXT, data TEXT, at INTEGER, PRIMARY KEY(who, scene, k))",           // 每個人自己存的鏡頭
];
let ready = false, tidy = true, asked = 0, pace = 4;                          // pace：一次最多補核對幾列。剛開機時程式還沒跑熱，算得慢，先少算一點
const jobs = new Map(), dirs = new Map(), recent = new Map();                 // 記憶體裡的：傳到一半的場景、還沒收齊的目錄、每個人最近送來幾則

const all = async (sql, ...a) => { asked++; return (await db.prepare(sql).bind(...a).all()).results; };
const one = async (sql, ...a) => (await all(sql, ...a))[0] || null;
const batch = async (list) => { asked += list.length; return list.length ? db.batch(list) : []; };
const q = (sql, ...a) => db.prepare(sql).bind(...a), marks = (n) => "?,".repeat(n).slice(0, -1);
const cut = (list, n) => { const o = []; for (let i = 0; i < list.length; i += n) o.push(list.slice(i, i + n)); return o; };
const int = (x, a, b) => { x = Math.floor(Number(x)); return x >= a && x <= b ? x : -1; }, may = (p) => p.operator === true || p.test === true;
const bytesOf = (s) => { let n = 0; const L = s.length; for (let i = 0; i < L; i++) { const c = s.charCodeAt(i); n += c < 128 ? 1 : c < 2048 || (c & 0xf800) === 0xd800 ? 2 : 3; } return n; };
const clean = (s, most) => typeof s === "string" ? s.replace(/[\u0000-\u0009\u000b-\u001f\u007f\u202a-\u202e\u2066-\u2069]/g, "").trim().slice(0, most) : "";
const json = (s, other) => { try { return JSON.parse(s); } catch { return other; } };

async function prepare() { if (ready) return; await batch(SCHEMA.map((s) => q(s))); ready = true; }

// ── 大廳的清單 ──
async function catalogue(to, spent) {
  const S = await all("SELECT id, title, meta, bytes, at FROM scene ORDER BY ord, at DESC"), parts = [[]], pics = []; let n = 0, sum = spent;
  for (const s of S) { const m = json(s.meta, {}), e = { id: s.id, title: s.title, about: clean(m.about, 160), cover: m.cover || "", size: m.x_cover || 0, sec: m.x_sec || 0, bytes: s.bytes, at: s.at }, w = bytesOf(JSON.stringify(e)) + 1; if (n + w > 11000) { parts.push([]); n = 0; } parts[parts.length - 1].push(e); n += w; sum += w; if (e.cover) pics.push([e.cover, e.size]); }
  if (to) { const left = ALL - sum - parts.length * 110; await rows(fit(pics, left), (x) => room.sendTo(to, Object.assign(x, { f: 1 })), left); }      // 進場的這一次不花訪客的名額：順便把前面幾張封面先送過去
  parts.forEach((s, k) => { const m = { t: "cat", k, of: parts.length, s }; if (to) room.sendTo(to, m); else room.broadcast(m); });
}
async function hello(p) {
  const now = Date.now(), up = may(p), m = { t: "hi", up, sent: (recent.get(p.id) || []).map((t) => now - t).filter((a) => a < 5500) };
  if (up) { m.most = MOST.rows; m.rows = (await one("SELECT COUNT(*) AS n FROM piece")).n; m.jobs = await waiting(); } room.sendTo(p.id, m); await catalogue(p.id, bytesOf(JSON.stringify(m)) + 64);
}
// 傳到一半的有哪些、傳到哪裡。剛重開時要從資料庫數，一份大的要查幾十次：這一次數不完的先不說傳到哪裡，下一次再數
async function waiting() { const o = []; for (const r of await all("SELECT id, k, title, LENGTH(pieces) AS w FROM x_job ORDER BY at")) { const J = jobs.has(r.k) || asked + 3 + r.w / 1200 < 31 ? await jobOf(r.k) : null; o.push({ id: r.id, k: r.k, title: r.title, all: J ? J.all : 0, left: J ? J.left : 0 }); } return o; }

// ── 下載。只送正在用的包（傳到一半的別人看不到）。一個 callback 最多送 64 KiB，每一次都盡量塞滿：訪客 5 秒只能問 20 次 ──
// R：[[哪一包, 從第幾列, 幾列]…]；left：這個 callback 還能送幾個位元組
async function rows(R, say, left, last) {
  const st = []; let n = 40; for (const r of R.slice(0, 16)) { const h = r && r[0], a = int(r && r[1], 0, 1e5), k = Math.min(n, int(r && r[2], 1, 40)); if (!HASH.test(h) || a < 0 || k < 1) continue; n -= k; st.push(q("SELECT hash, seq, data FROM piece WHERE hash = ? AND seq >= ? AND seq < ? AND EXISTS (SELECT 1 FROM uses WHERE hash = piece.hash) ORDER BY seq", h, a, a + k)); }
  let r = [], d = "", sent = 0; const size = () => d.length + r.length * 40 + 48, flush = (e) => { if (r.length || e) { sent += size() + 64; say(Object.assign({ t: "d", r, d }, e)); } r = []; d = ""; };
  send: for (const a of await batch(st)) for (const x of a.results) { const w = x.data.length + 40; if (size() + w > OUT) flush(); if (sent + size() + w + 64 > left) break send; r.push([x.hash, x.seq, x.data.length]); d += x.data; }
  flush(last);
}
const get = (p, m, say) => rows(Array.isArray(m.r) ? m.r : [], say, ALL, { e: 1 });
// 這幾包（[雜湊, 位元組數]）從頭開始，left 個位元組放得下哪幾列
function fit(P, left) { const r = [], seen = new Set(), into = crate(left); for (const [h, n] of P) { if (seen.has(h) || !HASH.test(h)) continue; seen.add(h); let k = 0; while (k < rowsOf(n) && into(wideOf(sizeOf(n, k)))) k++; if (k) r.push([h, 0, k]); if (k < rowsOf(n) || r.length >= 16) break; } return r; }
// 打開一個場景：目錄、這個人存的鏡頭、第一眼的前面幾包，一次給
async function open(p, m, say) {
  const id = String(m.id), from = int(m.from || 0, 0, 1e4), [S, C] = (await batch([q("SELECT list FROM scene WHERE id = ?", id), q("SELECT k, data FROM x_cam WHERE who = ? AND scene = ? ORDER BY at LIMIT ?", p.id, id, MOST.cams)])).map((r) => r.results); if (!S.length || from < 0) return say({ t: "no", why: "NONE" });
  const L = S[0].list, of = Math.ceil(L.length / PART); let left = ALL, k = from; const out = (x) => { left -= bytesOf(JSON.stringify(x)) + 90; say(x); }; for (; k < of && k < from + 5; k++) out({ t: "list", k, of, d: L.slice(k * PART, (k + 1) * PART) });
  if (!from) { const few = C.length <= 3 ? C : []; for (const c of few) out({ t: "cam", k: c.k, d: json(c.data, null) }); if (C.length > few.length) out({ t: "cams", n: C.length }); const M = k === of && left > 6000 ? json(L, {}) : {}; if (Array.isArray(M.pieces)) await rows(fit(M.pieces.slice(0, M.first).map((x) => [x[3], x[4]]), left - 100), say, left - 100); } say({ t: "end" });
}

// ── 上傳：頁面先說這個檔的代號（目錄的雜湊），伺服器說還缺哪幾列，頁面就傳那幾列；全部到齊、雜湊都對，才一次換上去 ──
//   好幾個人可以同時傳同一個檔（各傳各的）；斷了、走了、伺服器重開，再來一次 up 就從還缺的地方接著。
async function jobOf(k) {
  if (jobs.has(k)) return jobs.get(k); const r = typeof k === "string" && HASH.test(k) ? await one("SELECT * FROM x_job WHERE k = ?", k) : null; if (!r) return null;
  const J = { id: r.id, k, title: r.title, meta: json(r.meta, {}), list: r.list, bytes: r.bytes, lent: new Map(), P: json(r.pieces, []).map(([h, n]) => ({ h, n, rows: rowsOf(n), got: new Uint8Array(rowsOf(n)), have: 0, next: 0, sha: shaNew(), ok: false, bad: 0 })) }, at = new Map(J.P.map((p) => [p.h, p]));
  for (const c of cut([...at.keys()], MARKS)) { for (const u of await all(`SELECT DISTINCT hash FROM uses WHERE hash IN (${marks(c.length)})`, ...c)) { const p = at.get(u.hash); p.ok = true; p.have = p.rows; } }      // 別的場景（或這個場景的上一版）正在用的包：不必再傳，雜湊也對過了
  for (const c of cut([...at.values()].filter((p) => !p.ok).map((p) => p.h), MARKS)) for (const x of await all(`SELECT hash, seq FROM piece WHERE hash IN (${marks(c.length)})`, ...c)) { const p = at.get(x.hash); if (x.seq < p.rows && !p.got[x.seq]) { p.got[x.seq] = 1; p.have++; } }
  J.all = J.P.reduce((a, p) => a + p.rows, 0); J.left = J.all - J.P.reduce((a, p) => a + p.have, 0); jobs.set(k, J); return J;
}
const spare = (J, who) => { let n = 0; const now = Date.now(); for (const l of J.lent.values()) if (l.who === who && l.until > now) n++; return n; };
// 分幾列給這個人傳。借出去 25 秒沒有到的，可以分給別人；快傳完的時候，閒著的人幫忙傳別人手上的（重複了也沒關係）
function give(J, who, n) {
  const now = Date.now(), r = []; let k = 0;
  for (const late of [0, 21000]) { for (let i = 0; i < J.P.length && k < n; i++) { const p = J.P[i]; if (p.have === p.rows) continue; for (let s = 0; s < p.rows && k < n; s++) { if (p.got[s]) continue; const id = i * 1024 + s, l = J.lent.get(id); if (l && (l.who === who ? l.until > now : l.until - late > now)) continue; J.lent.set(id, { who, until: now + 25000 }); const e = r[r.length - 1]; if (e && e[0] === i && e[1] + e[2] === s) e[2]++; else r.push([i, s, 1]); k++; } } if (k || J.left > 2 * LEND) break; }
  return r;
}
const state = (J, who, n) => ({ t: "ok", left: J.left, all: J.all, check: J.P.reduce((a, p) => a + (p.ok ? 0 : p.rows - p.next), 0), r: n > 0 ? give(J, who, n) : [] });

const madeOf = async (k) => (await all("SELECT id, meta FROM scene")).find((s) => json(s.meta, {}).x_key === k);      // 已經上架的場景裡，有沒有就是這個檔的
async function up(p, m, say) {
  const k = String(m.k), c = Array.isArray(m.c) && HASH.test(m.c[0]) && int(m.c[1], 1, 400000) > 0 ? [m.c[0], m.c[1]] : null; if (!HASH.test(k)) return say({ t: "no", why: "FILE" });
  const s = m.again ? null : await madeOf(k); if (s) return say({ t: "done", id: s.id, same: true }); const J = await jobOf(k); if (!J) return say({ t: "send" });
  if (c && J.meta.cover && J.P[0].h === J.meta.cover && J.P[0].have < J.P[0].rows && J.P[0].h !== c[0]) {      // 封面的縮圖是上一個人的瀏覽器做的，還沒傳完就走了：換成這個人的
    const P = J.P.map((x) => [x.h, x.n]); P[0] = c; J.meta.cover = c[0]; J.meta.x_cover = c[1]; await batch([q("UPDATE x_job SET pieces = ?, meta = ? WHERE k = ?", JSON.stringify(P), JSON.stringify(J.meta), k)]); jobs.delete(k); return up(p, m, say);
  }
  for (const [id, l] of J.lent) if (l.who === p.id) J.lent.delete(id); const x = state(J, p.id, LEND); x.n = J.P.length; say(x);
}
// 目錄：一段一段的 JSON 文字
async function dir(p, m, say) {
  const of = int(m.of, 1, 80), i = int(m.i, 0, of - 1), k = String(m.k); if (of < 0 || i < 0 || typeof m.d !== "string" || !HASH.test(k)) return say({ t: "no", why: "FILE" }); let D = dirs.get(p.id); if (!D || D.k !== k || D.of !== of) { D = { k, of, d: [] }; dirs.set(p.id, D); } D.d[i] = m.d;
  for (let j = 0; j < of; j++) if (D.d[j] === undefined) return say({ t: "part" }); dirs.delete(p.id); const why = await begin(k, json(D.d.join(""), null)); if (why) return say({ t: "no", why }); return up(p, { k, again: 1 }, say);
}
async function begin(k, D) {
  if (await jobOf(k)) return ""; if (!D || typeof D !== "object" || !D.list || typeof D.list !== "object" || !Array.isArray(D.list.pieces) || !Array.isArray(D.pieces) || !D.list.pieces.length) return "FILE"; const id = D.id, title = clean(D.title, 80).replace(/\n/g, " "), L = JSON.stringify(D.list);
  if (typeof id !== "string" || !/^[a-z0-9][a-z0-9-]{0,39}$/.test(id) || !title) return "FILE"; if (D.list.format !== 1) return "NEWER"; if (D.pieces.length > MOST.pieces || L.length > MOST.list) return "BIG"; const have = new Map(); let rows = 0, bytes = 0;
  for (const x of D.pieces) { const h = x && x[0], n = int(x && x[1], 1, 1e9); if (!HASH.test(h) || n < 0 || have.has(h)) return "FILE"; if (n > MOST.piece) return "BIG"; have.set(h, n); rows += rowsOf(n); bytes += n; } for (const x of D.list.pieces) if (!Array.isArray(x) || have.get(x[3]) !== x[4]) return "FILE"; const c = D.cover && have.has(D.cover) ? D.cover : "";
  const now = await one("SELECT (SELECT COUNT(*) FROM piece) AS rows, (SELECT COUNT(*) FROM scene WHERE id <> ?) AS scenes, (SELECT COUNT(*) FROM x_job WHERE id <> ?) AS jobs", id, id); if (now.scenes >= MOST.scenes || now.jobs >= MOST.jobs) return "MANY"; if (rows > MOST.rows) return "BIG";
  const sec = Math.max(0, Math.min(3600, Number(D.list.seconds) || 0)), old = D.about === undefined ? json(((await one("SELECT meta FROM scene WHERE id = ?", id)) || {}).meta, {}) : null, meta = { about: clean(old ? old.about : D.about, 600), cover: c, x_cover: c ? have.get(c) : 0, x_sec: sec, x_key: k }; for (const [o, J] of jobs) if (J.id === id) jobs.delete(o);      // 同一個場景的另一個檔傳到一半：這一份取代它（一樣的包都還在，會接著用）
  await batch([q("INSERT INTO x_job(id, k, title, list, meta, pieces, bytes, at) VALUES(?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT(id) DO UPDATE SET k = excluded.k, title = excluded.title, list = excluded.list, meta = excluded.meta, pieces = excluded.pieces, bytes = excluded.bytes, at = excluded.at", id, k, title, L, JSON.stringify(meta), JSON.stringify([...have]), bytes, Date.now())]);
  const J = await jobOf(k); let more = J.left; for (const [o, x] of jobs) if (o !== k) more += x.left; if (now.rows + more > MOST.rows) { jobs.delete(k); await batch([q("DELETE FROM x_job WHERE k = ?", k)]); tidy = true; return "FULL"; } return "";
}
async function put(p, m, say) {
  const J = await jobOf(m.k); if (!J) return gone(m, say); const st = [], fresh = [];
  for (const r of Array.isArray(m.r) ? m.r.slice(0, 24) : []) { const i = int(r && r[0], 0, J.P.length - 1), P = J.P[i], s = P ? int(r[1], 0, P.rows - 1) : -1, d = r && r[2]; if (s < 0 || typeof d !== "string" || d.length !== wideOf(sizeOf(P.n, s)) || !TEXT.test(d)) return say({ t: "no", why: "ROW" }); J.lent.delete(i * 1024 + s); if (P.got[s]) continue; st.push(q("INSERT OR IGNORE INTO piece(hash, seq, data) VALUES(?, ?, ?)", P.h, s, d)); fresh.push([P, s, d]); }
  await batch(st); for (const [P, s, d] of fresh) { P.got[s] = 1; P.have++; J.left--; if (P.next === s) hash(P, d); } await work(p, J, say, spare(J, p.id) <= LEND / 2 ? LEND / 2 : 0);
}
async function more(p, m, say) { const J = await jobOf(m.k); if (!J) return gone(m, say); await work(p, J, say, LEND); }
async function gone(m, say) { const s = await madeOf(m.k); say(s ? { t: "done", id: s.id } : { t: "no", why: "NOJOB" }); }      // 沒有這一份：可能是一起傳的人剛好傳完最後一列

const box = new Uint8Array(ROW + 8);
function hash(P, d) { const n = toBytes(d, box, 0); if (P.next + 1 < P.rows) shaAdd(P.sha, box, 0, n); else if (shaEnd(P.sha, box, 0, n) === P.h) P.ok = true; else P.bad++; P.next++; }
// 核對還沒對過的（照順序到的列，到的時候就算好了；這裡補算上次留下的、沒有照順序到的）。全部都對了就上架
async function work(p, J, say, n) {
  let rows = pace; pace = Math.min(20, pace + 2); for (const P of J.P) { if (P.ok || P.have < P.rows || rows <= 0) continue; if (P.next < P.rows) { const a = await all("SELECT seq, data FROM piece WHERE hash = ? AND seq >= ? AND seq < ? ORDER BY seq", P.h, P.next, P.next + rows); for (const x of a) if (x.seq === P.next) hash(P, x.data); rows -= Math.max(4, a.length); }
    if (P.next >= P.rows && !P.ok) { await batch([q("DELETE FROM piece WHERE hash = ? AND NOT EXISTS (SELECT 1 FROM uses WHERE hash = ?)", P.h, P.h)]); if (P.bad > 1) { await forget(J); return say({ t: "no", why: "HASH" }); } P.got.fill(0); J.left += P.have; P.have = P.next = 0; P.sha = shaNew(); } }      // 內容和名字對不上：這一包重傳一次；再不對就是檔案壞了
  if (J.P.every((P) => P.ok)) return finish(J, say); say(state(J, p.id, n));
}
async function finish(J, say) {
  const top = (await one("SELECT COALESCE(MIN(ord), 0) - 1 AS n FROM scene")).n, st = [q("INSERT INTO scene(id, title, list, meta, bytes, ord, at) VALUES(?, ?, ?, ?, ?, ?, ?) ON CONFLICT(id) DO UPDATE SET title = excluded.title, list = excluded.list, meta = excluded.meta, bytes = excluded.bytes, at = excluded.at", J.id, J.title, J.list, JSON.stringify(J.meta), J.bytes, top, Date.now()), q("DELETE FROM uses WHERE scene = ?", J.id)];
  for (const c of cut(J.P.map((P) => P.h), MARKS)) st.push(q(`INSERT OR IGNORE INTO uses(scene, hash) SELECT ?, hash FROM piece WHERE seq = 0 AND hash IN (${marks(c.length)})`, J.id, ...c)); st.push(q("DELETE FROM x_job WHERE k = ?", J.k)); await batch(st);      // 一筆交易：看的人不會看到換到一半的場景
  jobs.delete(J.k); tidy = true; say({ t: "done", id: J.id }); await catalogue(null);
}
async function forget(J) { jobs.delete(J.k); await batch([q("DELETE FROM x_job WHERE k = ?", J.k)]); tidy = true; }
async function drop(p, m, say) { const J = await jobOf(m.k); if (J) await forget(J); say({ t: "ok" }); }
async function del(p, m, say) { await batch([q("DELETE FROM scene WHERE id = ?", String(m.id)), q("DELETE FROM uses WHERE scene = ?", String(m.id))]); tidy = true; say({ t: "ok" }); await catalogue(null); }
async function top(p, m, say) { await batch([q("UPDATE scene SET ord = (SELECT COALESCE(MIN(ord), 0) - 1 FROM scene) WHERE id = ?", String(m.id))]); say({ t: "ok" }); await catalogue(null); }
async function room4(p, m, say) { say({ t: "ok", rows: (await one("SELECT COUNT(*) AS n FROM piece")).n, tidy, jobs: await waiting() }); }

// 沒有人用的包（刪掉的場景、換掉的舊版、放棄的上傳）一次刪一些，沒刪完的下一則訊息再刪
async function sweep() {
  if (!tidy || asked > 30) return; const keep = new Set((await all("SELECT DISTINCT hash FROM uses")).map((r) => r.hash)); for (const j of await all("SELECT pieces FROM x_job")) for (const [h] of json(j.pieces, [])) keep.add(h);
  const dead = (await all("SELECT hash, COUNT(*) AS n FROM piece GROUP BY hash")).filter((r) => !keep.has(r.hash)), now = []; let n = 0; for (const r of dead) if (now.length < MARKS && (!n || n + r.n <= 400)) { now.push(r.hash); n += r.n; } if (now.length) await batch([q(`DELETE FROM piece WHERE hash IN (${marks(now.length)})`, ...now)]); tidy = now.length < dead.length;
}

// ── 每個人自己存的鏡頭（只有自己看得到） ──
async function cams(p, m, say) { const a = await all("SELECT k, data FROM x_cam WHERE who = ? AND scene = ? ORDER BY at LIMIT ?", p.id, String(m.id), MOST.cams); for (const r of a) say({ t: "cam", k: r.k, d: json(r.data, null) }); say({ t: "ok" }); }
async function cam(p, m, say) {
  const k = String(m.k), d = JSON.stringify(m.d); if (!/^[a-z0-9]{1,16}$/.test(k) || !d || d[0] !== "{" || d.length > 3800) return say({ t: "no", why: "CAM" }); const id = String(m.id).slice(0, 40), n = await one("SELECT (SELECT COUNT(*) FROM x_cam WHERE who = ? AND scene = ? AND k <> ?) AS mine, (SELECT COUNT(*) FROM x_cam) AS total", p.id, id, k); if (n.mine >= MOST.cams) return say({ t: "no", why: "CAMS" });
  const st = [q("INSERT INTO x_cam(who, scene, k, data, at) VALUES(?, ?, ?, ?, ?) ON CONFLICT(who, scene, k) DO UPDATE SET data = excluded.data", p.id, id, k, d, Date.now())]; if (n.total >= MOST.camsAll) st.push(q("DELETE FROM x_cam WHERE rowid IN (SELECT rowid FROM x_cam ORDER BY at LIMIT 20)")); await batch(st); say({ t: "ok" });
}
async function uncam(p, m, say) { await batch([q("DELETE FROM x_cam WHERE who = ? AND scene = ? AND k = ?", p.id, String(m.id), String(m.k))]); say({ t: "ok" }); }

const OPS = { open, get, cams, cam, uncam }, OWN = { up, dir, put, more, drop, del, top, room: room4 };
export async function onStart() { await prepare(); await batch([q("DELETE FROM x_job WHERE at < ?", Date.now() - KEEP)]); }
export async function onPlayerJoin(p) { asked = 0; try { await prepare(); await hello(p); } catch (e) { console.log("進場時出錯", String((e && e.message) || e).slice(0, 200)); room.sendTo(p.id, { t: "no", why: "ERROR" }); } }
export function onPlayerLeave(p) { dirs.delete(p.id); for (const J of jobs.values()) for (const [id, l] of J.lent) if (l.who === p.id) J.lent.delete(id); }
export async function onMessage(p, m) {
  asked = 0; const now = Date.now(), t = (recent.get(p.id) || []).filter((a) => now - a < 6000); t.push(now); recent.delete(p.id); recent.set(p.id, t); if (recent.size > 300) recent.delete(recent.keys().next().value);
  if (!m || typeof m !== "object") return; const say = (x) => { x.q = m.q; room.sendTo(p.id, x); }, own = Object.prototype.hasOwnProperty.call(OWN, m.op), f = own ? OWN[m.op] : Object.prototype.hasOwnProperty.call(OPS, m.op) ? OPS[m.op] : null; if (!f) return say({ t: "no", why: "OP" }); if (own && !may(p)) return say({ t: "no", why: "DENIED" });
  try { await prepare(); await f(p, m, say); await sweep(); } catch (e) { console.log("錯誤", String(m.op), String((e && e.message) || e).slice(0, 200)); jobs.clear(); say({ t: "no", why: "ERROR" }); }      // 記憶體裡的可能和資料庫對不上了：丟掉，下次從資料庫讀回來
}
