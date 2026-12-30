"""(KiCad Python) Klavye kartının üst (F) ve alt (B) yüz parçalarının avlu (courtyard) kutularını kart koordinatında yazar.
Kart koordinatı: (0,0) = kartın sol alt köşesi; x = kx - 68.604, y = 163.03 - ky."""
import pcbnew, sys, json
b = pcbnew.LoadBoard(sys.argv[1]); out = []
for f in b.GetFootprints():
    alt = f.IsFlipped()
    cy = f.GetCourtyard(pcbnew.B_CrtYd if alt else pcbnew.F_CrtYd)
    bb = cy.BBox() if cy.OutlineCount() > 0 else f.GetBoundingBox(False, False)
    x0, y0, x1, y1 = bb.GetX() / 1e6, bb.GetY() / 1e6, bb.GetRight() / 1e6, bb.GetBottom() / 1e6
    out.append(dict(ref=f.GetReference(), fp=str(f.GetFPID().GetLibItemName()), yuz="B" if alt else "F",
                    x0=x0 - 68.604, x1=x1 - 68.604, y0=163.03 - y1, y1=163.03 - y0))
json.dump(out, open(sys.argv[2], "w"), indent=0, ensure_ascii=False)
print("parca", len(out))
