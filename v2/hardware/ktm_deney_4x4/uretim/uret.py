"""4×4 deney kartı üretim dosyaları (JLCPCB): Gerber + delik (zip), BOM ve CPL (JLC biçimi).
Çalıştırma: python3 v2/hardware/ktm_deney_4x4/uretim/uret.py   (kicad-cli ve /usr/bin/python3 + pcbnew gerekir)
Dizgiye girmeyenler (elle): KTM1301TA-ST3 (LCSC'de yok, DigiKey), XIAO soketi/başlıkları, ölçüm jumper'ları, test noktaları,
switch'ler, montaj delikleri, DNP 1 nF'ler (CF). LCSC numaraları aşağıda; doğrulama durumu yanında."""
import csv, os, subprocess, zipfile, json, sys

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PCB = f"{KOK}/kicad/deney4x4.kicad_pcb"
CIK = f"{KOK}/uretim/cikti"
os.makedirs(f"{CIK}/gerber", exist_ok=True)

# değer/footprint → (LCSC, MPN, doğrulama)
LCSC = {
    ("DRV5055A4", "SOT-23"): ("C266123", "DRV5055A4QDBZR", "lcsc.com C266123 (29.11 arama)"),
    ("CD74HC4067SM", "SSOP-24_5.3x8.2mm_P0.65mm"): ("C98457", "CD74HC4067SM96", "lcsc.com C98457 (29.11 arama; stok yok görünebilir)"),
    ("MCP3202", "SOIC-8_3.9x4.9mm_P1.27mm"): ("C56997", "MCP3202-CI/SN", "lcsc.com C56997 (29.11 arama)"),
    ("AO3401A", "SOT-23"): ("C15127", "AO3401A", "JLC temel parça, doğrulanmadı"),
    ("100nF", "C_0603_1608Metric"): ("C14663", "CC0603KRX7R9BB104", "macropad BOM'unda kullanıldı"),
    ("10uF", "C_0603_1608Metric"): ("C19702", "CL10A106KP8NNNC", "JLC temel parça, doğrulanmadı"),
    ("10k", "R_0603_1608Metric"): ("C25804", "0603WAF1002T5E", "JLC temel parça, doğrulanmadı"),
    ("100k", "R_0603_1608Metric"): ("C25803", "0603WAF1003T5E", "JLC temel parça, doğrulanmadı"),
    ("0R", "R_0603_1608Metric"): ("C21189", "0603WAF0000T5E", "JLC temel parça, doğrulanmadı"),
    ("10R", "R_0603_1608Metric"): ("C22859", "0603WAF100JT5E", "JLC temel parça, doğrulanmadı"),
}
ELLE = {"KTM1301TA-ST3": "DigiKey 5845-KTM1301TA-ST3TR-ND (LCSC'de yok) — elle lehim"}

def calistir(*a):
    r = subprocess.run(a, capture_output=True, text=True)
    if r.returncode: sys.exit(f"HATA {' '.join(a)}\n{r.stdout}\n{r.stderr}")
    return r.stdout

# 1) Gerber + delik
for f in os.listdir(f"{CIK}/gerber"): os.remove(f"{CIK}/gerber/{f}")
calistir("kicad-cli", "pcb", "export", "gerbers", "--layers",
         "F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts",
         "--subtract-soldermask", "--no-protel-ext", "-o", f"{CIK}/gerber/", PCB)
calistir("kicad-cli", "pcb", "export", "drill", "--format", "excellon", "--drill-origin", "absolute",
         "--excellon-units", "mm", "--excellon-separate-th", "--generate-map", "--map-format", "gerberx2",
         "-o", f"{CIK}/gerber/", PCB)
with zipfile.ZipFile(f"{CIK}/deney4x4_gerber_jlc.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for f in sorted(os.listdir(f"{CIK}/gerber")): z.write(f"{CIK}/gerber/{f}", f)

# 2) parça listesi pcbnew'den (DNP ve BOM dışı bilgisiyle)
dok = subprocess.run(["/usr/bin/python3", "-c", r'''
import pcbnew, json, sys
b = pcbnew.LoadBoard(sys.argv[1]); T = pcbnew.ToMM; o = []
for f in b.GetFootprints():
    p = f.GetPosition()
    o.append(dict(ref=f.GetReference(), val=f.GetValue(), fp=f.GetFPID().GetUniStringLibItemName(),
        x=T(p.x), y=-T(p.y), rot=f.GetOrientationDegrees(), alt=f.IsFlipped(), dnp=f.IsDNP(), bomdisi=f.IsExcludedFromBOM()))
print(json.dumps(o))''', PCB], capture_output=True, text=True)
parcalar = json.loads(dok.stdout.strip().splitlines()[-1])

bom, cpl, elle, eksik = {}, [], [], []
for p in parcalar:
    if p["dnp"] or p["bomdisi"]: continue
    k = (p["val"], p["fp"])
    if k in LCSC and p["alt"] and "--cift-yuz" not in sys.argv:   # tek yüz dizgi: arka yüz pasifleri elle (S4 KTM'leriyle birlikte)
        elle.append((p["ref"], p["val"], f"arka yüz, elle lehim ({LCSC[k][0]}) — çift yüz dizgi için --cift-yuz"))
    elif k in LCSC:
        bom.setdefault(k, []).append(p["ref"])
        cpl.append([p["ref"], f"{p['x']:.3f}mm", f"{p['y']:.3f}mm", "Bottom" if p["alt"] else "Top", f"{p['rot'] % 360:.1f}"])
    elif p["val"] in ELLE: elle.append((p["ref"], p["val"], ELLE[p["val"]]))
    elif not p["ref"].startswith(("U1", "JP", "TP", "SW", "H")): eksik.append((p["ref"], p["val"], p["fp"]))
    else: elle.append((p["ref"], p["val"], "elle / dizgi dışı"))

sirala = lambda refs: sorted(refs, key=lambda r: (r.rstrip("0123456789"), int("".join(c for c in r if c.isdigit()) or 0)))
with open(f"{CIK}/deney4x4_bom_jlc.csv", "w", newline="") as f:
    w = csv.writer(f); w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #", "MPN", "Adet", "Doğrulama"])
    for (val, fp), refs in sorted(bom.items()):
        l, mpn, dog = LCSC[(val, fp)]; w.writerow([val, ",".join(sirala(refs)), fp, l, mpn, len(refs), dog])
with open(f"{CIK}/deney4x4_cpl_jlc.csv", "w", newline="") as f:
    w = csv.writer(f); w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"]); w.writerows(sorted(cpl))
with open(f"{CIK}/elle_lehimlenecek.csv", "w", newline="") as f:
    w = csv.writer(f); w.writerow(["Designator", "Değer", "Not"]); w.writerows(sorted(elle))
print("gerber zip:", sorted(os.listdir(f"{CIK}/gerber")).__len__(), "dosya")
print("BOM satır", len(bom), "· dizgi parça", sum(len(v) for v in bom.values()), "· CPL", len(cpl), "· elle", len(elle))
if eksik: print("LCSC EŞLEŞMEYEN:", eksik)
