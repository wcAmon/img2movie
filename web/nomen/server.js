// 房間的程式（Nomen Land 跑的 server.js）：場景的內容全部存在房間的資料庫，訪客要看才一塊一塊送；屋主在大廳上傳新的場景，不必換版本。
//   平台的規矩：一次只跑一個 callback；一個 callback 工作 100 毫秒、50 個查詢、送出 288 則／64 KiB；頁面來的訊息一則 4 KiB、任何 5 秒內 20 則。
//   連續三次超過 100 毫秒，整個房間的程式就停了。平台的引擎（QuickJS）沒有即時編譯，也不會越跑越快：用迴圈把六萬個字看一遍就要一百毫秒以上。
//   所以這裡不看內容：雜湊由頁面核對（上傳前、下載後各一次）；數列數、上架、清垃圾讓資料庫自己做；每一則訊息要做的事不隨場景變大。
//   換版本、退回舊版本都在同一個資料庫上重跑 onStart：這裡只新增表，不改、不清。記憶體隨時會沒有，所以要緊的東西都在資料庫裡。
// @code ← 匯出時換成 code.mjs（文字編碼、雜湊）

const MOST = { rows: 11000, scenes: 40, pieces: 800, piece: 2 << 20, list: 120000, jobs: 4, cams: 18, camsMine: 200, camsAll: 1200 };      // rows：資料庫上限 50 MB，一列大約 4.1 KB，留一點給鏡頭；piece：一包最多 656 列（列的編號用 10 個位元，見 give）
const KEEP = 14 * 86400000, PART = 3900, LEND = 36;                                                   // 傳到一半的留幾天；目錄一段幾個字（中文、表情符號一個字最多四個位元組，一段要少一點）；一次分幾列去傳
const SCHEMA = [
  "CREATE TABLE IF NOT EXISTS engine(hash TEXT PRIMARY KEY, bytes INTEGER, data TEXT, at INTEGER)",                              // 和自己架的網站同一套表；房間的引擎在套件裡，這張表是空的
  "CREATE TABLE IF NOT EXISTS scene(id TEXT PRIMARY KEY, title TEXT, list TEXT, meta TEXT, bytes INTEGER, ord INTEGER, at INTEGER)",
  "CREATE TABLE IF NOT EXISTS piece(hash TEXT, seq INTEGER, data TEXT, PRIMARY KEY(hash, seq))",
  "CREATE TABLE IF NOT EXISTS uses(scene TEXT, hash TEXT, PRIMARY KEY(scene, hash))",
  "CREATE INDEX IF NOT EXISTS uses_hash ON uses(hash)",
  "CREATE TABLE IF NOT EXISTS x_job(id TEXT PRIMARY KEY, k TEXT, title TEXT, list TEXT, meta TEXT, pieces TEXT, bytes INTEGER, at INTEGER)",      // 傳到一半的場景；內容已經在 piece 裡，但沒有人看得到
  "CREATE TABLE IF NOT EXISTS x_dir(k TEXT, i INTEGER, d TEXT, PRIMARY KEY(k, i))",                                              // 正在收的目錄，一段一列；到齊了接成一整份放在 i＝-1，用完就刪
  "CREATE TABLE IF NOT EXISTS x_card(scene TEXT PRIMARY KEY, at INTEGER, j TEXT, w INTEGER, cover TEXT, size INTEGER)",         // 大廳清單的一張卡片，做好的（at 和 scene 的一樣才算數）
  "CREATE TABLE IF NOT EXISTS x_cam(who TEXT, scene TEXT, k TEXT, data TEXT, at INTEGER, PRIMARY KEY(who, scene, k))",           // 每個人自己存的鏡頭
];
// 記憶體裡的（沒有了就從資料庫再做一次）：傳到一半的場景、每個人最近送來幾則、打開過的目錄（不含內容）、大廳的清單（做好的）、資料庫裡有幾列（-1＝還沒數）
const jobs = new Map(), recent = new Map(), lists = new Map(); let shelf = null, held = -1, ready = false, tidy = true, news = false;      // tidy：可能有沒人用的包；news：清單換了，還沒告訴大家

// ── 時間 ── 每個 callback 都看自己跑了多久，超過 LONG 毫秒就先回答，剩下的下一則再做。
//   上一個要是被平台中途停掉（began 沒有清掉）、出錯或跑太久，接下來就少做一點（weak＝1），再一次就只做最少的（weak＝2）；順利十二次才加回一級。這樣不會連續超時三次。
//   中途停掉的那一個，記憶體裡的帳可能只記到一半（列已經存了，還沒算進去）：全部丟掉，從資料庫再讀一次。
const LONG = 35; let t0 = 0, began = false, weak = 0, good = 0, asked = 0, spent = 0;      // asked、spent：這個 callback 查了幾次、送了大約幾個位元組
const late = (more = 0) => Date.now() - t0 > (weak ? 12 : LONG + more), less = () => { weak = Math.min(2, weak + 1); good = 0; }, wipe = () => { jobs.clear(); lists.clear(); hot.clear(); held8 = 0; shelf = null; held = -1; };
function start() { if (began) { less(); wipe(); } began = true; t0 = Date.now(); asked = spent = 0; pace(); if (quick) RegExp.prototype.exec = exec; }
function stop() { began = false; ended = Date.now(); if (ended - t0 > 2 * LONG) less(); else if (weak && ++good > 12) { weak--; good = 0; } }
// 平台每送一則，都要數它有幾個位元組：先看有沒有英數字以外的字，沒有就直接用字數（2026-12-28 起；以前一律用三次正規表示式數，更慢）。光是看那一眼，一次送滿 60 KB 就要 25 毫秒以上，比做這一則的其他工作（6 到 12 毫秒）還久。
// 場景的內容全部是 ASCII（幾個字就是幾個位元組），送這些的時候讓它不必看。平台收到以後自己會再數一次、由它決定，所以這裡不會讓任何上限失效。
// 用 crowd.mjs 量過要不要留（《遺跡》，留著 → 拿掉）：一個人的第一眼 1.2 → 1.6 秒；十六個人全部到齊 17 → 47 秒；五十個人 23 → 160 秒。哪一天平台換了寫法、這一步沒有用了，就是右邊的數字：慢，但不會停（rows 裡的 late(20) 就是留給這種時候的：一則照樣裝滿，不然一個人的第一眼要 6.7 秒）。
const exec = RegExp.prototype.exec, none = () => null, quick = (() => { try { RegExp.prototype.exec = none; RegExp.prototype.exec = exec; return true; } catch { return false; } })();
function send(to, x) { if (quick) RegExp.prototype.exec = none; try { if (to === null) room.broadcast(x); else room.sendTo(to, x); } finally { if (quick) RegExp.prototype.exec = exec; } }      // x 裡只能有 ASCII

