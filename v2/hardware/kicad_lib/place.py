#!/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3
"""CH585M macropad - yeni parcalarin yerlesimi (rota YOK).

Kullanim (KiCad'in kendi python'u ile):
  /Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3 place.py [GIRIS.kicad_pcb] [CIKIS.kicad_pcb]
Varsayilan: base.kicad_pcb -> work/macropad.kicad_pcb (bu klasore gore).

Yalnizca listelenen ayak izlerinin konum/aci/katmanini (F/B) degistirir ve
yoksa 'ANT_KEEPOUT' kural alanini ekler. Iz/via silmez, baska bir seye dokunmaz.
Tekrar calistirilabilir: kullanici yeni bir PCB kaydederse onun uzerine uygulayin.
"""
import os, sys
import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "base.kicad_pcb")
DST = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "work", "macropad.kicad_pcb")

# ref: (x_mm, y_mm, aci_derece, katman 'F'|'B', pad1_yonu veya None)
# pad1_yonu ('N','S','E','W') verilirse aci, pad 1 o yone bakacak sekilde otomatik secilir
# (B tarafinda ayna nedeniyle aci elle tahmin edilmez).
P = {}
def put(ref, x, y, rot=0, side="F", pad1=None):
    P[ref] = (x, y, rot, side, pad1)

# ---- RF: ANT (pin34, sag kenar ust) -> R46 -> ANT_FEED -> AE1 (sag ust kose, mevcut yerinde)
put("R46", 121.90, 77.75, 0, "F", "S")      # pad1=ANT asagi (pin34'e), pad2=ANT_FEED yukari
put("C54", 122.40, 70.50, 0, "F", "W")      # 0.5 pF sont, pad1 hat uzerinde
put("C55", 121.40, 71.50, 0, "F", "E")      # DNP sont, pad1 hat uzerinde
put("C50", 120.85, 76.70, 0, "F", "S")      # VDCIA pin35 (ust kenar sag kose)
put("C51", 122.45, 79.55, 0, "F", "W")      # VINTA pin33, ANT'in hemen altinda
put("X2",  124.20, 81.95, 270, "F")         # 32 MHz: pad1(XI) sol-ust -> pin32, pad3(XO) sag-alt
# ---- 32.768 kHz: pin47/48 (ust kenar sol kose) kuzeyinde
put("X1",  116.05, 75.40, 0, "F", "W")      # pad1 XI (pin48) batida, pad2 XO (pin47) dogruda
# ---- DC-DC + besleme: pin1 VDCID, pin2 VSW, pin3 VDD33 (sol kenar ust)
put("L4",  114.60, 77.75, 0, "F", "S")      # pad1 VSW asagi (pin2 hizasi), pad2 +1V3 yukari
put("C49", 114.15, 75.05, 0, "F", "S")      # +1V3 pad L4 pad2'ye bitisik
put("C53", 113.25, 78.30, 0, "F", "S")      # 0.1u VDD33
put("C52", 113.25, 80.35, 0, "F", "N")      # 2.2u VDD33
# ---- Pil / VBUS algilama, CHG_STAT (U1 sol-alt, pin6/7/8)
put("C56", 113.30, 84.60, 0, "F", "N")
put("R48", 112.25, 84.60, 0, "F", "N")      # VBAT_SENSE kuzeyde
put("R47", 111.25, 84.60, 0, "F", "S")      # batt+ guneyde, VBAT_SENSE kuzeyde
put("C57", 113.30, 86.60, 0, "F", "N")
put("R50", 112.25, 86.60, 0, "F", "N")
put("R49", 111.25, 86.60, 0, "F", "S")      # VBUS guneyde, VBUS_SENSE kuzeyde
put("D12", 109.80, 85.60, 0, "F", "S")      # BQ_STAT guneyde (Z1/R33), CHG_STAT kuzeyde
# ---- Eski ESP32 yerinden tasinan (pin45-48 cikisini ve X1'i kapatiyordu)
put("R38", 128.60, 87.40, 0, "F")           # WAKEUP pull-up
# ---- RT9080 (U36) girisi: D13 + Q5 + R51
put("D13", 127.35, 105.20, 0, "F", "S")     # katot LDO_IN asagida (U36 pin1'e)
put("Q5",  128.00, 111.75, 0, "F")
put("R51", 130.75, 111.75, 0, "F", "N")
# ---- Analog LDO: eski Q1 (B) / C5 (VCC_ANALOG) besleme noktasi, B yuzu
put("U37", 107.90, 67.60, 180, "B")    # EN (pin3) dogu - R6 tarafi, VCC_ANALOG (pin5) bati - C59/C5
put("C58", 107.90, 65.10, 0, "B", "E")      # LDO_IN
put("C59", 104.85, 67.60, 0, "B", "N")      # VCC_ANALOG
# ---- LED 5V zinciri basi, boost cikisi (C17/C18) altinda B yuzu
put("C61", 126.50, 119.10, 0, "B", "N")
# ---- J4: kullanici sol kenara koymus; yalnizca kart icine 0.45 mm kaydirildi
put("J4", 70.45, 82.60, 0, "F")

