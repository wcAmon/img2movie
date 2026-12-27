# 用 img2movie 把一張圖拍成影片

給 agent 看的入口。規則只有一條不能破：**不使用 text-to-3D、image-to-3D 模型**。看圖、判斷尺寸、寫場景是你的工作。

## 先讀哪一份

照順序做，每一步讀那一份；每份開頭都有「最短的路」。這份檔案後面是指令和欄位的查詢。

| 要做什麼 | 讀 |
|---|---|
| 1. 從一張圖（或一段描述）做出場景和影片：**從這裡開始** | [`docs/skills/scene/SKILL.md`](docs/skills/scene/SKILL.md)；形狀、材質、擺放的寫法在 [`pieces.md`](docs/skills/scene/pieces.md) |
| 2. 做一個人：體型、臉、頭髮、衣服、表情 | [`docs/skills/person/SKILL.md`](docs/skills/person/SKILL.md)；全部的欄位：衣服 [`clothes.md`](docs/skills/person/clothes.md)、臉 [`faces.md`](docs/skills/person/faces.md)、換零件 [`parts.md`](docs/skills/person/parts.md) |
| 3. 讓人和東西動起來：走路、坐、拿東西、車子、門、做新動作 | [`docs/skills/motion/SKILL.md`](docs/skills/motion/SKILL.md) |
| 4. 變成瀏覽器裡可以走進去的場景 | [`docs/skills/walkin/SKILL.md`](docs/skills/walkin/SKILL.md) |
| 5. 送出去：一個檔、自己架的網站、Nomen Land | [`docs/skills/publish/SKILL.md`](docs/skills/publish/SKILL.md) |

想看一次從頭到尾的樣子：[`docs/tutorial/README.md`](docs/tutorial/README.md)。

## 指令

程式是 `./build/img2movie`（下面省略路徑）；還沒有的話，照 [`README.md`](README.md) 的「開始」編譯。

```sh
img2movie new films/名字 --ref 圖.jpg                    # 開一部新片：建好資料夾和一份可以拍的 film.json
img2movie camera 圖.jpg --tall "490,700,415,1.75; …"     # 對鏡頭：圖上量幾樣東西（x,腳底y,頂端y,公尺），算出鏡頭和每樣東西的位置
img2movie palette 圖.jpg --at "0.2,0.6 0.7,0.3"          # 讀圖上的顏色；去背的圖，透明的地方印「（透明）」
img2movie check film.json                                # 哪裡寫錯；「沒有用到的欄位」多半是拼錯
img2movie check film.json --motion                       # 再量每個人的動作：打滑、突然跳一下、懸空、穿過東西、和別人疊在一起；列出從哪裡走到哪裡
img2movie check film.json --at "2 4.5"                   # 第幾秒每個角色在哪裡、面向哪裡、頭手腳在哪裡（不算圖，很快）
img2movie look film.json --t 3 --compare                 # 算一格，和參考圖並排，印出 4×3 格的亮度和顏色
img2movie look film.json --t 3 --quick                   # 只模擬那一刻附近（快；布料樣子和正式的略有不同）
img2movie look film.json --t 3 --pick "0.5,0.4"          # 畫面這一點在世界哪裡、是什麼東西；加 --compare 再印兩張圖這一點的顏色
img2movie look film.json --t "0 2 4 6" --sheet           # 好幾個時刻拼成一張（不寫 --sheet 就一個時刻一張）
img2movie look film.json --t 3 --cam 3,2,5,0,1,0,40      # 換機位：位置、看哪裡、視角。--cam 可以寫好幾次，一次看好幾個地方
img2movie look film.json --t 3 --on 阿明.hand.R --dist 0.7 --fov 25      # 鏡頭對準角色身上的一點（--turn、--pitch 繞著它轉）
img2movie look film.json --set sky.elevation=20          # 試參數，不改檔案；陣列用 id 或第幾個："actors.阿明.height=1.7"
img2movie look film.json --actors none                   # 不載入角色（快）；或 --actors id,id
img2movie model film.json 名稱 --views 4                 # 單獨看一個模型
img2movie person film.json 角色                          # 做人的工作台：四面、臉、表情、公分數；和參考圖並排
img2movie list                                           # 所有生成器、角色、預設臉、材質、內建動作與參數；list expressions、faces、fonts、materials 只看一類
img2movie play film.json                                 # 在瀏覽器裡即時看影片品質的畫面、擺鏡頭
img2movie render film.json --out out/片名.mp4            # 算成影片；中斷了再跑一次會接著算。--from 3 --to 5 只算一段
img2movie pack film.json                                 # 做成可以走進去的網頁版（walk 打開它）
img2movie export scene film.json                         # 裝成一個檔；export site 是網站、export nomen 是房間
```

