---
name: person
description: 用 img2movie 從照片或文字描述做出一個人：體型、臉、頭髮、衣服、表情、視線、姿勢，並用工作台看圖修正。要新增角色、覺得角色不像、要改臉或衣服、要加表情或說話、要做精靈／機器人／動物頭這類角色時使用。
---

# 做一個人

你在 `film.json` 的 `actors` 裡寫一段 JSON，引擎用內部底模做出這個人。你負責**看圖、寫公分、看結果、再改**；形狀、骨架、衣服合身、表情都由引擎算。沒寫的項目會自動補成自然的比例，所以**先寫少一點**。

下面的指令都在專案的根目錄執行，程式是 `./build/img2movie`。

## 三條界線

1. **照片裡是真實的人**：照著做體型、衣著、髮型、姿勢；臉用 `seed` 另外生成一張，不要量他的臉，也不要說「這就是他」。畫作、插畫、虛構角色可以照著臉做。
2. **人一定穿著衣服**。沒寫 `wear` 會自動穿素色衣褲。看起來未滿 18 歲的人，照片裡穿什麼就做什麼，不換裝。
3. **底模是成人**。小孩目前做不好，先告訴使用者，不要硬做。

## 流程

1. **看圖，先寫筆記**：身高多少（和門、馬、桌椅比）、胖瘦、肩寬和頭寬的比、腿多長、重心在哪隻腳；頭髮的長度、分線、顏色；衣服由裡到外有哪幾件、到哪裡、什麼料子；手在做什麼；看哪裡；心情。
2. **寫最小版**，用工作台看（見下一節）：

   ```jsonc
   { "id": "阿明", "make": "human", "at": [0, 0], "turn": 180, "seed": 7, "height": 1.75,
     "body": { "sex": "male", "weight": 0.2 }, "skinTone": "#c99a78",
     "hairStyle": "short", "hairColor": "#2a1c14",
     "wear": [ { "kind": "shirt", "color": "#b03030" }, "jeans", "sneakers" ] }
   ```

3. **體型**：和照片並排，或用 `--marks` 把像素換成公分。體型對了再往下，衣服和頭髮都跟著身體走。
4. **衣服 → 頭髮 → 臉 → 表情和視線**。一次改一類，改完就看。
5. **放進場景**：`look film.json --t 3 --compare` 和參考圖並排；臉另外拉近看一次。
6. 照最後一節的清單檢查。

## 工作台

```sh
./build/img2movie person film.json 阿明                      # 全身四面＋臉的近照＋常用表情，並印出每個尺寸現在幾公分
./build/img2movie person film.json 阿明 --show body,face     # 只看這兩張；還有 mood（常用表情）、basic（68 個基本表情）、none（只印數字）
./build/img2movie person '{"make":"human","seed":7,"height":1.75}' --show face      # 不用影片檔，直接試一段 JSON
./build/img2movie person film.json 阿明 --ref 圖.jpg --box 1040,330,320,760 --turn 38    # 和照片裡的人並排（框＝左上 x,y,寬,高；他轉了幾度）
```

圖存在 `out/person-body.png`、`-face.png`、`-mood.png`、`-ref.png`（`--out` 可改）。工作台只看人，不套動作和手的位置；那些用 `look` 看。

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
| `eyeGap`、`eyeWidth`、`eyeOpen` | 兩眼內角的距離、眼長、睜多大 | 3.5、2.6、0.9 | 3.7、2.5、0.8 |
| `noseWidth`、`noseLength`、`noseHeight` | 鼻翼寬、眉心到鼻底、鼻尖多挺 | 3.1、5.0、1.7 | 3.7、5.6、1.5 |
| `mouth`、`lips` | 嘴寬、上下唇總厚度 | 4.7、1.8 | 5.2、1.3 |
| `brow` | 眉毛離上眼皮多高 | 1.4 | 1.5 |
| `chin` | 下巴比鼻子下面往前多少（負的＝往後縮） | −0.7 | −0.8 |

臉很敏感：差 0.2 公分就看得出來，一次改 0.2–0.4。**臉的公分要留在自然範圍裡**（大約是上面的數字 ±15%）；硬寫到極端，眼袋和嘴會跟著變形。要誇張就用下面的 `edit`。

## 每個人都不一樣：`seed`

同一個 `seed` 永遠是同一個人；沒寫就用 `id`。想換一張臉，換 `seed` 最快：試 5–10 個再挑。它管臉型、五官、眉形、髮際線；胖瘦高矮幾乎不受影響，那些用 `weight` 和尺寸寫。`vary`（預設 1）是和平均臉差多遠：0 是平均臉，0.6 柔和，1.5 特徵很強；`asymmetry` 是左右不對稱的程度。

