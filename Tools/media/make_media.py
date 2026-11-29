# KAN-46. The printed pictures and the small screens of the flat (-AntLab=A): Higgsfield pictures without any lettering
# (SourceArt/Media/hf/*.png) are cropped here, and everything that is WRITTEN (magazine and book titles, the calendar, the
# phone's lock screen, the washing machine's display, the box labels) is set with the project's own fonts, so the Russian is
# exact.   py -3.12 Tools/media/make_media.py   -> SourceArt/Media/tex/T_Media_<name>.png  (then Tools/media/import_media.py)
import os, sys, math, random
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.abspath(os.path.join(HERE, "..", ".."))
HF = os.path.join(PROJ, "SourceArt", "Media", "hf")
OUT = os.path.join(PROJ, "SourceArt", "Media", "tex")
FONTS = os.path.join(PROJ, "Content", "UI", "Fonts")
os.makedirs(OUT, exist_ok=True)

def font(name, size): return ImageFont.truetype(os.path.join(FONTS, name), size)
RUSSO = lambda s: font("RussoOne-Regular.ttf", s)
SANS = lambda s: font("PTSansNarrow-Bold.ttf", s)
SANSR = lambda s: font("PTSansNarrow-Regular.ttf", s)
HAND = lambda s: font("Neucha-Regular.ttf", s)
MONO = lambda s: font("PTMono-Regular.ttf", s)

def src(name): return Image.open(os.path.join(HF, name + ".png")).convert("RGB")

def fit(im, w, h):
    """centre crop to w:h, then resize"""
    a = w / h; iw, ih = im.size
    if iw / ih > a:
        nw = int(round(ih * a)); x = (iw - nw) // 2; im = im.crop((x, 0, x + nw, ih))
    else:
        nh = int(round(iw / a)); y = (ih - nh) // 2; im = im.crop((0, y, iw, y + nh))
    return im.resize((w, h), Image.LANCZOS)

DONE = []
def save(name, im):
    im.convert("RGB").save(os.path.join(OUT, "T_Media_%s.png" % name))
    DONE.append(name)

def fit_font(mk, text, width, size):
    while size > 12 and mk(size).getlength(text) > width: size -= 2
    return mk(size)

# ---- framed pictures: the opening of SM_V3_PictureFrame is 800 x 520
for n in ("liv_paint_a", "liv_paint_b", "liv_paint_c", "liv_photo_a", "liv_photo_b", "liv_photo_c", "bed_paint_a", "bed_paint_b", "bed_paint_c",
          "cor_pic_a", "cor_pic_b", "kit_pic_a", "kit_pic_b", "hall_pic_a", "hall_pic_b"):
    save(n, fit(src(n), 1024, 666))
# ---- posters, drawings, small prints, magnets, stickers, the tablet
for n in ("kid_poster_a", "kid_poster_b", "kid_poster_c", "wc_pic_a", "wc_pic_b"): save(n, fit(src(n), 768, 1024))
for n in ("kid_draw_a", "kid_draw_b", "kid_draw_c", "kid_draw_d"): save(n, fit(src(n), 1024, 768))
for n in ("magnet_a", "magnet_b", "magnet_c", "magnet_d", "magnet_e", "magnet_f", "stick_a", "stick_b", "stick_d"): save(n, fit(src(n), 512, 512))
for n in ("tablet_a", "tablet_b"): save(n, fit(src(n), 1024, 688))