每個指令加 `--help` 看全部的選項；打錯的選項會被擋下來。`list`、`check`、`camera`、`palette` 的結果可以接 `| grep`。

## 座標

公尺，Y 向上。角色和鏡頭的**前方是 −Z**，右邊是 +X。
`turn` 是度：一個數字是繞 Y 軸（正的是往左轉，`180` 會面向 +Z），`[x, y, z]` 是三軸。

| 寫在哪裡 | 怎麼算 |
|---|---|
| `place`、角色的 `at`、`paths`、鏡頭、燈、物件的 `keys` | 世界座標 `[x, y, z]`；站在地上的可以只寫 `[x, z]` |
| 人的 `hands`、`gaze`、`parts`、`pose` 的 `move`，`hold` 和 `on` 的 `at`，鏡頭和燈的 `offset` | **[右, 高, 前]，往前是正的**。從他那一刻站的地方和面向算，走動、轉身都會跟著（`parts` 從那塊骨頭算，`hold` 從手心算） |
| 動作某一段的 `at` | [右, 前]，從角色自己的 `at`、`turn` 算 |
| 模型裡面、物件（`prop`）的 `parts` | 模型自己的 `[x, y, z]`，前面是 −Z |

檔案是 JSON，可以寫 `//` 註解和結尾逗號。

## film.json

```jsonc
{
  "title": "名稱", "size": [1920, 1080], "fps": 24, "duration": 10,
  "reference": { "image": "reference.jpg", "time": 4 },   // time：影片裡哪一刻對應參考圖
  "render": { "spp": 64, "slices": 8, "shutter": 0.4 },   // 每格取樣、動態模糊片數、快門（格）
  "sky": {}, "fog": {}, "grade": { "exposure": 0.6 }, "wind": {}, "ground": {}, "explore": {},
  "materials": {}, "paths": { "小路": [[0, 4], [0, -8]] },
  "models": { "箱子": { "make": "shape", "material": "planks", "parts": [ { "box": [0.5, 0.4, 0.5], "at": [0, 0.2, 0] } ] } },
  "place": [ { "model": "箱子", "at": [1.2, -3] } ],
  "actors": [], "lights": [],
  "shots": [ { "from": 0, "to": 10, "at": [0, 1.6, 4], "look": [0, 1.2, -6], "fov": 40 } ]
}
```

### 天空、霧、調色、風

- `sky`：`azimuth`（太陽方位，0 是 −Z、90 是 +X）、`elevation`、`sunPower`、`skyPower`、`haze`、`sunTint`、`clouds`（0–1）、`puffy`（積雲）、`stars`。自訂顏色用 `zenith`、`horizon`、`ground`、`glow`。
- `fog`：`density`（離 d 公尺剩 e^(−density×d) 的顏色）、`maxDist`（超過就不再變淡，預設 80）、`height`、`color`、`forward`（光束感）。
- `grade`：`exposure`（倍數，預設 0.2；戶外多半 0.5–0.9）、`contrast`（1 是電影底片的樣子，鮮豔的顏色會變淡；插畫 1.25 起）、`saturation`、`warmth`、`tint`、`lift`、`gain`（暗部加、亮部乘的 `[r, g, b]`）、`bloom`、`vignette`、`grain`。
- `wind`：`dir`、`strength`、`gust`、`speed`。植物、頭髮、布都會動。