## 超出真人範圍：`edit`

依序套用，方向一律是 **[往外側, 往上, 往前]**，單位公分。

```jsonc
"edit": [
  { "part": "eyes", "scale": 1.5, "move": [0.1, -0.3, 0.1] },          // 整塊放大、移動，旁邊自動順過去
  { "part": "nose", "scale": [0.9, 1, 1] },                            // 三個數字：寬、高、深
  { "at": "ear", "push": [1.0, 3.6, -1.6], "radius": 2.4 },            // 在一點推拉：耳朵拉尖
  { "at": "cheek", "push": -0.35, "radius": 2.2 } ]                    // push 一個數字：沿皮膚往外（負的往內）
```

- `part`：eyes、nose、mouth、chin、jaw、skull、brows、cheeks、ears，以及 head、hands、feet（這三個連骨頭一起放大）。只改一邊加 `.L`、`.R`。
- `at` 常用的點：nose.tip、nose.bridge、chin、jaw、temple、cheek、brow、forehead、ear、lobe、throat、nape、chest、belly、back、shoulder、elbow、knee、heel。`offset` 可以從這個點再偏一點。
- 骨頭也變了的地方表情照樣能用。改完看 `--show mood`。

`examples/styles` 有四個現成的：精靈、壯漢、動畫臉、老人。**先抄最接近的一個再改。**

## 換零件：`hide` 和 `parts`

動物頭、角、尾巴、機械手：用 `sculpt` 或 `shape` 做一個模型，裝到骨頭上；身體、動作、衣服都照舊。例子在 `examples/parts`。

```jsonc
"hide": "neck",                                                        // 拿掉：head、neck（脖子以上，換動物頭用這個）、hand.R、foreArm.R、arm.R、foot.L、shin.L、leg.L
"parts": [ { "model": "狐狸頭", "on": "head" },
           { "model": "角", "on": "head", "at": [0.044, 0.078, 0.012], "turn": [-8, 0, -14], "mirror": true },   // mirror：左右各一個
           { "model": "尾巴", "on": "hips", "at": [0, 0.045, -0.105], "sway": 9 } ]                                 // sway：左右擺幾度
```

`at` 是 [右, 上, 前]，單位**公尺**。模型的原點就是裝上去的地方，臉朝 −Z。手臂類的零件照 T 字站姿做：右手往 +X 伸直、掌心朝下。

## 頭髮、皮膚、眼睛

- `hairStyle`：long、short、bob、ponytail、bun、none。`hairLength`（公尺）、`hairVolume`（蓬度，1 是一般）、`hairWave`（捲的幅度，公尺；0.003 直、0.026 大波浪）、`hairWaveLength`、`hairFrizz`、`hairPart`（分線離中間幾公尺）、`hairline`（髮際線往上幾公分，正的＝額頭高）。
- `beard`：鬍子長度，公尺（0.004 鬍渣、0.03 短鬍、0.05 長鬍）；`beardStyle`：full（落腮，預設）、mustache（只有嘴唇上面）、goatee（嘴唇上面和下巴）。
- 顏色：`skinTone`、`blush`、`lips`、`eyeColor`、`hairColor`、`browColor`。眉毛和睫毛會自動比頭髮深（白髮、金髮也看得到），要別的顏色才寫 `browColor`。
- 顏色用 `palette 圖.jpg --at "x,y"` 從照片取，挑中間調，不要取反光或陰影。

## 衣服：`wear`

由裡到外一層層寫。只寫名字也可以（`"jeans"`）。

| 名字 | |
|---|---|
| 上身 | tshirt、shirt、sweater、vest、jacket、coat；基本款 `top` |
| 連身 | dress、`robe`（長袍） |
| 下身 | trousers、jeans、shorts、`pants`、`skirt` |
| 腳 | shoes、sneakers、boots |
| 頭 | hat、cap、beanie |

常用欄位：`color`、`material`（cotton、denim、wool、knit、linen、silk、leather、felt…）、`fit`（tight、slim、regular、loose、baggy）、`length`（waist、hip、thigh、knee、calf、ankle、floor）、`sleeve`（none、short、elbow、long）、`neck`（crew、round、v、deep、boat、high、collar）、`open`（敞開）、`tuck`（紮進去）、`belt`、`buttons`、`stripe`＋`color2`（條紋寬度，公尺）、`check`（格子）。褲子 `leg`：slim、straight、wide、bell。裙子 `flare`、`pleats`。帽子 `brim`、`crown`。

