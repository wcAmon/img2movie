# 零件、材質、擺放：查詢用

[`SKILL.md`](SKILL.md) 的附錄。先找現成的生成器；沒有就用 `shape`（拼）或 `sculpt`（雕）。所有生成器和參數的一行說明：`./build/img2movie list make`。單位公尺，Y 向上，前面是 −Z，右邊是 +X。

## 先抄這些

| 想做 | 抄哪裡 |
|---|---|
| 桌子、花瓶、小鳥、房子、路燈、輪子、水池 | `examples/objects` |
| 招牌、直招、弧形的字、海報、價目表 | `examples/signs`；一整個店門口：`examples/cinema` |
| 夜景、燈泡、聚光燈 | `examples/night` |
| 玻璃、水、透光的東西 | `examples/water-glass` |
| 車（會轉的輪子）、風車、會開的門、泥土路、柵欄 | `examples/vehicles` |
| 讓小場景像一個地方：挖了洞的地面、一圈圍牆、牆外的灌木和樹擋住天邊 | `examples/water-glass`（後院）、`examples/objects`（院子） |
| 同一棟房子轉一轉、換顏色，圍出一條街或一個廣場 | `examples/signs`、`examples/people` |
| 推車、雨傘、坐在車上的人 | `examples/motion-props` |
| 石牆、拱門、柱子、樹林、草地、藤蔓、石板路 | `films/ruins` |
| Blender 做的模型、動畫、攝影機 | `examples/blender` |

## `shape`：拼起來（家具、房子、車、工具）

```jsonc
"models": {
  "桌子": { "make": "shape", "material": "wood", "parts": [
    { "box": [1.6, 0.05, 0.8], "at": [0, 0.75, 0] },                          // [寬, 高, 深]，at 是中心
    { "box": [0.07, 0.72, 0.07], "at": [0.72, 0.36, 0.33], "mirror": "xz" } ] },   // 四隻腳：左右、前後各鏡射一次
  "路燈": { "make": "shape", "material": "iron", "parts": [
    { "cylinder": [0.05, 3.2], "at": [0, 1.6, 0] },                           // [半徑, 高]，直立
    { "cone": [0.16, 0.05, 0.4], "at": [0, 0.2, 0] },                         // [下半徑, 上半徑, 高]
    { "box": [0.24, 0.32, 0.24], "at": [0, 3.36, 0], "material": "glass" },
    { "ball": 0.05, "at": [0, 3.32, 0], "material": "light", "color": "#ffd9a0" } ] },
  "樓": { "make": "shape", "material": "plaster", "color": "#d8cfae", "parts": [
    { "box": [12, 15, 10], "at": [0, 7.5, 0], "round": 0 },
    { "box": [1.0, 1.7, 0.1], "at": [-4.8, 2.4, -5.0], "material": "paint", "color": "#4a5560",
      "repeat": { "count": 7, "step": [1.6, 0, 0], "rows": 4, "rowStep": [0, 3.2, 0] } } ] }     // 7 排 × 4 層窗戶
}
```

| 形狀 | 寫法 |
|---|---|
| `box` | `[寬, 高, 深]`；邊預設有一點圓。遠處的房子、木箱、圍籬寫 `"round": 0`：三角形少好幾倍，網頁版的字才留得住 |
| `ball`、`ellipsoid` | 半徑；`[rx, ry, rz]` |
| `cylinder`、`cone` | `[半徑, 高]`；`[下半徑, 上半徑, 高]`。直立，`at` 是中心；要躺下寫 `"turn": [0, 0, 90]` |
| `capsule` | `[[x,y,z],[x,y,z]]` ＋ `r`（一個數字，或兩端各一個） |
| `tube` | `[[點],[點],…]` ＋ `r`（可以寫一串，沿線變粗細）：水管、繩子、把手、樹枝。自動變平滑，要折角寫 `"smooth": false` |
| `torus` | `[大半徑, 小半徑]`，平躺；立起來寫 `"turn": [0, 0, 90]` |
| `lathe` | `[[半徑, 高],…]` 由下往上繞一圈：花瓶、碗、柱子、燈罩。`"smooth": true` 變圓滑，`sides` 是幾邊形（8 就是八角的傘） |
| `extrude` | `[[x, y],…]` 的輪廓往前後拉出 `depth`：屋頂、招牌、齒輪、階梯的側面。中間要挖空寫 `"holes": [[[x, y],…],…]`：木框、窗框、墊圈 |
| `text` | 立體的字，見〈招牌和文字〉 |
| `sheet` | `[寬, 深]` 一張平躺的紙：水面、地毯 |

