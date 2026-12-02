# 2.12.2026: the extra prints of the flat (Higgsfield pictures, SourceArt/Media/hf) -> SourceArt/Media/tex/T_Media_<name>.png
# then Tools/media/import_media.py. Kept apart from make_media.py so that run does not touch the pictures already imported.
import os
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.abspath(os.path.join(HERE, "..", ".."))
HF = os.path.join(PROJ, "SourceArt", "Media", "hf")
OUT = os.path.join(PROJ, "SourceArt", "Media", "tex")

def fit(im, w, h):
    a = w / h; iw, ih = im.size
    if iw / ih > a:
        nw = int(round(ih * a)); x = (iw - nw) // 2; im = im.crop((x, 0, x + nw, ih))
    else:
        nh = int(round(iw / a)); y = (ih - nh) // 2; im = im.crop((0, y, iw, y + nh))
    return im.resize((w, h), Image.LANCZOS)

for name, w, h in (("bath_pic_a", 768, 1024), ("kit_print_a", 1024, 768)):
    fit(Image.open(os.path.join(HF, name + ".png")).convert("RGB"), w, h).save(os.path.join(OUT, "T_Media_%s.png" % name))
    print("T_Media_" + name)
