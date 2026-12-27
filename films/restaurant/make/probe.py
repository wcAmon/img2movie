#!/usr/bin/env python3
# 量「直直走過來」的片段實際走多遠、停在哪裡：每個人只留走路的那幾段，用 check --at 讀出停下來的位置。結果印成 people.py 用的位移
import json, os, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "../../..")
s = "\n".join(l for l in open(os.path.join(HERE, "../film.json")) if not l.lstrip().startswith("//")); d = json.loads(s)
keep = {"妹妹": 2, "爸爸": 1, "媽媽": 1, "爺爺": 1}; T = float(sys.argv[1]) if len(sys.argv) > 1 else 7.6; start = {}
d["actors"] = [a for a in d["actors"] if a["id"] in keep]
for a in d["actors"]: a["motion"] = a["motion"][:keep[a["id"]]]; start[a["id"]] = a["at"]; [a.pop(k, None) for k in ("hands", "gaze", "expression")]
d["place"] = [{"model": {"make": "shape", "parts": [{"box": [40, .1, 40], "at": [0, -.05, 0]}]}, "at": [0, 0, 0]}]; d["lights"] = []; d["duration"] = 13
json.dump(d, open(os.path.join(HERE, "../_probe.json"), "w"), ensure_ascii=False)
o = subprocess.run(["./build/img2movie", "check", "films/restaurant/_probe.json", "--at", str(T)], cwd=ROOT, capture_output=True, text=True); o = o.stdout + o.stderr
for l in o.splitlines():
    m = re.match(r"\s*(\S+?)：站在 \[(\S+), (\S+)\]、面向 (\S+) 度；.*右腳尖 \[(\S+), \S+, (\S+)\]；左腳尖 \[(\S+), \S+, (\S+)\]", l)
    if m and m[1] in start: x, z = float(m[2]), float(m[3]); print(m[1], "停在", (x, z), "面向", m[4], "位移", (round(x-start[m[1]][0], 2), round(z-start[m[1]][1], 2)), "右腳尖", (m[5], m[6]), "左腳尖", (m[7], m[8]))
os.remove(os.path.join(HERE, "../_probe.json"))