每個零件都可以寫 `at`、`turn`（度，`[x,y,z]`）、`scale`、`material`、`color`、`mirror`（`"x"`、`"z"`、`"xz"`：以模型的中心左右、前後對稱）、`repeat`（`{ "count": 5, "step": [0.3, 0, 0], "turn": 0 }` 排成一排，`{ "ring": 12, "radius": 0.5 }` 排成一圈）、`noise`（`{ "amp": 0.01, "size": 0.2 }` 表面凹凸；只推動原有的頂點，大方塊只有角會動，要起伏的大面用 `sculpt`）。

要給人走進去看的：薄的東西、筆畫至少 2 公釐，疊在一起的兩層至少差 4 公釐。

## `sculpt`：雕出來（有機的形狀、挖洞）

和 `shape` 一樣的 `parts`，另外可以寫：

- `"op": "cut"` 挖掉、`"keep"` 只留重疊的地方；`"blend": 0.03` 和旁邊的零件融合的寬度（公尺）。
- 整體的 `detail`：最細幾公尺，預設是最大邊 ÷160。手掌大的東西 0.003，房間大的 0.03。寫太細會很慢、檔案很大。
- 整體的 `"noise": { "amp": 0.01, "size": 0.15 }` 讓表面不平。

```jsonc
"models": {
  "碗": { "make": "sculpt", "material": "ceramic", "color": "#8a4a32", "detail": 0.004, "parts": [
    { "lathe": [[0, 0], [0.07, 0], [0.13, 0.05], [0.16, 0.12], [0, 0.12]], "smooth": true },
    { "lathe": [[0, 0.02], [0.06, 0.02], [0.12, 0.06], [0.148, 0.14], [0, 0.14]], "smooth": true, "op": "cut" },
    { "torus": [0.022, 0.007], "at": [0.17, 0.09, 0], "turn": [90, 0, 0], "blend": 0.01, "mirror": "x" } ] },
  "窯烤麵包": { "make": "sculpt", "material": "plaster", "color": "#b9813f", "detail": 0.005, "noise": { "amp": 0.008, "size": 0.05 }, "parts": [
    { "ellipsoid": [0.14, 0.075, 0.11], "at": [0, 0.07, 0] },
    { "box": [0.18, 0.02, 0.012], "at": [0, 0.145, 0.01], "turn": [0, 25, 0], "op": "cut", "blend": 0.01 } ] }
}
```

`group` 把做好的模型併成一個新的模型（一桌四椅），之後整組一起擺：

```jsonc
"models": {
  "椅子": { "make": "shape", "material": "wood", "parts": [ { "box": [0.42, 0.04, 0.42], "at": [0, 0.45, 0] }, { "box": [0.04, 0.44, 0.04], "at": [0.18, 0.22, 0.18], "mirror": "xz" }, { "box": [0.42, 0.45, 0.03], "at": [0, 0.72, 0.2] } ] },
  "圓桌": { "make": "shape", "material": "wood", "parts": [ { "cylinder": [0.55, 0.04], "at": [0, 0.73, 0] }, { "cylinder": [0.05, 0.7], "at": [0, 0.36, 0] } ] },
  "一桌四椅": { "make": "group", "items": [ { "model": "圓桌" }, { "model": "椅子", "at": [0, 0, 0.75], "repeat": { "ring": 4, "radius": 0 } } ] }
}
```