const all = async (sql, ...a) => { asked++; return (await db.prepare(sql).bind(...a).all()).results; };
const one = async (sql, ...a) => (await all(sql, ...a))[0] || null;
const batch = async (list) => { asked += list.length; return list.length ? db.batch(list) : []; };
const q = (sql, ...a) => db.prepare(sql).bind(...a);
const may = (p) => p.operator === true || p.test === true;
// 訪客送來的：房間的網頁誰都能進，訊息也可以不經過網頁、自己寫程式送。每一格都先看是不是該有的樣子，不是就不碰它：
//   不變成文字、不送回去、不放進查詢。平台把一千九百層的陣列變成文字就要一百多毫秒，有人連送三則，整個房間的程式就停了。
const int = (x, a, b) => { if (typeof x !== "number") return -1; x = Math.floor(x); return x >= a && x <= b ? x : -1; }, hash = (x) => typeof x === "string" && HASH.test(x) ? x : "", sceneOf = (x) => typeof x === "string" && /^[a-z0-9][a-z0-9-]{0,39}$/.test(x) ? x : "";
const flat = (x, n) => typeof x !== "object" || x === null || (n > 0 && Object.values(x).every((v) => flat(v, n - 1)));      // 最多 n 層
const clean = (s, most) => typeof s === "string" ? s.replace(/[\u0000-\u0009\u000b-\u001f\u007f\u202a-\u202e\u2066-\u2069]/g, "").trim().slice(0, most) : "";
const json = (s, other) => { try { return JSON.parse(s); } catch { return other; } };
const plain = (s) => /[^\x00-\x7f]/.test(s) ? s.replace(/[^\x00-\x7f]/g, (c) => "\\u" + c.charCodeAt(0).toString(16).padStart(4, "0")) : s;      // JSON 文字裡的中文寫成 \u 開頭的六個字：全部是 ASCII，讀回來一樣
const wide = (x) => JSON.stringify(x).length;                                 // 一則訊息幾個位元組（只有 ASCII 的時候才對）

async function prepare() { if (ready) return; await batch(SCHEMA.map((s) => q(s))); ready = true; }
// 資料庫還有幾頁（一頁 4 KiB，差不多一列）可以用：全部的上限，減掉已經用的，再留下鏡頭之後會長到的。查不到就只看列數
async function space() { const r = await one("SELECT (SELECT max_page_count FROM pragma_max_page_count()) - (SELECT page_count FROM pragma_page_count()) + (SELECT freelist_count FROM pragma_freelist_count()) AS n, (SELECT COUNT(*) FROM x_cam) AS cams").catch(() => null); return r && r.n !== null ? r.n - Math.max(0, MOST.camsAll - r.cams) - 40 : Infinity; }
async function count() { if (held < 0) held = (await one("SELECT COUNT(*) AS n FROM piece")).n; return held; }

// ── 大廳的清單 ── 每個場景一張卡片，上架的時候就做好；整份清單也留在記憶體裡，上架、刪掉、排順序才重做
//   整份要和別的東西一起放進一次能送的 64 KiB，超過就全部不算、誰都進不了大廳：一張卡片最多 WIDE 個位元組，放不下就把說明切短
const WIDE = 1200, cut = (s, n) => { s = s.slice(0, n); const c = s.charCodeAt(s.length - 1); return c >= 0xd800 && c < 0xdc00 ? s.slice(0, -1) : s; };      // 不要切在一個字的中間（表情符號是兩個）
function card(id, title, m, bytes, at) {
  const c = { id, title, about: cut(m.about || "", 160), cover: m.cover || "", size: m.x_cover || 0, sec: m.x_sec || 0, bytes, at }; let j = plain(JSON.stringify(c)), w = wide(j);
  if (w > WIDE) { let k = c.about.length, over = w - WIDE + 7; while (k > 0 && over > 0) { const x = c.about.charCodeAt(--k); over -= x > 126 ? 7 : x === 34 || x === 92 ? 4 : x < 32 ? 3 : 1; } c.about = cut(c.about, k) + "…"; j = plain(JSON.stringify(c)); w = wide(j); }      // 一個中文字在清單裡是七個位元組
  return q("INSERT OR REPLACE INTO x_card(scene, at, j, w, cover, size) VALUES(?, ?, ?, ?, ?, ?)", id, at, j, w, c.cover, c.size);
}
async function shelves() {
  if (shelf) return shelf; let whole = false; for (let k = 0; k < 3; k++) { const old = await all("SELECT id, title, meta, bytes, at FROM scene WHERE NOT EXISTS (SELECT 1 FROM x_card WHERE scene = scene.id AND at = scene.at AND w <= ?) LIMIT 3", WIDE); if (!old.length) { whole = true; break; } try { await batch(old.map((s) => card(s.id, s.title, json(s.meta, {}), s.bytes, s.at))); } catch (e) { if (!/full/.test(e.message)) throw e; whole = true; break; } if (late()) break; }      // 以前的版本放的場景沒有卡片，或是太長：補上，一次最多九張（十二張要九十幾毫秒，平台只給一百），剩下的下一次再補；資料庫滿了補不進去，就先給有的（屋主才進得來刪東西）
  const parts = [[]], pics = []; let n = 0, size = 0; for (const c of await all("SELECT j, w, cover, size FROM scene AS s JOIN x_card AS c ON c.scene = s.id AND c.at = s.at ORDER BY s.ord, s.at DESC")) { if (size + c.w > 52000) break; if (n + c.w > 11800) { parts.push([]); n = 0; } parts[parts.length - 1].push(c.j); n += c.w + 1; size += c.w + 1; if (c.cover) pics.push([c.cover, c.size]); }
  const S = { parts: parts.map((p) => `[${p.join(",")}]`), pics, size: size + parts.length * 130 }; if (whole) shelf = S; else news = true; return S;
}
const tell = (to, S) => { spent += S.size; S.parts.forEach((j, k) => send(to, { t: "cat", k, of: S.parts.length, j })); };
// 清單換了：告訴大家。這一次已經送了很多東西的話（有人在收場景），加上去會超過 64 KiB、兩樣都不見：等下一則
async function spread() { const S = await shelves(); if (spent + S.size > ALL) return; tell(null, S); news = S !== shelf; }
async function hello(p) {      // 進場、重新連上都會送；那一次剛好掉了，頁面會自己來問（op：hi）
  const now = Date.now(), up = may(p), m = { t: "hi", up, sent: (recent.get(p.id) || []).map((t) => now - t).filter((a) => a < 5500).slice(-24) };
  if (up) { m.most = MOST.rows; m.rows = await count(); m.jobs = await waiting(); } room.sendTo(p.id, m); const S = await shelves(), left = ALL - 3 * wide(m) - 64 - S.size - 100;
  await rows(fit(S.pics, left), (x) => send(p.id, Object.assign(x, { f: 1 })), left); tell(p.id, S);      // 進場的這一次不花訪客的名額：順便把前面幾張封面先送過去
}
// 傳到一半的有哪些、傳到哪裡。剛重開時還沒數過的先不說傳到哪裡（all＝0），dig 的時候一次多數一份
async function waiting(dig) { const o = []; for (const r of await all("SELECT id, k, title FROM x_job ORDER BY at")) { let J = jobs.get(r.k); if (!J && dig && !late()) { J = await jobOf(r.k); dig = false; } o.push({ id: r.id, k: r.k, title: r.title, all: J ? J.all : 0, left: J ? J.left : 0 }); } return o; }

