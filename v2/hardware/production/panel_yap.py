#!/usr/bin/env python3
"""Uretim paneli: klavye + 3 dongle (KiCad python ile calistir).

Asil proje DEGISMEZ. Asil karttaki tek dongle kopyalanip klavyenin soluna alt alta 3 tane dizilir.
  - 1. dongle: asil referanslar (U40, C80...), dizgiye girer
  - 2. ve 3. dongle: referanslar +100 / +200 (U140, U240...), netler /Dongle2/, /Dongle3/ ; bos kart
  - mouse bite: her dongle klavyeye 2 kopruyle bagli, kopruler klavye kenarindaki J4/D7 bakirindan uzakta
Kullanim: KPY panel_yap.py <asil.kicad_pcb> <cikis.kicad_pcb>
"""
import sys, pcbnew

SRC, DST = sys.argv[1], sys.argv[2]
M, T = pcbnew.FromMM, pcbnew.ToMM
b = pcbnew.LoadBoard(SRC)

XL, XR = 48.604, 66.604          # dongle sol/sag kenar
KX = 68.604                      # klavye sol kenar
KY0, KY1, KX1 = 63.03, 163.03, 133.604
DY0, DH = 105.0, 30.0            # asil dongle ust kenari, yuksekligi
# her dongle: (yeni ust kenar, ref ofseti, net soneki, kopruler [(y_bas, y_bit) mutlak])
DONGLES = [
    (69.03, 0, "", [(74.0, 79.0), (94.3, 98.3)]),      # klavyede D7 (66-73) ve J4 (81.7-93.6) arasi/alti
    (101.03, 100, "2", [(103.53, 108.53), (120.03, 125.03)]),
    (133.03, 200, "3", [(135.53, 140.53), (152.03, 157.03)]),
]
MB_PITCH, MB_IN = 0.76, 0.30     # delik araligi, kenardan iceri

def dup(x):
    try: return x.Duplicate(False).Cast()
    except TypeError: return x.Duplicate().Cast()


is_dongle = lambda x: T(x) < KX - 0.5

fps = [f for f in b.GetFootprints() if is_dongle(f.GetPosition().x) and not f.GetReference().startswith("MB")]
mbs = [f for f in b.GetFootprints() if f.GetReference().startswith("MB")]
trks = [t for t in b.GetTracks() if is_dongle(t.GetPosition().x)]
zones = [z for z in b.Zones() if is_dongle(z.GetBoundingBox().GetRight())]
draws = [d for d in b.GetDrawings() if d.GetLayer() != pcbnew.Edge_Cuts and is_dongle(d.GetBoundingBox().GetRight())]
edges = [d for d in b.GetDrawings() if d.GetLayer() == pcbnew.Edge_Cuts]
mb_proto = mbs[0].Duplicate(False).Cast()
print(f"dongle: {len(fps)} parca, {len(trks)} iz/via, {len(zones)} bolge, {len(draws)} cizim; {len(mbs)} mouse-bite deligi")

nets = {}
def net_for(n, suf):
    name = n.GetNetname()
    if not suf:
        return n
    if name.startswith("/Dongle/"):
        new = name.replace("/Dongle/", f"/Dongle{suf}/", 1)
    elif name.startswith("unconnected-("):
        new = name + f"_{suf}"
    else:
        return n
    if new not in nets:
        ni = pcbnew.NETINFO_ITEM(b, new); b.Add(ni); nets[new] = ni
    return nets[new]

def reref(r, off):
    i = len(r.rstrip("0123456789"))
    return r if not off or i == len(r) else r[:i] + str(int(r[i:]) + off)

for top, off, suf, _ in DONGLES:
    v = pcbnew.VECTOR2I(0, M(top - DY0))
    if off == 0:
        continue
    for f in fps:
        g = dup(f); b.Add(g)
        g.SetReference(reref(f.GetReference(), off))
        for p in g.Pads():
            if p.GetNetCode() > 0: p.SetNet(net_for(p.GetNet(), suf))
        g.Move(v)
    for t in trks:
        g = dup(t); b.Add(g); g.SetNet(net_for(t.GetNet(), suf)); g.Move(v)
    for z in zones:
        g = dup(z); b.Add(g)
        if not z.GetIsRuleArea() and z.GetNetCode() > 0: g.SetNet(net_for(z.GetNet(), suf))
        g.Move(v)
    for d in draws:
        g = dup(d); b.Add(g); g.Move(v)
# asil dongle'i yerine kaydir (en son, kopyalar asil konumdan alindi)
v0 = pcbnew.VECTOR2I(0, M(DONGLES[0][0] - DY0))
for it in fps + trks + zones + draws:
    it.Move(v0)

# eski kenar ve mouse bite'lari sil, yeniden ciz
for it in edges + mbs:
    b.Remove(it)

def line(x0, y0, x1, y1):
    s = pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetLayer(pcbnew.Edge_Cuts)
    s.SetWidth(M(0.05)); s.SetStart(pcbnew.VECTOR2I(M(x0), M(y0))); s.SetEnd(pcbnew.VECTOR2I(M(x1), M(y1))); b.Add(s)

def split(x, y0, y1, tabs):
    y = y0
    for a, c in sorted(tabs):
        if a > y: line(x, y, x, a)
        y = c
    if y1 > y: line(x, y, x, y1)

alltabs = [t for d in DONGLES for t in d[3]]
line(KX, KY0, KX1, KY0); line(KX1, KY0, KX1, KY1); line(KX1, KY1, KX, KY1)
split(KX, KY0, KY1, alltabs)
n = 0
for top, off, suf, tabs in DONGLES:
    bot = top + DH
    assert KY0 <= top and bot <= KY1
    for a, c in tabs:
        assert top + 0.5 <= a and c <= bot - 0.5, (top, a, c)
    line(XL, top, XR, top); line(XL, top, XL, bot); line(XL, bot, XR, bot)
    split(XR, top, bot, tabs)
    for a, c in tabs:
        line(XR, a, KX, a); line(XR, c, KX, c)
        k = int((c - a - 0.9) / MB_PITCH) + 1
        y = a + (c - a - (k - 1) * MB_PITCH) / 2
        for i in range(k):
            for x in (XR - MB_IN, KX + MB_IN):
                h = dup(mb_proto); b.Add(h)
                h.SetReference(f"MB{n:03d}"); n += 1
                h.SetPosition(pcbnew.VECTOR2I(M(x), M(y + i * MB_PITCH)))
pcbnew.SaveBoard(DST, b)
import os, re
dru = os.path.splitext(SRC)[0] + ".kicad_dru"
txt = open(dru).read()
extra = ""
for m in re.finditer(r'\(rule "[^"]*"(?:(?!\(rule ).)*', txt, re.S):
    r = m.group(0)
    if "'U40'" in r or "'AE10'" in r:
        for _, off, suf, _ in DONGLES[1:]:
            extra += "\n" + r.strip().replace("'U40'", f"'U{40+off}'").replace("'AE10'", f"'AE{10+off}'").replace('" ', f' {suf}" ', 1)
open(os.path.splitext(DST)[0] + ".kicad_dru", "w").write(txt.rstrip() + extra + "\n")
print(f"panel: {XL}-{KX1} x {KY0}-{KY1} mm = {KX1 - XL:.2f} x {KY1 - KY0:.2f} mm, {n} mouse-bite deligi -> {DST}")
