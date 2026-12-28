# img2movie

![遺跡裡的早晨：女子牽著馬走過長滿常春藤的石頭遺跡](docs/img/ruins.jpg)

看一張圖，把它做成立體場景，再拍成影片的引擎。純 C++20，引擎沒有第三方函式庫（只有自己架的網站用 SQLite，放在 `third_party/`）；畫面用硬體光線追蹤（路徑追蹤）算出來：Linux 用 Vulkan，Mac 用 Metal，同一份著色器。

**不使用任何 text-to-3D 或 image-to-3D 模型。** 看圖的是 agent（或人）：看懂參考圖後，把場景寫成一個 JSON 檔，牆、柱、樹、藤蔓、人、馬、衣服都由程式產生。

| | |
|---|---|
| 做場景 | 一個 `film.json`：地形、模型、角色、燈光、鏡頭 |
| 做人 | 寫公分數，引擎從內部底模做出這個人；臉、體型、衣服、表情、說話、視線都能調，也能換成動物頭或機械手 |
| 看 | `look` 算單格、和參考圖並排；`check` 指出寫錯的地方 |
| 播放 | `play` 在瀏覽器裡播放、暫停、倒退、拖時間軸，攝影機可以自由移動 |
| 輸出 | `render` 輸出 mp4，中斷可以接著算，只改一個鏡頭就只重算那個鏡頭 |
| 走進去 | `pack` 把場景變成一個靜態網站（幾 MB）：電腦或手機的瀏覽器打開，照影片的鏡頭看、自己走、繞著人看，隨時暫停；不需要顯示卡伺服器 |
| 自己架站 | `export site` 做出一個完整的網站：場景清單、播放和探索、分享連結、用密碼登入上傳和管理。一個執行檔加一個資料庫檔，複製到任何 Linux 或 macOS 主機就能開 |
| 放進 Nomen Land | `export nomen` 做出一個房間的套件：大廳、播放和探索、分享連結；場景存在房間的資料庫，屋主在大廳上傳，不必換版本 |
| 一個場景一個檔 | `export scene` 把一個場景裝成 `.i2m`，從自己的網站或 Nomen Land 房間的網頁上傳 |
| 接 Blender | 場景匯出 `.glb`；Blender 做的模型、動畫、骨架、攝影機讀回來 |
| 接 kimodo.cpp | `motion` 用文字描述做出人的骨架動作 |

第一次來：看[教學](docs/tutorial/README.md)，從一張圖做到可以分享的網頁，每一步都有圖。交給 agent 做：請它先讀 [`AGENTS.md`](AGENTS.md)。

## 需要

| | Linux | Mac |
|---|---|---|
| 顯示卡 | 支援硬體光追（Vulkan 1.3，例如 RTX 系列）最快；沒有光追電路的卡（Vulkan 1.2）自動改用引擎自己的包圍盒樹，畫面一樣，慢 4–20 倍（看場景） | Apple M3 以後有光追電路：M4 Pro 算遺跡的一格（1920×1080、64 次取樣）約 8 秒；M1、M2 由系統用一般的運算單元代替，慢很多（沒試過） |
| 系統 | | macOS 15 以後 |
| 編譯 | g++ 或 clang（C++20）、cmake、ninja、`glslc`（或 `glslang`）、Vulkan 標頭 | Xcode 的命令列工具，再 `brew install cmake ninja glslang spirv-cross vulkan-headers` |
| 執行 | `ffmpeg`；場景裡有中文字的話，要有中文字型（Ubuntu：`fonts-noto-cjk`） | `ffmpeg` |

Mac 不需要裝 Vulkan（標頭只用到裡面的型別）。工具放在別的地方就加 `-DGLSLANG=路徑 -DSPIRV_CROSS=路徑 -DVULKAN_HEADERS=資料夾`。不想裝進系統，就抓 glslang、SPIRV-Cross、Vulkan-Headers 的原始碼到旁邊的資料夾自己編：glslang 加 `-DENABLE_OPT=OFF`，只要 `glslang-standalone` 和 `spirv-cross` 兩個目標，兩分鐘左右。
Blender 和 kimodo.cpp 是選用的。

## 開始

