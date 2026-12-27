# 從一張圖到可以分享的網頁

這份教學把一張畫做成一支短片，再變成瀏覽器裡可以走進去的街道，最後放上自己的網站。裡面的每一張圖都是照著步驟真的跑出來的；做好的檔案在 [`examples/street`](../../examples/street/film.json)，可以打開對照。

參考圖是 Gustave Caillebotte 1877 年畫的《巴黎街道，雨天》（公有領域）。

> 可以自己做，也可以交給 agent：把圖給它，跟它說「讀 `AGENTS.md`，把這張圖做成可以走進去的場景」。它做的是一樣的步驟，你在每一步看圖、說哪裡不像就好。
>
> 想知道引擎背後怎麼做到的，看 [這個引擎怎麼運作](how-it-works.md)。

## 0. 準備

先照 [`README.md`](../../README.md) 的「需要」和「開始」把程式編好，再開一部新片：

```sh
./build/img2movie new films/street --ref 圖.jpg --title "巴黎街道，雨天"
```

`films/street/film.json` 就是整部影片：地面、房子、人、光、鏡頭都寫在裡面，用文字編輯器打開改。改完存檔，再用下面的指令看。

## 1. 看圖，量尺寸

先不寫檔案。在圖上找兩樣東西：**地平線**，和每個東西的**腳底**。

![在參考圖上量](img/1-measure.jpg)

- 路上站著的人，眼睛都落在同一條線上，那就是地平線。所以鏡頭和人的眼睛一樣高：1.66 公尺。
- 腳底離地平線愈近，東西就愈遠：**離多遠＝鏡頭高 × 焦距 ÷ 腳底低幾個像素**。焦距由視角決定，這張圖高 970 像素、猜視角 40 度，焦距是 1333。
- 算出來過馬路的人有 1.8 公尺高（含帽子），是一個人的高度，表示視角猜對了。要是算出 2.5 公尺，就換一個視角再算。

量到的數字寫成筆記，後面每一步都照著它做。式子和常見視角的焦距在[場景手冊的第二節](../skills/scene/SKILL.md)。

## 2. 先用方塊對鏡頭

照量到的數字放幾個方塊，算一格和參考圖並排：

```sh
./build/img2movie look films/street/film.json --t 4 --compare
```

```jsonc
"shots": [ { "name": "參考圖那一刻", "from": 0, "to": 8, "at": [0, 1.66, 0], "look": [0, 1.30, -10], "fov": 40 } ],
"models": { "柱子": { "make": "shape", "material": "paint", "color": "#1d6b4c", "parts": [ { "box": [0.24, 4.1, 0.24], "at": [0, 2.05, 0] } ] } },
"place": [ { "id": "路燈的位置", "model": "柱子", "at": [0, -7.2] } ]
```

![四個階段](img/2-stages.jpg)

左上是參考圖，右上是這一步：樓、路燈、店面、人都只是方塊，但**位置和大小已經對了**。這一步沒對好，後面做得再細都不像，所以值得多花幾分鐘。

## 3. 大的東西

左下是第二個階段：樓有了窗戶、陽台、鋅板屋頂和煙囪，路燈是一條輪廓繞一圈做出來的，地上的石頭一塊一塊鋪。寫法不難，都是基本形狀拼的：

```jsonc
"models": {
  "樓": { "make": "shape", "material": "plaster", "parts": [
    { "box": [34, 17, 12], "at": [17, 13.2, 6], "round": 0 },
    { "box": [1.0, 2.1, 0.18], "at": [1.7, 6.65, 0], "round": 0, "material": "paint", "color": "#6f828e",
      "repeat": { "count": 13, "step": [2.6, 0, 0], "rows": 5, "rowStep": [0, 3.4, 0] } } ] } }      // 13 排、5 層窗戶
```

這一步踩到的坑，後來都寫進手冊了：

- 中間那棟尖角的樓，兩翼做 12 公尺厚就從對方身上穿出來。改成只有 2.4 公尺厚，反正看不到裡面。
- 遠處的樓太清楚。霧預設只算到 80 公尺，`"maxDist": 320` 之後遠近就出來了。
- 石頭材質本來帶青苔，巴黎的街道長滿綠色。

## 4. 人

右下是加上人的樣子。十個人，每個人都是「身高、身材、衣服、走哪條路線」：

```jsonc
"paths": { "人行道上": [[0.27, -14], [0.27, 9]] },
"actors": [
  { "id": "紳士", "make": "human", "path": "人行道上", "start": 7.8, "speed": 0.85, "motion": "walk", "seed": 4, "height": 1.74, "body": { "sex": "male" },
    "beard": 0.014, "beardStyle": "mustache", "hands": { "left": { "at": [-0.14, 1.33, 0.25], "grip": "fist" } },
    "wear": [ { "kind": "shirt", "color": "#eceae2" }, { "kind": "trousers", "color": "#cfc4be", "material": "wool" }, { "kind": "vest", "color": "#566370", "buttons": 6 },
              { "kind": "coat", "color": "#3a4046", "material": "wool" }, "shoes", { "kind": "hat", "crown": 0.17, "brim": 0.05, "curl": 0.35, "color": "#141416" } ] } ]
```

