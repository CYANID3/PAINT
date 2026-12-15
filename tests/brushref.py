#!/usr/bin/env python3
"""Эталонный лист кистей: рисует стандартные кисти одинаковыми мазками и сравнивает с tests/ref.

    python3 tests/brushref.py <путь к Molbert> [--update]

Нужны Python 3 с Pillow и дисплей (на Linux без экрана — Xvfb, DISPLAY=:77).
Пустая папка данных → стандартные кисти; случайность в мазках зафиксирована.
Листы: brushes_default — все стандартные кисти; dynamics — каждая связь динамики (источник → параметр)
с имитацией нажима, наклона, азимута, поворота пера и скорости; pen — сглаживание линии (плавно, верёвка),
сглаживание нажима и одинаковый результат при разной частоте событий пера; mixing — палец, смешивание, размытие
и краска с формой отпечатка, сплющиванием, поворотом и текстурой.
Без --update: разница больше допуска — код возврата 1 и картинка различий рядом с эталоном.
"""
import os, subprocess, sys, tempfile
from PIL import Image, ImageChops

ROOT = os.path.dirname(os.path.abspath(__file__))
SHEETS = {"brushes_default": "MOLBERT_BRUSHREF", "dynamics": "MOLBERT_DYNREF", "pen": "MOLBERT_STABREF", "mixing": "MOLBERT_MIXREF"}   # лист → переменная, которая его рисует
TOL = 3          # допустимое отличие канала (округления видеокарты)
MAX_SHARE = 0.0005   # доля пикселей, которым можно отличаться сильнее

def render(exe, out, var):
    with tempfile.TemporaryDirectory() as d:
        env = dict(os.environ, MOLBERT_DATA=d, MOLBERT_WINDOWED="1", **{var: out},
                   MOLBERT_SELFTEST=os.path.join(d, "shot.png"))
        subprocess.run([exe], env=env, timeout=600, check=False, capture_output=True)
    if not os.path.exists(out):
        sys.exit("Molbert не создал лист " + var)

def check(exe, name, var, update):
    ref = os.path.join(ROOT, "ref", name + ".png")
    out = os.path.join(tempfile.gettempdir(), "molbert_" + name + ".png")
    if os.path.exists(out):
        os.remove(out)
    render(exe, out, var)
    if update:
        Image.open(out).save(ref)
        print("эталон обновлён:", ref)
        return True
    a, b = Image.open(ref).convert("RGBA"), Image.open(out).convert("RGBA")
    if a.size != b.size:
        print(f"{name}: размер другой: эталон {a.size}, сейчас {b.size}")
        return False
    diff = ImageChops.difference(a, b)
    over = diff.point(lambda v: 255 if v > TOL else 0)
    m = over.split()
    any_ch = ImageChops.lighter(ImageChops.lighter(m[0], m[1]), ImageChops.lighter(m[2], m[3]))
    bad = any_ch.histogram()[255]
    share = bad / (a.width * a.height)
    print(f"{name}: отличаются {bad} пикселей ({share:.4%}), допуск {MAX_SHARE:.4%}")
    if share > MAX_SHARE:
        any_ch.save(os.path.join(ROOT, "ref", name + ".diff.png"))
        return False
    return True

def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    exe, update = sys.argv[1], "--update" in sys.argv
    ok = all([check(exe, n, v, update) for n, v in SHEETS.items()])
    sys.exit(0 if ok else 1)

if __name__ == "__main__":
    main()
