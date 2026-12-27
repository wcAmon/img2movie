# 衣服：`wear` 的所有欄位

`SKILL.md` 裡的名字和常用欄位夠用時，不必看這份。要做特別的帽子、外套、裙子，或要疊三層以上，再來查。
四套現成的在 `examples/outfits`：大衣＋背心＋高帽、高領毛衣＋長裙、風衣＋格子襯衫＋紳士帽、條紋洋裝＋開襟外套＋毛帽。

```sh
./build/img2movie person film.json 阿明 --show body          # 四面看衣服
./build/img2movie look film.json --on 阿明.chest --turn 20 --dist 2 --fov 20      # 靠近看領口、扣子
```

**長度都是公尺，而且是「177.5 公分的標準人」身上的公尺**，衣服會跟著這個人的身高和體型縮放。所以 `"length": "knee"` 在誰身上都是到膝蓋。寫數字（下襬離地多高）時照標準人想：膝蓋約 0.50，腰約 1.06，胯下約 0.83。

## 怎麼疊

- 由裡到外依序寫，後面的包住前面的，引擎會自己讓開。最多 12 件。
- 褲子和裙子不必排順序：先穿紮進去的上衣，再穿褲裙，最後是其他的。
- `"tuck": true` 是紮進褲裙。配裙子的第一件上衣自動紮進去；不要的話寫 `"tuck": false`。
- **沒寫就會補**：沒有（扣起來的）上衣，補一件米色的；沒有褲子、裙子、長袍，補一條深灰長褲。鞋子不補，會是赤腳。
- 外面那件比裡面寬一級就不會互相磨到：裡面 slim 或 regular，外面 regular 或 loose。外面敞開的話，裡面那件**要寫** `"fit": "slim"`，不然會從肩膀破出來。
- **轉了身、手還拉著背後的東西**（推開門、回頭請人進去）：敞開的外衣肩線會開一條縫，露出裡面那件，把外面放寬、裡面換短袖都沒有用。這種人外面那件扣起來（`"open": false`），裡面不要穿。
- 裡面那件寫 `"sleeve": "none"`（少一層袖子，手臂不會變粗）只有兩種時候安全：外面那件扣起來，或手臂垂著、在身體前面做事、直直往後伸不到 45 度。
- `vest`、`jacket`、`coat` 預設**敞開**。背心、西裝要扣起來寫 `"open": false`。
- **每多一層，那裡就粗 1–2 公分。** 只露出一小截的裡層寫薄一點：`"fit": 0.002, "thick": 0.001`（褲子只有 `fit`）。
- **領口、袖口的滾邊、束口的褲腳**：沒有欄位，用兩層做。裡面那件是滾邊的顏色，領子高 2 公分、袖子長 3 公分；束口是裡面一條窄的 `pants`，外面的褲腳短 4–5 公分：

```jsonc
"wear": [
  { "kind": "tshirt", "color": "#d27644", "sleeve": 0.285, "neck": 1.441, "neckWidth": 0.0725, "fit": 0.002, "thick": 0.001, "wrinkle": 0 },
  { "kind": "tshirt", "color": "#eeece8", "sleeve": 0.25, "neck": 1.42, "neckWidth": 0.09, "fit": 0.007, "wrinkle": 1.2 },
  { "kind": "pants", "color": "#2f2f32", "leg": 0.036, "length": 0.155, "fit": 0, "wrinkle": 0 },
  { "kind": "trousers", "color": "#303033", "leg": 0.045, "length": 0.2, "fit": 0.007, "wrinkle": 1.2 } ]
```

一套三件式：

```jsonc
"wear": [
  { "kind": "shirt", "color": "#f0eee8", "tuck": true },
  { "kind": "trousers", "color": "#6e675e", "material": "wool" },
  { "kind": "vest", "open": false, "fit": "slim", "buttons": 6, "buttonColor": "#b89a50", "color": "#3d4346", "material": "wool" },
  { "kind": "coat", "color": "#2a2c2e", "material": "wool" },
  { "kind": "shoes", "color": "#15120f" } ]
```

## 名字是哪一種基本款加什麼

基本款有六種：`top`、`robe`（連身、長大衣）、`pants`、`skirt`、`shoes`／`boots`、`hat`。其他名字都是基本款加預設值，自己寫的欄位優先。

| 名字 | 等於 |
|---|---|
| tshirt | top，短袖、圓領 |
| shirt | top，襯衫領、7 顆扣子 |
| sweater | top，針織、loose、厚 |
| vest | top，無袖、V 領、敞開、厚 |
| jacket | top，敞開、翻領、長 0.84 |
| coat | robe，敞開、翻領、到膝蓋、`flare` 0.12 |
| dress | robe，短袖、slim、到膝蓋、`flare` 0.24 |
| trousers、jeans、shorts | pants；jeans 是藍色丹寧布，shorts 長 0.56、褲管寬 |
| sneakers | shoes，白布面、白底 |
| cap | hat，只有前面有帽簷、圓頂 |
| beanie | hat，沒有帽簷、針織、下緣反摺 |

## 每一種都有

| 欄位 | |
|---|---|
| `color` | `"#rrggbb"`。布的顏色就是寫的這個顏色，不會被材質染掉 |
| `material` | cotton、denim、wool、knit、linen、silk、leather、felt、cloth、gauze…；`list materials` 看全部 |
| `stripe` | 橫條紋，一條多寬（0–0.5；0.02–0.04 像 T 恤） |
| `check` | 格子，一格多寬；或 `true`（0.05） |
| `color2` | 條紋、格子的第二個顏色；帽子是帽帶的顏色。沒寫就是同色系深一點 |
| `seed` | 換一種皺褶 |