（`ring` 是繞著中心轉幾份；椅子已經用 `at` 移到 0.75 公尺外，`radius` 就寫 0。）

**鋪滿一片**（石塊路面、瓦片、柵欄、一排路燈）：先做一小塊，再用 `place` 的 `repeat` 排成很多排。每一份都是獨立的一件，形狀的資料只有一份，所以鋪再大檔案也不會變大。不要用 `group` 鋪：它會併成一大塊，打包出來的檔案大五倍以上。

```jsonc
"materials": { "濕石頭": { "from": "concrete", "color": "#a3a09a", "rough": 0.14, "bump": 0.6 } },
"models": {
  "石塊": { "make": "shape", "material": "濕石頭", "parts": [       // 大小不一的四種石頭，自己先排四份
    { "box": [0.33, 0.10, 0.205], "round": 0.05, "noise": { "amp": 0.016, "size": 0.16 }, "repeat": { "count": 4, "step": [0.62, 0, 0] } },
    { "box": [0.255, 0.10, 0.21], "at": [0.315, -0.004, 0.005], "round": 0.05, "noise": { "amp": 0.018, "size": 0.13 }, "repeat": { "count": 4, "step": [0.62, 0, 0] } },
    { "box": [0.275, 0.10, 0.20], "at": [0.13, 0.003, 0.225], "round": 0.05, "noise": { "amp": 0.018, "size": 0.15 }, "repeat": { "count": 4, "step": [0.62, 0, 0] } },
    { "box": [0.31, 0.10, 0.215], "at": [0.44, -0.002, 0.23], "round": 0.05, "noise": { "amp": 0.016, "size": 0.12 }, "repeat": { "count": 4, "step": [0.62, 0, 0] } } ] }
},
"place": [
  { "id": "路面", "model": "石塊", "at": [-6, -0.03, -12], "repeat": { "count": 5, "step": [2.48, 0, 0], "rows": 28, "rowStep": [0, 0, 0.46] } },
  { "id": "踩的面", "model": { "make": "shape", "parts": [ { "box": [12.4, 0.02, 13], "round": 0 } ] }, "at": [0.1, 0.015, -5.5], "floor": true, "camera": false, "shadow": false, "bounce": false }
]
```

最後那片看不見的平板是給腳踩的：石頭一塊塊高高低低，直接踩上去膝蓋會一直彎著。

## 招牌和文字

```jsonc
"models": {
  "招牌": { "make": "shape", "parts": [                                       // 背面在 z = 0（貼牆），正面朝 −Z
    { "box": [3.1, 1.06, 0.08], "at": [0, 0, -0.04], "color": "#efe3c8" },
    { "extrude": [[-1.65, -0.63], [1.65, -0.63], [1.65, 0.63], [-1.65, 0.63]], "holes": [[[-1.53, -0.51], [1.53, -0.51], [1.53, 0.51], [-1.53, 0.51]]],
      "depth": 0.16, "round": 0.012, "at": [0, 0, -0.08], "material": "wood" },     // 木框：中間挖空的板子
    { "text": "電影院", "size": 0.78, "depth": 0.06, "gap": 0.1, "at": [0, 0, -0.08], "color": "#b3161b" } ] },      // 字的背面貼在底板上
  "直招": { "make": "shape", "parts": [ { "box": [0.5, 2.3, 0.09], "at": [0, 0, -0.045], "color": "#1f4a3a" },
    { "text": "老街茶行", "vertical": true, "size": 0.4, "gap": 0.1, "at": [0, 0, -0.09], "font": "明體", "color": "#f2d98a" } ] },
  "霓虹": { "make": "shape", "parts": [ { "text": "OPEN\n24H", "size": 0.12, "depth": 0.015, "material": "light", "color": "#ff5a7a" } ] }
},
"place": [ { "model": "招牌", "at": [0, 3.4, 0], "turn": 180 }, { "model": "直招", "at": [-2.8, 2.6, 0], "turn": 180 }, { "model": "霓虹", "at": [2.4, 2.2, 0], "turn": 180 } ]      // 牆面朝 +Z：轉 180 度
```

