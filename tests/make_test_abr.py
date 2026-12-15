#!/usr/bin/env python3
"""Синтетический .abr (v6.2) с известными настройками — проверка разбора дескрипторов Photoshop.

    python3 tests/make_test_abr.py out.abr

Три пресета: отпечаток с Shape Dynamics (нажим → размер, мин. 20%, разброс размера 30%, угол по направлению),
Transfer (нажим → непрозрачность), Color Dynamics (оттенок 20%), Scattering (150%, обе оси, 3 отпечатка) и
текстурой (узор из раздела patt, масштаб 50%, глубина 70%, инверсия, «Затемнение»), двойной кистью
(форма второго пресета 32 px, интервал 50%, рассеивание 80%, 2 отпечатка, «Умножение»);
второй — отпечаток без динамики; третий — круглая кисть (computedBrush) 30 px, жёсткость 40%.
"""
import struct, sys

def u32(v): return struct.pack(">I", v)
def key(k):
    b = k.encode("latin1")
    return u32(0) + b if len(b) == 4 else u32(len(b)) + b
def ustr(s): return u32(len(s) + 1) + s.encode("utf-16-be") + b"\0\0"
def obj(cls, items):
    out = ustr("") + key(cls) + u32(len(items))
    for k, v in items: out += key(k) + v
    return out
def O(cls, items): return b"Objc" + obj(cls, items)
def doub(v): return b"doub" + struct.pack(">d", v)
def untf(unit, v): return b"UntF" + unit.encode() + struct.pack(">d", v)
def long_(v): return b"long" + struct.pack(">i", v)
def bool_(v): return b"bool" + bytes([1 if v else 0])
def text(s): return b"TEXT" + ustr(s)
def enum(t, v): return b"enum" + key(t) + key(v)
def brvr(ctl, jitter=0, steps=25): return O("brVr", [("bVTy", long_(ctl)), ("fStp", long_(steps)), ("jitter", untf("#Prc", jitter))])

def sampled(uuid, dmtr, spcn, angle=0.0, rndn=100.0):
    return O("sampledBrush", [("Dmtr", untf("#Pxl", dmtr)), ("Angl", untf("#Ang", angle)), ("Rndn", untf("#Prc", rndn)),
                              ("Spcn", untf("#Prc", spcn)), ("Intr", bool_(True)), ("flipX", bool_(False)), ("flipY", bool_(True)),
                              ("sampledData", text(uuid))])

presets = [
    [("Nm  ", text("Динамика")), ("Brsh", sampled("uuid-a", 64, 10, 30, 50)),
     ("useTipDynamics", bool_(True)), ("szVr", brvr(2, 30)), ("minimumDiameter", untf("#Prc", 20)),
     ("angleDynamics", brvr(6)), ("roundnessDynamics", brvr(0)),
     ("useScatter", bool_(True)), ("bothAxes", bool_(True)), ("scatterDynamics", brvr(0, 150)), ("Cnt ", doub(3)), ("countDynamics", brvr(0)),
     ("usePaintDynamics", bool_(True)), ("opVr", brvr(2)), ("prVr", brvr(0)),
     ("useColorDynamics", bool_(True)), ("clVr", brvr(0)), ("H   ", untf("#Prc", 20)), ("Strt", untf("#Prc", 0)), ("Brgh", untf("#Prc", 0)),
     ("colorDynamicsPerTip", bool_(True)),
     ("useTexture", bool_(True)), ("Txtr", O("Ptrn", [("Nm  ", text("Холст")), ("Idnt", text("pat-1"))])),
     ("textureScale", untf("#Prc", 50)), ("textureDepth", untf("#Prc", 70)), ("InvT", bool_(True)),
     ("textureBlendMode", enum("BlnM", "Drkn")), ("TxtC", bool_(True)),
     ("useDualBrush", bool_(True)), ("dualBrush", O("dualBrush", [("Flip", bool_(False)), ("Brsh", sampled("uuid-b", 32, 50)),
                                                                  ("BlnM", enum("BlnM", "Mltp")), ("useScatter", bool_(True)),
                                                                  ("scatterDynamics", brvr(0, 80)), ("Cnt ", doub(2))])),
     ("Wtdg", bool_(False))],
    [("Nm  ", text("Статичная")), ("Brsh", sampled("uuid-b", 64, 25)), ("useTipDynamics", bool_(False))],
    [("Nm  ", text("Круглая")), ("Brsh", O("computedBrush", [("Dmtr", untf("#Pxl", 30)), ("Hrdn", untf("#Prc", 40)),
                                                              ("Angl", untf("#Ang", 0)), ("Rndn", untf("#Prc", 100)),
                                                              ("Spcn", untf("#Prc", 15)), ("Intr", bool_(True))]))],
]
desc = u32(16) + obj("null", [("Brsh", b"VlLs" + u32(len(presets)) + b"".join(b"Objc" + obj("brushPreset", p) for p in presets))])

def sample(uuid):
    w = h = 64
    px = bytes(255 if (x - 32) ** 2 + (y - 32) ** 2 < 900 and x % 4 else 0 for y in range(h) for x in range(w))
    head = bytes([len(uuid)]) + uuid.encode()
    head += b"\0" * (301 - len(head))
    body = head + struct.pack(">iiii", 0, 0, h, w) + struct.pack(">H", 8) + b"\0" + px
    rec = u32(len(body)) + body
    return rec + b"\0" * ((-len(body)) % 4)

samp = sample("uuid-a") + sample("uuid-b")

def pattern(pid, name, w=16, h=16):   # узор в сером режиме, один канал без сжатия
    px = bytes((x * 16 + y * 7) % 256 for y in range(h) for x in range(w))
    ch = u32(8) + struct.pack(">iiii", 0, 0, h, w) + struct.pack(">H", 8) + b"\0" + px
    vma = u32(3) + u32(0) + struct.pack(">iiii", 0, 0, h, w) + u32(24) + u32(1) + u32(len(ch)) + ch + u32(0) * 25
    body = u32(1) + u32(1) + struct.pack(">HH", h, w) + ustr(name) + bytes([len(pid)]) + pid.encode() + vma
    return u32(len(body)) + body + b"\0" * ((-len(body)) % 4)

def section(k, data): return b"8BIM" + k + u32(len(data)) + data + b"\0" * ((-len(data)) % 4)
abr = struct.pack(">HH", 6, 2) + section(b"samp", samp) + section(b"patt", pattern("pat-1", "Холст")) + section(b"desc", desc)
open(sys.argv[1], "wb").write(abr)
print("ok", len(abr))
