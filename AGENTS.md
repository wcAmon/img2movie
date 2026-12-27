# 用 img2movie 把一張圖拍成影片

給 agent 看的工作手冊。規則只有一條不能破：**不使用 text-to-3D、image-to-3D 模型**。看圖、判斷尺寸、寫場景是你的工作。

## 流程

1. **看圖**。寫下：主體是誰、在做什麼、前中後景各有什麼、太陽從哪來、鏡頭多高、視角多寬。
2. `img2movie new films/名字 --ref 圖.jpg`。用 `palette 圖 --at "x,y …"` 取顏色。
3. **先對鏡頭**。放地面和幾個方塊代替主體，用 `look --compare` 調 `at`、`look`、`fov`，直到地平線和大小對上。鏡頭不對，後面全部白做。
4. **由大到小做東西**：地形 → 牆與大物 → 主角 → 植物 → 小東西。每加一樣就 `check`，再 `look`。
5. **光**：先定太陽方向（看影子），再調 `sunPower`、`skyPower`、`exposure`。
6. **動**：角色的路線、動作、視線。用 `look --t "0 1 2 3"` 看幾個時刻。
7. **鏡頭**：參考圖那一刻放在中段，前後加幾個不同距離的鏡頭。每個鏡頭至少看頭、中、尾；鏡頭穿過樹葉、柱子是最常見的錯。
8. `render`。先用 `--size 640x360 --spp 16` 看整段，再出正式版。
9. 要讓人走進去看，再 `pack`（見〈走進去〉）。

```sh
img2movie check film.json                                # 哪裡寫錯；「沒有用到的欄位」多半是拼錯
img2movie look film.json --t 3 --compare                 # 和參考圖並排
img2movie look film.json --t 3 --quick                   # 只模擬那一刻附近（快；布料樣子和正式的略有不同）
img2movie look film.json --t 3 --pick "0.5,0.4"          # 畫面這一點在世界哪裡、是什麼東西
img2movie look film.json --t 3 --cam 3,2,5,0,1,0,40      # 換機位：位置、看哪裡、視角
img2movie look film.json --t 3 --on 阿明.hand.R --dist 0.7 --fov 25      # 鏡頭對準角色身上的一點（--turn、--pitch 繞著它轉）
img2movie look film.json --set sky.elevation=20          # 試參數，不改檔案；陣列用 id 或第幾個："actors.阿明.height=1.7"
img2movie look film.json --actors none                   # 不載入角色（快）；或 --actors id,id
img2movie model film.json 名稱 --views 4                 # 單獨看一個模型
img2movie person film.json 角色                          # 做人的工作台：四面、臉、表情、公分數；和參考圖並排
img2movie list                                           # 所有生成器、角色、預設臉、材質、內建動作與參數
```

## 座標

公尺，Y 向上。角色和鏡頭的**前方是 −Z**，右邊是 +X。
「相對於角色」的位置（`offset`、`hands.at`、`hold.at`、`parts.at`、`gaze`、`move`）一律是 **[右, 高, 前]**，往前是正的；模型裡面的座標照上面那一行，前面是 −Z。
`turn` 是度：一個數字是繞 Y 軸，`[x, y, z]` 是三軸。角色 `turn: 180` 會面向 +Z。
檔案是 JSON，可以寫 `//` 註解和結尾逗號。

## film.json

```jsonc
{
  "title": "名稱", "size": [1920, 1080], "fps": 24, "duration": 10,
  "reference": { "image": "reference.jpg", "time": 4 },   // time：影片裡哪一刻對應參考圖
  "render": { "spp": 64, "slices": 8, "shutter": 0.4 },   // 每格取樣、動態模糊片數、快門（格）
  "sky": {}, "fog": {}, "grade": {}, "wind": {}, "ground": {},
  "materials": {}, "paths": {}, "models": {}, "place": [], "actors": [], "lights": [], "shots": []
}
```

### 天空、霧、調色、風

