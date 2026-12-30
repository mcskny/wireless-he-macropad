"""Klavye kartı için gerçekçi PCB dokusu (üst + alt) üretir.
KiCad katmanlarını SVG olarak dışa aktarır, Chromium ile rasterleştirir, PIL ile birleştirir:
  alt tabaka (FR4 + yeşil maske) · maske altındaki bakır (açık yeşil, yollar görünür) ·
  maskesiz bakır (ENIG altın) · delikler (koyu) · serigrafi (beyaz).
Çalıştır: python3 v2/case/uygulama_modeli/pcb_doku.py   → pcb_ust.png/.jpg, pcb_alt.png/.jpg
"""
import glob, os, subprocess, tempfile
from PIL import Image, ImageChops, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
PCB = os.path.normpath(os.path.join(HERE, "..", "..", "hardware", "kicad_v2", "macropad.kicad_pcb"))
KCLI = "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"
# klavye kartının KiCad koordinatları (dongle aynı dosyada; sadece_klavye.py ile aynı sınır)
X0, Y0, W, H = 68.604, 63.03, 65.0, 100.0
PX = 36  # piksel / mm (21.11: 24 → 36, daha net yollar ve yazılar)

def chromium():
    for p in [os.path.expanduser("~/Library/Caches/ms-playwright/chromium-*/chrome-mac*/*.app/Contents/MacOS/*"),
              "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"]:
        for c in sorted(glob.glob(p)):
            if os.access(c, os.X_OK): return c
    raise SystemExit("Chromium bulunamadı")

def katman(tmp, layer):
    svg = os.path.join(tmp, layer + ".svg")
    subprocess.run([KCLI, "pcb", "export", "svg", "--layers", layer, "--mode-single", "--black-and-white",
                    "--exclude-drawing-sheet", "--page-size-mode", "1", "--drill-shape-opt", "2", "-o", svg, PCB],
                   check=True, capture_output=True)
    head = open(svg, encoding="utf-8").read(2000)
    import re
    vb = [float(v) for v in re.search(r'viewBox="([^"]+)"', head).group(1).split()]
    html = os.path.join(tmp, layer + ".html")
    open(html, "w").write(f"""<html><body style="margin:0;background:#fff;overflow:hidden">
<img src="{os.path.basename(svg)}" style="position:absolute;left:{-X0*PX}px;top:{-Y0*PX}px;width:{vb[2]*PX}px;height:{vb[3]*PX}px">
</body></html>""")
    png = os.path.join(tmp, layer + ".png")
    subprocess.run([chromium(), "--headless=new", "--disable-gpu", "--hide-scrollbars", "--force-device-scale-factor=1",
                    f"--window-size={int(W*PX)},{int(H*PX)}", f"--screenshot={png}", "file://" + html],
                   check=True, capture_output=True)
    im = Image.open(png).convert("L").crop((0, 0, int(W*PX), int(H*PX)))
    return ImageChops.invert(im)  # 255 = katmanda şekil var

def birlestir(cu, mask_open, silk, edge_holes, out):
    w, h = cu.size
    sub = Image.new("RGB", (w, h), (18, 70, 40))            # maske + FR4 (koyu yeşil)
    cu_under = Image.new("RGB", (w, h), (34, 110, 60))      # maske altındaki bakır (yollar)
    hasl = Image.new("RGB", (w, h), (198, 200, 204))        # HASL (kalay kaplama, gümüş gri)
    silkc = Image.new("RGB", (w, h), (236, 238, 232))
    img = sub.copy()
    img.paste(cu_under, (0, 0), cu)
    exposed = ImageChops.multiply(cu, mask_open)
    img.paste(hasl, (0, 0), exposed)
    # maskesiz ama bakırsız bölgeler (FR4 görünür)
    fr4 = ImageChops.subtract(mask_open, cu)
    img.paste(Image.new("RGB", (w, h), (120, 110, 70)), (0, 0), fr4)
    img.paste(silkc, (0, 0), ImageChops.subtract(silk, mask_open))   # serigrafi maske açıklığına basılmaz
    # hafif kabartı hissi: bakır kenarlarına ince gölge
    edge = cu.filter(ImageFilter.FIND_EDGES).filter(ImageFilter.GaussianBlur(0.8 * PX / 24))
    img = Image.composite(Image.new("RGB", (w, h), (14, 52, 30)), img, edge.point(lambda v: min(255, v // 2)))
    img.save(out, optimize=True)
    img.save(out[:-4] + ".jpg", quality=85, optimize=True)   # modelde bu kullanılır (USDZ küçük kalsın)
    print("yazıldı", out, img.size)

with tempfile.TemporaryDirectory() as tmp:
    L = {n: katman(tmp, n) for n in ["F.Cu", "F.Mask", "F.Silkscreen", "B.Cu", "B.Mask", "B.Silkscreen"]}
    birlestir(L["F.Cu"], L["F.Mask"], L["F.Silkscreen"], None, os.path.join(HERE, "pcb_ust.png"))
    birlestir(L["B.Cu"], L["B.Mask"], L["B.Silkscreen"], None, os.path.join(HERE, "pcb_alt.png"))
