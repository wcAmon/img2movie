// 網站的資料庫：一個 SQLite 檔。場景（目錄的原文）、每一包的內容、引擎、密碼、登入、上傳到一半的東西、存好的鏡頭。
// 前四張表和 Nomen Land 房間的一樣；x_ 開頭的是這個網站自己的。
// 只能在同一條執行緒用。別的程式（例如 img2movie-site add）同時改同一個檔沒關係：version() 會變，手上的舊資料就會重讀。
#pragma once
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "../engine/live/parcel.h"
#include "../engine/net/http.h"

struct sqlite3;
struct sqlite3_stmt;

namespace i2m {

struct Db {
    sqlite3* h = nullptr; std::unordered_map<std::string, sqlite3_stmt*> ready;      // ready：準備好的查詢，重複用
    u64 changes = 0, looks = 0;                                               // 改過幾次；其中場景清單改過幾次（只收一包內容的時候清單沒有變，不必重讀）
    int code = 0; std::string err; bool busy = false;                         // 最近一次失敗的原因；busy：碰到別的程式占著（用的人自己清掉）
    // 別的程式占著資料庫的時候最多等多久（毫秒）。命令列可以等。網站只有一條執行緒，一等大家都停住，所以讀的只等一下下、要改的完全不等，記下來過一會兒再試（app.cpp）
    int readWait = 5000, writeWait = 5000;
    ~Db() { close(); }
    bool open(const std::string& path, bool readOnly, std::string* why); void close();
    bool raw(const std::string& path, bool readOnly);                         // 只打開，不管是不是我們的檔、也不改它的設定
    bool exec(const char* sql); bool write(const char* sql); bool fail();     // write：會改東西的，照 writeWait 等
    void patience(int read, int write);
};
struct Query {                                                                // Query q(db, "SELECT … WHERE id = ?1"); q.text(id); while (q.row()) …
    Db& db; sqlite3_stmt* s = nullptr; int n = 0; bool bad = false;
    Query(Db& d, const char* sql); ~Query(); Query(const Query&) = delete;
    Query& text(const std::string& v); Query& blob(const std::string& v); Query& num(i64 v);      // 照順序填進 ?1、?2…：值永遠不會變成 SQL 的一部分
    bool row(); bool run();                                                   // run：不要結果的那種；做得成才回 true
    std::string str(int i) const; i64 i(int i) const;
};
struct Change {                                                               // 一起成功或一起不算：沒有呼叫 done() 就全部退回
    Db& db; bool open; explicit Change(Db& d) : db(d), open(d.write("BEGIN IMMEDIATE")) {} ~Change() { if (open) db.exec("ROLLBACK"); }
    bool done(bool look = true) { if (!open || !db.exec("COMMIT")) return false; open = false; db.changes++; db.looks += look; return true; }      // look：場景清單可能變了
};

struct SceneRow {
    std::string id, title, list, meta; u64 bytes = 0; i64 ord = 0, at = 0;    // 和資料表一樣
    std::string about, cover; bool hidden = false; f64 seconds = 0; size_t pieces = 0; std::vector<std::string> first;      // 從 meta、list 讀出來、檢查過的；first：第一眼要用的那幾包
    bool ownTitle = false, ownAbout = false, ownCover = false;                // 在網站上改過的項目：再上傳新的一版時，這幾項留著網站上的
};
struct UploadRow { std::string id, title; size_t pieces = 0, left = 0; u64 bytes = 0, leftBytes = 0; i64 at = 0; };
struct CamRow { std::string scene, name; i64 at = 0; };
struct Space { u64 scenes = 0, file = 0, free = 0, limit = 0; };              // 場景的內容、資料庫檔、磁碟還剩、自己設的上限（0＝沒有）

struct Store {
    Db db; std::string path; u64 limit = 0, cacheMax = 256u << 20;
    bool open(const std::string& path, std::string* err);
    u64 version();                                                            // 場景清單變過就會不一樣

    // 看
    const std::vector<SceneRow>& scenes();                                    // 照排好的順序，包含下架的
    const SceneRow* find(const std::string& id);
    bool shown(const std::string& hash);                                      // 上架的場景有沒有用到這一包（沒有的只給登入的人）
    u64 size(const std::string& hash, bool engine = false);                   // 這一包（或這一版引擎）多大，沒有就是 0。不會把內容讀出來
    // 從第 at 個位元組開始的一段，最多 most 個。常用的整包留在記憶體裡，大家共用同一份；記憶體放不下、或只要其中一段的，就只從資料庫讀那一小段
    HttpPart part(const std::string& hash, u64 at, u64 most, bool engine = false);
    std::shared_ptr<const std::string> piece(const std::string& hash);        // 整包；沒有就是空指標
    struct Look { const char* type = nullptr; int w = 0, h = 0; }; Look look(const std::string& hash);      // 封面：哪一種圖、多大。不是圖片，type 就是空的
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
    bool changePass(const std::string& pass);                                 // 換密碼（雜湊），同時把所有人登出：一起成功，中間沒有空檔
    int login(const std::string& token, i64 until, const std::string& pass);  // pass：剛剛拿來比對的那個雜湊。比對要花一段時間，這段時間裡密碼換過的話就不能算（401）。200、401、503（資料庫在忙）、500
    bool logged(const std::string& token, i64 now); bool logout(const std::string& token);
    void tidy(i64 now);                                                       // 過期的登入、放了一個星期沒傳完的
    bool shrink(int pages);                                                   // 刪掉的空間還給磁碟，一次一點；還有剩就回 true

    // ---- 內部 ----
    // 記憶體裡的內容：recent 最前面的是剛剛用過的。inUse：所有還活著的加起來多大（包括已經不留、但是還有人正在收的），任何時候都不超過 cacheMax 加上每條連線手上的一小段
    struct Kept { std::shared_ptr<const std::string> data; std::list<std::string>::iterator at; };
    std::list<std::string> recent; std::unordered_map<std::string, Kept> kept; i64 keptAt = -1; std::shared_ptr<u64> inUse = std::make_shared<u64>(0); u64 loaded = 0;      // loaded：一共從資料庫讀出多少（測試看的）
    void forget(); void fresh(); bool room(u64 n); std::shared_ptr<const std::string> hold(std::string&& data);
    std::vector<SceneRow> rows; u64 rowsAt = ~0ull; Space space_; u64 spaceAt = ~0ull; std::unordered_set<std::string> shown_; u64 shownAt = ~0ull; std::unordered_map<std::string, Look> looks_;
    std::string trouble(int* status); bool sweep();
};

// 備份：正在用的資料庫也可以備份（得到的是那一刻的樣子）。先寫到旁邊、檢查過才換上去；目的地是網站正在用的檔就不做。
// 還原：檢查過才換，網站開著也可以；登入的憑證一律不留（不然登出過、換過密碼的又能用了），密碼會回到備份那時候的。
bool backupDb(const std::string& from, const std::string& to, std::string* err);
bool restoreDb(const std::string& from, const std::string& to, std::string* err);

}  // namespace i2m
