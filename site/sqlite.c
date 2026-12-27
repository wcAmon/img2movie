/* SQLite 的編譯選項放在這裡，三種建置方式（CMake、build.sh、開發用的腳本）就不會各寫各的。原始碼一個字都沒改：third_party/sqlite/ */
#define SQLITE_DQS 0                       /* 雙引號只能當名稱：寫錯的 SQL 會報錯，不會默默變成文字 */
#define SQLITE_THREADSAFE 2
#define SQLITE_DEFAULT_MEMSTATUS 0
#define SQLITE_DEFAULT_WAL_SYNCHRONOUS 1
#define SQLITE_TRUSTED_SCHEMA 0            /* 還原別人給的資料庫檔時，裡面的定義不能叫用危險的函式 */
#define SQLITE_LIKE_DOESNT_MATCH_BLOBS 1
#define SQLITE_USE_ALLOCA 1
#define SQLITE_OMIT_LOAD_EXTENSION 1
#define SQLITE_OMIT_DEPRECATED 1
#define SQLITE_OMIT_SHARED_CACHE 1
#define SQLITE_OMIT_PROGRESS_CALLBACK 1
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "../third_party/sqlite/sqlite3.c"