夜景：`"sky": {"zenith":[0.010,0.016,0.040],"horizon":[0.030,0.038,0.070],"ground":[0.004,0.005,0.008],"stars":1,"azimuth":20,"elevation":26,"sunPower":0.012,"sunTint":[0.6,0.75,1.0]}`、`exposure` 1.0、燈的 `power` 7–9。見 `examples/night`。

### 材質與模型

- `ground`：整個不寫就沒有地面；`{}` 是有起伏的泥地，遠處有山。**室內和平地寫 `"ground": { "noise": 0, "hillHeight": 0, "material": "concrete" }`**。其他：`noise`（起伏幾公尺，預設 0.06）、`size`、`hillStart`、`hillHeight`（0 沒有山）、`bumps [{ at, radius, height }]`（土丘）、`flats [{ at, radius, blend }]`（壓平一塊）、`roads [{ path, width, blend, sink }]`（路面）。

`"materials": { "紅漆": { "from": "paint", "color": "#a02018", "rough": 0.2 } }`。從內建的改最省事。
零件上的 `color` 會**乘上**材質本來的顏色。白底的材質（paint、plastic、ceramic、cotton、cloth、felt、knit、silk）寫什麼就是什麼；wood、leather、iron、stone 本來就有顏色，要換色就在 `materials` 裡 `from` 它再改 `color`。

`models` 是名稱 → `{ "make": 生成器, … }`。找不到現成的生成器，就用三個萬用的：

- `shape`：基本形狀拼起來（家具、車、房子、工具）
- `sculpt`：同樣的零件，但會融合、挖洞（有機的形狀、石像）
- `group`：把別的模型組成一組

```jsonc
"桌子": { "make": "shape", "material": "wood", "parts": [
  { "box": [1.2, 0.04, 0.7], "at": [0, 0.74, 0], "round": 0.01 },
  { "box": [0.05, 0.72, 0.05], "at": [0.55, 0.36, 0.3], "mirror": "xz" } ] }
```

`mirror` 做對稱，`repeat` 做重複（直線、格子、環形），`lathe` 做瓶子柱子，`extrude` 做剖面（`holes` 挖洞），`tube` 做管線，`text` 做立體的字（`{ "text": "電影院", "size": 0.8 }`，字型自己找）。

海報、價目表、照片：`{ "make": "picture", "image": "海報.jpg", "size": 0.6 }`。字和海報的欄位在 [`pieces.md`](docs/skills/scene/pieces.md)〈招牌和文字〉〈海報和印刷品〉。

### 擺放

`place`：`{ "model": 名稱, "at": [x, y, z], "turn": 度, "scale": 1, "id": 名字 }`。`scale` 可以寫 `[寬, 高, 深]`，`"tint": "#d8d0c0"` 整件再乘一個顏色。`floor: true` 表示腳可以踩在上面（台階、樓梯、平台、木板都要寫，走路線的人才會走上去，不然會穿過去）。`repeat: { "count": 6, "step": [0, 0, 5] }` 排成一排，加 `rows`、`rowStep` 是一片，`{ "ring": 8, "radius": 1.2 }` 是一圈。大量撒植物的寫法見 `films/ruins/film.json`。
藤蔓、苔蘚、鋪石是「世界模型」：直接用 `on` 指定長在哪些 `id` 上，不必擺。

### 角色

**人**（`make: human`）：站著用 `at`、`turn`；走路用 `path`、`start`、`speed`、`motion`。

> **要做人，先讀 [`docs/skills/person/SKILL.md`](docs/skills/person/SKILL.md)**：怎麼從照片量尺寸、每個尺寸的一般範圍、臉和衣服怎麼改、常見毛病。這裡只列欄位。

