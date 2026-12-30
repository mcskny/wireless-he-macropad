"""KiCad Python ile Rev 2.1 ön yüz avlu ve delik sınırlarını çıkarır."""
import json
import sys
from pathlib import Path
import pcbnew as k

board = k.LoadBoard(sys.argv[1])
def rect(box):
    return [k.ToMM(v) for v in (box.GetLeft(), box.GetTop(), box.GetRight(), box.GetBottom())]

keys, boxes = {}, []
for f in board.GetFootprints():
    name = f.GetReference()
    if name.startswith("MX") and name[2:].isdigit():
        keys[name] = [k.ToMM(v) for v in (f.GetX(), f.GetY())]
    if name == "U2":
        courtyard = f.GetCourtyard(k.B_CrtYd).BBox()
        half = [k.ToMM(courtyard.GetWidth())/2, k.ToMM(courtyard.GetHeight())/2]
    if f.GetLayer() == k.F_Cu and not name.startswith("MX"):
        court = f.GetCourtyard(k.F_CrtYd)
        box = court.BBox() if court.OutlineCount() else f.GetBoundingBox(False, False)
        boxes.append(rect(box))
    for pad in f.Pads():
        if pad.HasDrilledHole():
            boxes.append(rect(pad.GetBoundingBox()))
assert len(keys) == 12
# Bir ortak ofset tüm tuşlara sığmalı. Yalnız tarama penceresine yakın engeller.
local = set()
for x, y in keys.values():
    for left, top, right, bottom in boxes:
        if left < x+13 and right > x-13 and top < y+13 and bottom > y-13:
            local.add(tuple(round(a-b, 4) for a,b in zip((left,top,right,bottom),(x,y,x,y))))
Path(__file__).with_name("geometri.json").write_text(json.dumps(dict(keys=keys, half=half, obstacles=sorted(local))))
