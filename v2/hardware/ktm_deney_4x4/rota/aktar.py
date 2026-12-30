"""(KiCad Python) Freerouting SES'ini karta aktarır, KiCad'in düşürdüğü çok kısa parçaları onarır, iki yüze GND döker.
Kullanım: /usr/bin/python3 aktar.py <yolsuz_kaynak.kicad_pcb> <rota.ses> <hedef.kicad_pcb>
(Var olan izleri Python'dan silmek pcbnew'i çökertiyor; bu yüzden hep yolsuz kaynaktan başlanır.)
Onarım: aynı ağdaki iz uçları / via merkezleri arasında 1 µm < d ≤ 0,15 mm boşluk varsa kısa bir iz eklenir
(Freerouting 2.1'in köşelerde ürettiği 0,03–0,04 mm'lik parçalar ImportSpecctraSES sırasında kayboluyor)."""
import pcbnew, sys, math

KAYNAK, SES, PCB = sys.argv[1], sys.argv[2], sys.argv[3]
mm = pcbnew.FromMM; T = pcbnew.ToMM
pro = open(PCB.replace(".kicad_pcb", ".kicad_pro")).read()
b = pcbnew.LoadBoard(KAYNAK)
assert not list(b.GetTracks()) and not list(b.Zones()), "kaynak yolsuz olmalı"
assert pcbnew.ImportSpecctraSES(b, SES), "SES aktarılamadı"

# Freerouting'in sıkışık yerde 0,1 mm'ye incelttiği izler: en az GENIS (varsayılan 0,15 mm) yap
GENIS = float(sys.argv[4]) if len(sys.argv) > 4 else 0.15
inceltilen = 0
for t in b.GetTracks():
    if t.GetClass() == "PCB_TRACK" and t.GetWidth() < mm(GENIS):
        t.SetWidth(mm(GENIS)); inceltilen += 1
print("genişletilen iz", inceltilen, "→", GENIS, "mm")

# ağ başına noktalar: (x, y, katmanlar, genişlik)
noktalar = {}
for t in b.GetTracks():
    n = t.GetNetCode()
    if t.GetClass() == "PCB_VIA":
        p = t.GetPosition(); noktalar.setdefault(n, []).append((p.x, p.y, {pcbnew.F_Cu, pcbnew.B_Cu}, t.GetWidth(pcbnew.F_Cu)))
    else:
        for p in (t.GetStart(), t.GetEnd()):
            noktalar.setdefault(n, []).append((p.x, p.y, {t.GetLayer()}, t.GetWidth()))
eklenen = 0
for n, ps in noktalar.items():
    gorulen = set()
    for i, (x0, y0, l0, w0) in enumerate(ps):
        for x1, y1, l1, w1 in ps[i + 1:]:
            d = math.hypot(x1 - x0, y1 - y0)
            ortak = l0 & l1
            if not ortak or not (mm(0.001) < d <= mm(0.15)): continue
            anahtar = (min((x0, y0), (x1, y1)), max((x0, y0), (x1, y1)), min(ortak))
            if anahtar in gorulen: continue
            gorulen.add(anahtar)
            t = pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(x0, y0)); t.SetEnd(pcbnew.VECTOR2I(x1, y1))
            t.SetLayer(min(ortak)); t.SetWidth(min(w0, w1)); t.SetNetCode(n); b.Add(t); eklenen += 1

for f in b.GetFootprints():
    if f.GetReference() == "U1": f.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)   # XIAO soketi GND: tam
e = b.GetBoardEdgesBoundingBox(); gnd = b.FindNet("GND")
for lay in (pcbnew.F_Cu, pcbnew.B_Cu):
    z = pcbnew.ZONE(b); z.SetLayer(lay); z.SetNet(gnd); o = z.Outline(); o.NewOutline()
    for x, y in ((e.GetLeft(), e.GetTop()), (e.GetRight(), e.GetTop()), (e.GetRight(), e.GetBottom()), (e.GetLeft(), e.GetBottom())):
        o.Append(x, y)
    z.SetLocalClearance(mm(0.3)); z.SetMinThickness(mm(0.25)); z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)  # SMD tam, delikli termal
    z.SetThermalReliefGap(mm(0.3)); z.SetThermalReliefSpokeWidth(mm(0.3))
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS); b.Add(z)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
tr = list(b.GetTracks())
print("iz", sum(t.GetClass() == "PCB_TRACK" for t in tr), "via", sum(t.GetClass() == "PCB_VIA" for t in tr), "onarım", eklenen)
pcbnew.SaveBoard(PCB, b)
open(PCB.replace(".kicad_pcb", ".kicad_pro"), "w").write(pro)