// ── 人多的時候 ── 一個人收一個大的場景，要佔住這裡大約半秒。幾十個人一起來，要做的比做得完的多；平台最多讓 64 則在等，再來的直接丟掉，也不告訴頁面，頁面只好重問，就更塞。
//   所以由這裡排（說法像看診叫號）。第一眼：同時在路上的最多 way 則，位子滿了就排隊（open 的回答裡 w：大約還要幾毫秒；別的事也要時間，所以是前面的則數 × 一則的時間 × 1.5，模擬裡和真的差的中位數不到一秒），輪到了送一則 go；其餘的內容：大家平分剩下的時間（open、get 的回答裡 m：同時最多幾則在路上，o：過幾毫秒再問）。
//   人少的時候這幾格都沒有，頁面和以前一樣一口氣要。以前的頁面不說這一則是第一眼還是其餘（m.p），也看不懂這幾格：照樣馬上回答。
//   now1：輪到的人 → { n 還要幾則, s 什麼時候輪到的, t 最近一次聽到他, on 來過了沒有 }；line1：在等的人（先來的在前面）→ 還要幾則；owed：在等的一共幾則；rest：正在收其餘的人 → 最近一次來問；cost：一則 get 佔多久（邊做邊量）；share：其餘的可以用掉幾成時間（rest 裡也有已經收完的人，所以可以超過 1）；dozing：叫他等一下再來拿其餘的（等最久的在前面）；spare：剛才閒著幾毫秒
//   有人輪到了卻不來（點完就切到背景、那一刻斷線），也有人收到一半就不見。這裡看不出來，只知道多久沒有聲音：超過 mute() 就不算他佔位子，讓下一個來。他晚一點真的來了，照樣馬上給，位子再算回去
//   一個人十二秒（4 × SPELL）內再坐下（又打開一次、還沒叫到就自己來拿），三秒從第一次坐下算起，不重新來：不然幾個一直重新打開的人就佔住全部的位子，後來的人要等半分鐘。只是不算他佔位子，要什麼照樣馬上給；排到、叫到的才是新的位子
//   come：從叫到他，到收到他的第一則，平常要多久（網路來回，加上在平台那裡排的時間；邊做邊量）
let come = 250; const mute = () => Math.min(SPELL, 200 + 3 * come);
const SPELL = 3000, now1 = new Map(), line1 = new Map(), rest = new Map(); let way = 32, owed = 0, cost = 12, share = 0.8, ended = 0, idle = 0, mark = 0, spare = 0; const dozing = new Map();      // SPELL：一個位子最多佔這麼久（網路慢的人，自己接著收就好）
// 空檔有多少，看得出忙不忙：半秒看一次。幾乎沒有空檔，在等的就會越排越長（進場、封面這些不必叫號的也在裡面）：少叫幾個、其餘的慢一點；空檔很多就多一點、快一點。人很多的時候放得太快，空檔看起來還有，下一刻就塞滿了：六十人以上最多 1.2
//   low：兩個 callback 背對背的時候，中間最短隔幾毫秒。那是平台自己要用的，這裡看不到它在忙什麼，但是不算空檔（一次加一點點，碰到更短的就換掉）
let low = 1; function pace() { const g = Math.max(0, t0 - ended); low = Math.min(g, 8, low + 0.05); const gap = Math.max(0, g - low - 1); idle += gap; spare = Math.min(100, spare / 2 + gap); if (t0 - mark > 500) { const k = idle / (t0 - mark); share = Math.min(rest.size > 60 ? 1.2 : 2, Math.max(0.1, share * (k < 0.05 ? 0.8 : k > 0.2 ? 1.25 : 1))); way = Math.min(40, Math.max(12, way + (k < 0.02 ? -4 : k > 0.1 ? 4 : 0))); idle = 0; mark = t0; } }
function queue(p, n) { const x = { t: "end" }; if (line1.has(p.id)) { owed += n - line1.get(p.id); line1.set(p.id, n); } else if (n > 0) { if (now1.has(p.id) || !line1.size && fits(n)) sit(p.id, n); else { line1.set(p.id, n); owed += n; } } if (line1.has(p.id)) x.w = Math.round(owed * cost * 1.5); return next(p, x); }
const sit = (id, n) => { const a = now1.get(id); now1.set(id, { n, s: a ? a.s : t0, t: t0, on: !!a }); }, fits = (n, sure) => { let k = Math.min(8, n); const g = mute(); for (const [id, a] of now1) { if (t0 - a.s > 4 * SPELL) now1.delete(id); else if ((a.on || !sure) && t0 - a.t <= g && t0 - a.s <= SPELL) k += Math.min(8, a.n); } return k <= way; };
function call() {      // 有位子了：叫下一個。第一眼都沒有人在等、伺服器又閒著，就提早叫等最久的來拿其餘的。這一次送的要是快滿 64 KiB 了就等下一則：超過的話，連剛才送的都不算
  const go = (id, x) => { spent += 160; room.sendTo(id, x); }, full = () => spent > ALL - 400;
  while (line1.size) { const [id, n] = line1.entries().next().value; if (full() || !fits(n)) return; line1.delete(id); owed -= n; now1.delete(id); sit(id, n); go(id, { t: "go" }); }
  for (const id of dozing.keys()) { if (spare < cost || full()) break; spare -= cost; dozing.delete(id); go(id, { t: "go", o: 1 }); }
}
function next(p, x) {
  rest.delete(p.id); for (const [id, t] of rest) { if (t0 - t < 8000) break; rest.delete(id); } rest.set(p.id, t0); dozing.delete(p.id); const n = rest.size, gap = n * cost / (line1.size ? 0.15 : share);
  if (gap > 260) { dozing.set(p.id, t0); x.m = 1; x.o = Math.round(Math.min(5000, gap) * (0.75 + Math.random() / 2)); } else if (n > 5) x.m = Math.max(2, Math.round(48 / n)); return x;      // 260：一個人本來就是平均這麼久才問得了一則（5 秒 19 則）。48：頁面一次最多 8 則在路上，慢了一陣子突然都放開，八個人就是 64 則，剛好塞滿；至少 2 則：一則一則來，網路遠的人會用不完名額
}
function after(p, kind) { cost += (Math.min(60, Date.now() - t0 + 1.5 + low) - cost) * 0.1; if (kind === 1) { const n = line1.get(p.id); if (n) { owed -= n; line1.delete(p.id); sit(p.id, n); } const a = now1.get(p.id); if (!a) return null; if (!a.on && !n) come += (Math.min(SPELL, t0 - a.s) - come) * 0.1; a.on = true; a.t = t0; if (--a.n < 1) now1.delete(p.id); return null; } if (kind !== 3) return null; quit(p.id); return next(p, {}); }      // 還沒叫到就自己來了（等太久、叫的那一則掉了）：算輪到了，不然等一下叫到他，位子就空著
// 在排的人，等得比說的久，就先拿一則來問（get 的 w，pieces.mjs）。這裡沒有計時器，有人說話才會往下做：前面的人要是都不見了、房裡又安靜，沒有這一則就沒有人會被叫到
//   來問的人一定還在；伺服器這時候又閒著的話，前面那些在不在都不必管，直接給他。回 0：輪到了，照平常給；不然就是大約再等幾毫秒
const turn = (p) => { const n = line1.get(p.id); if (!n || spare >= 100 || fits(n, true)) return 0; let k = n; for (const [id, x] of line1) { if (id === p.id) break; k += x; } return Math.round(Math.max(200, k * cost * 1.5)); };
const quit = (id) => { const n = line1.get(id); if (n) { owed -= n; line1.delete(id); } now1.delete(id); }, away = (p) => { quit(p.id); rest.delete(p.id); dozing.delete(p.id); };

