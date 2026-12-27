// 房間資料庫的替身：平台給 server.js 的 db 是 D1 的樣子（prepare／bind／all／first／run／batch），這裡用 node:sqlite 做出一樣的介面，
// 並且照平台的限制擋：一個 callback 50 個查詢（batch 裡每一句都算）、一個值 1 MiB、一次回答 4 MiB、
// 不准 BEGIN／COMMIT／SAVEPOINT／ATTACH／VACUUM／設定用的 PRAGMA。錯誤訊息都用「db:」開頭。回來的列，欄位照名字排序。

const emit = process.emitWarning;
process.emitWarning = (w, ...a) => (String((w && w.message) || w).includes("SQLite is an experimental") ? undefined : emit.call(process, w, ...a));
const { DatabaseSync } = await import("node:sqlite");

// 花了多久：只算這條執行緒真的用掉的 CPU 時間（毫秒）。用牆上的時間的話，電腦同時在忙別的（例如幾份測試一起跑），
// 被作業系統擱著等的時間也會算進來，好好的程式會被誤判成超時。舊的 Node 沒有 threadCpuUsage，退回牆上的時間
export const cpuNow = typeof process.threadCpuUsage === "function" ? () => { const c = process.threadCpuUsage(); return (c.user + c.system) / 1000; } : () => performance.now();

export const DB_LIMITS = { queries: 50, value: 1048576, answer: 4 * 1048576, queryMs: 50, size: 50 * 1048576 };
const REFUSED = /^\s*(begin|commit|end|rollback|savepoint|release|attach|detach|vacuum|pragma)\b/i;
const ROWS = /^\s*(select|with|values|explain)\b|\breturning\b/i;

export function openD1(file, { wal = true, over = () => false } = {}) {      // over：這個 callback 的時間用完了沒有。用完了，平台連查詢都不讓做
  const raw = new DatabaseSync(file);
  raw.exec(`PRAGMA max_page_count = ${DB_LIMITS.size / 4096}`);      // 平台就是這樣擋 50 MB 的：滿了，寫進去的那一句會出錯
  raw.exec("PRAGMA busy_timeout = 3000"); if (wal) raw.exec("PRAGMA journal_mode = WAL");      // 同一個檔會有兩個行程開著：server.js 那邊和測試這邊
  // 這個 callback 用掉多少：engine.mjs 在每個 callback 開始前歸零。rows、chars：拿回來幾列、進出幾個字（engine.mjs 的時鐘用）
  const use = { queries: 0, rows: 0, chars: 0, ms: 0, slow: 0, enabled: true };
  const err = (m) => new Error("db: " + m);

  function check(sql, args) {
    if (typeof sql !== "string" || !sql.trim()) throw err("statement must be a string");
    if (REFUSED.test(sql)) throw err("statement not allowed");
    if (/;\s*\S/.test(sql.replace(/'(?:[^']|'')*'/g, "''"))) throw err("one statement at a time");
    for (const a of args) {
      const t = typeof a;
      if (a === null || t === "number" || t === "boolean") { if (t === "number" && !Number.isFinite(a)) throw err("number must be finite"); continue; }
      if (t === "string") { if (Buffer.byteLength(a) > DB_LIMITS.value) throw err("value too large"); continue; }
      if (ArrayBuffer.isView(a) || Object.prototype.toString.call(a) === "[object ArrayBuffer]") { if (a.byteLength > DB_LIMITS.value) throw err("value too large"); continue; }
      throw err("cannot bind a value of type " + (a === undefined ? "undefined" : t));
    }
  }
  const norm = (a) => (typeof a === "boolean" ? (a ? 1 : 0) : a && typeof a === "object" ? (ArrayBuffer.isView(a) ? new Uint8Array(a.buffer, a.byteOffset, a.byteLength) : new Uint8Array(a)) : a);
  const sorted = (row) => { const o = {}; for (const k of Object.keys(row).sort()) o[k] = row[k]; return o; };

  // 真的跑一句
  function exec(sql, args) {
    const t0 = cpuNow();
    let results = [], changes = 0, last = 0;
    try {
      const st = raw.prepare(sql), a = args.map(norm);
      if (ROWS.test(sql)) results = st.all(...a).map(sorted);
      else { const r = st.run(...a); changes = Number(r.changes); last = Number(r.lastInsertRowid); }
    } catch (e) { throw err(String(e && e.message ? e.message : e)); }
    const letters = (v) => { if (typeof v === "string") use.chars += v.length; }; use.rows += results.length; args.forEach(letters); for (const r of results) for (const k in r) letters(r[k]);
    const ms = cpuNow() - t0;
    use.ms += ms;
    if (ms > DB_LIMITS.queryMs) use.slow++;
    if (results.length && Buffer.byteLength(JSON.stringify(results)) > DB_LIMITS.answer) throw err("answer too large");
    return { results, success: true, meta: { changes, last_row_id: last, duration: ms, rows_read: results.length } };
  }
  function count(n) {
    if (!use.enabled) throw err("not available here"); if (over()) throw err("the callback ran out of time");
    use.queries += n;
    if (use.queries > DB_LIMITS.queries) throw err("too many queries in one callback (" + use.queries + " > " + DB_LIMITS.queries + ")");
  }

  function statement(sql, args) {
    return {
      __sql: sql, __args: args,
      bind: (...a) => statement(sql, a),
      async all() { check(sql, args); count(1); return exec(sql, args); },
      async run() { check(sql, args); count(1); const r = exec(sql, args); return { ...r, results: [] }; },
      async first(col) {
        check(sql, args); count(1);
        const row = exec(sql, args).results[0];
        if (!row) return null;
        if (col === undefined) return row;
        if (!(col in row)) throw err("no such column in the answer: " + col);
        return row[col];
      },
      async raw() { check(sql, args); count(1); return exec(sql, args).results.map((r) => Object.values(r)); },
    };
  }
  const db = {
    prepare: (sql) => statement(sql, []),
    // 一筆交易：全部成功，或全部不算
    async batch(list) {
      if (!Array.isArray(list)) throw err("batch needs a list of statements");
      for (const s of list) { if (!s || typeof s.__sql !== "string") throw err("batch needs prepared statements"); check(s.__sql, s.__args); }
      count(list.length);
      if (!list.length) return [];
      raw.exec("BEGIN IMMEDIATE");
      try {
        const out = list.map((s) => exec(s.__sql, s.__args));
        raw.exec("COMMIT");
        return out;
      } catch (e) { try { raw.exec("ROLLBACK"); } catch { /* 已經退回了 */ } throw e; }
    },
  };
  return {
    db, use,
    reset() { use.queries = use.rows = use.chars = use.ms = use.slow = 0; },
    // 測試和檢查用：不算進限制
    query(sql, ...args) { const st = raw.prepare(sql); return ROWS.test(sql) ? st.all(...args) : st.run(...args); },
    size() { const r = raw.prepare("SELECT page_count * page_size AS n FROM pragma_page_count(), pragma_page_size()").get(); return Number(r.n); },
    close() { try { raw.close(); } catch { /* 已經關了 */ } },
  };
}