| `text` 的欄位 | |
|---|---|
| `size` | 字高（公尺）。有中文：一個字的方框；只有英文、數字：大寫字母的高度 |
| `depth`、`round` | 多厚（預設是字高的 6%，最多 5 公分；寫 0 是 1.5 公釐的薄字）、稜磨掉多少 |
| `font` | 不寫就挑一個字都有的。可以寫名字（`"Songti TC Bold"`）、通稱（黑體、明體、楷體、圓體），或影片資料夾裡的檔案（`"fonts/店招.ttf"`）。只有這台電腦才有的字型，用 `\|` 接上備用的（JSON 裡寫 `"Bradley Hand\|黑體"`），不然別人的電腦讀不進來。這台電腦有哪些：`./build/img2movie list fonts` |
| `gap`、`line`、`align` | 多留的字距、行距、對齊（`center`、`left`、`right`；直排 `top`、`bottom`）。`at` 是整塊字的中央；靠左就是左緣 |
| `vertical`、`arc` | 直排，由右往左；排成彎幾度的弧（中間高，負的是中間低） |

- **字反了、看不到**：字面朝 −Z，和人物一樣。牆朝 +Z 就在 `place` 寫 `"turn": 180`。
- **看不到招牌**：牆有厚度，`at` 的 z 是牆的中心，招牌要再往鏡頭移牆厚的一半，不然會埋在牆裡。
- **換一台電腦，字變了**：字型是那台電腦的。把字型檔放進影片資料夾、`font` 寫檔名（要公開的專案先看它的授權）。`check` 會印出每段字用了哪個檔案；打包後的場景裡只有形狀，看的人不需要字型。
- **打包以後字碎掉**：背景的三角形太多，先把遠處的方塊寫 `"round": 0`（見 [`walkin`](../walkin/SKILL.md) 的毛病表）。
- **刻進去**：改用 `sculpt`，字加 `"op": "cut"`，`at` 往板子裡推到要刻的深度。

## 海報和印刷品

```jsonc
"models": {
  "海報": { "make": "picture", "image": "../signs/poster.jpg", "size": 0.8, "curl": 0.03 },      // 從影片資料夾算起的 JPG、PNG。只寫寬，高照圖的比例；紙角離牆最多 3 公分
  "票價表": { "make": "picture", "image": "../signs/prices.jpg", "size": 0.5, "frame": { "width": 0.035, "material": "wood" } },
  "月亮": { "make": "picture", "image": "../signs/poster.jpg", "crop": [0.4, 0.1, 0.9, 0.4], "size": [0.6, 0.54], "material": "canvas", "thick": 0.025 }     // 只用圖的一塊：[左, 上, 右, 下]，0–1 或像素
},
"place": [ { "model": "海報", "at": [-1.35, 1.55, 0], "turn": 180 }, { "model": "票價表", "at": [1.55, 1.5, 0], "turn": 180 }, { "model": "月亮", "at": [0.2, 1.6, 0], "turn": 180 } ]
```

正面朝 −Z、背面貼牆，和招牌一樣。`material`：`paper`（預設）、`canvas` 畫布、`paint` 漆在牆上、`light` 燈箱（字也可以：霓虹）；要暗一點、顏色濃一點，就在 `materials` 從 `light` 改 `x1`（預設 8，燈箱 1.5、燈管 5）。`thick` 預設 3 公釐。

- **海報就在參考圖上**：把它的四個角（左上、右上、左下、右下的像素）攤平成一張圖再貼，最後的 `scale` 寫海報的比例：

  ```sh
  ffmpeg -i 圖.jpg -vf "perspective=843:352:935:352:837:486:927:488:sense=source:interpolation=cubic,scale=600:888,setsar=1" films/名字/poster.png
  ```
