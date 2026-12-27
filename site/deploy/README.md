# 自己架的場景網站

這個資料夾就是完整的網站：首頁有場景清單，每個場景可以播放、暫停、走進去看，連結可以分享；你用密碼登入後可以上傳、改名、排順序、刪除。
只有一個執行檔和一個資料庫檔，不需要顯示卡，也不用另外裝資料庫。

| 檔案 | 是什麼 |
| --- | --- |
| `img2movie-site` | 伺服器。網頁和引擎都在裡面 |
| `site.db` | 資料庫：場景、設定、密碼的雜湊。**要備份的就是它** |
| `deploy/` | 開機自動啟動和 https 的設定範例 |
| `source/` | 伺服器的原始碼。換到不同種的電腦時，在那裡重編一次 |

## 1. 先在自己的電腦打開

```sh
./img2movie-site passwd      # 設管理密碼：至少 10 個字，太好猜的不收，輸入時不會顯示
./img2movie-site             # 開網站，按 Ctrl-C 結束
```

瀏覽器打開 <http://127.0.0.1:8097/>。管理頁在 <http://127.0.0.1:8097/admin>。

## 2. 放到主機上

把整個資料夾複製過去，例如：

```sh
rsync -a 這個資料夾/ 你@主機:img2movie-site/
```

主機的系統或處理器和做這個資料夾的電腦不一樣（例如 Mac 做的要放到 Linux），就在主機上重編一次，大約一兩分鐘：

```sh
sudo apt install g++         # 只有第一次要；Fedora 用 sudo dnf install gcc-c++
sh source/build.sh
```

分不出來一不一樣：直接執行 `./img2movie-site --help`，有印出說明就不用重編。

## 3. 讓它一直開著

**Linux**：執行檔歸 root（網站就算被攻破也改不了自己），資料庫放在 `/var/lib/img2movie-site`，只有它自己的使用者看得到。

```sh
sudo useradd --system --no-create-home --shell /usr/sbin/nologin img2movie
sudo install -D -m 755 img2movie-site /opt/img2movie-site/img2movie-site
sudo cp deploy/img2movie-site.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now img2movie-site
systemctl status img2movie-site        # 看有沒有開起來；記錄用 journalctl -u img2movie-site
```

之後對網站下指令，要用同一個使用者、同一個資料庫。把這一行放進 `~/.bashrc` 會方便很多，下面就用它：

```sh
site() { sudo -u img2movie /opt/img2movie-site/img2movie-site --db /var/lib/img2movie-site/site.db "$@"; }
site passwd        # 設管理密碼
site list
```

第 1 步已經在自己的電腦放過場景的話，用備份搬過去（不要直接複製 `site.db`）：在自己的電腦 `./img2movie-site backup 搬家.db`，把檔案放到主機的 `/tmp`，再 `site restore /tmp/搬家.db`。

**Mac**：照 `deploy/com.img2movie.site.plist` 開頭的說明做。

## 4. 加上 https（一定要做）

沒有加密的網址（`http://`）有兩個問題：

- **iPhone、iPad 和新版 Safari 會慢十幾倍**。這些瀏覽器在沒加密的網頁上故意不做即時編譯：同一個場景在同一台電腦上量，https 1.5 秒看到畫面，http 要 20 秒，之後每秒也只剩 14 格。
- 管理密碼會原封不動地在網路上傳。

三種做法選一種。伺服器本身都維持只有這台電腦連得到（預設就是），由前面那個程式負責對外。
這時候網站要加 `--proxy`（開機自動啟動的範例已經加了；自己打指令就是 `./img2movie-site --proxy`）：每個訪客都是經過前面那個程式來的，要看它送來的標頭才知道誰是誰。沒加的話，一個陌生人猜錯密碼，連你自己都會被擋。反過來，前面沒有這種程式就不要加。

