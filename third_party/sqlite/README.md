# SQLite

- 版本：3.55.0（2026-12-07，`SQLITE_SOURCE_ID` 開頭 `c63252be05c68d55`）
- 從哪裡來：官方的單檔版 <https://sqlite.org/2026/sqlite-amalgamation-3550000.zip>，SHA3-256 和下載頁公布的相同：
  `d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214`
- 放了哪些：`sqlite3.c`、`sqlite3.h`，一個字都沒有改
  - `sqlite3.c` SHA-256 `d16663a4682aed21b2e595c68d94758b94c1efba655636093cf18f12b4c1df5a`
  - `sqlite3.h` SHA-256 `40f64c4288bb9ec835d5f8926bfcbb610e715af625d4041a4d82beaaa3945ed6`
- 授權：公有領域（<https://sqlite.org/copyright.html>）

這是整個專案唯一的第三方程式，只有自己架的網站（`site/`）用到；引擎本身不用。
編譯選項寫在 `site/sqlite.c`（拿掉用不到的功能，例如載入外掛）。

換新版：到 <https://sqlite.org/download.html> 下載新的 amalgamation，核對 SHA3-256，換掉這兩個檔，改上面的版本和雜湊，再跑一次 `img2movie-tests 網站`。
