# -*- coding: utf-8 -*-
"""Shots of flat A from fixed cameras: python flatshots.py <DistFolder> <prefix> [extra flags]. Then sheets <prefix>_sheetN.jpg."""
import subprocess, sys, os, glob, time
W = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
dist, pre = sys.argv[1], sys.argv[2]
extra = sys.argv[3:] 
U = 1900.0
def w(x, y, z): return 60000 + x * U, y * U, z * U
ONLY = os.environ.get('SHOTS_ONLY', '').split(',') if os.environ.get('SHOTS_ONLY') else None
CAMS = [  # name, x, y, z (m), yaw, pitch, fov
    ('kitchenA', 2.8, 3.4, 1.9, 225, -25, 95), ('kitchenB', 0.3, 0.3, 1.9, 45, -25, 95),
    ('livingA', 8.2, 3.4, 1.9, 215, -22, 95), ('livingB', 3.3, 0.3, 1.9, 35, -22, 95),
    ('corridorE', 4.3, 4.4, 1.6, 180, -15, 90), ('corridorW', 0.8, 4.4, 1.6, 0, -15, 90),
    ('bedroomA', 4.8, 3.9, 1.9, 40, -22, 95), ('bedroomB', 8.2, 6.7, 1.9, 220, -22, 95),
    ('bath', 0.9, 5.3, 1.8, 80, -35, 100), ('wc', 2.36, 5.3, 1.7, 90, -30, 100),
    ('hall', 3.1, 5.3, 1.9, 50, -25, 100), ('loggia', 0.3, -0.85, 1.5, 0, -12, 90),
    ('door_living', 3.9, 4.5, 0.2, 270, 8, 80), ('door_kitchen', 2.5, 4.3, 0.2, 270, 8, 80),
    ('door_bedroom', 3.9, 4.4, 0.2, 0, 8, 80), ('door_bath', 1.2, 4.4, 0.2, 90, 8, 80),
    ('door_wc', 2.36, 4.4, 0.2, 90, 8, 80), ('arch_hall', 3.73, 4.4, 0.2, 90, 8, 80),
    ('ktable_ant', 1.5, 1.2, 0.83, 20, -8, 80), ('ftable_ant', 5.2, 1.4, 0.83, 30, -8, 80),
    ('floor_living', 4.0, 2.6, 0.06, 330, 6, 85), ('floor_bedroom', 5.0, 5.6, 0.06, 20, 6, 85),
]
if ONLY: CAMS = [c for c in CAMS if c[0] in ONLY]
t, do = 30, ['26:key F8', '27:key F5', '28:key F2', '29:key F6']
for n, x, y, z, yaw, p, f in CAMS:
    X, Y, Z = w(x, y, z)
    do.append('%d:at %.0f %.0f %.0f %d %d %d' % (t, X, Y, Z, yaw, p, f))
    do.append('%d:shot %s_%s' % (t + 3, pre, n))
    t += 4
exe = os.path.join(W, dist, 'Windows', 'AntKitchen.exe')
t0 = time.time()
p = subprocess.Popen([exe, '-windowed', '-ResX=1280', '-ResY=720', '-AntArtOpen', '-AntNoMenu', '-AntFastVote', '-NOSTEAM', '-nosound', '-log',
                      '-AntLab=A', '-AntRaidNow', '-AntFilmDo=' + ';'.join(do)] + extra)
time.sleep(t + 8)
p.kill()
shots = [f for f in glob.glob(os.path.join(W, dist, '**', 'film', pre + '_*.png'), recursive=True) if os.path.getmtime(f) > t0]
print(len(shots), 'shots', os.path.dirname(shots[0]) if shots else '')
from PIL import Image
order = {n[0]: i for i, n in enumerate(CAMS)}
shots.sort(key=lambda f: order.get(os.path.basename(f)[len(pre) + 1:-4], 99))
for s in range(0, len(shots), 6):
    sheet = Image.new('RGB', (960 * 2, 540 * 3))
    for k, f in enumerate(shots[s:s + 6]):
        sheet.paste(Image.open(f).convert('RGB').resize((960, 540)), (960 * (k % 2), 540 * (k // 2)))
    out = os.path.join(W, 'Saved', 'shots', '%s_sheet%d.jpg' % (pre, s // 6))
    sheet.save(out, quality=82)
    print(out, [os.path.basename(f)[len(pre) + 1:-4] for f in shots[s:s + 6]])
