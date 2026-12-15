#!/usr/bin/env python3
"""Эталонный лист кистей: рисует стандартные кисти одинаковыми мазками и сравнивает с tests/ref.

    python3 tests/brushref.py <путь к Molbert> [--update]

Нужны Python 3 с Pillow и дисплей (на Linux без экрана — Xvfb, DISPLAY=:77).
Пустая папка данных → стандартные кисти; случайность в мазках зафиксирована.
Без --update: разница больше допуска — код возврата 1 и картинка различий рядом с эталоном.
"""
import os, subprocess, sys, tempfile
from PIL import Image, ImageChops

ROOT = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(ROOT, "ref", "brushes_default.png")
TOL = 3          # допустимое отличие канала (округления видеокарты)
MAX_SHARE = 0.0005   # доля пикселей, которым можно отличаться сильнее

def render(exe, out):
    with tempfile.TemporaryDirectory() as d:
        env = dict(os.environ, MOLBERT_DATA=d, MOLBERT_BRUSHREF=out, MOLBERT_WINDOWED="1",
                   MOLBERT_SELFTEST=os.path.join(d, "shot.png"))
        subprocess.run([exe], env=env, timeout=600, check=False, capture_output=True)
    if not os.path.exists(out):
        sys.exit("Molbert не создал лист кистей")

def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    exe, update = sys.argv[1], "--update" in sys.argv
    out = os.path.join(tempfile.gettempdir(), "molbert_brushref.png")
    if os.path.exists(out):
        os.remove(out)
    render(exe, out)
    if update:
        Image.open(out).save(REF)
        print("эталон обновлён:", REF)
        return
    a, b = Image.open(REF).convert("RGBA"), Image.open(out).convert("RGBA")
    if a.size != b.size:
        sys.exit(f"размер листа другой: эталон {a.size}, сейчас {b.size} (добавились или пропали кисти?)")
    diff = ImageChops.difference(a, b)
    over = diff.point(lambda v: 255 if v > TOL else 0)
    m = over.split()
    any_ch = ImageChops.lighter(ImageChops.lighter(m[0], m[1]), ImageChops.lighter(m[2], m[3]))
    bad = any_ch.histogram()[255]
    share = bad / (a.width * a.height)
    print(f"отличаются {bad} пикселей ({share:.4%}), допуск {MAX_SHARE:.4%}")
    if share > MAX_SHARE:
        any_ch.save(os.path.join(ROOT, "ref", "brushes_default.diff.png"))
        sys.exit(1)

if __name__ == "__main__":
    main()
