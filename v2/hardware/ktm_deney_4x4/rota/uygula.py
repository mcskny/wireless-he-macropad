import pcbnew, json, sys
src, rota, dst = sys.argv[1], sys.argv[2], sys.argv[3]
dok = len(sys.argv) > 4 and sys.argv[4] == "dokum"
b = pcbnew.LoadBoard(src); R = json.load(open(rota)); mm = pcbnew.FromMM
V = lambda x, y: pcbnew.VECTOR2I(mm(x), mm(y))
for t in list(b.GetTracks()): b.Remove(t)
for z in list(b.Zones()): b.Remove(z)
nets = b.GetNetsByName(); ad = {int(k): v for k, v in R["net"].items()}
N = lambda n: b.FindNet(ad[n])
for x0, y0, x1, y1, l, n in R["iz"]:
    t = pcbnew.PCB_TRACK(b); t.SetStart(V(x0, y0)); t.SetEnd(V(x1, y1)); t.SetWidth(mm(R["W"]))
    t.SetLayer(pcbnew.F_Cu if l == 0 else pcbnew.B_Cu); t.SetNet(N(n)); b.Add(t)
for x, y, n in R["via"]:
    v = pcbnew.PCB_VIA(b); v.SetPosition(V(x, y)); v.SetWidth(mm(0.6)); v.SetDrill(mm(0.3)); v.SetNet(N(n)); b.Add(v)
if dok:
    e = b.GetBoardEdgesBoundingBox(); gnd = b.FindNet("GND")
    for lay in (pcbnew.F_Cu, pcbnew.B_Cu):
        z = pcbnew.ZONE(b); z.SetLayer(lay); z.SetNet(gnd)
        o = z.Outline(); o.NewOutline()
        for x, y in ((e.GetLeft(), e.GetTop()), (e.GetRight(), e.GetTop()), (e.GetRight(), e.GetBottom()), (e.GetLeft(), e.GetBottom())): o.Append(x, y)
        z.SetLocalClearance(mm(0.3)); z.SetMinThickness(mm(0.25))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL); z.SetThermalReliefGap(mm(0.3)); z.SetThermalReliefSpokeWidth(mm(0.3))
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        b.Add(z)
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard(dst, b); print("kaydedildi", len(R["iz"]), "iz", len(R["via"]), "via", "döküm" if dok else "")