// ── 下載。只送正在用的包（傳到一半的別人看不到）。一個 callback 最多送 64 KiB，每一次都盡量塞滿：訪客 5 秒只能問 20 次 ──
// 最近有人要的留在記憶體裡（hot：雜湊 → 這一包的每一列，最久沒有人要的先丟）：好幾個人看同一個場景，只從資料庫讀一次，一則省下將近一半的時間。
//   平台給程式的記憶體是 32 MiB，用光了整個房間就停了：最多留 HOT 個字（內容都是 ASCII，一個字一個位元組），最大的場景放得下
const HOT = 8e6, hot = new Map(); let held8 = 0;
function keep(L) { for (const x of L) { let H = hot.get(x.hash); if (!H) hot.set(x.hash, H = { d: [], n: 0 }); if (H.d[x.seq] === undefined) { H.d[x.seq] = x.data; H.n += x.data.length; held8 += x.data.length; } } for (const [h, H] of hot) { if (held8 <= HOT) break; hot.delete(h); held8 -= H.n; } }
// R：[[哪一包, 從第幾列, 幾列]…]；left：這個 callback 還能送幾個位元組。時間不夠就只送前面的，最後一則寫 c＝1：後面的還有，再來問
async function rows(R, say, left, last) {
  const st = [], L = []; let n = [40, 16, 1][weak], more = false;
  for (const r of R.slice(0, 16)) {
    const h = hash(r && r[0]), a = int(r && r[1], 0, 1e5), ask = int(r && r[2], 1, 40), k = Math.min(n, ask); if (!h || a < 0 || ask < 1) continue; if (k < ask) more = true; if (k < 1) continue; n -= k; let H = hot.get(h); if (H) { for (let s = a; s < a + k; s++) if (H.d[s] === undefined) { H = undefined; break; } if (H) { hot.delete(h); hot.set(h, H); } }
    L.push([h, a, k, H, H ? -1 : st.length]); if (!H) st.push(q("SELECT hash, seq, data FROM piece WHERE hash = ? AND seq >= ? AND seq < ? AND EXISTS (SELECT 1 FROM uses WHERE hash = piece.hash) ORDER BY seq", h, a, a + k));
  }
  let r = [], d = "", sent = 0; const A = st.length ? await batch(st) : [], size = () => d.length + r.length * 40 + 48, flush = (e) => { if (r.length || e) { sent += size() + 64; spent += size() + 64; say(Object.assign({ t: "d", r, d }, e)); } r = []; d = ""; };
  send: for (const [h, a, k, H, i] of L) { const X = H ? null : A[i].results, m = H ? k : X.length; for (let j = 0; j < m; j++) { const s = H ? a + j : X[j].seq, x = H ? H.d[s] : X[j].data, w = x.length + 40; if (size() + w > OUT) { flush(); if (late(20)) { more = true; break send; } } if (sent + size() + w + 64 > left) { more = true; break send; } r.push([h, s, x.length]); d += x; } }
  flush(last && more ? { ...last, c: 1 } : last); for (const a of A) keep(a.results);
}
const get = async (p, m, say) => { const w = m.w && turn(p); if (w) return say({ t: "end", e: 1, w }); await rows(Array.isArray(m.r) ? m.r : [], (x) => say(x.e ? Object.assign(x, after(p, m.p)) : x, true), ALL - (news && shelf ? shelf.size : 0), { e: 1 }); };      // 有新的清單要告訴大家：留位子給它
// 這幾包（[雜湊, 位元組數]）從頭開始，left 個位元組放得下哪幾列
function fit(P, left) { const r = [], seen = new Set(), into = crate(left); for (const [h, n] of P) { if (seen.has(h) || !hash(h)) continue; seen.add(h); let k = 0; while (k < rowsOf(n) && into(wideOf(sizeOf(n, k)))) k++; if (k) r.push([h, 0, k]); if (k < rowsOf(n) || r.length >= 16) break; } return r; }
// 打開一個場景：目錄、這個人存的鏡頭、第一眼的前面幾包，一次給
//   目錄最多十二萬個字：只向資料庫拿正要送的那幾段。整份搬進來的話，光是搬就要三十毫秒以上（以前的版本放的沒有先把中文寫成 \u，更慢）
//   記得的只有：幾個字、是不是全部 ASCII、第一眼要哪幾包
async function listOf(id) {
  if (lists.has(id)) return lists.get(id); const r = await one("WITH s AS MATERIALIZED (SELECT list, CASE WHEN json_valid(list) THEN MIN(48, COALESCE(json_extract(list, '$.first'), 0)) END AS f FROM scene WHERE id = ?) SELECT length(list) AS n, length(list) = length(CAST(list AS BLOB)) AS a, CASE WHEN f > 0 THEN (SELECT SUM(json_extract(j.value, '$[4]')) FROM json_each(s.list, '$.pieces') AS j WHERE j.key < json_extract(s.list, '$.first')) END AS big, CASE WHEN f > 0 THEN (SELECT json_group_array(json_array(json_extract(j.value, '$[3]'), json_extract(j.value, '$[4]'))) FROM json_each(s.list, '$.pieces') AS j WHERE j.key < s.f) END AS first FROM s", id); if (!r) return null;
  if (lists.size > 60) lists.delete(lists.keys().next().value); const o = { n: r.n, ascii: r.a === 1, first: json(r.first, null) || [], big: r.big || 0 }; lists.set(id, o); return o;
}
async function open(p, m, say) {
  const id = sceneOf(m.id), from = int(m.from || 0, 0, 1e4), S = id && from >= 0 ? await listOf(id) : null; if (!S) return say({ t: "no", why: "NONE" }); const wid = S.ascii ? PART : 2900, of = Math.ceil(S.n / wid), at = [0, 1, 2, 3, 4].map((i) => (from + i) * wid + 1); let left = ALL, k = from; const out = (x, w = wide(x) + 90, ascii = true) => { left -= w; spent += w; say(x, ascii); };
  const D = from < of ? await one("SELECT substr(list, ?, ?) AS a, substr(list, ?, ?) AS b, substr(list, ?, ?) AS c, substr(list, ?, ?) AS d, substr(list, ?, ?) AS e FROM scene WHERE id = ?", ...at.flatMap((x) => [x, wid]), id) : null;      // 由資料庫切：一個表情符號在它那裡是一個字、在這裡是兩個
  for (const d of D ? [D.a, D.b, D.c, D.d, D.e] : []) { if (!d || (k > from && late())) break; const x = { t: "list", k: k++, of, d }; if (S.ascii) out(x); else out(x, 4 * d.length + 160, false); } if (from) return say({ t: "end" });
  const C = await shots(p, id, 0, 4); if (C.length <= 3) for (const c of C) out(shot(c)); else out({ t: "cams", n: (await one("SELECT COUNT(*) AS n FROM x_cam WHERE who = ? AND scene = ?", p.id, id)).n });      // 多的話頁面再用 cams 來拿
  let got = 0; if (k === of && left > 6000 && !late()) await rows(fit(S.first, left - 100), (x) => { got += x.d.length; say(x, true); }, left - 100); const n = Math.max(0, Math.ceil((S.big * 1.27 - got) / 61000)); say(m.p === 1 ? queue(p, n) : { t: "end" });
}