```sh
cmake -S . -B build -G Ninja && cmake --build build

./build/img2movie play films/ruins/film.json                 # 開 http://127.0.0.1:8095
./build/img2movie look films/ruins/film.json --t 16 --compare # 和參考圖並排
./build/img2movie person examples/people/film.json man        # 做人的工作台
./build/img2movie render films/ruins/film.json --out out/film.mp4

./build/img2movie pack films/ruins/film.json                 # 變成可以走進去的網頁版（films/ruins/walk/）
./build/img2movie walk films/ruins/film.json                 # 開 http://127.0.0.1:8096

./build/img2movie export site films/ruins/film.json --out out/site      # 自己架的網站；怎麼放到主機上看 out/site/README.md
./build/img2movie export scene films/ruins/film.json --out out/ruins.i2m  # 一個場景一個檔，之後從網站的管理頁上傳

./build/img2movie new films/mine --ref 我的圖.jpg             # 從自己的圖開始
```

從別的裝置看：`play`、`walk` 都可以加 `--tailnet`（只接受 Tailscale 與本機），或 `--allow 網段`。預設只有本機連得到。iPhone、iPad 請走 https：新版 WebKit 在沒加密的 `http://` 網頁上故意不做即時編譯（[Enhanced Security](https://bugs.webkit.org/show_bug.cgi?id=324968)，iOS 上的 Chrome 也一樣），慢十幾倍（用 WebKit 26.5 量，第一眼從 1 秒變 17 秒）。用 Tailscale 的話，`walk` 不必加 `--tailnet`，另外執行 `tailscale serve 8096`，打開它印出來的 https 網址。

## 怎麼運作

每一格都是時間的純函式：給定檔案和第 t 秒，畫面就確定了，沒有「上一格」。所以暫停、倒退、重播、跳到任何時間都不需要特別處理。布料、頭髮這類要模擬的東西先算好整段存起來，之後只是查表。

播放器移動時用低取樣加去噪，暫停後會逐漸累積到接近成品的畫質。

**走得進去的版本**是另一條路：`pack` 用影片版自己的程式把光、布料、頭髮先算好，壓成一塊一塊的資料；瀏覽器裡的引擎只負責查表和畫，不需要會追光線的顯示卡；手機會自動用比較省的設定。內容和引擎分開，加一個場景只是多一包資料。

瀏覽器裡的引擎是**一個 WASM 檔**（`web/live/engine.wasm.gz`，約 350 KB，著色器也在裡面）：鏡頭、時間軸、走路、人物的姿勢、挑看得到的東西、每一格怎麼畫，都是 C++。瀏覽器不讓 WASM 自己碰顯示卡和網路，所以外面留一層很薄的 JS，只轉接 WebGL2、抓檔案、收滑鼠鍵盤和觸控、改按鈕上的字。改了 `engine/web/`、`engine/live/`、`web/live/glsl/` 或 `engine/gfx/shaders/{material,shade}.glsl` 之後要重編：`WASI_SDK=…/wasi-sdk web/live/build.sh`（[wasi-sdk](https://github.com/WebAssembly/wasi-sdk/releases)，十幾秒）；忘了的話測試會說。

## 目錄

- `films/ruins`：完整例子，牽馬的女子走過羅馬遺跡
- `films/restaurant`：完整例子，照一張插畫做的餐廳門口：一家四口走過來、看菜單、推門進去，四個鏡頭，也走得進店裡
- `examples/`：小例子。`objects` 院子裡的一桌小東西、`night` 同一個院子的晚上、`water-glass` 後院的水池和玻璃、`vehicles` 風車和車子、`motion-props` 會動的東西和拿在手上的東西、`motions` 人的動作（走停、坐下、拿東西、兩個人說話）、`blender` 接 Blender、`street` 教學做的那條街（一張畫 → 十個人的雨天路口）、`cinema` 水彩畫裡的老戲院門口、`runner` 照一張人物圖做的晨跑的人（動作是自己寫的）、`signs` 老街上的招牌和海報；人物有 `people` 廣場上的六個人、`styles` 精靈到動畫臉、`outfits` 穿搭、`parts` 換零件
- `engine/`：`core` 基礎、`geo` 網格、`gen` 生成器、`anim` 角色、`gfx` 算圖、`scene` 影片、`net` 播放器的伺服器、`live` 走得進去的版本（打包和解開）、`web` 瀏覽器裡的引擎（只編成 WASM）
- `web/live/`：播放頁、著色器、編好的引擎（`engine.wasm.gz`）
- `site/`：自己架的網站：伺服器、頁面、[架設說明](site/deploy/README.md)、[測試](site/test/README.md)
- `assets/`：人物底模、16 張預設臉、內建動作
- `tools/`：`motion/rig.py` 自己寫動作片段用的骨架和反算、`human/` 產生底模和預設臉的程式
- [`AGENTS.md`](AGENTS.md)：**寫影片的人（或 agent）從這份開始**：指令、`film.json` 每一段的欄位，和什麼時候看哪一份手冊
- `docs/skills/`：給 agent 照著做的手冊。[總流程](docs/skills/scene/SKILL.md)（一張圖 → 影片，先讀）、[做人](docs/skills/person/SKILL.md)、[做動作](docs/skills/motion/SKILL.md)、[做成走得進去的場景](docs/skills/walkin/SKILL.md)、[發布](docs/skills/publish/SKILL.md)
- `docs/tutorial/`：給人看的[教學](docs/tutorial/README.md)和[這個引擎怎麼運作](docs/tutorial/how-it-works.md)
- [`docs/design.md`](docs/design.md)：從照片到可以走進去的場景，整體設計和三個階段

## 環境變數

| | |
|---|---|
| `I2M_GPU` | 用哪張顯示卡（預設挑剩餘顯存最多、有光追的） |
| `I2M_VRAM_MB` | 顯存上限 |
| `I2M_SLICE_MS` | Mac、和沒有光追電路的卡：一次最多佔用顯示卡幾毫秒（預設 Mac 25、其他 50）。畫面切成小段算，桌面不會卡住；`0` 是一次算完 |
| `I2M_SOFT` | `1`：有光追電路也不用，改走引擎自己的包圍盒樹（檢查畫面用） |
| `I2M_THREADS` | CPU 執行緒數 |
| `I2M_CACHE_GB`、`I2M_FRAMES_GB` | 模型與模擬快取（預設 2）、影格快取（預設 12）的上限 |
| `I2M_KIMODO` | kimodo.cpp 的資料夾（預設 `../kimodo/kimodo.cpp`） |

## 測試

```sh
./build/img2movie-tests            # 全部
./build/img2movie-tests GLB        # 名字含「GLB」的
```

## 授權和出處

img2movie 以 [Apache License 2.0](LICENSE) 授權。別人的東西和各自的條款都列在 [`THIRD_PARTY.md`](THIRD_PARTY.md)。

人物底模整理自 Google 的 [GNM](https://github.com/google/GNM)（Apache 2.0），只取網格、尺寸和表情的統計資料；`tools/human/make_base.py` 是產生它的程式，引擎執行時不需要 GNM。說明在 [`assets/human/NOTICE.md`](assets/human/NOTICE.md)；16 張預設臉怎麼來的也在那裡。

`assets/motion/` 的動作片段是用 kimodo.cpp 照一句話做的（模型是 NVIDIA 的 Kimodo SOMA RP v1.1，[NVIDIA Open Model License](https://www.nvidia.com/en-us/agreements/enterprise-software/nvidia-open-model-license/)）；每一段用的句子在它自己的 `prompt.txt`。模型不在這裡。

`examples/street` 的參考圖是 Gustave Caillebotte 1877 年的《巴黎街道，雨天》（公有領域）；遺跡、餐廳、電影院、跑者的參考圖是作者自己生成的。網站用的 [SQLite](third_party/sqlite/README.md) 也是公有領域。

## 限制

- 人可以寫幾歲（3 歲以上），更小的嬰兒做不出來。臉拉近到只剩眼睛或嘴角，看得出是電腦做的（皮膚沒有毛孔）。口型要自己寫，或用自動說話，不會照聲音對嘴。
- `wear` 的衣服跟著身體動，不做布料模擬；很胖的人配動作很大的片段，手臂可能碰到身體。
- 四足動物目前只有馬（走路）。
- Blender 的貼圖會烘成頂點顏色，細字和精細圖樣會糊（招牌、海報用形狀清單的 `text`、`picture` 做，邊緣是銳利的）；形狀鍵、Draco 壓縮不支援。
- 文字不支援彩色表情符號、可變字型和字距微調。
- 匯出到 Blender 時，程式算的花紋只剩平均顏色；會變形的角色停在指定的那一刻。
- 影片沒有自動配樂，可用 `render --audio 檔案` 加上聲音。
- 走得進去的版本比影片簡單：葉子和髮絲是照同樣的分布重新長的，細的布褶會少一些，倒影是拼出來的，不能換日夜。`pack` 做完會列出這個場景有哪些地方和影片不一樣。