- `sky`：`azimuth`（太陽方位，0 是 −Z、90 是 +X）、`elevation`、`sunPower`、`skyPower`、`haze`、`sunTint`、`clouds`（0–1）、`puffy`（積雲）、`stars`。自訂顏色用 `zenith`、`horizon`、`ground`、`glow`。
- `fog`：`density`（0.003 就很明顯）、`height`、`color`、`forward`（光束感）。
- `grade`：`exposure`（EV）、`contrast`、`saturation`、`warmth`、`bloom`、`vignette`、`grain`。
- `wind`：`dir`、`strength`、`gust`、`speed`。植物、頭髮、布都會動。

夜景：`"sky": {"zenith":[0.010,0.016,0.040],"horizon":[0.030,0.038,0.070],"ground":[0.004,0.005,0.008],"stars":1,"azimuth":20,"elevation":26,"sunPower":0.012,"sunTint":[0.6,0.75,1.0]}`、`exposure` 1.0、燈的 `power` 7–9。見 `examples/night`。

### 材質與模型

- `ground`：預設是有起伏的泥地，遠處有山。**室內和平地寫 `"ground": { "noise": 0, "material": "concrete" }`**。其他：`noise`（起伏幾公尺，預設 0.06）、`size`、`hillStart`、`hillHeight`（0 沒有山）、`bumps [{ at, radius, height }]`（土丘）、`flats [{ at, radius, blend }]`（壓平一塊）、`roads [{ path, width, blend, sink }]`（路面）。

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

`mirror` 做對稱，`repeat` 做重複（直線、格子、環形），`lathe` 做瓶子柱子，`extrude` 做剖面，`tube` 做管線。

### 擺放

`place`：`{ "model": 名稱, "at": [x, y, z], "turn": 度, "scale": 1, "id": 名字 }`。`floor: true` 表示腳可以踩在上面（台階、樓梯、平台、木板都要寫，走路線的人才會走上去，不然會穿過去）。大量撒植物的寫法見 `films/ruins/film.json`。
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

- `face.from`：內建的 16 張臉（`list faces`；`person … --show faces` 看樣子）、混合 `{ "woman-1": 0.6, "woman-3": 0.4 }`，或照臉模貼出來的 `.face` 檔。沒寫就照性別、年紀、`seed` 挑兩張混合。
- 手上有一個臉的 3D 模型（`.glb`、`.obj`）：`face measure 臉模` 印出最接近的預設臉和公分數；`face fit 臉模 --out faces/阿明.face` 整張貼合。**只用生成的虛構人物或有授權的，不拿真人的照片、掃描做臉。**
- `body`、`face`：公分。`edit`：整塊放大、移動，或在一點推拉（精靈耳、動畫大眼）。`hide`、`parts`：換掉頭、手，裝上角、尾巴。例子在 `examples/styles`、`examples/parts`、`examples/outfits`。
- `wear` 的 `kind`：tshirt、shirt、sweater、vest、jacket、coat、dress、robe、trousers、jeans、shorts、skirt、shoes、sneakers、boots、hat、cap、beanie。常用欄位：`color`、`color2`、`stripe`／`check`（寬度，公尺）、`fit`（tight–baggy）、`length`、`sleeve`、`neck`；全部的欄位在 [`clothes.md`](docs/skills/person/clothes.md)。沒寫就穿素色衣褲。
- `dress: true` 是參考片那套會飄的多層洋裝（布料模擬）；`wear` 的衣服跟著身體動，不做模擬。
- `hairStyle`：long、short、bob、ponytail、bun、none。
- `expression`：smile、laugh、surprise、angry、sad、fear、disgust、doubt、kiss，加上 `talk`（自動說話）或 `mouth`（指定口型）。沒寫會帶一點點笑意，`{}` 是面無表情。眨眼和細微的眼動是自動的。
- `gaze`：看著誰（`"小美.head"`、`"馬"`、`"杯子"`）、一個方向 `[右, 高, 前]`，或照時間換 `[{ "t": 0, "at": … }, { "t": 3, "at": …, "over": 0.6 }]`（t 是看到的時間，over 是花幾秒轉過去）。繞到背後的看不到。
- `pose`：`stand`、`sit`（`seat` 是椅面高度），或關鍵格 `[{ "t": 0, "base": "stand", "RightArm": [0,20,40], "RightForeArm": [0,0,70] }, …]`（度）。關節：Hips、Spine1、Spine2、Chest、Neck1、Neck2、Head、Jaw，以及加上 Left／Right 的 Shoulder、Arm、ForeArm、Hand、Leg、Shin、Foot、ToeBase。
- `motion`：一個名稱，或 `[{ "clip", "t", "from", "to", "speed", "loop", "blend" }]` 接起來。先找影片資料夾，再找內建的（`list motion`）。走路線只能用走路的片段（stroll、walk）。
- `on: "車"`：坐在、站在別的角色上，跟著走。

