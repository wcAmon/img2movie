// 網站的資料庫：一個 SQLite 檔。場景（目錄的原文）、每一包的內容、引擎、密碼、登入、上傳到一半的東西、存好的鏡頭。
// 前四張表和 Nomen Land 房間的一樣；x_ 開頭的是這個網站自己的。
// 只能在同一條執行緒用。別的程式（例如 img2movie-site add）同時改同一個檔沒關係：version() 會變，手上的舊資料就會重讀。
#pragma once
#include <list>
#include <memory>
#include <unordered_map>

#include "../engine/live/parcel.h"

struct sqlite3;
struct sqlite3_stmt;

namespace i2m {

struct Db {
    sqlite3* h = nullptr; std::unordered_map<std::string, sqlite3_stmt*> ready; u64 changes = 0;      // ready：準備好的查詢，重複用
    int code = 0; std::string err;                                            // 最近一次失敗的原因
    ~Db() { close(); }
    bool open(const std::string& path, bool readOnly, std::string* why); void close();
    bool exec(const char* sql); bool fail();
};
struct Query {                                                                // Query q(db, "SELECT … WHERE id = ?1"); q.text(id); while (q.row()) …
    Db& db; sqlite3_stmt* s = nullptr; int n = 0; bool bad = false;
    Query(Db& d, const char* sql); ~Query(); Query(const Query&) = delete;
    Query& text(const std::string& v); Query& blob(const std::string& v); Query& num(i64 v);      // 照順序填進 ?1、?2…：值永遠不會變成 SQL 的一部分
    bool row(); bool run();                                                   // run：不要結果的那種；做得成才回 true
    std::string str(int i) const; i64 i(int i) const;
};
struct Change {                                                               // 一起成功或一起不算：沒有呼叫 done() 就全部退回
    Db& db; bool open; explicit Change(Db& d) : db(d), open(d.exec("BEGIN IMMEDIATE")) {} ~Change() { if (open) db.exec("ROLLBACK"); } bool done() { if (!open || !db.exec("COMMIT")) return false; open = false; db.changes++; return true; }
};

struct SceneRow {
    std::string id, title, list, meta; u64 bytes = 0; i64 ord = 0, at = 0;    // 和資料表一樣
    std::string about, cover; bool hidden = false; f64 seconds = 0; size_t pieces = 0; std::vector<std::string> first;      // 從 meta、list 讀出來的；first：第一眼要用的那幾包
};
struct UploadRow { std::string id, title; size_t pieces = 0, left = 0; u64 bytes = 0, leftBytes = 0; i64 at = 0; };
struct CamRow { std::string scene, name; i64 at = 0; };
struct Space { u64 scenes = 0, file = 0, free = 0, limit = 0; };              // 場景的內容、資料庫檔、磁碟還剩、自己設的上限（0＝沒有）

struct Store {
    Db db; std::string path; u64 limit = 0, cacheMax = 256u << 20;
    bool open(const std::string& path, std::string* err);
    u64 version();                                                            // 內容變過就會不一樣

    // 看
    const std::vector<SceneRow>& scenes();                                    // 照排好的順序，包含下架的
    const SceneRow* find(const std::string& id);
    std::shared_ptr<const std::string> piece(const std::string& hash);        // 沒有就是空指標；常用的留在記憶體
    std::shared_ptr<const std::string> engine(const std::string& hash);       // gzip 壓過的
    Space space(); std::vector<UploadRow> uploads(); std::vector<CamRow> cams(); bool cam(const std::string& scene, const std::string& name, std::string& shots);

    // 改。回空字串＝做好了，不然是給人看的原因；status 是對應的 HTTP 狀態碼
    std::string begin(const std::string& dir, Parcel& p, std::vector<std::string>& need, int* status);      // 開始上傳：給目錄，回缺哪幾包。斷了再叫一次就會接著
    std::string put(const std::string& hash, const std::string& data, int* status);                         // 一包內容：只收正在等的，雜湊要對
    std::string finish(const std::string& id, int* status);                                                 // 都到齊了：換上新的
    std::string cancel(const std::string& id, int* status);
    std::string edit(const std::string& id, const std::string* title, const std::string* about, const bool* hidden, int* status);
    std::string cover(const std::string& id, const std::string& picture, int* status);
    std::string order(const std::vector<std::string>& ids, int* status);
    std::string erase(const std::string& id, int* status);
    std::string keepCam(const std::string& scene, const std::string& name, const std::string& shots, int* status); std::string dropCam(const std::string& scene, const std::string& name, int* status);
    bool putEngine(const std::string& hash, const std::string& gz, u64 bytes);      // 留最近三版：換新版的時候，已經打開的頁面還拿得到它要的那一版

    // 設定、登入
    std::string get(const char* k); bool set(const char* k, const std::string& v);
    bool login(const std::string& token, i64 until); bool logged(const std::string& token, i64 now); void logout(const std::string& token); void logoutAll();
    void tidy(i64 now);                                                       // 過期的登入、放了一個星期沒傳完的
    bool shrink(int pages);                                                   // 刪掉的空間還給磁碟，一次一點；還有剩就回 true

    // ---- 內部 ----
    struct Kept { std::shared_ptr<const std::string> data; std::list<std::string>::iterator at; };
    std::list<std::string> recent; std::unordered_map<std::string, Kept> kept; u64 keptBytes = 0; i64 keptAt = -1; void forget();
    std::vector<SceneRow> rows; u64 rowsAt = ~0ull; Space space_; u64 spaceAt = ~0ull;
    std::string trouble(int* status); bool sweep(); std::shared_ptr<const std::string> keep(const std::string& hash, std::string&& data);
};

// 備份：正在用的資料庫也可以備份（得到的是那一刻的樣子）。還原：檢查過才換，網站開著也可以
bool backupDb(const std::string& from, const std::string& to, std::string* err);
bool restoreDb(const std::string& from, const std::string& to, std::string* err);

}  // namespace i2m