- **小字糊掉**：圖太小，長邊至少要 1000 像素；也可能是字太小：站在一公尺外、畫面 1080 高，8 公釐高的字只有十個像素左右。
- **圖被拉扁**：`check` 會提醒比例不對；只寫寬，或用 `crop` 切掉多的。
- **檔案**：顏色存在頂點上，花的地方密、平的地方疏。一般的海報打包後 20–40 KB，照片最多約 100 KB。貼很多張、或在很遠的地方，寫 `"detail": 300`（長邊分幾格，預設最多 1200）會更小。

## 現成的

- **石頭、牆、柱子、石階**：`rock`（`size`、`cut` 0 天然 1 方石）、`wall`（`length` 或折線 `path`、`height`、`thick`、`openings` 拱和窗洞、`ruin` 殘破）、`column`（`capital`：corinthian、tuscan、none）、`stairs`（`steps`、`width`、`rise`、`run`；從 z=0 往 −Z 走上去）。都有 `moss`（青苔 0–1）、`seed`。
- **植物**：`tree`（`height`、`spread`、`firstBranch`、`leafSize`、`droop`）、`bush`（往外散的枝條）、`fern`、`grass`（一叢：`height`、`radius`、`blades`、`seedheads`）、`herb`（小草花，`kind`：clover 三葉、nettle 直立、dock 大葉、buttercup 黃花、umbel 小白花；花的顏色用 `"petal": "自己的材質"`）、`limb`（一根枝條，伸進畫面邊緣很好用）、`trunk`（近景的粗樹幹，`path` 是曲線）。葉子的顏色改材質 `leaf`、`grass`、`fern`，或用 `"leaf": "自己的材質"` 只改這一棵；`leafShape` 0 尖的、1 五裂、2 長的、3 圓的。
- **長在別的東西上**：`ivy`（藤蔓）、`moss`（青苔絨毛）用 `on` 寫長在哪些 `id` 上；`paving` 沿 `paths` 的一條路鋪石板（要有 `ground`）；`litter` 撒落葉和細枝。這四種在 `place` 裡只寫 `{ "model": 名稱 }`，不寫 `at`。完整的例子都在 `films/ruins`。
- **修剪成圓球的盆栽**：一顆深綠的球，讓 `ivy` 爬滿它。`strands` 的 `at` 是球心，`box` 比球小一圈：

```jsonc
"models": { "球": { "make": "shape", "material": "felt", "color": "#1f3a1a", "parts": [ { "ball": 0.27 } ] } },
"place": [ { "id": "盆栽一", "model": "球", "at": [1.7, 0.82, 0] },
  { "model": { "make": "ivy", "on": ["盆栽一"], "leafSize": 0.05, "leafShape": 0, "hang": 0,
      "strands": [ { "at": [1.7, 0.82, 0], "box": [0.34, 0.34, 0.34], "count": 200, "length": 0.45, "toward": [0, 0.2, 0], "wander": 1.2 } ] } } ]
```

## 材質

`"materials": { "紅漆": { "from": "paint", "color": "#a02018", "rough": 0.2 } }`：從內建的改最省事。

| | |
|---|---|
| 白底，寫什麼顏色就是什麼 | paint（漆）、paper、canvas、plastic、ceramic、cotton、cloth、felt、knit、silk、denim |
| 本來就有顏色和花紋；零件的 `color` 會**再乘上去**變暗 | wood、planks、stone、brick、tiles、plaster、concrete、asphalt、leather、iron、steel、copper、gold、bark、soil |
| 特別的 | glass（薄玻璃；厚的寫 `"x2": 0.4`；玻璃箱用四片薄板圍起來，不要用一整塊方塊，不然裡面是黑的）、water、light（會發光的面）、chrome、rubber |