**馬**（`make: horse`）走 `path`。**韁繩**（`make: reins`）連馬嘴和手。

**物件**（`make: prop`）：會動的東西。`keys` 關鍵格、`path`＋`speed` 沿路線、`parts` 分零件（`roll` 輪子、`spin` 風扇、`keys` 開門）、`hold: "阿明.hand.R"` 拿在手上（或 `{ "of": "阿明.hand.R", "at": [右, 上, 前], "upright": 1, "from": 2, "to": 6 }`：upright 1 永遠直立）、`bob` 隨波晃動、`glb` 播 Blender 的動畫。見 `examples/vehicles`、`examples/motion-props`。

### 燈

`"lights": [{ "at": [0, 2.4, 0], "color": "#ffd9a0", "power": 8, "radius": 0.05 }]`，最多 16 盞。`at` 可以是 `{ "of": "角色", "offset": […] }`；`spot`＋`look` 是聚光燈；`flicker` 是火光。要看得見燈泡本身，另外放一個 `light` 材質的小球。

### 鏡頭

```jsonc
"shots": [ { "name": "開場", "from": 0, "to": 5, "ease": 0.5, "shake": 0.2, "fstop": 2.8, "keys": [
  { "t": 0, "at": [3, 1.5, 6], "look": { "of": "阿明", "offset": [0, 1.4, 0] }, "focus": "阿明.head", "fov": 30 },
  { "t": 5, "at": { "of": "阿明", "offset": [1, 1.5, 3] }, "look": "阿明.head", "fov": 30 } ] } ]
```

`fov` 是垂直視角。`fstop` 越小背景越糊。位置寫成 `{ "of": "阿明", "offset": [右, 高, 前] }` 就是跟拍；加 `"mark": "hand.R"` 是跟著身上的那一點。人臉用 15–30 度、離 2 公尺以上比較好看。

播放器（`play`）和走得進去的頁面（`walk`）裡也能擺鏡頭：自由移動、加鏡頭點、存檔（在 `cameras/`），再用 `render --shots 檔案` 輸出，或把內容貼進 `shots`。

## 走進去

```sh
img2movie pack films/名字/film.json            # 做出 films/名字/walk/：一個完整的靜態網站
img2movie walk films/名字/film.json            # 本機打開；在頁面上存的鏡頭會進 films/名字/cameras/
img2movie export site films/名字/film.json --out 資料夾      # 自己架的網站：清單、播放、分享、上傳管理。怎麼架看裡面的 README.md
img2movie export scene films/名字/film.json --out 名字.i2m --about "一兩句說明"      # 只要這個場景：一個檔，從網站的管理頁上傳
```

- **先把影片做好再打包。** 打包會照影片的鏡頭和角色的路線，決定哪裡留得細、哪裡走得到。改了場景就要重打包。
- `--quick` 光線少追幾倍，先看樣子；`--no-people` 不要人物。`-v` 列出每一步和每一塊多大。
- 目標是整包 4 MB、第一眼 1 MB 以內。太大就先看是石頭、植物還是人物，再用 `--detail 0.7` 或縮小範圍。
- `"explore": { "area": [x 起, z 起, x 到, z 到] }`：人可以走的範圍。沒寫就從鏡頭、路線和角色站的地方往外留 6 公尺。範圍外看得到、走不到。
- 角色加 `"name": "牽馬的女子"`，頁面上「繞著看」「跟著走」就會用這個名字；沒寫是「人物 1」「人物 2」。
- 做完會列出「和影片不一樣的地方」。常見的：會動的燈照得到東西但石頭不會替它擋光；材質超過 680 種放不下。
- 出現「少了一個零件」就是打包漏了影片裡看得到的東西（每次都會數一遍）：照它說的位置放大看，把那個零件做大一點、或和旁邊的併成一塊再打包。
- **一定要自己走一遍**：`walk` 打開，按 2 走到每個角落、按 4 繞著每個角色看、暫停等畫面變細，再拿影片同一秒的 `look` 並排比。