// ── 上傳：頁面先說這個檔的代號（目錄的雜湊），伺服器說還缺哪幾列，頁面就傳那幾列；全部到齊就一次換上去 ──
//   好幾個人可以同時傳同一個檔（各傳各的）；斷了、走了、伺服器重開，再來一次 up 就從還缺的地方接著。
//   J.P：每一包 [雜湊, 位元組數]；J.have：每一包到了幾列；J.got：到了哪幾列（只有傳到一半的包才有）；J.left 還缺幾列。列的編號＝第幾包 × 1024 ＋ 第幾列
//   J.i、J.s：下一個還沒分出去的；J.lent：分出去還沒到的（先分的在前面）；J.back：收回來要重分的；J.out：每個人手上幾列；J.sure：剛從資料庫數過，之後還沒收過新的
const PARTS = `WITH n AS MATERIALIZED (SELECT j.key AS i, json_extract(j.value, '$[0]') AS h, (json_extract(j.value, '$[1]') + ${ROW - 1}) / ${ROW} AS size, (SELECT COUNT(*) FROM piece WHERE hash = json_extract(j.value, '$[0]')) AS have FROM x_job, json_each(x_job.pieces) AS j WHERE x_job.k = ?) `;
async function jobOf(k) {
  if (jobs.has(k)) return jobs.get(k); const r = hash(k) ? await one("SELECT id, title, meta, pieces, bytes FROM x_job WHERE k = ?", k) : null; if (!r) return null;
  const n = await one(PARTS + "SELECT group_concat(have, ',' ORDER BY i) AS have, SUM(size) AS total, SUM(size - have) AS need, SUM(have > 0 AND have < size) AS some FROM n", k), J = { id: r.id, k, title: r.title, bytes: r.bytes, meta: json(r.meta, {}), P: json(r.pieces, []), have: json(`[${n.have}]`, []), got: new Map(), all: n.total, left: n.need, i: 0, s: 0, lent: new Map(), back: [], out: new Map(), sure: true };
  if (n.some) { for (const x of await all(PARTS + "SELECT i, (SELECT group_concat(seq) FROM piece WHERE hash = n.h) AS s FROM n WHERE have > 0 AND have < size LIMIT 200", k)) { const g = new Uint8Array(1024); for (const s of json(`[${x.s}]`, [])) g[s] = 1; J.got.set(x.i, g); } if (n.some > 200) J.P.forEach((p, i) => { const h = J.have[i]; if (h && h < rowsOf(p[1]) && !J.got.has(i)) { J.have[i] = 0; J.left += h; } }); }      // 傳到一半的包太多，查不完的當作還沒傳：重複的列資料庫會略過
  jobs.set(k, J); return J;
}
const has = (J, id) => { const i = id >> 10, g = J.got.get(i); return J.have[i] >= rowsOf(J.P[i][1]) || (g !== undefined && g[id & 1023] === 1); };
const land = (J, id) => { const l = J.lent.get(id); if (l) { J.lent.delete(id); J.out.set(l.who, J.out.get(l.who) - 1); } };
const back = (J, who) => { for (const [id, l] of J.lent) if (l.who === who) { land(J, id); J.back.push(id); } };
// 分幾列給這個人傳。借出去 25 秒沒有到的，收回來分給別人；快傳完的時候，閒著的人幫忙傳別人手上的（重複了也沒關係）
function give(J, who, n) {
  const now = Date.now(), r = []; let k = 0, b = 0; const add = (id) => { J.lent.set(id, { who, until: now + 25000 }); J.out.set(who, (J.out.get(who) || 0) + 1); k++; const i = id >> 10, s = id & 1023, e = r[r.length - 1]; if (e && e[0] === i && e[1] + e[2] === s) e[2]++; else r.push([i, s, 1]); };
  for (const [id, l] of J.lent) { if (l.until > now) break; land(J, id); J.back.push(id); } while (k < n && b < J.back.length) { const id = J.back[b++]; if (!has(J, id) && !J.lent.has(id)) add(id); } J.back.splice(0, b);
  while (k < n && J.i < J.P.length) { const w = rowsOf(J.P[J.i][1]); if (J.have[J.i] >= w || J.s >= w) { J.i++; J.s = 0; continue; } const id = J.i * 1024 + J.s++; if (!has(J, id)) add(id); }
  if (!k && J.left <= 2 * LEND) for (const [id, l] of [...J.lent]) { if (k >= n) break; if (l.who !== who && l.until - 21000 <= now) { land(J, id); add(id); } } return r;
}
const state = (J, who, n) => ({ t: "ok", left: J.left, all: J.all, r: n > 0 ? give(J, who, n) : [] });