| 情況 | 怎麼做 |
| --- | --- |
| 有自己的網域 | 裝 [Caddy](https://caddyserver.com/docs/install)，用 `deploy/Caddyfile`。憑證會自動申請和更新 |
| 主機上已經有 nginx | 用 `deploy/nginx.conf` |
| 只給自己和家人看，有用 Tailscale | 一行就好：`tailscale serve --bg 8097`，再打開它印出來的 `https://…ts.net` 網址 |

（`tailscale funnel --bg 8097` 則是讓整個網際網路都連得到。）

## 5. 放場景

從做影片的電腦匯出，一個場景一個檔：

```sh
img2movie pack 影片.json
img2movie export scene 影片.json --out 遺跡.i2m --about "清晨的石頭遺跡"
```

再打開管理頁把 `.i2m` 拖進去，或在主機上執行（檔案要放在那個使用者讀得到的地方，例如 `/tmp`）：

```sh
site add /tmp/遺跡.i2m
```

- 同一個場景（代號一樣）再放一次就是更新。只會傳有變的部分；在網站上改過的名稱、說明、封面會留著。
- 上傳到一半斷線會自己接著傳。關掉網頁也沒關係，再選一次同一個檔就會從斷掉的地方繼續。
- 封面：匯出時沒有的話，登入後打開場景，把畫面擺好，按右上角「設成封面」。
- 下架：首頁和連結都看不到，內容也要登入才拿得到。已經看過的人，瀏覽器裡可能還留著一份，這個收不回來。
- 指令都可以在網站開著的時候用：`list` 看有哪些、`remove 代號` 刪掉。

## 6. 備份和還原

```sh
site backup /var/lib/img2movie-site/備份.db         # 網站開著也可以；得到的是那一刻完整的一份
site restore /var/lib/img2movie-site/備份.db        # 換回備份的樣子：場景、設定、密碼都是
```

- 備份先寫到旁邊、整個檢查過，才換掉舊的那份。目的地不能是網站正在用的資料庫。
- 還原以後所有人都要重新登入，**管理密碼也回到備份那時候的**。如果是因為密碼外洩才換過密碼，還原完要再 `site passwd` 換一次。
- 備份檔裡有密碼的雜湊，不要放在別人拿得到的地方。
- 不要在網站開著的時候直接複製 `site.db`：可能複製到寫一半的內容。

每天自動備份（留七天，放進 `sudo crontab -u img2movie -e`）：

```
0 4 * * * /opt/img2movie-site/img2movie-site --db /var/lib/img2movie-site/site.db backup /var/lib/img2movie-site/backup-$(date +\%u).db
```

這些備份和網站在同一台機器上，主機壞了會一起不見，偶爾也抄一份到別的地方。

## 7. 更新網站的程式

在做影片的電腦上對同一個資料夾再匯出一次（只換程式，密碼和場景都留著），把新的 `img2movie-site` 和 `source/` 複製到主機，再換上去、重開服務：

```sh
img2movie export site --out 這個資料夾                                        # 在做影片的電腦上
sudo install -m 755 img2movie-site /opt/img2movie-site/img2movie-site        # 在主機上
sudo systemctl restart img2movie-site
```

已經打開網頁的人不會中斷：資料庫裡會留最近三版的引擎。
換好以後把每個場景都打開看一下：新版的打包格式變了的話，舊的場景會打不開，要重新匯出再放一次。先 `site backup`，有問題就能換回來。

## 遇到問題

| 情況 | 怎麼辦 |
| --- | --- |
| 忘記密碼 | 在主機上再執行一次 `site passwd`。舊的登入都會失效 |
| 登入說「錯太多次」 | 同一個位址錯 5 次要等 30 秒，之後每次加倍，最多 15 分鐘 |
| 自己沒打錯，卻說「錯太多次」 | 網站前面有代理，但是沒加 `--proxy`（或代理沒有送 `X-Forwarded-For`），所有人看起來都是同一個。記錄裡會有提醒 |
| 登入說「這個請求不是從這個網站的頁面送出來的」 | 前面的 nginx 少了 `proxy_set_header Host $http_host;` |
| 打開場景說「打不開這個場景」（資料解不開、格式比較新） | 場景和網站的程式不是同一版做的。用同一版的 `img2movie` 重新 `pack`、`export scene`，再放一次 |
| 說「資料庫正在忙」 | 正在 `add` 或 `restore` 很大的東西，等它做完再試。其他人照常看 |
| 「埠 8097 綁不上」 | 已經開著一個了，或別的程式在用：加 `--port 8098` 換一個 |
| 別台電腦連不到 | 預設只有這台連得到，請照第 4 步。只是要在家裡的網路試一下：`--host 0.0.0.0` |
| 分享出去的預覽沒有圖，或網址不對 | 加 `--url https://你的網址` |
| 想限制場景佔的空間 | 加 `--limit 2000`（MB） |

`img2movie-site --help` 有全部的選項。
