---
name: person
description: 用 img2movie 從照片或文字描述做出一個人（大人、小孩、老人）：體型、年紀、臉、頭髮、衣服、表情、視線、姿勢，並用工作台看圖修正。要新增角色、覺得角色不像、要改臉或衣服、要加表情或說話、要讓角色拿東西、要做精靈／機器人／動物頭這類角色時使用。
---

# 做一個人

你在 `film.json` 的 `actors` 裡寫一段 JSON，引擎用內部底模做出這個人。你負責**看圖、寫公分、看結果、再改**；形狀、骨架、衣服合身、表情都由引擎算。沒寫的項目會自動補成自然的比例，所以**先寫少一點**。

下面的指令都在專案的根目錄執行，程式是 `./build/img2movie`。

## 三條界線

1. **照片裡是真實的人**：照著做體型、衣著、髮型、姿勢；臉用內建的預設臉（`face.from`）或 `seed` 另外生成一張，不要量他的臉，也不要說「這就是他」。畫作、插畫、虛構角色可以照著臉做。**不拿真人的照片、掃描做臉模**：`face fit`、`face measure` 只用在生成的虛構人物，或有授權的臉模。
2. **人一定穿著衣服**。沒寫 `wear` 會自動穿素色衣褲。看起來未滿 18 歲的人，照片裡穿什麼就做什麼，不換裝。
3. **小孩只做平常生活的樣子**：一般的日常衣服、一般的動作。寫幾歲就好（見「年紀」），最小 3 歲；更小的嬰兒做不出來，先告訴使用者。

## 流程

1. **看圖，先寫筆記**：大概幾歲、身高多少（和門、馬、桌椅比）、胖瘦、肩寬和頭寬的比、腿多長、重心在哪隻腳；頭髮的長度、分線、顏色；衣服由裡到外有哪幾件、到哪裡、什麼料子；手在做什麼；看哪裡；心情。
2. **寫最小版**，用工作台看（見下一節）：

   ```jsonc
   { "id": "阿明", "make": "human", "at": [0, 0], "turn": 180, "seed": 7, "height": 1.75,
     "body": { "sex": "male", "weight": 0.2 }, "skinTone": "#c99a78",
     "hairStyle": "short", "hairColor": "#2a1c14",
     "wear": [ { "kind": "shirt", "color": "#b03030" }, "jeans", "sneakers" ] }
   ```

3. **體型**：和照片並排，或用 `--marks` 把像素換成公分。體型對了再往下，衣服和頭髮都跟著身體走。
4. **衣服 → 頭髮 → 臉 → 表情和視線**。一次改一類，改完就看。
5. **放進場景**：`look film.json --t 3 --compare` 和參考圖並排；臉和手另外拉近看一次。
6. 照最後一節的清單檢查。

## 工作台

```sh
./build/img2movie person film.json 阿明                      # 全身四面＋臉的近照＋常用表情，並印出每個尺寸現在幾公分
./build/img2movie person film.json 阿明 --show body,face     # 只看這兩張；還有 mood（常用表情）、basic（68 個基本表情）、none（只印數字）
./build/img2movie person film.json 阿明 --bare               # 先拿掉帽子再看
./build/img2movie person '{"make":"human","seed":7,"height":1.75}' --show face      # 不用影片檔，直接試一段 JSON
./build/img2movie person film.json 阿明 --ref 圖.jpg --box 1040,330,320,760 --turn -38   # 和照片裡的人並排
```

- `--box` 是照片裡的一塊：左上角 x、y，寬，高。**上緣對頭頂、下緣對腳底**；腳在畫面外就把框往外延伸，比例才對。只比臉加 `--part face`，框剛好包住臉。
- `--turn` 是他轉了幾度：0 正對鏡頭，**正的＝臉朝畫面左邊**，負的＝朝右邊。
- 圖存在 `out/person-body.png`、`-face.png`、`-mood.png`、`-ref.png`（`--out` 可改）。