const madeOf = (k) => one("SELECT id FROM scene WHERE instr(meta, ?) > 0", `"x_key":"${k}"`);      // 已經上架的場景裡，有沒有就是這個檔的
async function up(p, m, say) {
  const k = hash(m.k), c = Array.isArray(m.c) && hash(m.c[0]) && int(m.c[1], 1, 400000) === m.c[1] ? [m.c[0], m.c[1]] : null; if (!k) return say({ t: "no", why: "FILE" });
  const s = m.again ? null : await madeOf(k); if (s) return say({ t: "done", id: s.id, same: true }); let J = await jobOf(k); if (!J) return say({ t: "send" });
  if (c && J.meta.cover && J.P[0][0] === J.meta.cover && J.have[0] < rowsOf(J.P[0][1]) && J.P[0][0] !== c[0]) {      // 封面的縮圖是上一個人的瀏覽器做的，還沒傳完就走了：換成這個人的
    J.meta.cover = c[0]; J.meta.x_cover = c[1]; await batch([q("UPDATE x_job SET pieces = json_set(pieces, '$[0]', json(?)), meta = ? WHERE k = ?", JSON.stringify(c), JSON.stringify(J.meta), k)]); jobs.delete(k); J = await jobOf(k);
  }
  if (J.left <= 0) return finish(p, J, say); back(J, p.id); const x = state(J, p.id, LEND); x.n = J.P.length; say(x);
}
// 目錄（{ id, title, about, list, cover, pieces: [[雜湊, 位元組數]…] }）：一段一段存進資料庫，到齊了由資料庫自己接起來、檢查：一千包的目錄有十萬個字，搬進來看一遍就超時了
async function dir(p, m, say) {
  const of = int(m.of, 1, 80), i = int(m.i, 0, of - 1), k = hash(m.k); if (of < 0 || i < 0 || typeof m.d !== "string" || !m.d || !k) return say({ t: "no", why: "FILE" });
  await batch([q("INSERT OR REPLACE INTO x_dir(k, i, d) VALUES(?, ?, ?)", k, i, m.d)]); if ((await one("SELECT COUNT(*) AS n FROM x_dir WHERE k = ? AND i >= 0 AND i < ?", k, of)).n < of) return say({ t: "part" });
  const why = await begin(k, of); await batch([q("DELETE FROM x_dir WHERE k = ?", k)]); if (why) return say({ t: "no", why }); if (late()) return say({ t: "part" }); return up(p, { k, again: 1 }, say);      // 時間用完了：頁面看到每一段都收到了，會再問一次 up
}
async function begin(k, of) {
  if (await jobOf(k)) return ""; await batch([q("INSERT OR REPLACE INTO x_dir(k, i, d) SELECT ?, -1, group_concat(d, '' ORDER BY i) FROM x_dir WHERE k = ? AND i >= 0 AND i < ?", k, k, of)]);
  const D = await one("SELECT json_extract(d, '$.id') AS id, json_extract(d, '$.title') AS title, json_extract(d, '$.about') AS about, json_extract(d, '$.cover') AS cover, json_extract(l, '$.format') AS format, json_extract(l, '$.seconds') AS sec, length(l) AS w FROM (SELECT d, json_extract(d, '$.list') AS l FROM x_dir WHERE k = ? AND i = -1 AND json_valid(d)) WHERE json_valid(l)", k); if (!D) return "FILE";
  const id = D.id, title = clean(D.title, 80).replace(/\n/g, " "); if (typeof id !== "string" || !/^[a-z0-9][a-z0-9-]{0,39}$/.test(id) || !title) return "FILE"; if (D.format !== FORMAT) return D.format > FORMAT ? "NEWER" : "OLDER"; if (D.w > MOST.list) return "BIG";
  const N = await one("SELECT COUNT(*) AS n, COUNT(DISTINCT h) AS names, SUM(length(h) = 24 AND h NOT GLOB '*[^0-9a-f]*' AND typeof(b) = 'integer' AND b > 0) AS good, SUM((b + ?) / ?) AS rows, SUM(b) AS bytes, MAX(b) AS most, MAX(CASE WHEN h = ? THEN b ELSE 0 END) AS cover FROM (SELECT json_extract(j.value, '$[0]') AS h, json_extract(j.value, '$[1]') AS b FROM x_dir, json_each(x_dir.d, '$.pieces') AS j WHERE k = ? AND i = -1)", ROW - 1, ROW, String(D.cover), k);
  const U = await one("SELECT COUNT(*) AS n, SUM((json_extract(j.value, '$[3]') || ' ' || json_extract(j.value, '$[4]')) IN (SELECT json_extract(p.value, '$[0]') || ' ' || json_extract(p.value, '$[1]') FROM x_dir, json_each(x_dir.d, '$.pieces') AS p WHERE k = ? AND i = -1)) AS good FROM x_dir, json_each(json_extract(x_dir.d, '$.list'), '$.pieces') AS j WHERE k = ? AND i = -1", k, k);
  if (N.n > MOST.pieces || N.most > MOST.piece || N.rows > MOST.rows) return "BIG"; if (!N.n || !U.n || N.names !== N.n || N.good !== N.n || U.good !== U.n) return "FILE";
  const now = await one("SELECT (SELECT COUNT(*) FROM scene WHERE id <> ?) AS scenes, (SELECT COUNT(*) FROM x_job WHERE id <> ?) AS jobs, (SELECT meta FROM scene WHERE id = ?) AS meta", id, id, id); if (now.scenes >= MOST.scenes || now.jobs >= MOST.jobs) return "MANY";
  const about = typeof D.about === "string" ? D.about : json(now.meta, {}).about, meta = { about: clean(about, 600), cover: N.cover ? D.cover : "", x_cover: N.cover, x_sec: Math.max(0, Math.min(3600, Number(D.sec) || 0)), x_key: k }; for (const [o, J] of jobs) if (J.id === id) jobs.delete(o);      // 同一個場景的另一個檔傳到一半：這一份取代它（一樣的包都還在，會接著用）
  await batch([q("INSERT INTO x_job(id, k, title, list, meta, pieces, bytes, at) SELECT ?, ?, ?, json_extract(d, '$.list'), ?, json_extract(d, '$.pieces'), ?, ? FROM x_dir WHERE k = ? AND i = -1 ON CONFLICT(id) DO UPDATE SET k = excluded.k, title = excluded.title, list = excluded.list, meta = excluded.meta, pieces = excluded.pieces, bytes = excluded.bytes, at = excluded.at", id, k, title, JSON.stringify(meta), N.bytes, Date.now(), k)]);
  const J = await jobOf(k); let more = J.left; for (const [o, x] of jobs) if (o !== k) more += x.left;
  if (await count() + more > MOST.rows || more * 1.02 + D.w / 4096 + N.n / 22 > await space()) { await forget(k); return "FULL"; } return "";      // 目錄上架時會再抄一份，每一包在 uses 裡佔一百多個位元組
}
// 收下幾列：只看列數、長度、用的字，內容頁面上傳前已經核對過（下載的人收到還會再核對一次）
async function put(p, m, say) {
  const J = await jobOf(m.k); if (!J) return gone(m, say); const st = [], fresh = [];
  for (const r of Array.isArray(m.r) ? m.r.slice(0, 24) : []) { const i = int(r && r[0], 0, J.P.length - 1), P = J.P[i], s = P ? int(r[1], 0, rowsOf(P[1]) - 1) : -1, d = r && r[2]; if (s < 0 || typeof d !== "string" || d.length !== wideOf(sizeOf(P[1], s)) || !TEXT.test(d)) return say({ t: "no", why: "ROW" }); const id = i * 1024 + s; land(J, id); if (has(J, id)) continue; st.push(q("INSERT OR IGNORE INTO piece(hash, seq, data) VALUES(?, ?, ?)", P[0], s, d)); fresh.push(id); }
  if (await count() + st.length > MOST.rows) return say({ t: "no", why: "FULL" });      // 剛重開的時候，別人傳到一半的還沒算進去：這裡一定擋得住
  for (const a of await batch(st)) if (held >= 0) held += a.meta.changes; for (const id of fresh) { if (has(J, id)) continue; J.sure = false; const i = id >> 10; let g = J.got.get(i); if (!g) J.got.set(i, g = new Uint8Array(1024)); g[id & 1023] = 1; J.left--; if (++J.have[i] >= rowsOf(J.P[i][1])) J.got.delete(i); }      // 同一列在一則裡可能出現兩次（兩個人快傳完時互相幫忙）：只能算一次，不然會跳過 0，永遠不上架
  await more(p, m, say, J, (J.out.get(p.id) || 0) <= LEND / 2 ? LEND / 2 : 0);
}
async function more(p, m, say, J, n = LEND) { J = J || await jobOf(m.k); if (!J) return gone(m, say); if (J.left <= 0) return finish(p, J, say); say(state(J, p.id, n)); }
async function gone(m, say) { const s = hash(m.k) ? await madeOf(m.k) : null; say(s ? { t: "done", id: s.id } : { t: "no", why: "NOJOB" }); }      // 沒有這一份：可能是一起傳的人剛好傳完最後一列