傘是一個物件，寫「握在紳士的左手、保持直立」就會跟著他走。女士的右手寫「搭在紳士的左前臂上」，走路時手會一直搭著。

`person` 是專門看一個人的工作台，四面、臉、表情和公分數都在一張圖上：

```sh
./build/img2movie person films/street/film.json 紳士
```

![人物工作台](img/3-person.jpg)

這些臉都是憑空生成的（換 `seed` 就換一張臉），沒有照著畫裡的人做。參考圖是真人的照片時也一樣。

## 5. 光和顏色

陰天沒有影子，整個天空都在發光，所以太陽幾乎關掉，把天空寫成畫裡的顏色。`--compare` 除了並排，還會把畫面分成 4×3 格印出數字：

```
第 1 列第 1 欄  亮度 0.519｜0.463（×1.12）  紅/綠 1.09｜1.08  藍/綠 0.78｜0.80
整張            0.328｜0.311（×1.06）
```

左邊是參考、右邊是現在，括號裡是差幾倍。先調到整張在 0.9–1.1 倍之間，再看哪一格差最多。

這張圖差最多的是傘下的兩張臉：天空被傘擋住，只剩地面反上來的一點光。畫家可以直接畫亮，拍片的人會補一盞燈，這裡也一樣，在兩個人前面放一盞很大很柔的燈，跟著他們走：

```jsonc
"lights": [ { "at": { "of": "紳士", "offset": [0.7, 1.5, 2.1] }, "color": "#e4e9f0", "power": 7, "radius": 0.5 } ]
```

## 6. 動和鏡頭

畫裡的一瞬間放在第 4 秒，前後各加幾秒。鏡頭和兩個主角一樣快地往後退，他們就一直在畫面裡同樣的位置。前面接一個路口的遠景，後面接兩個人的近景，就是一支 9 秒的短片：

![三個鏡頭](img/4-shots.jpg)

人走起來對不對，用數字查比用眼睛快。這一行會找出打滑、突然跳一下、兩腳懸空、穿牆：

```sh
./build/img2movie check films/street/film.json --motion
```

最後算成影片：

```sh
./build/img2movie render films/street/film.json --size 828x628 --spp 16 --out out/試看.mp4      # 先看整段的動作
./build/img2movie render films/street/film.json --out out/巴黎街道.mp4
```

## 7. 走進去

影片只拍得到前面。走進去的人會回頭，所以先補背後：鏡頭後面和左右再放幾棟同樣的樓，紅色店面的樓上補三層。這些是猜的，畫裡沒有。

```jsonc
"explore": { "area": [-11.5, -24, 2.1, 7] }      // 人可以走的範圍：公尺，[x 起, z 起, x 到, z 到]
```

```sh
./build/img2movie pack films/street/film.json      # 光、動作、布料先算好，壓成一包資料
./build/img2movie walk films/street/film.json      # 在自己的電腦上打開
```

![在瀏覽器裡](img/5-walk.jpg)

按 1 照影片的鏡頭看、2 用走的、3 用飛的、4 繞著一個人看、5 跟著一個人走；空白鍵隨時暫停。擺好的鏡頭可以存下來，再算成影片品質的畫面。

這條街打包後是 3.7 MB：房子和地面 0.8 MB，十個人和一匹馬的樣子、衣服、動作 2.8 MB。打開網頁時先收 0.75 MB 就看得到第一眼，人物和細節隨後補上；在自己的電腦上打開，1 秒就全部到齊。能走的地方有 427 平方公尺。打包完會列出和影片不一樣的地方，這條街只有一處：水裡的人物倒影，要那個人自己也在畫面裡才看得到。

## 8. 分享

```sh
./build/img2movie export scene films/street/film.json --about "1877 年的巴黎，雨剛停"      # 一個場景一個檔：out/street.i2m
./build/img2movie export site out/street.i2m --out out/site                              # 可以自己架的完整網站
```

`out/site` 整個資料夾就是網站：設好管理密碼就能開，有場景清單、分享連結（可以指到某一秒）和上傳用的管理頁。放到主機上的步驟在資料夾裡的 `README.md`。

![自己架的網站](img/6-site.jpg)

也可以放進 Nomen Land 變成大家走得進來的房間。三種做法和公開前要檢查的事，在[發布手冊](../skills/publish/SKILL.md)。

## 接下來

| 想做 | 讀 |
|---|---|
| 自己的場景 | [場景手冊](../skills/scene/SKILL.md)、[零件、材質、擺放](../skills/scene/pieces.md) |
| 更像的人 | [做人](../skills/person/SKILL.md) |
| 更多動作 | [做動作](../skills/motion/SKILL.md)，例子在 [`examples/motions`](../../examples/motions/film.json) |
| 走得進去的場景要注意什麼 | [做成可以走進去的場景](../skills/walkin/SKILL.md) |