工作台只看人，不套動作、視線和手的位置。那些用 `look` 看：

```sh
./build/img2movie look film.json --t 3 --on 阿明.hand.R --dist 0.7 --turn 30 --fov 25      # 鏡頭對準他的右手；turn 從他的正面往他的左手邊繞，--pitch 往上抬
./build/img2movie look film.json --t 3 --on 阿明.face --dist 1.6 --fov 13                  # 看臉要遠遠地拉近，太近會變形
./build/img2movie look film.json --t 3 --set "actors.阿明.height=1.7"                      # 試一個數字，不改檔案（陣列用 id 或第幾個）
```

**像素換公分**。從照片讀出像素座標，工作台會換算，並直接給出該寫的那一段 JSON：

```sh
./build/img2movie person film.json 阿明 --show none --turn 0 --marks "crown=512,130 sole=520,905 crotch=515,540 shoulder.R=430,265 shoulder.L=600,265 waist=462,430,575,430 hips=448,500,590,500"
```

- 比例尺：全身照標 `crown`（頭頂，不含頭髮厚度）和 `sole`（腳底）；半身照標 `crown` 和 `chin`；臉部特寫標 `nose.bridge` 和 `chin`。
- 圍度標左右兩邊（`waist=x1,y1,x2,y2`），會照體型和 `--turn` 換成一圈有多長。第一次大約差 3%，照著改完**再量一次**就準。
- 衣服很寬的地方量到的是衣服，不是身體：往內估，或不要標。
- `.R` 是這個人自己的右邊，正面照裡在畫面的**左邊**。所有的點：執行 `./build/img2movie person` 不加參數。

## 尺寸（公分）

寫在 `body` 和 `face`。只寫你確定的幾項。寫一個圍度，其他圍度會自然地跟著變；寫長度（腿、手臂、肩），圍度維持不變。範圍是一般成人；超出一點可以，差太多 `check` 會提醒。

| `body` | 是什麼 | 女 165 | 男 178 |
|---|---|---|---|
| `legs` | 胯下到腳底 | 76（74–79） | 83（80–86） |
| `arms` | 肩關節到手腕 | 50（47–52） | 55（53–58） |
| `shoulders` | 兩肩外緣的寬度 | 35（32–40） | 41（38–46） |
| `neckLength` | 脖子的骨頭長 | 14（13–15.5） | 14（13–15.5） |
| `chest`／`ribs` | 胸圍／胸部下緣一圈 | 87／75 | 99／91 |
| `waist` | 腰圍 | 69（56–99） | 82（69–112） |
| `hips` | 臀圍 | 94（85–114） | 97（87–116） |
| `chestOut` | 胸部比下緣突出多少 | 2（0–5） | −2 |
| `neck`、`upperArm`、`foreArm`、`wrist` | 圍度 | 32、26、22、15 | 38、32、28、17 |
| `thigh`、`calf`、`ankle` | 圍度 | 55、35、21 | 56、38、23 |
| `hand`、`palm`、`foot`、`head` | 手長、掌寬、腳長、頭頂到下巴 | 18、12.5、24、21 | 19、14、27、22 |

身高寫在外面，單位是**公尺**（`"height": 1.75`，1.2–2.4）。`sex` 是 female 或 male，介於中間寫 `"male": 0.5`。`weight`（−1.5 到 2）是胖瘦，一次帶動所有圍度，粗調用它就好。