// 上架。先請資料庫自己數一次每一包是不是都齊了，再用一筆交易換上去：看的人不會看到換到一半的場景
async function finish(p, J, say) {
  if (late()) return say(state(J, p.id, 0)); if (!J.sure && (await one(PARTS + "SELECT COUNT(*) AS n FROM n WHERE have < size", J.k)).n) { jobs.delete(J.k); J = await jobOf(J.k); return say(J ? state(J, p.id, LEND) : { t: "no", why: "NOJOB" }); }      // 記憶體裡的和資料庫對不上：從資料庫再數，缺的再要
  const at = Date.now(); await batch([q("INSERT INTO scene(id, title, list, meta, bytes, ord, at) SELECT id, title, list, meta, bytes, (SELECT COALESCE(MIN(ord), 0) - 1 FROM scene), ? FROM x_job WHERE k = ? ON CONFLICT(id) DO UPDATE SET title = excluded.title, list = excluded.list, meta = excluded.meta, bytes = excluded.bytes, at = excluded.at", at, J.k), q("DELETE FROM uses WHERE scene = ?", J.id), card(J.id, J.title, J.meta, J.bytes, at),
    q("INSERT OR IGNORE INTO uses(scene, hash) SELECT x_job.id, json_extract(j.value, '$[0]') FROM x_job, json_each(x_job.pieces) AS j WHERE x_job.k = ?", J.k), q("DELETE FROM x_job WHERE k = ?", J.k)]);
  jobs.delete(J.k); changed(J.id); say({ t: "done", id: J.id });
}
const changed = (id) => { shelf = null; lists.delete(id); hot.clear(); held8 = 0; news = tidy = true; };      // 清單換了：這一則做完要是還有時間就告訴大家，沒有就等下一則
async function forget(k) { jobs.delete(k); await batch([q("DELETE FROM x_job WHERE k = ?", k)]); tidy = true; }
async function drop(p, m, say) { if (hash(m.k)) await forget(m.k); say({ t: "ok" }); }
async function del(p, m, say) { const id = sceneOf(m.id); if (!id) return say({ t: "no", why: "NONE" }); await batch([q("DELETE FROM scene WHERE id = ?", id), q("DELETE FROM uses WHERE scene = ?", id), q("DELETE FROM x_card WHERE scene = ?", id)]); changed(id); say({ t: "ok" }); }
async function top(p, m, say) { await batch([q("UPDATE scene SET ord = (SELECT COALESCE(MIN(ord), 0) - 1 FROM scene) WHERE id = ?", sceneOf(m.id))]); shelf = null; news = true; say({ t: "ok" }); }
async function room4(p, m, say) { const J = await waiting(true); say({ t: "ok", rows: await count(), tidy: tidy || J.some((j) => !j.all), jobs: J }); }      // tidy：還有事沒做完，再問一次

