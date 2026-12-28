# 把參考圖上的海報攤平、放大，存成 art/*.png 給 picture 積木用
import os; from PIL import Image, ImageDraw, ImageFilter
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, '../art'); os.makedirs(OUT, exist_ok=True); R = Image.open(os.path.join(HERE, '../reference.jpg')).convert('RGB')
def flat(q, w, h):                                       # q：紙的四個角（左上、右上、右下、左下，參考圖的像素）
    o = R.transform((w, h), Image.QUAD, (*q[0], *q[3], *q[2], *q[1]), Image.BICUBIC); return o.filter(ImageFilter.UnsharpMask(4, 90, 2))
def save(n, im): im.save(os.path.join(OUT, n + '.png')); print(n, im.size)
def blank(im, box, seed):                                # 把一塊紙上的東西擦掉：用旁邊紙的顏色補，再撒一點紙的顆粒
    import numpy as np; a = np.asarray(im).astype(float); x0, y0, x1, y1 = box; b = a[y0:y1, x0:x1]; paper = np.median(np.concatenate([a[y0-14:y0-2, x0:x1].reshape(-1, 3), a[y1+2:y1+10, x0:x1].reshape(-1, 3)]), 0)
    g = np.random.default_rng(seed).normal(0, 1, (y1-y0, x1-x0)); f = Image.fromarray((np.clip(g*40+128, 0, 255)).astype('uint8')).filter(ImageFilter.GaussianBlur(2.2)); g = (np.asarray(f).astype(float)-128)*.4
    m = Image.new('L', (x1-x0, y1-y0), 0); ImageDraw.Draw(m).rectangle((12, 12, x1-x0-13, y1-y0-13), fill=255); m = np.asarray(m.filter(ImageFilter.GaussianBlur(6)))[..., None]/255
    a[y0:y1, x0:x1] = b*(1-m)+(paper+g[..., None])*m; return Image.fromarray(np.clip(a, 0, 255).astype('uint8'))
# 兩張大海報的片名：參考圖上是不成字的筆畫，擦掉，由 build.py 用 text 積木寫
save('poster1', blank(flat([(843.2, 352.2), (935.4, 352.2), (927.4, 488.2), (837.4, 486.2)], 600, 888), (24, 664, 578, 838), 1))
# 第二張只拍到左邊一半：右邊用鏡射補，下面留一塊深色的底給片名（原圖的字被切掉了）
W, H = 600, 888; a = flat([(977.5, 351.5), (1023.5, 351.5), (1020.5, 490.0), (968.8, 490.0)], W // 2, H); p = Image.new('RGB', (W, H)); p.paste(a, (0, 0)); p.paste(a.transpose(Image.FLIP_LEFT_RIGHT), (W // 2, 0))
m = p.filter(ImageFilter.GaussianBlur(14)); k = Image.new('L', (W, H), 0); ImageDraw.Draw(k).rectangle((W // 2 - 10, 0, W // 2 + 10, H), fill=170); p = Image.composite(m, p, k.filter(ImageFilter.GaussianBlur(8)))      # 接縫暈開
d = Image.new('L', (W, H), 0); ImageDraw.Draw(d).rectangle((-40, int(H * .755), W + 40, H + 40), fill=255); p = Image.composite(Image.new('RGB', (W, H), (43, 56, 68)), p, d.filter(ImageFilter.GaussianBlur(16)))
t = ImageDraw.Draw(p)
for y, x0, x1 in ((.935, .24, .76), (.96, .32, .68)): t.line((W * x0, H * y, W * x1, H * y), fill=(214, 206, 186), width=5)
save('poster2', p)
for n, q, w, h in (('small1', [(178.5, 393.5), (221.5, 392.5), (224.0, 460.5), (179.5, 461.5)], 420, 610), ('small2', [(232.5, 445.5), (263.5, 443.5), (266.5, 488.5), (234.0, 489.5)], 380, 500), ('small3', [(764.5, 410.5), (799.5, 410.5), (800.0, 466.5), (763.5, 466.5)], 380, 553)): save(n, flat(q, w, h))
