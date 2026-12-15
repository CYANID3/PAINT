#!/usr/bin/env python3
"""Отмена мазков смешивающими кистями возвращает холст точно как был.

Смешивающие кисти читают слой плитками по мере движения кисти; тест проверяет, что отмена
восстанавливает и задетые, и незадетые плитки (сравнение до пикселя).

    python3 tests/mix_undo.py путь/к/Molbert
"""
import os, subprocess, sys, tempfile
from PIL import Image, ImageChops

exe = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/Molbert")
with tempfile.TemporaryDirectory() as d:
    env = dict(os.environ, MOLBERT_DATA=os.path.join(d, "data"), MOLBERT_MIXREF=os.path.join(d, "mix.png"),
               MOLBERT_MIXUNDO=os.path.join(d, "mu"), MOLBERT_WINDOWED="1", MOLBERT_SELFTEST=os.path.join(d, "s.png"))
    subprocess.run([exe], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
    base, undo = os.path.join(d, "mu.base.png"), os.path.join(d, "mu.undo.png")
    if not (os.path.exists(base) and os.path.exists(undo)):
        print("Molbert не создал снимки до и после отмены"); sys.exit(1)
    box = ImageChops.difference(Image.open(base).convert("RGBA"), Image.open(undo).convert("RGBA")).getbbox()
    if box:
        print("после отмены холст отличается в области", box); sys.exit(1)
    print("отмена смешивающих кистей: ок")