| `face` | 是什麼 | 女 | 男 |
|---|---|---|---|
| `width`、`cheeks`、`jaw` | 太陽穴、顴骨、下顎角的寬度 | 13.8、12.4、9.8 | 15.0、14.1、12.2 |
| `length` | 眉心到下巴 | 11.1（10.8–11.5） | 12.1（11.8–12.5） |
| `eyeGap`、`eyeWidth`、`eyeOpen` | 兩眼內角的距離、眼長、睜多大 | 3.5、2.6、1.0 | 3.7、2.5、0.9 |
| `noseWidth`、`noseLength`、`noseHeight` | 鼻翼寬、眉心到鼻底、鼻尖多挺 | 3.1、5.0、1.7 | 3.7、5.6、1.5 |
| `mouth`、`lips` | 嘴寬、上下唇總厚度 | 4.7、1.8 | 5.2、1.3 |
| `brow` | 眉毛離上眼皮多高 | 1.2 | 1.4 |
| `chin` | 下巴比鼻子下面往前多少（負的＝往後縮） | −0.7 | −0.8 |

臉很敏感：差 0.2 公分就看得出來，一次改 0.2–0.4。**臉的公分要留在自然範圍裡**（大約是上面的數字 ±15%）；硬寫到極端，眼袋和嘴會跟著變形。要誇張就用下面的 `edit`。

## 臉：先挑一張（`face.from`）

內建 16 張臉（都是生成的虛構人物），名字寫在圖上。**先挑一張接近的，再用公分數補差別**，比從零開始寫尺寸快，也好看得多。

![16 張預設臉](faces.jpg)

```jsonc
"face": { "from": "woman-1" }
"face": { "from": { "woman-1": 0.6, "woman-3": 0.4 } }          // 照比例混
"face": { "from": "man-2", "jaw": 11.6, "noseWidth": 3.6 }      // 再疊上公分數、edit
```

- 膚色、唇色、眉色、虹膜、性別、年紀沒寫就照那張臉；髮型、髮色、鬍子要自己寫。
- **沒寫 `from`**：照 `body.sex`、`body.age` 和 `seed` 從同一類挑兩張混合。背景的人這樣就夠了；主角自己挑，同一場戲不要兩個人用同一張。
- **手上有一個臉的 3D 模型**（`.glb`、`.obj`）：`face measure 臉模.glb` 印出最接近的預設臉和公分數；`face fit 臉模.glb --out faces/阿明.face` 整張貼合，再寫 `"from": "faces/阿明.face"`。只用生成的虛構人物或有授權的，不拿真人的照片或掃描做臉。
- **要更年輕、下巴更尖**：不要混異性的臉，寫 `"edit": [ { "part": "jaw", "scale": [0.92, 1, 1] }, { "part": "chin", "scale": [0.8, 1, 1] } ]`。公分的 `jaw` 比那張臉小超過 1 公分，下巴會鬆。
- 16 張各是什麼樣子、怎麼混、怎麼照臉模調整：[`faces.md`](faces.md)。

## 年紀：`body.age`

`"body": { "age": 8, "sex": "male" }`。寫幾歲（3–110），沒寫就是成人；18 歲到 55 歲都和沒寫一樣。身高、頭身比、肩寬、腿長、手腳大小、脖子、站姿、步子會一起變，**其他尺寸先不要寫**，看過工作台再補。寫了公分的照樣做得到，但上面兩張表是大人的數字，不要抄給小孩。

| 歲 | 3 | 4 | 6 | 8 | 10 | 12 | 14 | 16 |
|---|---|---|---|---|---|---|---|---|
| 身高（公分；一個數字＝男女一樣） | 95 | 102 | 115 | 128 | 139 | 男 149、女 151 | 男 161、女 160 | 男 174、女 163 |
| 身高是幾個頭 | 5.4 | 5.7 | 6.2 | 6.7 | 7.0 | 7.4、7.5 | 7.7 | 8.0、7.7 |

- **小孩**：衣服、鞋子、髮型、動作的寫法和大人一樣，會自己合身。10 歲以前男女的身材差不多，差在頭髮和衣服。坐著時椅面要低（8 歲約 0.32 公尺，`seat` 照椅子寫，椅子也要做小一點）。要手去拿的東西照他的身高重新擺。
- **老人**：60 歲左右開始，80 歲最明顯：矮幾公分、背和膝蓋微彎、脖子前傾、手臂細一點、睫毛疏一點、走路步子小。頭髮不會自己變白，要寫 `hairColor`（灰白 `#a9a6a1`、銀白 `#cfcdc8`）。
- 走路的速度跟著身高：8 歲約 0.9–1.0、78 歲約 0.8（公尺／秒）；寫大人的速度會變成小碎步快走。

