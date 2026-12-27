# 測試自己架的網站

都在專案最外層的資料夾執行。六種測試各看不同的東西：

| 測什麼 | 怎麼跑 | 大約多久 |
| --- | --- | --- |
| 資料庫、`.i2m`、密碼、權限、上限、奇怪的要求、佔著不收的人、備份還原 | `build/img2movie-tests 網站` | 10 秒 |
| 瀏覽器讀 `.i2m` 的那一支不收奇怪的檔案 | `node site/test/parcel.mjs` | 1 秒 |
| 真的瀏覽器從頭用到尾（Chromium 和 WebKit、桌機和手機大小） | `node site/test/site.mjs build/img2movie-site 場景.i2m 另一個.i2m` | 2 分鐘 |
| 第一次來的訪客會碰到的狀況：重新整理、網路斷掉、畫面被系統收走、舊的瀏覽器、開著注音按快捷鍵、手機的大小 | `node site/test/visit.mjs build/img2movie-site 場景.i2m` | 3 分鐘 |
| 亂數弄壞的檔案和要求（帶記憶體檢查） | `sh site/test/build.sh out/t && out/t/fuzz 30` | 1 分鐘 |
| 可以同時服務多少人 | 先開著網站（`img2movie-site --proxy`），再跑 `out/t/load 8097 ruins 300` | 10 秒 |

## 瀏覽器測試

需要 [Playwright](https://playwright.dev/)：

```sh
npm i playwright && npx playwright install chromium webkit
img2movie export scene films/ruins/film.json --out out/ruins.i2m        # 測試用的兩個場景：有鏡頭、有人的，和隨便另一個
img2movie export scene examples/people/film.json --out out/people.i2m
node site/test/site.mjs build/img2movie-site out/ruins.i2m out/people.i2m
```

- 只跑其中一種：後面加 `chromium` 或 `webkit`、`desk` 或 `phone`。
- 訪客那一個（`visit.mjs`）用法一樣，場景給一個有人的就好；後面加步驟的名字就只跑那幾步，例如 `node site/test/visit.mjs build/img2movie-site out/people.i2m webkit 重新整理`。
- Playwright 裝在別的資料夾：`PLAYWRIGHT_DIR=那個資料夾 node site/test/site.mjs …`
- 存截圖：`SHOTS=out/shots node site/test/site.mjs …`；失敗的那一步會存成 `fail-….png`。
- 每次都用新的暫存資料庫、亂數產生的密碼和自己的埠（4616，用 `PORT` 換），不會碰到真的網站。
- 要真的顯示卡。同一時間不要跑好幾個，畫面太慢會等不到。

## 亂數測試

`fuzz 秒數 種子`。會印出種子；出錯的話用同一個種子再跑，前半（檔案和資料庫）會照同樣的順序重來。
改了 `engine/net/http.cpp`、`engine/live/parcel.cpp`、`site/` 的程式，至少換三個種子各跑 30 秒。

`build.sh` 需要編好的網頁（`site_files.inc`）：用 CMake 編過的話在 `build/gen/`，放在別的地方就寫在第二個參數。