`dress: true` 是參考片那套會飄的多層洋裝（布料模擬，寫法見 `films/ruins`）；`wear` 的衣服跟著身體動，不模擬。

## 表情、說話、視線

```jsonc
"expression": { "smile": 0.3 }                                                  // 整段都一樣
"expression": [ { "t": 0, "smile": 0.2 }, { "t": 3, "surprise": 0.8, "over": 0.25 }, { "t": 5, "surprise": 0, "laugh": 0.6 } ]    // t 開始變，over 秒變完
"expression": { "talk": 0.7 }                                                   // 自動說話的口型；0–1 是嘴張多大
"expression": { "mouth": "a i u - o m a", "step": 0.18 }                        // 指定口型：a i u e o m f，- 是停；每 step 秒一個
"gaze": "小美.head"                                                             // 看著誰；或 [右, 高, 前]；或 [{ "t": 0, "at": "小美.head" }, { "t": 3, "at": [0, 1.6, 4] }]
```

- 常用：smile、laugh、surprise、angry、sad、fear、disgust、doubt、kiss、blink。名字後加 `.L`／`.R` 只動一邊。另有 68 個基本表情（`--show basic`）。
- 自然的強度是 0.2–0.6；1.0 是舞台劇。`expression` 整個沒寫，會帶一點點笑意（0.12）；真的要面無表情就寫 `"expression": {}`。
- 眨眼、細微的眼動、頭跟著視線轉都是自動的；`"blink": false` 關掉。拍靜態圖剛好閉眼時，換一個 `t`。

## 姿勢、動作、手

- 站著：`"pose": "stand"`；坐著：`"pose": "sit", "seat": 0.45`（椅面高度，公尺）。
- 動起來：`"motion": "talk"`（bow、cheer、clap、dance、idle、look-around、pickup、point、run、stroll、talk、walk、wave），或用 `img2movie motion` 從文字做新的。沒事做的人用 `idle`，比 `stand` 自然。
- 走路線：`path`、`start`、`speed`、`motion`（stroll 或 walk）。腳步照走過的距離擺，什麼速度都不會滑，但差太多會像快轉：stroll 約 1.1、walk 約 1.3 最自然。`run` 不能走路線，用 `at`＋`motion` 直接播。
- 手：`"hands": { "right": { "at": [0.22, 1.12, 0.3], "grip": "fist" } }`，`at` 是相對於人的 [右, 高, 前]（公尺）；`grip`：fist（握住東西也用這個，拳頭中間留了一個直徑約 2 公分的洞）、open、relaxed、point。拿東西是在那個東西上寫 `"hold": "阿明.hand.R"`。
- 手跟著別的角色身上的點：`"right": { "near": "horse.bit.L", "offset": [-0.10, -0.16, 0.16], "follow": 0.6 }`。手腕會自己轉到拇指那一端朝著它，牽繩就從拳頭的一端進、另一端出。

## 毛病和原因

| 看到 | 多半是 |
|---|---|
| 臉不像、但說不出哪裡 | 先比臉長寬比，再比眼距、鼻長、下顎寬；一次改一項 |
| 臉像蠟像 | 光太平、沒有表情。給 0.2 的 smile，換有方向的光 |
| 頭髮在大太陽下反光太亮 | 影片的 `materials` 裡寫 `"hair": { "spec": 0.5 }` |
| 眼袋腫、嘴變形 | 臉的公分寫到極端。改回自然範圍，用 `edit` 放大 |
| 全身比例怪 | 身高和腿長不配（腿約是身高的 0.46–0.47），或頭太大（身高約 7.5–8 個頭） |
| 皮膚穿出衣服 | 衣服太緊又疊兩層：外層 `fit` 放寬一級 |
| 手臂穿進身體 | 很胖的人配很瘦的動作：`body` 減一點，或換動作 |
| 「想要 x，最接近只能做到 y」 | 兩個尺寸互相矛盾，拿掉比較沒把握的那個 |
| 改了沒反應 | 欄位拼錯：`check film.json` 會列出「沒有用到的欄位」 |

## 交出去以前

- [ ] `./build/img2movie check film.json` 沒有 ✗，也沒有「沒有用到的欄位」
- [ ] `person … --show body,face` 四面都看過；背面和側面最容易漏
- [ ] 影片裡至少看三個時刻，臉拉近看一次（20–30 度視角、離 2 公尺以上）
- [ ] 每件衣服的層次、長度和照片一樣；手拿的東西真的在手裡
- [ ] 真實的人：臉是生成的，回報時說清楚