## 每個人都不一樣：`seed`

同一個 `seed` 永遠是同一個人；沒寫就用 `id`。沒寫 `face.from` 的人，換 `seed` 就是換一張臉（從 16 張裡挑兩張混合，比例也不同）：試 5–10 個再挑。寫了 `from` 的，臉不隨 `seed` 變，只有髮際線、髮絲、小動作會變。`vary`（0–3，預設 1）是在挑出來的臉上再加多少自己的變化：0 就是剛好那兩張的混合，2 以上特徵很強；胖瘦高矮用 `weight` 和尺寸寫。`asymmetry`（0–4，預設 1）是左右不對稱的程度。

## 超出真人範圍：`edit`

依序套用，方向一律是 **[往外側, 往上, 往前]**，單位公分。

```jsonc
"edit": [
  { "part": "eyes", "scale": 1.5, "move": [0.1, -0.3, 0.1] },          // 整塊放大、移動，旁邊自動順過去
  { "part": "nose", "scale": [0.9, 1, 1] },                            // 三個數字：寬、高、深
  { "at": "ear", "push": [1.0, 3.6, -1.6], "radius": 2.4 },            // 在一點推拉：耳朵拉尖
  { "at": "cheek", "push": -0.35, "radius": 2.2 } ]                    // push 一個數字：沿皮膚往外（負的往內）
```

- `part`：eyes、nose、mouth、chin、jaw、skull、brows、cheeks、ears；只改一邊加 `.L`、`.R`。另外有 head、hands、feet：連骨頭一起放大，只能寫一個數字的 `scale`。
- `at` 常用的點：nose.tip、nose.bridge、chin、jaw、temple、cheek、brow、forehead、ear、lobe、throat、nape、chest、belly、back、shoulder、elbow、knee、heel。`offset` 可以從這個點再偏一點。
- 改過的臉，表情照樣能用。改完看 `--show mood`。

`examples/styles` 有四個現成的：精靈、壯漢、動畫臉、老人。**先抄最接近的一個再改。**

## 換零件、戴東西：`hide` 和 `parts`

眼鏡、領結、珍珠項鍊直接抄 `examples/outfits` 的模型和位置。動物頭、角、尾巴、機械手：做一個模型，用 `"parts": [ { "model": "領結", "on": "Chest", "at": [0, 0.246, 0.104] } ]` 裝到骨頭上，跟著身體動。寫法、每個點在哪裡、拿掉原來的頭或手：[`parts.md`](parts.md)。

## 頭髮、皮膚、眼睛

先抄最接近的一組，再寫 `hairColor`（黑 `#17110d`、深棕 `#2a1c14`、棕 `#5a3c26`、金 `#b08a55`；沒寫是淡棕）：

| 想要 | 寫 |
|---|---|
| 平頭 | `"hairStyle": "short", "hairLength": 0.02, "hairVolume": 0.6` |
| 旁分，上班族 | `"hairStyle": "short", "hairLength": 0.075, "hairVolume": 1.2, "hairPart": 0.035` |
| 亂的短髮，有瀏海 | `"hairStyle": "short", "hairLength": 0.088, "hairVolume": 1.6, "hairWave": 0.009, "hairWaveLength": 0.07, "fringe": 0.9, "hairPart": -0.03` |
| 短捲髮 | `"hairStyle": "short", "hairLength": 0.05, "hairVolume": 1.5, "hairWave": 0.008, "hairWaveLength": 0.02` |
| 齊耳，有瀏海 | `"hairStyle": "bob", "fringe": 1` |
| 長直髮 | `"hairStyle": "long", "hairLength": 0.45, "hairWave": 0.003` |
| 大波浪 | `"hairStyle": "long", "hairLength": 0.5, "hairVolume": 1.3, "hairWave": 0.022, "hairWaveLength": 0.14` |
| 馬尾、包頭、光頭 | `"hairStyle": "ponytail"`、`"bun"`、`"none"` |