- `stone` 朝上的地方會長青苔；街道、室內的石頭寫 `"moss": 0`，或改用 `concrete`。
- 要把有花紋的材質換顏色：在 `materials` 裡 `from` 它，改 `color`、`color2`（花紋的第二個顏色）、`color3`（磚縫、青苔）。只改 `color`，第二個顏色還是原來的（布料例外，會跟著變）。
- 磚、瓷磚、石板地：`brick`、`tiles` 的 `x1`、`x2` 是一塊的長和高（公尺），`x3` 是每排錯開多少（0–1），`color3` 是縫的顏色。方石鋪的路就是：`"鋪石": { "from": "brick", "color": "#8f8a80", "color2": "#6f695f", "color3": "#4a463f", "x1": 0.24, "x2": 0.18, "rough": 0.4 }`。
- `rough`：0 像鏡子、1 完全霧面。下過雨的地面 0.25–0.4。玻璃的 `rough` 只把倒影糊掉（0.3 就看不出倒影裡的細線），看穿過去還是清楚的。`bump`：表面凹凸多明顯；走得到旁邊的木頭 0.5–0.7。
- `x1` 每一種的意思不同：`light` 是多亮（預設 8；白天 2–3）；`brick`、`tiles` 是一塊多長；paint、plaster、concrete、asphalt 是顏色斑駁的程度（0–1）；iron、steel、copper 是鏽多少（−1 全新）；wood 是木紋的方向（0 順著長邊），`x2` 是拼板多寬；玻璃和水是折射率。
- `light` 的面真的會照亮旁邊的東西：一整排燈泡會讓牆過亮，把 `x1` 調小。`lights` 最多 16 盞，多的不算。
- 顏色寫 `"#rrggbb"`。從照片取色時，亮部比材質亮、陰影比材質暗，取中間的。最白的牆也不要超過 `#e8e4dc`，最黑的衣服不要低於 `#141414`。

## 擺放：`place`

```jsonc
"place": [
  { "model": "桌子", "at": [0.2, 0.4], "turn": 8 },                                    // 兩個數字 [x, z]：自己貼著地面
  { "id": "花瓶", "model": "花瓶", "at": [0.2, 0.775, 0.4] },                          // 三個數字：y 是絕對高度（桌面 0.75＋0.025）
  { "id": "平台", "model": { "make": "shape", "material": "planks", "parts": [ { "box": [3, 0.3, 2] } ] }, "at": [3, 0.15, -2], "floor": true },     // 腳踩得上去；模型也可以直接寫在這裡
  { "id": "石頭", "model": { "make": "rock", "size": [0.8, 0.4, 0.6], "seed": 3 }, "at": [-1.5, -1], "scale": 1.2, "sink": 0.05, "tilt": [4, -3] },
  { "id": "路燈", "model": "燈", "at": [2, -20], "repeat": { "count": 6, "step": [0, 0, 5] } }      // 每 5 公尺一根；at 是兩個數字，每一根都自己貼著地面
]
```

- `floor: true`：台階、樓梯、平台、木板、橋、人行道。沒寫的話，走路線的人會從裡面穿過去。
- 同一個模型擺很多個很省：一個模型擺 200 次，資料只有一份。所以窗戶、樹、石頭都做 2–3 種，用 `seed`、`turn`、`scale`（可以寫三個數字 `[寬, 高, 深]`：一塊石板拉成各種大小）、`tint`（整件再乘一個顏色：`"#d8d0c0"`，同一種石頭有深有淺）變化。
- **後來才加的東西放在 `place` 的最後面**：沒寫 `seed` 的，花紋（木紋、青苔、磚色）照它是第幾件決定。插在中間，後面每一件的花紋都會跟著換，和之前拍的圖就對不起來。
- `repeat` 排整齊的：一排 `{ "count", "step" }`，一片再加 `{ "rows", "rowStep" }`，一圈 `{ "ring": 8, "radius": 1.2 }`（正面朝外）；每一份多轉幾度寫 `turn`。`step` 是世界的方向和公尺，不會跟著 `turn`、`scale` 變。