## 放進 Nomen Land 的房間

```sh
img2movie export nomen --out 房間                          # 房間/room/：整包放進 living room（每一間都一樣）
img2movie export scene films/名字/film.json --out 名字.i2m  # 先 pack 過；進房間後在大廳按「場景管理」上傳
```

- 引擎和頁面在套件裡，場景在房間的資料庫裡：加場景、改場景只要上傳 `.i2m`，不必換版本。
- 這個指令只寫檔案，不碰帳號。放進房間由 agent 用自己的 Nomen Land 身分做：先放試播房，主人看過、說可以才公開。
- 上傳很慢（平台一則訊息只收 4 KiB）：4 MB 大約 5 分半。可以斷，再選同一個檔就接著傳；幾個人一起傳同一個檔會更快。
- 房間怎麼運作、怎麼改、怎麼測：`web/nomen/dev/README.md`。

## Blender

**引擎 → Blender**：`img2movie export-glb film.json --t 3 --out scene.glb --keep 0.2`。每樣東西一個節點，每個鏡頭一台會動的攝影機。大場景一定要用 `--keep` 減面，或用 `--only`、`--skip` 挑東西，不然檔案很大、Blender 吃很多記憶體。

**Blender → 引擎**：匯出 glTF 2.0，格式選 **.glb**，不要開壓縮，要攝影機就勾 Cameras。軸向自動轉換，位置原封不動；在 Blender 面向 −Y（正面視圖）的模型，進來會面向 +Z，需要就 `turn: 180`。

- 靜態模型：`"models": { "椅子": { "make": "glb", "file": "chair.glb", "height": 0.9, "materials": { "Material.001": "wood" } } }`
- 動畫與骨架：`{ "id": "機器", "make": "prop", "glb": "machine.glb", "clip": "Run", "loop": true, "at": [0,0,0] }`
- 攝影機：`{ "name": "空拍", "from": 0, "to": 5, "glb": "cams.glb", "camera": "Camera", "fstop": 4 }`。時間一致：Blender 第 0 格是第 0 秒，差一點可用 `shift` 補。

材質名稱和引擎的一樣（`wood`、`leather`、`glass`…）就直接換成引擎的。例子和產生它的腳本在 `examples/blender`。

## kimodo.cpp（人的動作）

`img2movie motion films/名字 wave --prompt "A person waves with the right hand." --seconds 4`，結果在 `films/名字/motion/wave`，影片裡寫 `"motion": "motion/wave"`。只產生骨架動作。換 `--seed` 會得到不同的表演，多做幾個再挑。用英文、一句一個動作最穩。顯存不夠加 `--cpu`。

## 出問題時

| 現象 | 原因 |
|---|---|
| 畫面整片糊綠、糊黑 | 鏡頭貼在葉子或牆上。用 `--pick` 看是什麼 |
| 全黑、全白 | `exposure`；或鏡頭在牆裡、地底 |
| 走路像快轉或慢動作 | `speed` 和動作不配：stroll 約 1.1、walk 約 1.3 |
| 人剛好閉著眼睛 | 自動眨眼。換一個 `t`，或 `"blink": false` |
| 手沒碰到東西 | 太遠，手臂搆不到（`check` 會說差幾公分）；移近或改 `offset` |
| 角色看著別的地方 | `gaze` 的名字拼錯，或目標在背後：`check` 會列在 `·` 提醒裡 |
| 第一次很慢 | 在生模型和烘布料；第二次讀快取 |
| 整台電腦變慢、程式被殺 | 記憶體不足。大場景匯出要 `--keep`；用 `systemd-run --user --scope -p MemoryMax=8G 指令` 設上限 |
