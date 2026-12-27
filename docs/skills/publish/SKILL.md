---
name: publish
description: 把打包好的場景送出去給別人看：裝成一個 .i2m 檔（img2movie export scene）、做成自己架的完整網站（export site）、做成 Nomen Land 的房間（export nomen），還有公開前的檢查和界線。場景已經 pack 過、要給別人連結、要放上網站或放進 Nomen Land 時使用；還沒打包先讀 walkin。
---

# 把場景送出去

## 先守住的界線

- **做檔案、在自己的電腦上打開，不用問。放到任何別人連得到的地方，先問屋主**：說清楚要放哪幾個場景、放在哪裡、誰看得到。屋主說可以，才放。
- 先試、再公開：自己看過 → 屋主看過 → 屋主說可以 → 公開。
- 密碼、token、金鑰由屋主自己輸入和保管。不要替他想密碼、不要請他貼給你、不要寫進檔案或指令。
- 名稱、說明、封面會給所有人看到：不要寫真人的姓名、地址、email。照片裡是真人的，臉要是生成的（見 [`person`](../person/SKILL.md)）。

## 選哪一種

| 想要 | 做法 |
|---|---|
| 自己或同一個網路的人看 | `img2movie walk`（見 [`walkin`](../walkin/SKILL.md)），不用這一份 |
| 一個場景給別人，或放進已經有的網站、房間 | 一：裝成一個檔 |
| 自己的網址：場景清單、分享連結、管理頁 | 二：自己架的網站 |
| 在 Nomen Land 有一間大家走得進來的房間 | 三：Nomen Land |
| 只有放靜態檔案的空間 | 把 `films/名字/walk/` 整個資料夾放上去就會動，不用後端 |

## 一、裝成一個檔

```sh
./build/img2movie pack films/名字/film.json                 # 正式的打包，不要加 --quick
./build/img2movie export scene films/名字/film.json --about "一句話說明"
```

得到 `out/名字.i2m`：資料、名稱、說明、封面都在裡面。

- `--id 代號`：出現在網址裡，只能用小寫英文、數字、減號。沒寫就用資料夾的名字。**同一個代號再上傳一次就是更新**，所以定了就不要改。
- `--title 名稱`：沒寫就用影片的 `title`。
- 封面會自動算一張（參考圖那一刻）；想用別的寫 `--cover 圖片`，不要就 `--no-cover`。
- 看到「在打包之後又改過」：忘了重新 `pack`。

## 二、自己架的網站

```sh
./build/img2movie export site out/名字.i2m --out out/site      # 也可以直接寫 film.json（要先 pack 過），一次好幾個都行
cd out/site
./img2movie-site passwd        # 請屋主自己輸入管理密碼（至少 10 個字，不會顯示）
./img2movie-site               # 打開 http://127.0.0.1:8097/　管理頁在 /admin
```

整個資料夾就是網站：一個執行檔、一個資料庫 `site.db`、說明和設定範例。之後加場景不用重做網站：管理頁上傳 `.i2m`，或 `./img2movie-site add 檔.i2m`。

**給屋主看之前，自己先看過：**

- [ ] 首頁：每個場景的封面、名稱、說明都對
- [ ] 每個場景打得開，播放、暫停、走路都可以（要檢查什麼見 `walkin` 第四節）
- [ ] 按「分享」複製連結，在另一個瀏覽器打開：是同一個場景、同一秒
- [ ] 手機寬度看一次首頁和場景頁

**放到主機上**：照資料夾裡的 `README.md` 做（複製、重編、開機自動啟動、https、備份）。三件事不能省：

1. **一定要 https**。iPhone 和新的 Safari 在 `http://` 網頁上慢十幾倍；密碼也會沒加密地送出去。
2. 伺服器維持只有本機連得到（預設就是），由 Caddy、nginx 或 Tailscale 對外。
3. 每天備份 `site.db`：`./img2movie-site backup 檔`。不要直接複製開著的資料庫。

更新網站的程式：對同一個資料夾再 `export site --out out/site` 一次，密碼和場景都留著。