![照上表的次序：平頭、旁分、亂的短髮、短捲髮、齊耳；長直髮、大波浪、馬尾、包頭、旁分（往另一邊）](hair.jpg)

上排：平頭、旁分、亂的短髮、短捲髮、齊耳。下排：長直髮、大波浪、馬尾、包頭、旁分往另一邊（`hairPart` 寫負的）。

- `hairLength`（公尺，0–1.5）、`hairVolume`（蓬度 0–4，1 是一般）、`hairWave` 和 `hairWaveLength`（捲的幅度、一個波多長，公尺）、`hairFrizz`（每根亂翹幾公尺，0–0.1：0.002 很順、0.004 自然、0.012 剛睡醒）。
- `hairPart`：分線離中間幾公尺（−0.1–0.1）。短髮是往哪邊撥：**負的往他自己的右邊**（正面看是畫面左邊），正的往左邊。
- `fringe`：瀏海 0–1，短髮和齊耳才有，1 蓋到眉毛上緣（小孩預設就有，大人預設 0）。`hairline`：髮際線往上幾公分，正的＝額頭高。
- `ponytail`、`bun` 把兩側全部往後梳，臉的兩邊和太陽穴會露出來、看得到一個直角；`hairline` 只動額頭，改不掉。要柔和的臉用 `long` 或 `bob`。
- `beard`：鬍子長度，公尺（0.01 短鬍、0.03、0.05 長鬍），哪一種髮型都能配。寫得再短也是一整片濃的；只要一點鬍渣就不要寫，臉挑 `man-4`（下巴本來就帶青）；`beardStyle`：full（落腮，預設）、mustache（只有嘴唇上面；0.015 到嘴角，0.03 往下垂過嘴角）、goatee（嘴唇上面和下巴）；`beardColor`。
- 顏色：`skinTone`、`blush`、`lips`、`eyeColor`、`hairColor`、`browColor`。眉毛和睫毛會自動比頭髮深（白髮、金髮也看得到），要別的顏色才寫 `browColor`。
- 顏色用 `palette 圖.jpg --at "x,y"` 從照片取，挑中間調，不要取反光或陰影。

## 衣服：`wear`

由裡到外一層層寫，最多 12 件。只寫名字也可以（`"jeans"`）。

| | 名字 |
|---|---|
| 上身 | tshirt、shirt、sweater、vest、jacket、coat；基本款 `top` |
| 連身 | dress、`robe`（長袍） |
| 下身 | trousers、jeans、shorts、`pants`、`skirt` |
| 腳、頭 | shoes、sneakers、boots；hat、cap、beanie |

- 常用欄位：`color`、`material`（cotton、denim、wool、knit、linen、silk、leather、felt…）、`fit`（tight、slim、regular、loose、baggy）、`length`（waist、hip、thigh、knee、calf、ankle、floor）、`sleeve`（none、short、elbow、long）、`neck`（crew、round、v、deep、boat、high、collar）、`open`（敞開）、`tuck`（紮進去）、`stripe`／`check`（條紋、格子多寬，公尺）＋`color2`。
- **每一項的範圍、怎麼疊三件式、扣子、皮帶、百褶裙、高帽和草帽：看 [`clothes.md`](clothes.md)**。四套現成的在 `examples/outfits`。
- `dress: true` 是參考片那套會飄的多層洋裝（布料模擬，寫法見 `films/ruins`）；`wear` 的衣服跟著身體動，不模擬。

## 表情、說話、視線