```jsonc
{ "id": "阿明", "make": "human", "at": [0, 0], "turn": 180, "seed": 7, "height": 1.75,          // seed：換一個數字就換一個人
  "body": { "sex": "male", "weight": 0.2, "shoulders": 43 }, "face": { "from": "man-1", "jaw": 12.6 },   // from：16 張預設臉挑一張；公分數沒寫的照它的
  "skinTone": "#c99a78", "hairStyle": "short", "hairColor": "#2a1c14", "beard": 0.004,
  "wear": [ { "kind": "shirt", "color": "#b03030", "check": 0.05 }, "jeans", "sneakers" ],
  "expression": [ { "t": 0, "smile": 0.2 }, { "t": 2, "talk": 0.7 } ],
  "pose": "stand", "gaze": "小美.head", "hands": { "right": { "grip": "point" } } }
```

- `face.from`：內建的 16 張臉（樣子看 [`faces.jpg`](docs/skills/person/faces.jpg)）、混合 `{ "woman-1": 0.6, "woman-3": 0.4 }`，或照臉模貼出來的 `.face` 檔。沒寫就照性別、年紀、`seed` 挑兩張混合。
- 手上有一個臉的 3D 模型（`.glb`、`.obj`）：`face measure 臉模` 印出最接近的預設臉和公分數；`face fit 臉模 --out faces/阿明.face` 整張貼合。**只用生成的虛構人物或有授權的，不拿真人的照片、掃描做臉。**
- `body`、`face`：公分。`edit`：整塊放大、移動，或在一點推拉（精靈耳、動畫大眼）。`hide`、`parts`：換掉頭、手，裝上角、尾巴。例子在 `examples/styles`、`examples/parts`、`examples/outfits`。
- `wear` 的 `kind`：tshirt、shirt、sweater、vest、jacket、coat、dress、robe、trousers、jeans、shorts、skirt、shoes、sneakers、boots、hat、cap、beanie。常用欄位：`color`、`color2`、`stripe`／`check`（寬度，公尺）、`fit`（tight–baggy）、`length`、`sleeve`、`neck`；全部的欄位在 [`clothes.md`](docs/skills/person/clothes.md)。沒寫就穿素色衣褲。
- `dress: true` 是參考片那套會飄的多層洋裝（布料模擬）；`wear` 的衣服跟著身體動，不做模擬。
- `hairStyle`：long、short、bob、ponytail、bun、none。
- `expression`：smile、laugh、surprise、angry、sad、fear、disgust、doubt、kiss，加上 `talk`（自動說話）或 `mouth`（指定口型）。沒寫會帶一點點笑意，`{}` 是面無表情。眨眼和細微的眼動是自動的。
- `gaze`：看著誰（`"小美.head"`、`"馬"`、`"杯子"`）、一個方向 `[右, 高, 前]`，或照時間換 `[{ "t": 0, "at": … }, { "t": 3, "at": …, "over": 0.6 }]`（t 是看到的時間，over 是花幾秒轉過去）。繞到背後的看不到。
- `pose`：`stand`、`sit`（`seat` 是椅面高度），或關鍵格 `[{ "t": 0, "base": "stand", "RightArm": [0,20,40], "RightForeArm": [0,0,70] }, …]`（度；每一格會停一下，不要停的加 `"flow": true`）。關節：Hips、Spine1、Spine2、Chest、Neck1、Neck2、Head、Jaw，以及加上 Left／Right 的 Shoulder、Arm、ForeArm、Hand、Leg、Shin、Foot、ToeBase。
- `motion`：一個名稱，或 `[{ "clip", "t", "from", "to", "speed", "loop", "blend", "turn", "arrive" }]` 接起來（`arrive`：`at` 是走完停下來的地方）。先找影片資料夾，再找內建的（`list motion`）。走路線只能用走路的片段（stroll、walk）。不能和 `pose` 一起寫；內建沒有的動作，做法在 `motion` 的〈自己寫一個片段〉。
- `on: "車"`：坐在、站在別的角色上，跟著走。

**馬**（`make: horse`）走 `path`。**韁繩**（`make: reins`）連馬嘴和手。