// 沒有人用的包（刪掉的場景、換掉的舊版、放棄的上傳）一次刪一點，沒刪完的下一則訊息再刪。找和刪都是資料庫自己做
async function sweep() {
  const [r] = await batch([q("DELETE FROM piece WHERE rowid IN (SELECT p.rowid FROM piece AS p WHERE p.hash IN (SELECT d.hash FROM (SELECT DISTINCT hash FROM piece) AS d WHERE NOT EXISTS (SELECT 1 FROM uses WHERE uses.hash = d.hash) AND d.hash NOT IN (SELECT json_extract(j.value, '$[0]') FROM x_job, json_each(x_job.pieces) AS j) LIMIT 16) LIMIT 64)")]);
  if (held >= 0) held -= r.meta.changes; if (!r.meta.changes) tidy = false;
}

// ── 每個人自己存的鏡頭（只有自己看得到） ──
const camOf = (k) => typeof k === "string" && /^[a-z0-9]{1,16}$/.test(k) ? k : "";
const shots = (p, id, from, most = MOST.cams) => all("SELECT k, data, length(data) = length(CAST(data AS BLOB)) AS a FROM x_cam WHERE who = ? AND scene = ? ORDER BY at LIMIT ? OFFSET ?", p.id, id, most, from), shot = (r) => ({ t: "cam", k: r.k, j: r.a ? r.data : plain(r.data) });
async function cams(p, m, say) { let k = int(m.from || 0, 0, 99), left = ALL - 200; const from = k; for (const r of k < 0 || !sceneOf(m.id) ? [] : await shots(p, m.id, k)) { const x = shot(r), w = wide(x) + 90; left -= w; spent += w; if (left < 0 || (k > from && late())) return say({ t: "ok", more: k }); say(x, true); k++; } say({ t: "ok" }); }
async function cam(p, m, say) {
  const id = sceneOf(m.id), k = camOf(m.k), d = id && k && m.d && typeof m.d === "object" && flat(m.d, 4) ? plain(JSON.stringify(m.d)) : ""; if (d[0] !== "{" || d.length > 3900) return say({ t: "no", why: "CAM" }); const n = await one("SELECT EXISTS (SELECT 1 FROM scene WHERE id = ?) AS there, (SELECT COUNT(*) FROM x_cam WHERE who = ? AND scene = ? AND k <> ?) AS here, (SELECT COUNT(*) FROM x_cam WHERE who = ?) AS mine, (SELECT COUNT(*) FROM x_cam) AS total", id, p.id, id, k, p.id);
  if (!n.there) return say({ t: "no", why: "NONE" }); if (n.here >= MOST.cams) return say({ t: "no", why: "CAMS" }); const st = [];
  // 滿了：自己存太多的，丟自己最舊的；整個房間太多的，先丟場景已經不在的，再丟存最多的那個人最舊的——一個人一直存，不會擠掉別人的
  if (n.mine >= MOST.camsMine) st.push(q("DELETE FROM x_cam WHERE rowid IN (SELECT rowid FROM x_cam WHERE who = ? ORDER BY at LIMIT ?)", p.id, n.mine - MOST.camsMine + 1)); else if (n.total >= MOST.camsAll) st.push(q("DELETE FROM x_cam WHERE rowid IN (SELECT c.rowid FROM x_cam AS c JOIN (SELECT who, COUNT(*) AS n FROM x_cam GROUP BY who) AS w ON w.who = c.who ORDER BY c.scene IN (SELECT id FROM scene), w.n DESC, c.at LIMIT ?)", n.total - MOST.camsAll + 1));
  st.push(q("INSERT INTO x_cam(who, scene, k, data, at) VALUES(?, ?, ?, ?, ?) ON CONFLICT(who, scene, k) DO UPDATE SET data = excluded.data", p.id, id, k, d, Date.now())); await batch(st); say({ t: "ok" });
}
async function uncam(p, m, say) { if (sceneOf(m.id) && camOf(m.k)) await batch([q("DELETE FROM x_cam WHERE who = ? AND scene = ? AND k = ?", p.id, m.id, m.k)]); say({ t: "ok" }); }

const OPS = { hi: hello, open, get, cams, cam, uncam }, OWN = { up, dir, put, more: (p, m, say) => more(p, m, say), drop, del, top, room: room4 }, own = (o, k) => Object.prototype.hasOwnProperty.call(o, k);
const oops = (what, e) => { console.log("錯誤", what, String((e && e.message) || e).slice(0, 200)); };
export async function onStart() { start(); await prepare(); await batch([q("DELETE FROM x_job WHERE at < ?", Date.now() - KEEP), q("DELETE FROM x_dir")]); stop(); }
// 同一個人開第二個分頁，會換掉第一個。平台要是先說新的進來、才說舊的離開，那一次離開就不能把新的那一頁的號碼丟掉。離開的時候只知道是誰，不知道是哪一條連線，所以用數的：進來幾次、離開幾次，還有剩就是人還在
const inside = new Map();
export async function onPlayerJoin(p) { inside.set(p.id, (inside.get(p.id) || 0) + 1); start(); try { await prepare(); await hello(p); } catch (e) { oops("進場", e); room.sendTo(p.id, { t: "no", why: "ERROR" }); } stop(); }
export function onPlayerLeave(p) { t0 = Date.now(); spent = 0; for (const J of jobs.values()) back(J, p.id); const n = inside.get(p.id) - 1; if (n > 0) inside.set(p.id, n); else { inside.delete(p.id); away(p); } call(); }
// 出錯的時候：上傳的那幾種可能帳記到一半，began 不清掉，下一個就會把記憶體裡的丟掉、從資料庫再讀。一般訪客的不會改到帳，只算這一則沒做成——不然有人一直送會出錯的，別人就一直慢
export async function onMessage(p, m) {
  start(); const now = Date.now(), t = (recent.get(p.id) || []).filter((a) => now - a < 6000); t.push(now); recent.delete(p.id); recent.set(p.id, t); if (recent.size > 300) recent.delete(recent.keys().next().value); if (!m || typeof m !== "object") return stop();
  const n = Number.isSafeInteger(m.q) ? m.q : 0, say = (x, ascii) => { x.q = n; if (ascii) send(p.id, x); else room.sendTo(p.id, x); }, op = typeof m.op === "string" ? m.op : "", mine = own(OWN, op), f = mine ? OWN[op] : own(OPS, op) ? OPS[op] : null;
  if (!f || (mine && !may(p))) { say({ t: "no", why: f ? "DENIED" : "OP" }); return stop(); }
  try { await prepare(); await f(p, m, say); call(); if (news && !late()) await spread(); if (tidy && !weak && !late() && asked < 40) await sweep(); stop(); } catch (e) { oops(op, e); say({ t: "no", why: "ERROR" }); if (!mine) stop(); }
}