```jsonc
"expression": { "smile": 0.3 }                                                  // 整段都一樣
"expression": [ { "t": 0, "smile": 0.2 }, { "t": 3, "surprise": 0.8, "over": 0.25 }, { "t": 5, "surprise": 0, "laugh": 0.6 } ]    // t 是變完的時間，從 over 秒前開始變（沒寫是 0.35）
"expression": { "talk": 0.7 }                                                   // 自動說話的口型；0–1 是嘴張多大
"expression": { "mouth": "a i u - o m a", "step": 0.18 }                        // 指定口型：a i u e o m f，- 是停；每 step 秒一個。寫嘴形，不是寫台詞
"gaze": "小美.head"                                                             // 看著誰；或 [右, 高, 前]
"gaze": [{ "t": 0, "at": "小美.head" }, { "t": 3, "at": [0, 1.6, 4], "over": 0.6 }]      // t 一樣是看到的時間；over 沒寫是 1.1
```

- 常用：smile（0.7 以上看一眼嘴角，老人的牙齒可能露出一塊）、laugh、surprise、angry、sad、fear、disgust、doubt、kiss、blink。名字後加 `.L`／`.R` 只動一邊。另有 68 個基本表情（`--show basic` 看樣子，`img2movie list expressions` 印全名），例如張嘴喘氣是 `jaw_drop` 0.2–0.4。
- 自然的強度是 0.2–0.6；1.0 是舞台劇。`expression` 整個沒寫，會帶一點點笑意（0.12）；真的要面無表情就寫 `"expression": {}`。
- `gaze` 可以看人、馬、別人或自己的手（`"小美.hand.R"`）、手上拿的東西（`"杯子"`）、世界上的一點（`{ "world": [x, y, z] }`；照時間換的時候和 `t` 寫在一起：`{ "t": 3, "world": [x, y, z] }`）。目標繞到**背後**時，頭會慢慢放掉、看回前面，`check` 會提醒；要他回頭，先轉身。
- 眨眼、細微的眼動、頭跟著視線轉都是自動的；`"blink": false` 關掉。拍靜態圖剛好閉眼時，換一個 `t`；結尾的特寫就關掉，在 `expression` 裡自己寫 `blink`。

## 姿勢、動作

- 站著：`"pose": "stand"`；坐著：`"pose": "sit", "seat": 0.45`（椅面高度，公尺）。
- 動起來：`"motion": "talk"`（bow、cheer、clap、dance、idle、look-around、pickup、point、run、stroll、talk、walk、wave），或用 `img2movie motion` 從文字做新的。沒事做的人用 `idle`，比 `stand` 自然。
- 走路線：`path`、`start`、`speed`、`motion`（stroll 或 walk）。腳步照走過的距離擺，什麼速度都不會滑，但差太多會像快轉：stroll 約 1.1、walk 約 1.3 最自然。`run` 不能走路線，用 `at`＋`motion` 直接播。
- 路線可以上下台階：石階、樓梯、平台在 `place` 寫 `"floor": true`，路線從上面經過就好，不必寫高度，多高的樓梯都可以。一開始就在樓上的話，路線的點寫三個數字 `[x, y, z]`，y 是那一層地板的高度。一般的樓梯（一階深 0.29）寫 `"strideScale": 0.45, "speed": 0.55`，一步剛好一階；不寫會一次跨兩三階。

## 手、拿東西

```jsonc
"hands": { "right": { "at": [0.22, 1.12, 0.3], "grip": "fist" },                                       // 相對於人的 [右, 高, 前]，公尺；左手邊是負的
           "left":  { "near": "horse.bit.L", "offset": [-0.10, -0.16, 0.16], "follow": 0.6 } }          // 跟著別的角色身上的點；只寫 near 就是伸到那一點
```