## 三、Nomen Land

`img2movie` 只做檔案，**不會連到 Nomen Land，也碰不到 token**。上傳由你（agent）用自己的身分做：連線的設定放在使用者層級的 MCP 設定裡，不要寫進這個版本庫。

**以線上的說明書為準**：開始前先呼叫 `whoami` 確認身分，再用 `get_guide` 讀 `build/living-room` 和 `build/living-room/trial`。和這裡寫的不一樣，就照說明書。

```sh
./build/img2movie export nomen films/名字/film.json --out out/nomen --title "大廳的名字"
```

- `out/nomen/room/`：整包放進房間（頁面、引擎、`server.js`、說明、原始碼）。
- `out/nomen/scenes/*.i2m`：場景。**場景不在房間的檔案裡，在房間的資料庫裡**，進大廳之後上傳。所以以後加場景不用換房間的版本。

步驟：

1. **先告訴屋主**：要在哪一棟樓開試播房、叫什麼名字、放哪些場景。`whoami` 的 `lots` 是空的，就是還沒有地方可以放，跟屋主說，停在這裡。
2. **開試播房**：`create_living_room`，帶 `"trial": true`。試播房只有屋主、管理者和試看的人看得到。
3. **放檔案**：`room/` 裡每一個檔用 `create_room_upload` 傳上去（小的文字檔可以直接寫在呼叫裡），記下 `sha256`，再用**一次** `put_room_files` 全部放進去，帶一行 `note`。`dev/` 也要放：那是說明和原始碼，訪客看不到，下一個來改的人要用。
4. **自己先試**：打開 `get_space` 給的 `live_test_url`，或用 `test_room`；看 `server_js.faults` 有沒有錯。
5. **上傳場景**：屋主進大廳按「場景管理」→「選場景檔」。頁面要開著；斷線了再選同一個檔，會從沒傳完的地方接下去。平台限制傳的速度，`export nomen` 會印每個檔大約要幾分鐘，先告訴屋主。
6. **請屋主看**，把要看的地方列給他。要改就改，再請他看。
7. **屋主說可以，才 `go_live`**。只給 `room`：這間試播房直接變成公開的，場景都還在。

**改一間已經公開的房間**：開試播房時加 `copy_of`，改好、屋主說可以，再 `go_live` 帶 `replace` 換掉原來那間的檔案。試播房的資料庫是空的（場景不會跟著複製過去，試的時候要另外上傳一個）；原來那間的場景和連結都不變。改之前先讀房間裡的 `dev/README.md`、`dev/LOG.md`，每次都帶 `base_version`，做完在 `LOG.md` 加一段。回答 `ROOM_CHANGED`，就是別人也改過：先把對方改的併進來，問過屋主再用 `force`。

**給人的連結**：`/b/<地址>/<房間>` 是大廳，後面加 `?to=<場景代號>` 直接到那個場景，`?to=<代號>~<秒>` 從那一秒開始。頁面上的「分享」會幫你做好。

## 送出去之後

告訴屋主：連結、放了哪幾個場景、多大、在什麼機器和瀏覽器上看過、**哪些還沒試過**（真的手機、慢的網路），以及怎麼收回來（網站：`./img2movie-site remove 代號`；Nomen：`rollback`，或在大廳刪掉場景）。

## 毛病和原因

| 看到 | 多半是 |
|---|---|
| 「還沒打包過」 | 先 `img2movie pack`；打包在別的資料夾就加 `--dir` |
| iPhone 上很慢、卡住 | 網址是 `http://`。換成 https |
| 管理頁說「先設定密碼」 | 還沒執行 `./img2movie-site passwd` |
| 更新之後多出一個場景，不是換掉舊的 | 代號不一樣。用 `--id` 寫成和原來的一樣 |
| 搬到主機上執行不了 | 系統或處理器不同：`sh source/build.sh` 在那裡重編 |
| Nomen 拒收某個檔 | 看回答的 `details`；副檔名有限制（不收 `.wasm`、`.svg`），`export nomen` 已經避開，不要自己加檔案 |
