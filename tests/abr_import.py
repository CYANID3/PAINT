#!/usr/bin/env python3
"""Проверка импорта .abr: синтетический набор с известными настройками → кисти в brushes.ini.

    python3 tests/abr_import.py <путь к Molbert>
"""
import os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.abspath(__file__))
EXPECT = {
    "Динамика": {"size": "64", "spacing": "0.1", "angle": "-30", "ratio": "0.5", "flipY": "1", "scatter": "1.5",
                 "sprayCount": "3", "dynamics": "custom", "dyn.size.pressure": "0.2 1 1 1", "dyn.size.random": "0.7 1 1 1",
                 "dyn.opacity.pressure": "0 1 1 1", "dyn.angle.direction": "0 1 1 1", "dyn.hue.random": "-0.1 0.1 1 1",
                 "texture": r"~abr_[0-9a-f]{8}\.png\|0\.5\|0\.7\|0\|1\|1\|3", "dualBrush": r"~abr_[0-9a-f]{8}_0_dual\.png\|0\.5\|0\.5\|0\.8\|2\|0", "!unsupported": ""},
    "Статичная": {"size": "64", "spacing": "0.25", "dynamics": "custom", "!dyn": ""},   # динамики в файле нет — и в кисти нет
    "Круглая": {"size": "30", "hardness": "0.4", "spacing": "0.15", "tip": ""},
}

def main():
    exe = sys.argv[1]
    with tempfile.TemporaryDirectory() as d:
        abr = os.path.join(d, "test.abr")
        subprocess.run([sys.executable, os.path.join(ROOT, "make_test_abr.py"), abr], check=True, capture_output=True)
        data = os.path.join(d, "data")
        os.mkdir(data)
        env = dict(os.environ, MOLBERT_DATA=data, MOLBERT_ABR=abr, MOLBERT_WINDOWED="1", MOLBERT_SELFTEST=os.path.join(d, "s.png"))
        subprocess.run([exe], env=env, timeout=300, capture_output=True)
        text = open(os.path.join(data, "Brushes", "brushes.ini"), encoding="utf-8").read()
        pats = os.listdir(os.path.join(data, "Brushes", "Patterns")) if os.path.isdir(os.path.join(data, "Brushes", "Patterns")) else []
    got = {}
    for block in text.split("[brush]"):
        kv = dict(l.split("=", 1) for l in block.strip().splitlines() if "=" in l)
        if kv.get("set", "").startswith("test"):
            got[kv["name"]] = kv
    ok = True
    for name, want in EXPECT.items():
        b = got.get(name)
        if b is None:
            print("нет кисти", name); ok = False; continue
        for k, v in want.items():
            if k == "!dyn":
                extra = [x for x in b if x.startswith("dyn.")]
                if extra: print(name, "лишняя динамика:", extra); ok = False
            elif k.startswith("!"):
                if k[1:] in b: print(f"{name}: лишнее {k[1:]} = {b[k[1:]]!r}"); ok = False
            elif v.startswith("~"):
                if not re.fullmatch(v[1:], b.get(k, "")): print(f"{name}: {k} = {b.get(k)!r}, ожидалось /{v[1:]}/"); ok = False
            elif b.get(k) != v:
                print(f"{name}: {k} = {b.get(k)!r}, ожидалось {v!r}"); ok = False
    if not any(p.startswith("abr_") for p in pats): print("узор не скопирован в Brushes/Patterns"); ok = False
    print("импорт .abr:", "ок" if ok else "ОШИБКИ")
    sys.exit(0 if ok else 1)

if __name__ == "__main__":
    main()