- `grip`：fist（握住東西也用這個，拳頭中間留了一個直徑約 2 公分的洞）、open、relaxed、point。
- `weight`：0 是照動作擺，1 是伸到指定的地方，可以隨時間變：`"weight": [[0, 0], [1.2, 1], [4, 1], [5, 0]]`＝第 1.2 秒伸到，第 5 秒放下。
- 寫 `near` 時，手腕會自己轉到拇指那一端朝著它，牽繩就從拳頭的一端進、另一端出。
- 手伸不到，`check` 會說差幾公分：人移近一點，或把 `at` 移近。肩膀到掌心大約是身高的 0.36。

拿東西寫在**那個東西**上，模型的原點就是握住的地方：

```jsonc
{ "id": "雨傘", "make": "prop", "model": "傘", "hold": { "of": "阿明.hand.R", "upright": 0.9 } }               // upright：1 永遠直立，0 跟著手歪
{ "id": "杯子", "make": "prop", "model": "杯子", "hold": { "of": "阿明.hand.R", "at": [0, 0, 0.03], "upright": 1, "from": 2, "to": 6 } }     // from–to：這段時間在手上，其他時間在它自己的 at
```

手杖、傘柄、提把做成直徑 1.5–2 公分，剛好穿過拳頭。手先用 `hands.right.at` 擺好（提包大約 `[0.36, 0.82, 0.05]`、提燈 `[0.30, 1.16, 0.34]`），再用 `look --on 阿明.hand.R` 看。

## 毛病和原因

| 看到 | 多半是 |
|---|---|
| 臉不像、但說不出哪裡 | 先比臉長寬比，再比眼距、鼻長、下顎寬；一次改一項 |
| 臉像蠟像 | 光太平、沒有表情。給 0.2 的 smile，換有方向的光 |
| 小孩看起來像縮小的大人 | `height` 或圍度抄了大人的數字。只留 `age`，其他拿掉再看 |
| 頭髮在大太陽下反光太亮 | 影片的 `materials` 裡寫 `"hair": { "spec": 0.5 }` |
| 眼袋腫、嘴變形 | 臉的公分寫到極端。改回自然範圍，用 `edit` 放大 |
| 全身比例怪 | 身高和腿長不配（腿約是身高的 0.46–0.47），或頭太大（身高約 7.5–8 個頭） |
| 皮膚或裡面的衣服穿出來 | 外層 `fit` 放寬一級 |
| 手臂穿進身體 | 很胖的人配很瘦的動作：`body` 減一點，或換動作 |
| 提的東西插進裙子、大衣 | 手往外、往前移 5–10 公分 |
| 零件裝反、飛在後面 | `at` 往前是正的，模型裡的前面是 −Z |
| 零件的顏色比寫的暗 | 材質本身有顏色，換白底的材質 |
| 「想要 x，最接近只能做到 y」 | 兩個尺寸互相矛盾，拿掉比較沒把握的那個 |
| 改了沒反應 | 欄位拼錯：`check film.json` 會列出「沒有用到的欄位」 |

`check`、`look`、`person` 印出來的 `✗` 一定要改；`·` 是提醒（尺寸差太多、手伸不到、名字找不到、兩個角色同名…），看過確定沒關係才留著。

## 目前做不到

先告訴使用者，不要硬做：3 歲以下的嬰兒、高跟鞋、長髮和綁起來的頭髮的瀏海（可以用 `sculpt` 做一片裝在 `head`）、辮子、指定手心朝哪裡、兩個人互相碰到（牽手、擁抱：手會伸到，身體不會讓開）、對嘴型唸指定的台詞。會飄的布只有 `dress: true`；`run` 不能走路線。

## 交出去以前

- [ ] `./build/img2movie check film.json` 沒有 ✗，也沒有「沒有用到的欄位」；每一條 `·` 都看過
- [ ] `person … --show body,face` 四面都看過；背面和側面最容易漏
- [ ] 影片裡至少看三個時刻，臉拉近看一次（`look --on 阿明.face --dist 1.6 --fov 13`）
- [ ] 每件衣服的層次、長度和照片一樣；手拿的東西真的在手裡（`look --on 阿明.hand.R`）
- [ ] 真實的人：臉是生成的，回報時說清楚