# ---- ADC seri R + DNP C: U1 ust kenari (pin36-46) altinda, B yuzu, 2 kat x 7 kolon
cols = [120.40, 119.25, 118.10, 116.95, 115.80, 114.65, 113.50]
tierS = (74.50, 76.40)   # (R satiri, C satiri) - MCU'ya yakin kat
tierN = (70.65, 72.55)
S_R = ["R54", "R55", "R56", "R57", "R58", "R59", "R64"]
S_C = ["C62", "C63", "C64", "C65", "C66", "C67", "C72"]
N_R = ["R60", "R61", "R52", "R53", "R62", "R63", "R65"]
N_C = ["C68", "C69", "C60", None, "C70", "C71", "C73"]
for tier, rr, cc in ((tierS, S_R, S_C), (tierN, N_R, N_C)):
    for x, r, c in zip(cols, rr, cc):
        if r:
            # R: pad1 (ANA_RAW / VCC_ANALOG / VANA_SENSE) kuzey, pad2 guney
            put(r, x, tier[0], 0, "B", "S" if r == "R53" else "N")
        if c:
            # C: pad1 (ANA_KEY / VANA_SENSE) kuzey (R'ye), pad2 GND guney
            put(c, x, tier[1], 0, "B", "N")

KEEPOUT_NAME = "ANT_KEEPOUT"
KEEPOUT_RECT = (117.50, 62.90, 133.75, 68.40)   # x0,y0,x1,y1 mm (anten + yanlari, tum bakir katmanlar)

MM = pcbnew.FromMM


def pad1_dir(fp):
    c = fp.GetPosition()
    for p in fp.Pads():
        if p.GetNumber() == "1":
            dx = p.GetPosition().x - c.x
            dy = p.GetPosition().y - c.y
            if abs(dx) > abs(dy):
                return "E" if dx > 0 else "W"
            return "S" if dy > 0 else "N"
    return None


def main():
    b = pcbnew.LoadBoard(SRC)
    fps = {f.GetReference(): f for f in b.GetFootprints()}
    moved = []
    for ref, (x, y, rot, side, want) in P.items():
        fp = fps.get(ref)
        if fp is None:
            print("YOK (atlandi):", ref)
            continue
        if (side == "B") != fp.IsFlipped():
            try:
                fp.Flip(fp.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
            except AttributeError:
                fp.Flip(fp.GetPosition(), False)
        fp.SetPosition(pcbnew.VECTOR2I(MM(x), MM(y)))
        if want:
            for a in (0, 90, 180, 270):
                fp.SetOrientationDegrees(a)
                if pad1_dir(fp) == want:
                    break
            else:
                raise SystemExit(f"{ref}: pad1 {want} yonune cevrilemedi")
        else:
            fp.SetOrientationDegrees(rot)
        moved.append(ref)

    if not any(z.GetIsRuleArea() and z.GetZoneName() == KEEPOUT_NAME for z in b.Zones()):
        z = pcbnew.ZONE(b)
        z.SetIsRuleArea(True)
        z.SetZoneName(KEEPOUT_NAME)
        ls = pcbnew.LSET()
        for l in (pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu):
            ls.AddLayer(l)
        z.SetLayerSet(ls)
        z.SetDoNotAllowTracks(True)
        z.SetDoNotAllowVias(True)
        z.SetDoNotAllowPads(True)
        z.SetDoNotAllowFootprints(False)
        if hasattr(z, "SetDoNotAllowZoneFills"):
            z.SetDoNotAllowZoneFills(True)
        else:
            z.SetDoNotAllowCopperPour(True)
        x0, y0, x1, y1 = KEEPOUT_RECT
        ol = z.Outline()
        ol.NewOutline()
        for px, py in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
            ol.Append(MM(px), MM(py))
        b.Add(z)
        print("Keep-out eklendi:", KEEPOUT_RECT)
    pcbnew.SaveBoard(DST, b)
    print(f"{len(moved)} ayak izi yerlestirildi -> {DST}")


if __name__ == "__main__":
    main()
