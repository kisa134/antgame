# -*- coding: utf-8 -*-
"""v15.15: the pictures of the lived-in flat. Our own noise for paint, stains and wear; four scans are generated pictures (SourceArt/Home/raw)."""
import os, numpy as np
from PIL import Image, ImageFilter
H = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "SourceArt", "Home")
R = np.random.default_rng(5)


def noise(n, cells, seed=0, octaves=5):
    r = np.random.default_rng(seed); out = np.zeros((n, n)); amp = 1.0; tot = 0
    for o in range(octaves):
        c = min(n // 2, cells * 2 ** o); g = r.random((c, c)); g = np.pad(g, ((0, 1), (0, 1)), "wrap")
        t = np.arange(n) * c / n; i = t.astype(int); f = t - i; f = f * f * (3 - 2 * f)
        a = g[i][:, i]; b = g[i][:, i + 1]; d = g[i + 1][:, i]; e = g[i + 1][:, i + 1]
        out += amp * ((a * (1 - f) + b * f) * (1 - f[:, None]) + (d * (1 - f) + e * f) * f[:, None]); tot += amp; amp *= .5
    return out / tot


def sm(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def save(name, rgb, a=None):
    im = np.clip(rgb, 0, 1) if a is None else np.dstack([np.clip(rgb, 0, 1), np.clip(a, 0, 1)])
    Image.fromarray((im * 255).astype("uint8")).save(os.path.join(H, name + ".png"))
def col(n, c): return np.ones((n, n, 3)) * np.array(c)


n = 1024
yy, xx = np.mgrid[0:n, 0:n] / n
# old oil paint: brush lines, yellowing, dirt in the low places, chips
k = noise(n, 6, 1); f = noise(n, 90, 2, 3); br = noise(n, 200, 3, 2).mean(1, keepdims=True)
p = .86 + .10 * (k - .5) + .05 * (f - .5) + .05 * (br - .5); d = sm(.60, .74, noise(n, 5, 4)) * .16; ch = sm(.80, .815, noise(n, 22, 9))
rgb = col(n, (1, .985, .945)) * (p - d)[..., None]; rgb = rgb * (1 - ch[..., None]) + col(n, (.34, .20, .12)) * ch[..., None]
save("T_HM_Paint", rgb)
r1, r2 = noise(n, 9, 11), noise(n, 60, 12); t = sm(.35, .62, r1 * .7 + r2 * .3)[..., None]
save("T_HM_Rust", col(n, (.36, .15, .06)) * (1 - t) + col(n, (.52, .44, .34)) * t + (noise(n, 150, 13, 2)[..., None] - .5) * .12)
save("T_HM_Plain", col(256, (.9, .9, .9)) * (0.94 + .12 * (noise(256, 8, 14)[..., None] - .5)))
lt = noise(n, 70, 15, 4); lw = sm(.55, .7, noise(n, 6, 16)); save("T_HM_Leather", col(n, (.33, .18, .09)) * (.75 + .5 * lt)[..., None] * (1 + .5 * lw)[..., None])
cb = noise(n, 6, 17); ln = .5 + .5 * np.sin(xx * 2 * np.pi * 150); save("T_HM_Cardboard", col(n, (.60, .44, .28)) * (.85 + .2 * (cb - .5) + .04 * ln)[..., None])
wv = .5 + .25 * np.sin(xx * 2 * np.pi * 256) + .25 * np.sin(yy * 2 * np.pi * 256)
st = ((yy * 14) % 1 < .5) & ((np.abs(yy - .5) > .30)); tw = np.where(st[..., None], col(n, (.36, .50, .62)), col(n, (.86, .84, .78))); save("T_HM_Towel", tw * (.8 + .25 * wv + .12 * (noise(n, 120, 18, 2) - .5))[..., None])
save("T_HM_Linen", col(n, (.90, .89, .86)) * (.86 + .12 * wv + .14 * (noise(n, 5, 19) - .5))[..., None])
def stripes(cols, w, seed):
    o = np.zeros((n, n, 3)); x = 0; r = np.random.default_rng(seed)
    while x < n:
        ww = int(r.integers(*w)); o[:, x:x + ww] = np.array(cols[r.integers(len(cols))]); x += ww
    return o
u = np.minimum(yy, 1 - yy); run = np.where((u < .035)[..., None], col(n, (.16, .10, .07)), np.where((u < .13)[..., None], col(n, (.36, .09, .07)), np.where((u < .16)[..., None], col(n, (.72, .56, .30)), col(n, (.26, .30, .16)))))
dm = (np.abs(((xx * 6) % 1) - .5) + np.abs(((yy - .5) * 2.0)) < .32) & (u > .2); run = np.where(dm[..., None], col(n, (.58, .20, .12)), run)
save("T_HM_Runner", run * (.62 + .5 * noise(n, 240, 21, 2) + .35 * (noise(n, 4, 22) - .5))[..., None])
rr = stripes([(.55, .16, .14), (.75, .70, .58), (.20, .28, .42), (.30, .38, .22), (.66, .48, .22), (.24, .20, .20)], (12, 60), 23); save("T_HM_RagRug", rr * (.55 + .6 * noise(n, 110, 24, 3))[..., None])
bg = noise(n, 14, 25); save("T_HM_Bag", col(n, (.86, .87, .90)) * (.72 + .5 * np.abs(bg - .5) * 2)[..., None])
on = noise(n, 7, 26); lg = .5 + .5 * np.sin(xx * 2 * np.pi * 26 + 3 * noise(n, 3, 27)); save("T_HM_Onion", (col(n, (.70, .36, .12)) * (.8 + .3 * lg)[..., None]) * (.85 + .3 * on)[..., None])

# ---- wear, laid on as decals: colour + alpha
def edge(s=.12): return sm(0, s, np.minimum(np.minimum(xx, 1 - xx), np.minimum(yy, 1 - yy)))
a1, a2, a3 = noise(n, 4, 31), noise(n, 16, 32), noise(n, 80, 33, 3)
rad = np.hypot(xx - .5, yy - .5) * 2; rw = rad + (a1 - .5) * .7 + (a2 - .5) * .18
ring = lambda c, w: np.exp(-((rw - c) / w) ** 2)
wa = (.20 * sm(.86, .60, rw) + .62 * ring(.80, .022) + .35 * ring(.55, .03) + .20 * ring(.34, .03)) * (.75 + .5 * a3) * sm(1.0, .9, rad)
save("T_HD_Water", col(n, (.36, .23, .10)), wa)
save("T_HD_Hand", col(n, (.16, .12, .08)), sm(1.0, .1, rad + (a2 - .5) * .5) ** 1.6 * (.25 + .55 * a3) * .75)
save("T_HD_Soot", col(n, (.09, .065, .04)), (sm(0, .25, 1 - yy) * sm(1.0, .0, np.abs(xx - .5) * 2 * (1.35 - .5 * (1 - yy)) + (a1 - .5) * .5) * sm(0, .3, yy + .05)) * (.35 + .5 * a2) * .8 * edge(.06))
sc = np.zeros((n, n)); g = np.random.default_rng(41)
for i in range(260):
    x0, y0 = g.random(2) * n; an = g.normal(0, .5); l = g.integers(20, 210); tt = np.arange(l); X = (x0 + tt * np.cos(an)).astype(int) % n; Y = (y0 + tt * np.sin(an) + 8 * np.sin(tt / 60)).astype(int) % n; sc[Y, X] = np.maximum(sc[Y, X], g.random() * np.sin(np.pi * tt / l))
sc = np.asarray(Image.fromarray((sc * 255).astype("uint8")).filter(ImageFilter.GaussianBlur(.9))) / 255.
save("T_HD_Scuff", col(n, (.10, .075, .05)), (np.clip(sc * 1.6, 0, 1) * .55 + sm(.52, .75, a1) * .22 * (.5 + a3)) * edge(.2))
dirt = np.exp(-(1 - yy) * 7) * (.45 + .8 * a2) + np.exp(-(1 - yy) * 26) * .5; save("T_HD_Base", col(n, (.13, .10, .065)), np.clip(dirt, 0, 1) * (.5 + .6 * a3) * .8 * sm(0, .12, np.minimum(xx, 1 - xx)))
mo = sm(.52, .66, noise(n, 34, 51, 4) + .35 * (a1 - .5)) * sm(.95, .15, np.hypot(xx, yy) * 1.05 + (a1 - .5) * .4); save("T_HD_Mold", col(n, (.045, .055, .04)), mo * .85)
# a crack in the plaster and a seam of the wallpaper that has opened
cr = np.zeros((n, n)); g = np.random.default_rng(61)
def walk(x, y, a, l, w):
    for i in range(l):
        x += np.cos(a); y += np.sin(a); a += g.normal(0, .09)
        if 0 <= int(x) < n and 0 <= int(y) < n: cr[int(y), int(x)] = max(cr[int(y), int(x)], w * (1 - i / l * .7))
        if g.random() < .006 and l > 120: walk(x, y, a + g.choice([-1, 1]) * g.uniform(.4, 1), l // 3, w * .7)
walk(30, 60, .75, 1150, 1.0)
cr = np.asarray(Image.fromarray((cr * 255).astype("uint8")).filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(1.0))) / 255.; save("T_HD_Crack", col(n, (.10, .08, .06)), np.clip(cr * 1.5, 0, 1) * .85 * edge(.03))
se = np.exp(-((xx - .5 - .01 * (noise(n, 5, 62)[:, :1] - .5)) / .004) ** 2) * sm(.35, .6, noise(n, 5, 63)[:, :1]) ; save("T_HD_Seam", col(n, (.14, .11, .08)), np.clip(se, 0, 1) * .75 * sm(0, .05, np.minimum(yy, 1 - yy)))

# ---- the generated scans
raw = os.path.join(H, "raw")
def lum(im): return np.asarray(im.convert("L")).astype(float) / 255
c = Image.open(os.path.join(raw, "carpet.png")).convert("RGB").resize((2048, 1536), Image.LANCZOS); c.save(os.path.join(H, "T_HM_Carpet.png"))
def tile(im, m=96):
    a = np.asarray(im).astype(float); w = np.linspace(0, 1, m)
    for ax in (0, 1):
        a = np.swapaxes(a, 0, ax); body = a[m:].copy(); body[-m:] = body[-m:] * (1 - w)[:, None, None] + a[:m] * w[:, None, None]; a = np.swapaxes(body, 0, ax)
    return Image.fromarray(a.astype("uint8"))
tile(Image.open(os.path.join(raw, "floral.png")).convert("RGB").resize((1024 + 96, 1024 + 96), Image.LANCZOS)).save(os.path.join(H, "T_HM_Floral.png"))
l = lum(tile(Image.open(os.path.join(raw, "lace.png")).convert("RGB").resize((1024 + 96, 1024 + 96), Image.LANCZOS))); save("T_HM_Lace", col(1024, (.93, .92, .88)), .30 + .75 * sm(.15, .7, l))
im = Image.open(os.path.join(raw, "doily.png")).convert("RGB"); a = lum(im); ys, xs = np.where(a > .35); im = im.crop((xs.min(), ys.min(), xs.max(), ys.max())).resize((1024, 1024), Image.LANCZOS); a = lum(im); save("T_HM_Doily", np.asarray(im).astype(float) / 255 * .95, sm(.22, .42, a))
print("TEX DONE")
ims = [Image.open(os.path.join(H, f)).convert("RGBA").resize((256, 256)) for f in sorted(os.listdir(H)) if f.endswith(".png")]
sheet = Image.new("RGB", (256 * 7, 256 * ((len(ims) + 6) // 7)), (190, 185, 170))
for i, q in enumerate(ims): sheet.paste(q, (256 * (i % 7), 256 * (i // 7)), q)
sheet.save(os.path.join(H, "..", "..", "Saved", "shots", "hometex.jpg"))
