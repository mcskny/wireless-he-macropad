# KiCad Python: kartın engellerini ve pad'lerini JSON'a dök
import pcbnew, json, sys
b = pcbnew.LoadBoard(sys.argv[1]); T = pcbnew.ToMM
out = {"pads": [], "edge": None}
for f in b.GetFootprints():
    for p in f.Pads():
        n = p.GetNetname()
        if n.startswith("unconnected") : n = ""
        bb = p.GetBoundingBox()
        att = p.GetAttribute()
        lay = "TH" if att in (pcbnew.PAD_ATTRIB_PTH, pcbnew.PAD_ATTRIB_NPTH) else ("F" if p.IsOnLayer(pcbnew.F_Cu) else "B")
        circ = p.GetShape(pcbnew.F_Cu if lay != "B" else pcbnew.B_Cu) == pcbnew.PAD_SHAPE_CIRCLE if hasattr(pcbnew, "PAD_SHAPE_CIRCLE") else False
        pos = p.GetPosition()
        out["pads"].append({"ref": f.GetReference(), "no": p.GetNumber(), "net": n, "lay": lay, "npth": att == pcbnew.PAD_ATTRIB_NPTH,
            "x": T(pos.x), "y": T(pos.y), "x0": T(bb.GetLeft()), "y0": T(bb.GetTop()), "x1": T(bb.GetRight()), "y1": T(bb.GetBottom()), "circ": bool(circ)})
bb = b.GetBoardEdgesBoundingBox(); out["edge"] = [T(bb.GetLeft()), T(bb.GetTop()), T(bb.GetRight()), T(bb.GetBottom())]
json.dump(out, open(sys.argv[2], "w"), indent=0); print(len(out["pads"]), out["edge"])