## 上衣 `top`、連身 `robe`

| 欄位 | 範圍 | 沒寫 |
|---|---|---|
| `length` | waist 1.06、hip 0.90、thigh 0.72、knee 0.50、calf 0.30、ankle 0.085、floor 0.02，或數字 | top 0.90、robe 0.12 |
| `fit` | tight、slim、regular、loose、baggy（離身體 0.004、0.007、0.012、0.022、0.034），或 0–0.08 | top regular、robe loose |
| `sleeve` | none、short、elbow、long，或 0–1（1 到手腕） | long |
| `neck` | crew（圓領）、round（大圓領）、v、deep（深 V）、boat（一字領）、high（高領，會反摺）、collar（襯衫領），或領口前面離地多高 1.15–1.60 | crew |
| `neckWidth` | 領口半寬，圓領約 0.07、一字領 0.116。愈大，後面的領口也愈低 | 看領型 |
| `collar`、`collarColor` | `true` 加領子：扣著的是襯衫領，敞開的是翻領 | 沒有 |
| `lapel`、`stand` | 翻領多寬、領子立起來多高 | 0.072、0.03 |
| `open`、`gap` | 敞開；中間的縫有多寬（一半，0–0.20） | 0.045 |
| `buttons`、`buttonColor`、`buttonMat` | 幾顆扣子（0–40） | 0 |
| `flare` | 下襬往外撐（0–1.2）：0.06 直筒、0.24 小傘裙、0.6 以上是蓬裙 | top 0.06、robe 0.16 |
| `cuff` | 袖口放寬多少（0–0.10）：0.05 是喇叭袖 | 0 |
| `thick` | 布多厚（0–0.03）：0.009 是厚大衣 | 0.0055 |
| `wrinkle` | 皺褶（0–4）：0 燙平、1 一般。照布被扯的方向長（腋下、手肘、膝蓋後面）；貼身的衣服很淺，要明顯就 `"fit": 0.007, "wrinkle": 1.2` | 1 |

## 褲子 `pants`、裙子 `skirt`

| 欄位 | 範圍 | 沒寫 |
|---|---|---|
| `length` | 同上衣 | 褲 0.075、裙 0.50 |
| `rise` | 腰的高度 0.85–1.30：0.98 低腰、1.12 高腰 | 褲 1.055、裙 1.07 |
| `leg`（褲） | 褲腳半徑：slim 0.05、straight 0.08、wide 0.12、bell 0.135，或 0.035–0.25 | 0.072 |
| `fit`、`wrinkle`（褲） | 同上衣 | 0.009、1 |
| `belt`、`beltColor`、`beltMat`（褲） | `"belt": true` 加皮帶。裙子和上衣沒有皮帶 | 沒有 |
| `flare`（裙） | 0.05 窄裙、0.22 A 字、0.5 大圓裙、1.2 幾乎攤平 | 0.22 |
| `pleats`（裙） | 幾道褶子（0–80）：0 沒有褶、14 自然的波浪、40 百褶裙 | 14 |

## 鞋 `shoes`、`boots`

`height`（鞋口多高：shoes 0.04–0.20、boots 0.08–0.60；沒寫 0.082、0.26）、`sole`（鞋底顏色）、`soleMat`。0.42 是到膝蓋下面的長靴。沒有高跟鞋。鞋帶、後跟、標誌用 `parts` 裝在 `foot.R`、`foot.L`：鞋子從這個點往前 0.15、往後 0.14 公尺，鞋面最高的地方在前 0.01、高 0.09（做法抄 `examples/runner`）。

## 帽子 `hat`

| 欄位 | 範圍 | 沒寫 |
|---|---|---|
| `crown` | 帽身多高（0.02–0.50） | 0.115 |
| `brim` | 帽簷多寬（0–0.40） | 0.075 |
| `curl` | 帽簷兩側往上翹（−1–2；負的往下垂） | 0.10 |
| `dome` | 0 平頂；2–3 圓頂（數字越大越方） | 0 |
| `dent` | 帽頂中間凹下去多少（0–0.10）：0.03 是紳士帽 | 0 |
| `y` | 戴多低：帽圈離頭部中心多高（−0.02–0.10） | 0.048 |
| `lift` | 帽圈比頭寬多少（0–0.10） | 0.020 |
| `frontOnly`、`roll` | 1＝只有前面有帽簷；下緣反摺多寬 | 0 |

高帽 `{ "kind": "hat", "crown": 0.17, "brim": 0.05, "curl": 0.35, "color": "#141414" }`、
大草帽 `{ "kind": "hat", "brim": 0.22, "dome": 2.4, "color": "#d8c08a", "material": "linen" }`。
換一頂完全不同的（頭盔、皇冠、斗笠）用 `parts` 裝在 `head` 上。

## 衣服上的東西

領結、項鍊、眼鏡、背包、圍巾：做一個模型，用 `parts` 裝到骨頭上（寫法和每個點的位置在 [`parts.md`](parts.md)）。`examples/outfits` 有領結、眼鏡、珍珠項鍊。

## 目前做不到

- `wear` 的衣服跟著身體動，不會自己飄。要會飄的長裙，用 `"dress": true`（參考片那一套，寫法見 `films/ruins`）。
- 口袋、拉鍊、印花圖案、蕾絲、高跟鞋沒有現成的欄位。口袋、徽章可以用 `parts` 加上去。
- 斗篷、圍巾沒有現成的款式，可以用 `sculpt` 做成零件。