**物件**（`make: prop`）：會動的東西。`keys` 關鍵格、`path`＋`speed` 沿路線、`parts` 分零件（`roll` 輪子、`spin` 風扇、`keys` 開門）、`hold: "阿明.hand.R"` 拿在手上（或 `{ "of": "阿明.hand.R", "at": [右, 上, 前], "upright": 1, "from": 2, "to": 6 }`：upright 1 永遠直立）、`bob` 隨波晃動、`glb` 播 Blender 的動畫。見 `examples/vehicles`、`examples/motion-props`。

### 燈

`"lights": [{ "at": [0, 2.4, 0], "color": "#ffd9a0", "power": 8, "radius": 0.05 }]`，最多 16 盞。`at` 可以是 `{ "of": "角色", "offset": […] }`；`spot`＋`look` 是聚光燈；`flicker` 是火光。要看得見燈泡本身，另外放一個 `light` 材質的小球；它有多亮是材質的 `x1`（預設 8，夜景用；白天 2–3 就夠，再高整顆是白的）。

### 鏡頭

```jsonc
"shots": [ { "name": "開場", "from": 0, "to": 5, "ease": 0.5, "shake": 0.2, "fstop": 2.8, "keys": [
  { "t": 0, "at": [3, 1.5, 6], "look": { "of": "阿明", "offset": [0, 1.4, 0] }, "focus": "阿明.head", "fov": 30 },
  { "t": 5, "at": { "of": "阿明", "offset": [1, 1.5, 3] }, "look": "阿明.head", "fov": 30 } ] } ]
```

`fov` 是垂直視角。`fstop` 越小背景越糊。位置寫成 `{ "of": "阿明", "offset": [右, 高, 前] }` 就是跟拍；加 `"mark": "hand.R"` 是跟著身上的那一點。每一格還可以寫 `roll`（鏡頭歪幾度）、`exposure`（乘上整部的曝光：從暗處走到亮處）。人臉用 15–30 度、離 2 公尺以上比較好看。

播放器（`play`）和走得進去的頁面（`walk`）裡也能擺鏡頭：自由移動、加鏡頭點、存檔（在 `cameras/`），再用 `render --shots 檔案` 輸出，或把內容貼進 `shots`。

## Blender

**引擎 → Blender**：`img2movie export-glb film.json --t 3 --out scene.glb --keep 0.2`。每樣東西一個節點，每個鏡頭一台會動的攝影機。大場景一定要用 `--keep` 減面，或用 `--only`、`--skip` 挑東西，不然檔案很大、Blender 吃很多記憶體。

**Blender → 引擎**：匯出 glTF 2.0，格式選 **.glb**，不要開壓縮，要攝影機就勾 Cameras。軸向自動轉換，位置原封不動；在 Blender 面向 −Y（正面視圖）的模型，進來會面向 +Z，需要就 `turn: 180`。

- 靜態模型：`"models": { "椅子": { "make": "glb", "file": "chair.glb", "height": 0.9, "materials": { "Material.001": "wood" } } }`
- 動畫與骨架：`{ "id": "機器", "make": "prop", "glb": "machine.glb", "clip": "Run", "loop": true, "at": [0,0,0] }`
- 攝影機：`{ "name": "空拍", "from": 0, "to": 5, "glb": "cams.glb", "camera": "Camera", "fstop": 4 }`。時間一致：Blender 第 0 格是第 0 秒，差一點可用 `shift` 補。

材質名稱和引擎的一樣（`wood`、`leather`、`glass`…）就直接換成引擎的。例子和產生它的腳本在 `examples/blender`。

## 出問題時

場景、人、動作、走進去、發布的毛病，在各自那份 skill 的最後一節。這裡只有機器的：

| 現象 | 原因 |
|---|---|
| 第一次很慢 | 在生模型和烘布料；第二次讀快取 |
| 整台電腦變慢、程式被殺 | 記憶體不足。大場景匯出要 `--keep`；用 `systemd-run --user --scope -p MemoryMax=8G 指令` 設上限 |