# ---- magazines and books: the picture plus a title
def cover(name, title, sub, lines, col, title_font=RUSSO, w=768, h=1024):
    im = fit(src(name), w, h).convert("RGBA")
    L = Image.new("RGBA", (w, h), (0, 0, 0, 0)); dr = ImageDraw.Draw(L)
    f = fit_font(title_font, title, w - 80, 120)
    dr.text((w // 2, 110), title, font=f, fill=(255, 255, 255, 255), anchor="mm", stroke_width=6, stroke_fill=col + (255,))
    if sub: dr.text((w // 2, 190), sub, font=SANS(34), fill=(255, 255, 255, 255), anchor="mm", stroke_width=3, stroke_fill=col + (255,))
    y = h - 60 - 58 * len(lines)
    for ln in lines:
        tw = SANS(44).getlength(ln)
        dr.rounded_rectangle([34, y - 4, 34 + tw + 32, y + 50], 8, fill=col + (225,))
        dr.text((50, y + 23), ln, font=SANS(44), fill=(255, 255, 255, 255), anchor="lm")
        y += 58
    im.alpha_composite(L)
    return im
save("mag_a", cover("mag_a", "ДОМАШНИЙ СТОЛ", "№ 11 · ноябрь", ["Торт к празднику: 5 рецептов", "Пироги без хлопот"], (190, 50, 60)))
save("mag_b", cover("mag_b", "ДАЧА И САД", "№ 11 · ноябрь", ["Запасы на зиму", "Что посадить под снег"], (40, 120, 50)))
save("mag_c", cover("mag_c", "УЮТНЫЙ ДОМ", "№ 11 · ноябрь", ["Тепло без ремонта", "Пледы, лампы, цветы"], (150, 95, 50)))
save("book_a", cover("book_a", "СКАЗКИ НА НОЧЬ", "для самых маленьких", [], (30, 50, 120), HAND))
save("book_b", cover("book_b", "ТУМАН НА ФОНАРНОЙ", "детектив", [], (30, 60, 40)))

# ---- the wall calendar: November, the 1st is a Friday, the 23rd (a Saturday, the birthday) is circled
def calendar(name):
    w, h = 768, 1075
    im = Image.new("RGB", (w, h), (250, 248, 242)); dr = ImageDraw.Draw(im)
    im.paste(fit(src(name), w - 40, 540), (20, 44))
    for k in range(16):
        x = 40 + k * (w - 80) / 15
        dr.ellipse([x - 9, 14, x + 9, 32], fill=(60, 60, 60)); dr.ellipse([x - 5, 18, x + 5, 28], fill=(250, 248, 242))
    dr.text((w // 2, 640), "НОЯБРЬ", font=RUSSO(72), fill=(190, 50, 50), anchor="mm")
    cw = (w - 80) / 7.0
    for k, d in enumerate(("Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс")):
        dr.text((40 + cw * (k + 0.5), 716), d, font=SANS(36), fill=(190, 50, 50) if k >= 5 else (90, 90, 90), anchor="mm")
    dr.line([40, 742, w - 40, 742], fill=(170, 170, 170), width=2)
    first = 4
    for day in range(1, 31):
        cell = first + day - 1; r, c = cell // 7, cell % 7
        x, y = 40 + cw * (c + 0.5), 786 + r * 62
        dr.text((x, y), str(day), font=SANS(46), fill=(190, 50, 50) if c >= 5 else (40, 40, 40), anchor="mm")
        if day == 23:
            for k in range(3): dr.ellipse([x - 36 - k, y - 30 - k, x + 36 + k, y + 30 + k], outline=(220, 30, 30))
    return im
save("cal_a", calendar("cal_a")); save("cal_b", calendar("cal_b"))

# ---- the phone's lock screen
def phone(name, who, msg):
    w, h = 576, 1024
    im = fit(src(name), w, h).convert("RGBA")
    L = Image.new("RGBA", (w, h), (0, 0, 0, 0)); dr = ImageDraw.Draw(L)
    dr.text((w // 2, 190), "19:30", font=SANSR(170), fill=(255, 255, 255, 255), anchor="mm", stroke_width=2, stroke_fill=(0, 0, 0, 90))
    dr.text((w // 2, 300), "пятница, 22 ноября", font=SANS(42), fill=(255, 255, 255, 255), anchor="mm", stroke_width=2, stroke_fill=(0, 0, 0, 110))
    dr.rounded_rectangle([30, 700, w - 30, 860], 28, fill=(255, 255, 255, 225))
    dr.text((56, 736), who, font=SANS(40), fill=(30, 30, 30, 255), anchor="lm")
    dr.text((w - 56, 736), "сейчас", font=SANSR(30), fill=(120, 120, 120, 255), anchor="rm")
    f = fit_font(SANSR, msg, w - 112, 40)
    dr.text((56, 806), msg, font=f, fill=(50, 50, 50, 255), anchor="lm")
    im.alpha_composite(L)
    return im
save("phone_a", phone("phone_a", "Мама", "Буду поздно. Торт не трогать!"))
save("phone_b", phone("phone_b", "Бабушка", "Очки мои никто не видел?"))

# ---- the washing machine's display (10 x 3.6 cm on the model)
def washer(time, temp, spin):
    w, h = 512, 184
    im = Image.new("RGB", (w, h), (4, 10, 14)); dr = ImageDraw.Draw(im)
    dr.text((150, h // 2), time, font=MONO(130), fill=(120, 235, 255), anchor="mm")
    dr.text((400, 56), temp, font=MONO(52), fill=(120, 235, 255), anchor="mm")
    dr.text((400, 128), spin, font=MONO(52), fill=(120, 235, 255), anchor="mm")
    return im.filter(ImageFilter.GaussianBlur(0.6))
save("washer_a", washer("0:42", "40°", "800")); save("washer_b", washer("1:15", "60°", "1000"))

# ---- the router's face: signs instead of letters, five lamps
def router(amber):
    w, h = 512, 256
    im = Image.new("RGB", (w, h), (22, 23, 26)); dr = ImageDraw.Draw(im)
    for y in range(h):
        g = int(26 + 10 * math.sin(y / h * math.pi)); dr.line([0, y, w, y], fill=(g - 3, g - 2, g))
    dr.rounded_rectangle([6, 6, w - 6, h - 6], 22, outline=(60, 62, 66), width=3)
    glow = Image.new("RGB", (w, h), (0, 0, 0)); gd = ImageDraw.Draw(glow)
    for k in range(5):
        x = 76 + k * 90; col = (255, 170, 30) if (amber and k == 1) else (60, 255, 110)
        gd.ellipse([x - 16, 84, x + 16, 116], fill=col)
        cx, cy = x, 176; c2 = (150, 152, 158)
        if k == 0:
            dr.arc([cx - 14, cy - 14, cx + 14, cy + 14], -60, 240, fill=c2, width=3); dr.line([cx, cy - 18, cx, cy - 2], fill=c2, width=3)
        elif k == 1:
            dr.ellipse([cx - 14, cy - 14, cx + 14, cy + 14], outline=c2, width=3); dr.line([cx - 14, cy, cx + 14, cy], fill=c2, width=2)
            dr.ellipse([cx - 6, cy - 14, cx + 6, cy + 14], outline=c2, width=2)
        elif k in (2, 3):
            for r in (6, 12, 18): dr.arc([cx - r, cy - r + 6, cx + r, cy + r + 6], 225, 315, fill=c2, width=3)
            dr.ellipse([cx - 2, cy + 6, cx + 2, cy + 10], fill=c2)
        else:
            dr.rectangle([cx - 13, cy - 9, cx + 13, cy + 9], outline=c2, width=3)
            dr.line([cx - 5, cy + 9, cx - 5, cy + 3], fill=c2, width=2); dr.line([cx + 5, cy + 9, cx + 5, cy + 3], fill=c2, width=2)
    halo = glow.filter(ImageFilter.GaussianBlur(14))
    return ImageChops.lighter(ImageChops.add(im, halo), glow)
save("router_a", router(False)); save("router_b", router(True))

# ---- the labels on the loggia's boxes: a paper label, a marker
def boxlabel(text, seed):
    w, h = 768, 384
    rnd = random.Random(seed)
    im = Image.new("RGB", (w, h), (176, 138, 92)); dr = ImageDraw.Draw(im)
    for k in range(260):
        y = rnd.randrange(h); c = rnd.randrange(-10, 10)
        dr.line([0, y, w, y], fill=(176 + c, 138 + c, 92 + c))
    dr.rounded_rectangle([40, 60, w - 40, h - 60], 10, fill=(244, 240, 228), outline=(200, 195, 180), width=3)
    f = fit_font(HAND, text, w - 140, 150)
    dr.text((w // 2 + rnd.randrange(-8, 8), h // 2 + rnd.randrange(-6, 6)), text, font=f, fill=(25, 30, 70), anchor="mm")
    return im
for k, t in enumerate(("ЁЛОЧНЫЕ ИГРУШКИ", "ВАРЕНЬЕ", "КНИГИ", "ЗИМНЯЯ ОБУВЬ")): save("boxlabel_%s" % "abcd"[k], boxlabel(t, 7 + k))

print("MEDIA %d textures -> %s" % (len(DONE), OUT))
print(" ".join(DONE))
