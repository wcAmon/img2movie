#!/usr/bin/env python3
"""把 16 個臉模貼成預設臉（assets/human/faces.bin）。只用標準函式庫；貼合本身是引擎的指令（img2movie face fit）。

    python3 tools/human/make_faces.py 臉模資料夾 [--engine build/img2movie] [--work 暫存資料夾] [--check] [名字…]

臉模資料夾裡放 <名字>.glb（man-1…4、woman-1…4、boy-1/2、girl-1/2、oldman-1/2、oldwoman-1/2）。這 16 個人都是生成的虛構人物：
先生成正面照，再從照片生成臉模（來源見 assets/human/NOTICE.md）。暫存資料夾裡會有每張臉的 .face 和「臉模｜貼合後」的對照圖。
--check：只重貼、印出多準，不改 faces.bin。寫名字就只重貼那幾張，其餘沿用暫存資料夾裡上次的。
"""
import argparse, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# 名字、中文名、性別、年紀、臉模要拉高幾倍（從照片生成的臉模都比照片矮一點；用正面照和臉模正面圖上的特徵點量的，見 landmarks.swift）
FACES = [("man-1", "成年男1", "male", 28, 1.050), ("man-2", "成年男2", "male", 34, 1.036), ("man-3", "成年男3", "male", 30, 1.037), ("man-4", "成年男4", "male", 42, 1.056),
         ("woman-1", "成年女1", "female", 26, 1.022), ("woman-2", "成年女2", "female", 30, 1.041), ("woman-3", "成年女3", "female", 28, 1.041), ("woman-4", "成年女4", "female", 40, 1.040),
         ("boy-1", "男童1", "male", 8, 1.016), ("boy-2", "男童2", "male", 10, 1.034), ("girl-1", "女童1", "female", 7, 1.049), ("girl-2", "女童2", "female", 10, 1.030),
         ("oldman-1", "老男1", "male", 72, 1.034), ("oldman-2", "老男2", "male", 76, 1.034), ("oldwoman-1", "老女1", "female", 70, 1.036), ("oldwoman-2", "老女2", "female", 74, 1.053)]
CAP = "0.3"      # 頭上的薄布帽有多厚（公分）


def main():
    p = argparse.ArgumentParser(); p.add_argument("models"); p.add_argument("names", nargs="*"); p.add_argument("--engine", default=os.path.join(ROOT, "build", "img2movie")); p.add_argument("--work", default=os.path.join(ROOT, "out", "faces")); p.add_argument("--check", action="store_true"); a = p.parse_args()
    models, work, engine = (os.path.abspath(x) for x in (a.models, a.work, a.engine)); os.makedirs(work, exist_ok=True)
    unknown = [n for n in a.names if n not in [f[0] for f in FACES]]
    if unknown: sys.exit("沒有這張臉：" + "、".join(unknown))

    def fit(f):
        name, zh, sex, age, tall = f; out = os.path.join(work, name + ".face")
        r = subprocess.run([engine, "face", "fit", os.path.join(models, name + ".glb"), "--out", out, "--tall", str(tall), "--hair", CAP, "--fresh", "--name", name, "--zh", zh, "--sex", sex, "--age", str(age)], cwd=ROOT, capture_output=True, text=True)
        text = r.stdout + r.stderr; m = re.search(r"平均 ([\d.]+)、最大 ([\d.]+)", text); return name, r.returncode == 0 and bool(m), m.groups() if m else text.strip()[-400:]

    todo = [f for f in FACES if not a.names or f[0] in a.names]; bad = 0
    with ThreadPoolExecutor(4) as pool:
        for name, ok, info in pool.map(fit, todo): bad += not ok; print(f"{name:11s}" + (f"貼得多準：平均 {info[0]} 公釐、最大 {info[1]}" if ok else "✗ " + str(info)), flush=True)
    files = [os.path.join(work, f[0] + ".face") for f in FACES]; missing = [x for x in files if not os.path.exists(x)]
    if bad or missing: sys.exit("沒有全部貼好" + ("；還缺 " + "、".join(os.path.basename(x) for x in missing) if missing else ""))
    if not a.check: sys.exit(subprocess.run([engine, "face", "pack", *files, "--out", os.path.join(ROOT, "assets", "human", "faces.bin")], cwd=ROOT).returncode)


if __name__ == "__main__": main()