**大量撒**（草、樹、石頭、落葉）：

```jsonc
"paths": { "小路": [[-6, -12], [-2, -6], [0, 0], [1, 6]] },
"ground": { "size": 60, "roads": [ { "path": "小路", "width": 1.4 } ] },
"models": { "草": { "make": "grass", "height": 0.18, "blades": 170 }, "蕨": { "make": "fern", "size": 0.6 }, "樹": { "make": "tree", "height": 8 } },
"place": [
  { "scatter": ["草"], "in": { "ring": [0, -4, 0, 9] }, "count": 4000, "avoidPath": { "小路": 0.8 }, "clump": 0.25, "clumpSize": 1.7, "scale": [0.7, 1.3] },
  { "scatter": ["蕨"], "in": { "along": "小路", "near": 1.0, "far": 2.5 }, "count": 60, "minDist": 0.5 },
  { "scatter": ["樹"], "in": { "ring": [0, -4, 9, 28] }, "count": 60, "minDist": 2.5, "avoidPath": { "小路": 3 }, "avoid": [[2, -9, 3]], "align": 0 }
]
```

| 欄位 | |
|---|---|
| `in` | `circle [x, z, 半徑]`、`ring [x, z, 內, 外]`、`box [x 起, z 起, x 到, z 到]`，或沿路線 `{ "along": 名字, "near": 0.9, "far": 2.5, "side": 1 }`（1 是右邊、−1 左邊，不寫是兩邊） |
| `count` 或 `density` | 幾個，或每平方公尺幾個。近處的草每平方公尺 20–40 叢，10 公尺外減到十分之一 |
| `clump`、`clumpSize` | 一群一群地長（0.2–0.5；愈大愈稀疏），一群多大 |
| `minDist` | 彼此至少離多遠：樹、大石頭一定要寫 |
| `avoid`、`avoidPath` | 不要長的地方：`[[x, z, 半徑]]`、`{ 路線: 公尺 }`。**鏡頭經過的地方一定要避開** |
| `on`、`height` | 長在別的東西上（牆頭的草）：`"on": ["石牆"], "height": [2, 4]` |
| `gaps` | 這些東西的上面不長。沿著石板路撒草，就只剩石縫裡有：`"in": { "along": "小路", "near": 0, "far": 1 }, "gaps": ["石板路"]` |
| `clear` | 這些東西的底下（往上 3 公尺以內）不長，例如椅子、屋簷下面：`"clear": ["長椅"]` |
| `scale`、`tint` | 隨機的大小、深淺，各寫一個範圍：`"scale": [0.7, 1.3], "tint": [0.8, 1]` |
| `align`、`tilt`、`sink` | 跟著坡度歪多少（樹寫 0）、隨機歪幾度、埋進去多深 |
| `seed` | 換一種排法 |

## 地面：`ground`

| | |
|---|---|
| 整個不寫 | 沒有地面。街道、廣場、室內在 `place` 放一塊大板子，打包給人走最省：`{ "id": "地", "model": { "make": "shape", "material": "concrete", "parts": [ { "box": [60, 0.2, 60], "round": 0 } ] }, "at": [0, -0.1, 0], "floor": true }` |
| `{}` | 有起伏的泥地（起伏約 6 公分），遠處有山 |
| `noise`、`noiseScale` | 起伏幾公尺、一個起伏多寬。室內、街道寫 `"noise": 0` |
| `hillStart`、`hillHeight` | 離中心幾公尺開始有山、多高；0 就是沒有山 |
| `size`、`material` | 整塊多大、用什麼材質（soil、grass 的地用 `soil` 再撒草；街道用 `concrete`、`asphalt` 或自己的） |
| `bumps`、`flats`、`roads` | 土丘 `[{ "at": [x, 0, z], "radius", "height" }]`、壓平 `[{ "at": [x, 高, z], "radius" }]`（房子底下要壓平）、路面 `[{ "path", "width", "blend", "sink" }]` |
