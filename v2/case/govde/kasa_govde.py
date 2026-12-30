# Wireless HE Macropad v2 — kasa (alt + üst kapak), switch plakası, encoder/düğme/pil montajı.
# Çalıştır:  /Applications/Blender.app/Contents/MacOS/Blender -b ref/kasa_baslangic.blend --python kasa_govde.py
# Koordinat: (0,0,0) = klavye kartının sol alt köşesi, kart ALT yüzü; +Y = USB-C tarafı; 1 BU = 1 mm.
# ÖLÇÜLER v2 kartından, GÖRÜNÜŞ v1'den (düz levha gövde, yuvarlatılmış kenarlar, 12 tuşa tek pencere,
# katman tuşuna ayrı pencere + yanında 4 yatay LED yarığı, sağ üstte gömülü düğme, pil sağda boyuna).
import bpy, bmesh, math, os, sys, json
from mathutils import Vector, Matrix
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import importlib, ortak; importlib.reload(ortak)
from ortak import *

# =============================================================== PARAMETRELER
KART_X, KART_Y, KART_T = 65.0, 100.2, 1.6
GAP_KART = 0.2                       # kart–kasa yan boşluk
SERIT = 1.2                          # kartı alttan taşıyan kenar şeridi (bakırsız 1,4 mm şeridin içinde)

PLATE_Z0, PLATE_T = KART_T + 3.5, 1.5        # 5,1 – 6,6
PLATE_TOP = PLATE_Z0 + PLATE_T
CAP_Z0, CAP_Z1 = PLATE_TOP + 1.0, PLATE_TOP + 11.0   # 7,6 – 17,6 (başlangıç dosyasıyla aynı)
CAP_HALF, PAY = 9.1, 0.8          # kapak zarfı 18,2 (18,0 ±0,2); kapak–duvar boşluğu 0,8 (kart sahibi kararı, rev 3)
CAP_R = 1.0                         # kapak taban köşe yarıçapı (varsayım, doğrulanmadı) -> pencere köşesi CAP_R + PAY
MX = {"MX1": (50.316, 66.897), "MX2": (31.216, 66.824), "MX3": (12.164, 66.901),
      "MX4": (50.276, 47.797), "MX5": (31.176, 47.824), "MX6": (12.116, 47.797),
      "MX7": (50.316, 28.697), "MX8": (31.196, 28.73), "MX9": (12.116, 28.697),
      "MX10": (50.316, 9.597), "MX11": (31.196, 9.624), "MX12": (12.116, 9.597)}
SW2 = (12.116, 90.43)            # gerçek anahtar merkezi (Ø4 orta delik); eski 14,656/95,51 = pim 1 (hatalıydı)
LEDS = {"D8": (25.70, 96.84), "D9": (25.70, 92.27), "D10": (25.70, 87.70), "D11": (25.70, 83.13)}   # led_tasima sonrası

# Dış gövde
X_L, X_R, Y_F, Y_B = -2.7, 91.6, -5.2, 107.0
Z_BOT, Z_S, Z_TOP = -11.2, 3.0, 12.8        # alt yüz, ayrım çizgisi, üst yüz
R_C, R_T, R_B = 4.0, 2.2, 1.0                # dikey köşe, üst kenar, alt kenar yuvarlatma
SEAM = 0.35                                  # ayrım çizgisinde V-yiv (her iki parçada 45° pah)
W = 2.4                                      # dış duvar kalınlığı
TABAN = 2.2                                  # alt taban (ayak yuvası altında 1,6 kalır)
DECK = 2.0                                   # üst tabla kalınlığı (anten üstünde 1,6)
TONGUE, TONGUE_H, TOL = 1.0, 1.2, 0.15       # dil–oluk hizalama

# Plaka (1,5 mm Al)
PL_X0, PL_X1, PL_Y0, PL_Y1, PL_R = 0.0, 63.4, -2.0, 80.0, 1.0
CUT, CUT_R = 14.0, 0.3

# Pencereler
OPEN_E, OPEN_R = 0.0, CAP_R + PAY   # pencere = kapak zarfı + 0,8; köşe = kapak köşesi + 0,8 (eş merkezli)
SW2_E, SW2_R = 0.0, CAP_R + PAY      # SW2: 18,2 + 2×0,8 = 19,8 mm kare
CHAMF = 0.3                   # pencere üst kenar pahı (dar boşluk görünümü bozulmasın)
SW2_CHAMF = 0.3              # SW2 penceresinde ince pah: LED yarığına perde yüzeyde de ≥0,6 kalsın

# Encoder: Bourns PEC11R-4220F-S0024 (veri sayfası: ref/datasheet/PEC11R.pdf)
E_X, E_Y = 77.8, 93.0
ENC_BODY = (12.5, 13.4, 6.5)     # gövde x × y × yükseklik (montaj yüzeyinden aşağı)
BUSH_D, BUSH_L = 7.0, 7.0        # M7 boğaz, LB = 7 (L=20 seçeneği)
SHAFT_D, SHAFT_L0 = 6.0, 20.0    # mil Ø6, L=20 (montaj yüzeyinden); F (düz kısım) = 10
NUT_AF, NUT_T = 10.0, 2.0        # M7 somun (doğrulanmadı)
WASH_D, WASH_T = 11.0, 0.5       # pul (doğrulanmadı)
# Düğme: Adafruit 5527 (kart sahibinin ölçüleri): Ø20 × 12,5, iç etek Ø15
KNOB_D, KNOB_H = 20.0, 12.5
KNOB_SKIRT_D, KNOB_SKIRT_H = 15.0, 3.0      # çizim: Ø15 × 3
KNOB_BORE = 9.0                              # mil deliği derinliği (çizimden türetildi, doğrulanmadı)
KNOB_SETSCREW_Z = 3.4                        # set vidası düğme altından (çizimden türetildi, doğrulanmadı)
KNOB_ABOVE = 7.0                             # düğme üstü kasa üstünden
SERVIS_ACI = 20.0                            # set vidası servis deliği eğimi (°)
POCKET_D = KNOB_D + 2 * 1.0                  # Ø22
KNOB_GAP = 1.0                               # düğme altı – çukur tabanı
FLOOR_T = 4.0                                # çukur tabanı (panel) kalınlığı
KNOB_Z1 = Z_TOP + KNOB_ABOVE                 # 21,0
KNOB_Z0 = KNOB_Z1 - KNOB_H                   # 8,5
POCKET_Z = KNOB_Z0 - KNOB_GAP                # 7,5
MOUNT_Z = POCKET_Z - FLOOR_T                 # 3,5 encoder montaj yüzeyi
SHAFT_L = (KNOB_Z0 + KNOB_BORE) - MOUNT_Z    # 14,0 -> mil kesim boyu (montaj yüzeyinden)

# Pil 18650 (yatay, Y boyunca)
BAT_D, BAT_L_MAX, BAT_L_NOM = 18.6, 69.0, 65.2
BAT_X, BAT_Z = 77.95, 0.7
BAT_Y0 = 2.0
CLIP_RI, CLIP_RO, CLIP_W = 9.45, 10.55, 8.0
CLIP_TIP = 3.6                               # kol uçları eksenin 3,6 mm üstünde -> ağız 17,5 < 18,6 (tık diye oturur)
CLIP_YS = (12.0, 54.0)
BAY_X0 = KART_X + GAP_KART + 1.6             # 66,8 (kart çerçevesi = bölme duvarı)
BAY_STOP_Y = 73.5                            # arka dayanma duvarı (69 mm + 2,5 mm uç/kablo)

# Vidalar: M2 ısıl insert (Ø3,2 delik) üst kapakta, M2×16 alttan
SCREWS = {"A": (1.35, 103.35), "B": (40.0, 103.4), "C": (87.4, 103.2), "D": (87.4, -1.05)}
BOSS_R_TOP, BOSS_R_BOT = 2.9, 3.0
INSERT_R, INSERT_Z1 = 1.6, Z_S + 5.5
SCREW_R, CB_R, CB_H = 1.2, 2.2, 2.4
HOOKS_X = (15.0, 45.0)                       # ön kenarda 2 tırnak (gerekçe: ön bantta vida yeri yok)

# USB-C fiş tüneli (başlangıç dosyasındaki fiş zarfı + 0,3)
USB_X0, USB_X1, USB_Z0, USB_Z1 = 20.02 - 0.3, 33.02 + 0.3, -5.13 - 0.3, 1.87 + 0.3

ANT = (46.0, 65.0, 89.0, 100.2)
LS_X0, LS_X1 = 23.9, 27.5        # LED yarığı / düz baca x aralığı (LED x 25,70 üstünde ortalı)
LED_BLOK_Z0 = KART_T + 0.3        # perdeler karta 0,3 mm'ye kadar iner; bileşenlerin üstünde +0,5 cep

# =============================================================== SAHNE
sc = bpy.context.scene
sc.unit_settings.system = 'METRIC'; sc.unit_settings.scale_length = 0.001; sc.unit_settings.length_unit = 'MILLIMETERS'
for o in list(bpy.data.objects):
    if o.name in ("Plane",): delete(o)
# başlangıç dosyasındaki Reset/Boot iğne yolları kart sahibinin kararıyla yok sayılır (delik YOK)
for n in ("Reset_igne_yolu_d2", "Boot_igne_yolu_d1.5"):
    o = bpy.data.objects.get(n)
    if o: o.hide_set(True); o.hide_render = True; o.name = n + " (YOK SAYILDI)"
for c in bpy.data.collections:
    if c.name.startswith("REFERANS"):
        for o in c.objects: o.hide_set(True); o.hide_render = True

C_KASA = coll("KASA (govde)", color='COLOR_02')
C_PLATE = coll("PLAKA (govde)", color='COLOR_07')
C_ENC = coll("ENCODER + DUGME", color='COLOR_06')
C_BAT = coll("PIL 18650", color='COLOR_03')
C_VIS = coll("GORSEL (kapak, switch, kablo)", color='COLOR_08')
C_CHK = coll("KONTROL HACIMLERI (govde)", color='COLOR_01')

M_CASE = mat("kasa_PLA", (0.82, 0.82, 0.80, 1), rough=0.55)
M_CASE2 = mat("kasa_alt_PLA", (0.80, 0.80, 0.78, 1), rough=0.55)
M_AL = mat("plaka_Al", (0.78, 0.80, 0.83, 1), metal=1.0, rough=0.3)
M_BLK = mat("siyah_eloksal", (0.03, 0.03, 0.035, 1), metal=0.8, rough=0.35)
M_STEEL = mat("celik", (0.6, 0.6, 0.62, 1), metal=1.0, rough=0.25)
M_BAT = mat("pil", (0.1, 0.35, 0.75, 1), rough=0.4)
M_CAP = mat("tus_kapagi", (0.93, 0.93, 0.9, 1), rough=0.6)
M_SW = mat("switch", (0.25, 0.25, 0.28, 1), rough=0.5)
M_LEDW = mat("led_difuzor", (1.0, 1.0, 1.0, 1), rough=0.3)
M_CHK = mat("kontrol", (1, 0.1, 0.1, 1), alpha=0.25)
M_CABLE = mat("kablo", (0.85, 0.25, 0.15, 1))

def in_plate_cuts():
    return [(n, x, y) for n, (x, y) in MX.items()]

# ---------------------------------------------------------------- yardımcı profiller
def outer(d):          # dış gövde profili, d kadar içeri
    return rrect(X_L + d, Y_F + d, X_R - d, Y_B - d, max(R_C - d, 0.4), 12)

def ring(name, p_out, p_in, z0, z1, c=None):
    o = prism(name, p_out, z0, z1, 'Z', c)
    i = prism(name + "_i", p_in, z0 - 1, z1 + 1, 'Z', c)
    return boolean(o, i)

def slab(name, z0, z1, bottom_round, top_round, c, m):
    """Dış gövde: alt/üst kenarlar çeyrek daire (r) ya da 45° pah (negatif değer) ile."""
    loops = []
    def add(z, d): loops.append([(x, y, z) for x, y in outer(d)])
    # alt
    if bottom_round > 0:
        r = bottom_round
        for i in range(7):
            a = math.radians(90 * i / 6)
            add(z0 + r - r * math.cos(a), r - r * math.sin(a))
    else:
        s = -bottom_round; add(z0, s); add(z0 + s, 0)
    # üst
    if top_round > 0:
        r = top_round
        for i in range(7):
            a = math.radians(90 * i / 6)
            add(z1 - r + r * math.sin(a), r - r * math.cos(a))
    else:
        s = -top_round; add(z1 - s, 0); add(z1, s)
    return loft(name, loops, c, m)

def key_open_rect():
    xs = [x for x, y in MX.values()]; ys = [y for x, y in MX.values()]
    return (min(xs) - CAP_HALF - PAY - OPEN_E, min(ys) - CAP_HALF - PAY - OPEN_E,
            max(xs) + CAP_HALF + PAY + OPEN_E, max(ys) + CAP_HALF + PAY + OPEN_E)

def sw2_open_rect():
    x, y = SW2; h = CAP_HALF + PAY + SW2_E
    return (x - h, y - h, x + h, y + h)

def opening(name, rect, r, chamf, z_bottom=Z_S - 5):
    """Pencere kesici: dik duvar + üst kenarda 45° pah."""
    x0, y0, x1, y1 = rect
    loops = [[(x, y, z_bottom) for x, y in rrect(x0, y0, x1, y1, r, 12)],
             [(x, y, Z_TOP - chamf) for x, y in rrect(x0, y0, x1, y1, r, 12)],
             [(x, y, Z_TOP + 0.01) for x, y in rrect(x0 - chamf - 0.01, y0 - chamf - 0.01, x1 + chamf + 0.01, y1 + chamf + 0.01, r + chamf, 12)],
             [(x, y, Z_TOP + 2) for x, y in rrect(x0 - chamf - 2, y0 - chamf - 2, x1 + chamf + 2, y1 + chamf + 2, r + chamf + 2, 12)]]
    return loft(name, loops)

# =============================================================== KONTROL HACİMLERİ (yeniden üret: tek kaynak)
def keepouts():
    K = {}
    for n, (x, y) in list(MX.items()) + [("SW2", SW2)]:
        h = CAP_HALF + PAY
        K[f"{n}_kapak+pay"] = prism(f"chk_{n}_kapak_pay", rrect(x - h, y - h, x + h, y + h, CAP_R + PAY, 8), CAP_Z0, CAP_Z1, 'Z', C_CHK, M_CHK)
    K["USB_C_fis"] = box("chk_USB_C_fis", 20.02, 33.02, 100.2, 128, -5.13, 1.87, C_CHK, M_CHK)
    return K

# =============================================================== KART BİLEŞEN ZARFLARI
def board_parts():
    """Kart GLB nesnelerinden bileşen kutuları (alt / üst yüz)."""
    bot, top = [], []
    k = bpy.data.collections.get("KART (dokunma)")
    for o in k.all_objects:
        if o.type != 'MESH': continue
        mn, mx = bbox(o)
        if mx[0] - mn[0] > 60: continue          # kartın kendisi
        if mn[2] < -0.02: bot.append((o.name, mn, mx))
        elif mx[2] > KART_T + 0.02: top.append((o.name, mn, mx))
    # GLB'de olmayanlar (doğrulanmadı zarflar)
    bot.append(("J1_pil_konnektoru_zarf(dogrulanmadi)", [58.8, 3.7, -5.0], [64.8, 9.7, 0.0]))
    bot.append(("J4_alttan_baslik_zarf(2.5+6.0)", [1.846 - 1.27, 70.27 - 1.27, -8.5], [1.846 + 1.27, 80.43 + 1.27, 0.0]))
    bot.append(("SW2_pin_merkez_cikintisi_zarf(dogrulanmadi)", [SW2[0] - 7.0, SW2[1] - 7.0, -2.3], [SW2[0] + 7.0, KART_Y, 0.0]))
    top.append(("SW2_govde_MX(14x14 alt)", [SW2[0] - 7.0, SW2[1] - 7.0, KART_T], [SW2[0] + 7.0, SW2[1] + 7.0, PLATE_TOP]))
    # J2'nin üst yüzde görünen pim/ayak lehimleri (led_tasima raporu; doğrulanmadı): Ø1,6 × 1,0 mm
    for (jx, jy) in ((23.63, 93.34), (29.41, 93.34), (22.20, 92.81), (22.20, 96.99), (30.84, 92.81), (30.84, 96.99)):
        top.append((f"J2_lehim_{jx}_{jy}", [jx - 0.8, jy - 0.8, KART_T], [jx + 0.8, jy + 0.8, KART_T + 1.0]))
    top.append(("J4_ust_pin_uclari", [1.846 - 0.4, 70.27 - 0.4, KART_T], [1.846 + 0.4, 80.43 + 0.4, KART_T + 1.5]))
    return bot, top

BOT_PARTS, TOP_PARTS = board_parts()

# =============================================================== ALT KAPAK
def build_bottom():
    B = slab("alt_kapak", Z_BOT, Z_S, R_B, -SEAM, C_KASA, M_CASE2)
    cut_all(B, [prism("i", outer(W), Z_BOT + TABAN, Z_S + 5)])
    add = []
    # dil: dış duvarın iç kısmı (W-TONGUE .. W) ayrım çizgisinden yukarı uzar -> üst kapağın oluğuna girer
    add.append(ring("dil", outer(W - TONGUE), outer(W), Z_S - 0.5, Z_S + TONGUE_H))
    # kart çerçevesi (kartı yanlardan 0,2 mm boşlukla tutar) + sağda pil bölmesi duvarı
    g = GAP_KART
    add.append(ring("kart_cerceve", rrect(-g - 1.6, -g - 1.6, KART_X + g + 1.6, KART_Y + g + 1.6, 0.8, 4),
                    rrect(-g, -g, KART_X + g, KART_Y + g, 0.05, 4), Z_BOT + 1, Z_S))
    # kartı alttan taşıyan kenar şeridi (Z=0'a kadar)
    add.append(ring("kart_serit", rrect(-g - 0.5, -g - 0.5, KART_X + g + 0.5, KART_Y + g + 0.5, 0.3, 4),
                    rrect(SERIT, SERIT, KART_X - SERIT, KART_Y - SERIT, 0.3, 4), Z_BOT + 1, 0.0))
    # kart altı destek ayakları (bileşen zarfı + 0,5 dışında; kontrol aşağıda)
    for (px, py) in POSTS:
        add.append(cyl("ayak", px, py, 2.0, Z_BOT + 1, 0.0, 32))
    # vida kolonları
    for n, (sx, sy) in SCREWS.items():
        add.append(cyl("kolon" + n, sx, sy, BOSS_R_BOT, Z_BOT + 1, Z_S, 48))
    # pil: klipsler, dayanmalar
    for cy in CLIP_YS:
        p_o = circle(BAT_X, BAT_Z, CLIP_RO, 96); p_i = circle(BAT_X, BAT_Z, CLIP_RI, 96)
        cl = prism("klips", p_o, cy - CLIP_W / 2, cy + CLIP_W / 2, 'Y')
        boolean(cl, prism("k_i", p_i, cy - CLIP_W, cy + CLIP_W, 'Y'))
        boolean(cl, box("k_ust", BAT_X - 20, BAT_X + 20, cy - CLIP_W, cy + CLIP_W, BAT_Z + CLIP_TIP, 40))
        # uçlarda giriş pahı
        for sgn in (-1, 1):
            xt = BAT_X + sgn * CLIP_RI * math.cos(math.asin(CLIP_TIP / CLIP_RI))
            tri = [(xt - sgn * 0.1, BAT_Z + CLIP_TIP + 0.01), (xt + sgn * 1.0, BAT_Z + CLIP_TIP + 0.01), (xt - sgn * 0.1, BAT_Z + CLIP_TIP - 1.1)]
            boolean(cl, prism("pah", tri, cy - CLIP_W, cy + CLIP_W, 'Y'))
        # tabana oturan dolu taban (halkanın -45° altı desteksiz basılsın diye dolu)
        s45 = CLIP_RO * math.sin(math.radians(45))
        boolean(cl, box("k_ayak", BAT_X - s45, BAT_X + s45, cy - CLIP_W / 2, cy + CLIP_W / 2, Z_BOT + 1, BAT_Z - s45), 'UNION')
        boolean(cl, prism("k_i2", p_i, cy - CLIP_W, cy + CLIP_W, 'Y'))
        add.append(cl)
    # arka dayanma duvarı + ön dayanma çıkıntıları
    add.append(box("pil_arka_dayanma", BAY_X0 - 0.5, X_R - W + 0.5, BAY_STOP_Y, BAY_STOP_Y + 1.6, Z_BOT + 1, BAT_Z - 2.0))
    for px in (BAT_X - 6.5, BAT_X + 6.5):
        add.append(box("pil_on_dayanma", px - 1.5, px + 1.5, BAT_Y0 - 1.6, BAT_Y0, Z_BOT + 1, BAT_Z - 5.0))
    # pil yatağı tabanı (beşik): iki klips arası ve uçlarda hafif kavisli kızaklar
    for cy in (BAT_Y0 + 4.0, 33.0, BAY_STOP_Y - 4.0):
        sad = box("kizak", BAT_X - 7.0, BAT_X + 7.0, cy - 1.5, cy + 1.5, Z_BOT + 1, BAT_Z - 6.0)
        boolean(sad, prism("kz_i", circle(BAT_X, BAT_Z, BAT_D / 2 + 0.25, 96), cy - 3, cy + 3, 'Y'))
        add.append(sad)
    union_all(B, add)
    # --- kesimler
    cuts = []
    # kablo geçitleri (kart çerçevesi / pil bölmesi duvarında)
    cuts.append(box("gecit_J1", KART_X - 0.5, BAY_X0 + 0.5, 1.5, 11.0, Z_BOT + TABAN - 0.01, 0.0))
    cuts.append(box("gecit_J3_enc", KART_X - 0.5, BAY_X0 + 0.5, 66.5, 80.0, Z_BOT + TABAN - 0.01, -1.0))
    # USB-C fiş tüneli: yalnız alt kapakta, köşeleri R1,2 kapalı delik + dış ağızda 0,6 mm pah
    tun = rrect(USB_X0, USB_Z0, USB_X1, USB_Z1, 0.9, 6)
    cuts.append(prism("usb_tunel", tun, KART_Y - 0.5, Y_B + 1, 'Y'))
    cuts.append(loft("usb_pah", [[(x, Y_B - 0.6, z) for x, z in rrect(USB_X0, USB_Z0, USB_X1, USB_Z1, 0.9, 6)],
                                 [(x, Y_B + 0.01, z) for x, z in rrect(USB_X0 - 0.61, USB_Z0 - 0.61, USB_X1 + 0.61, USB_Z1 + 0.61, 1.51, 6)],
                                 [(x, Y_B + 1, z) for x, z in rrect(USB_X0 - 1.6, USB_Z0 - 1.6, USB_X1 + 1.6, USB_Z1 + 1.6, 2.5, 6)]]))
    # alt yüz bileşen zarfları + 0,5
    for (n, mn, mx) in BOT_PARTS:
        cuts.append(box("bz", mn[0] - 0.5, mx[0] + 0.5, mn[1] - 0.5, mx[1] + 0.5, mn[2] - 0.5, 0.01))
    # üst yüz bileşenleri (SW2 gövdesi kart kenarından taşar) +0,5
    for (n, mn, mx) in TOP_PARTS:
        cuts.append(box("tz", mn[0] - 0.5, mx[0] + 0.5, mn[1] - 0.5, mx[1] + 0.5, KART_T - 0.01, mx[2] + 0.5))
    # J4 için tabanda 0,4 mm cep (J4 pin ucu -8,5 -> boşluk 0,9)
    cuts.append(box("J4_cep", 1.846 - 1.75, 1.846 + 1.75, 70.27 - 1.75, 80.43 + 1.75, Z_BOT + TABAN - 0.4, Z_BOT + TABAN + 0.1))
    # encoder pim uçları altında tabanda 0,6 mm cep (pim + lehim + kablo payı)
    cuts.append(box("enc_pim_cep", E_X - 3.6, E_X + 3.6, E_Y - 6.6, E_Y + 6.6, Z_BOT + 1.6, Z_BOT + TABAN + 0.1))
    # anten altı: taban inceltme (1,6)
    cuts.append(box("anten_alt", ANT[0], ANT[1], ANT[2], ANT[3], Z_BOT + 1.6, Z_BOT + TABAN + 0.1))
    # vida delikleri ve havşa
    for n, (sx, sy) in SCREWS.items():
        cuts.append(cyl("vd", sx, sy, SCREW_R, Z_BOT - 1, Z_S + 3, 32))
        cuts.append(cyl("hv", sx, sy, CB_R, Z_BOT - 1, Z_BOT + CB_H, 32))
    # ön tırnak yuvaları (duvar iç yüzünde 0,6 mm cep)
    for hx in HOOKS_X:
        cuts.append(box("tirnak_yuva", hx - 4.4, hx + 4.4, Y_F + W - 0.4, Y_F + W + 0.05, -4.6, -2.0))
        # tırnağın esneyeceği bölgede kart çerçevesi kesilir (kartın ön kenarı çerçevenin kalanıyla konumlanır)
        cuts.append(box("tirnak_bosluk", hx - 4.6, hx + 4.6, Y_F + W + 0.05, -0.25, Z_BOT + TABAN, Z_S + 2))
    # lastik ayak yuvaları Ø10 × 0,6
    for fx, fy in FEET:
        cuts.append(cyl("ayak_yuva", fx, fy, 4.1, Z_BOT - 1, Z_BOT + 0.6, 64))
    cut_all(B, cuts)
    return B

FEET = [(9.0, 1.0), (82.0, 9.0), (9.0, 100.0), (86.0, 90.0)]

def free_post_points():
    """Kart altında bileşen zarflarına (+0,5) değmeyen destek ayağı noktaları."""
    targets = [(21.6, 19.0), (40.7, 19.0), (21.6, 38.2), (40.7, 38.2), (21.6, 57.3), (40.7, 57.3), (6.0, 38.0), (58.0, 30.0), (45.0, 86.0), (10.0, 86.0)]
    pts = []
    for tx, ty in targets:
        best = None
        for dx in [i * 0.5 for i in range(-10, 11)]:
            for dy in [i * 0.5 for i in range(-10, 11)]:
                x, y = tx + dx, ty + dy
                if not (SERIT + 2.5 < x < KART_X - SERIT - 2.5 and SERIT + 2.5 < y < KART_Y - SERIT - 2.5): continue
                ok = True
                for (n, mn, mx) in BOT_PARTS:
                    if mn[0] - 0.5 - 2.0 < x < mx[0] + 0.5 + 2.0 and mn[1] - 0.5 - 2.0 < y < mx[1] + 0.5 + 2.0:
                        ok = False; break
                if ok:
                    d = dx * dx + dy * dy
                    if best is None or d < best[0]: best = (d, x, y)
        if best: pts.append((best[1], best[2]))
    return pts

POSTS = free_post_points()

# =============================================================== ÜST KAPAK
def build_top():
    T = slab("ust_kapak", Z_S, Z_TOP, -SEAM, R_T, C_KASA, M_CASE)
    cut_all(T, [prism("i", outer(W), Z_S - 1, Z_TOP - DECK)])
    add = []
    # plaka çevresinde çerçeve (plakayı yukarıdan bastırır) – pencere sonra kesilir
    add.append(box("cerceve", PL_X0 - 0.3, PL_X1 + 0.3, PL_Y0 - 0.3, PL_Y1 + 0.3, PLATE_TOP, Z_TOP - DECK + 0.5))
    # plakayı yanlardan konumlayan iç duvar (Z 4,0 – 6,6)
    add.append(ring("plaka_duvar", rrect(PL_X0 - 1.8, PL_Y0 - 1.8, PL_X1 + 1.8, PL_Y1 + 1.8, 1.5, 6),
                    rrect(PL_X0 - 0.3, PL_Y0 - 0.3, PL_X1 + 0.3, PL_Y1 + 0.3, PL_R + 0.3, 6), 4.0, PLATE_TOP + 0.5))
    # LED ışık bloğu
    add.append(box("led_blok", 20.4, 29.5, 81.4, 98.6, LED_BLOK_Z0, Z_TOP - DECK + 0.5))
    # encoder kabı (çukur + taban) ve gövde beşiği
    add.append(cyl("enc_kap", E_X, E_Y, POCKET_D / 2 + 2.0, max(MOUNT_Z, Z_S + 0.3), Z_TOP - DECK + 0.5, 96))
    add.append(cyl("enc_kap_alt", E_X, E_Y, 9.5, MOUNT_Z, Z_S + 0.4, 96))   # ayrım çizgisinin altında dar taban
    bx, by = ENC_BODY[0] / 2 + 0.3, ENC_BODY[1] / 2 + 0.3
    add.append(ring("enc_besik", rrect(E_X - bx - 1.2, E_Y - by - 1.2, E_X + bx + 1.2, E_Y + by + 1.2, 1.0, 4),
                    rrect(E_X - bx, E_Y - by, E_X + bx, E_Y + by, 0.2, 4), 0.5, MOUNT_Z + 0.1))
    # vida kuleleri (insert)
    for n, (sx, sy) in SCREWS.items():
        add.append(cyl("kule" + n, sx, sy, BOSS_R_TOP, Z_S, Z_TOP - DECK + 0.5, 48))
    # ön tırnaklar (esnek dil + burun)
    yi = Y_F + W                       # iç duvar yüzü (-4,6)
    for hx in HOOKS_X:
        add.append(box("tirnak", hx - 4.0, hx + 4.0, yi + 0.1, yi + 1.3, -4.0, 4.6))
        nose = [(yi + 0.1, -4.0), (yi - 0.3, -3.6), (yi - 0.3, -2.8), (yi + 0.1, -2.57)]
        add.append(prism("burun", nose, hx - 4.0, hx + 4.0, 'X'))
    union_all(T, add)
    # dil oluğu (dış duvar bandında, W-TONGUE-TOL .. W)
    cut_all(T, [ring("oluk", outer(W - TONGUE - TOL), outer(W), Z_S - 1, Z_S + TONGUE_H + TOL)])

    # --- kesimler
    cuts = []
    cuts.append(opening("tus_penceresi", key_open_rect(), OPEN_R, CHAMF))
    cuts.append(opening("sw2_penceresi", sw2_open_rect(), SW2_R, SW2_CHAMF, CAP_Z0))   # altında LED bloğu kalır
    # düğme çukuru Ø22 (+ üst kenar pahı) ve boğaz deliği
    pk = loft("cukur", [[(x, y, POCKET_Z) for x, y in circle(E_X, E_Y, POCKET_D / 2, 128)],
                        [(x, y, Z_TOP - CHAMF) for x, y in circle(E_X, E_Y, POCKET_D / 2, 128)],
                        [(x, y, Z_TOP + 0.01) for x, y in circle(E_X, E_Y, POCKET_D / 2 + CHAMF + 0.01, 128)],
                        [(x, y, Z_TOP + 2) for x, y in circle(E_X, E_Y, POCKET_D / 2 + CHAMF + 2, 128)]])
    cuts.append(pk)
    cuts.append(cyl("bogaz_delik", E_X, E_Y, 3.7, MOUNT_Z - 1, POCKET_Z + 0.1, 64))
    cuts.append(box("enc_govde_bosluk", E_X - bx, E_X + bx, E_Y - by, E_Y + by, -6, MOUNT_Z))
    # set vidası servis deliği (sağ yan yüzden, Ø3,2, düğme set vidası yüksekliğinde)
    # 20° aşağı eğik Ø2,6: dış ağzı üst kenar yuvarlatmasının altında kalır; 2 mm bilyalı alyan ile set vidasına ulaşır
    zs, tn = KNOB_Z0 + KNOB_SETSCREW_Z, math.tan(math.radians(SERVIS_ACI))
    x_a, x_b = E_X + KNOB_D / 2 - 1.0, X_R + 1.0
    cuts.append(cyl_axis("set_servis", (x_a, E_Y, zs - (x_a - (E_X + KNOB_D / 2)) * tn), (x_b, E_Y, zs - (x_b - (E_X + KNOB_D / 2)) * tn), 1.3, 32))
    # insert delikleri
    for n, (sx, sy) in SCREWS.items():
        cuts.append(cyl("insert", sx, sy, INSERT_R, Z_S - 1, INSERT_Z1, 32))
    # LED ışık kanalları: LED -> 45° tavan -> düşey baca -> 3,4 × 1,0 yatay yarık
    for n, (lx, ly) in LEDS.items():
        # düz dikey baca 3,6 × 1,4, karttan tablaya kadar sabit kesit
        cuts.append(box("kanal_" + n, LS_X0, LS_X1, ly - 0.7, ly + 0.7, KART_T - 1, Z_TOP - 0.8))
        cuts.append(prism("yarik_" + n, stadium((LS_X0 + LS_X1) / 2, ly, LS_X1 - LS_X0, 1.0, 8), Z_TOP - 0.9, Z_TOP + 1, 'Z'))
    # anten üstü: tabla 1,6 mm'ye incelir
    cuts.append(box("anten_ust", ANT[0], ANT[1], ANT[2], ANT[3], Z_TOP - DECK - 1, Z_TOP - 1.6))
    cut_all(T, cuts)
    # kesin güvence: tuş kapağı + 1,5 mm pay hacimleri ve USB fiş zarfı kasa malzemesinden çıkarılır
    hh = CAP_HALF + PAY
    ko = [prism("ko", rrect(x - hh, y - hh, x + hh, y + hh, CAP_R + PAY, 8), CAP_Z0, CAP_Z1) for x, y in list(MX.values()) + [SW2]]
    cut_all(T, ko)
    # üst yüz bileşenleri (+0,5) -> hiçbir şeye değmesin
    tcuts = [box("tz", mn[0] - 0.5, mx[0] + 0.5, mn[1] - 0.5, mx[1] + 0.5, KART_T - 0.01, mx[2] + 0.5) for (n, mn, mx) in TOP_PARTS]
    cut_all(T, tcuts)
    return T

# =============================================================== PLAKA
def plate_outline():
    return rrect(PL_X0, PL_Y0, PL_X1, PL_Y1, PL_R, 8)

def build_plate():
    P = prism("switch_plate", plate_outline(), PLATE_Z0, PLATE_TOP, 'Z', C_PLATE, M_AL)
    cuts = [prism("kesik", rrect(x - CUT / 2, y - CUT / 2, x + CUT / 2, y + CUT / 2, CUT_R, 4), PLATE_Z0 - 1, PLATE_TOP + 1) for (n, x, y) in in_plate_cuts()]
    cut_all(P, cuts)
    return P

# =============================================================== ENCODER, DÜĞME, PİL
def build_encoder():
    parts = []
    bx, by, bh = ENC_BODY
    parts.append(box("enc_govde", E_X - bx / 2, E_X + bx / 2, E_Y - by / 2, E_Y + by / 2, MOUNT_Z - bh, MOUNT_Z, C_ENC, M_STEEL))
    for i, dx in enumerate((-2.5, 0, 2.5)):
        parts.append(box(f"enc_pin_{i}", E_X + dx - 0.4, E_X + dx + 0.4, E_Y - by / 2 + 0.6, E_Y - by / 2 + 1.4, MOUNT_Z - bh - 3.5, MOUNT_Z - bh, C_ENC, M_STEEL))
    for i, dx in enumerate((-2.5, 2.5)):
        parts.append(box(f"enc_sw_pin_{i}", E_X + dx - 0.4, E_X + dx + 0.4, E_Y + by / 2 - 1.4, E_Y + by / 2 - 0.6, MOUNT_Z - bh - 3.5, MOUNT_Z - bh, C_ENC, M_STEEL))
    parts.append(cyl("enc_bogaz_M7", E_X, E_Y, BUSH_D / 2, MOUNT_Z, MOUNT_Z + BUSH_L, 48, C_ENC, M_STEEL))
    parts.append(cyl("enc_mil_kesik_L%.1f" % SHAFT_L, E_X, E_Y, SHAFT_D / 2, MOUNT_Z + BUSH_L - 0.01, MOUNT_Z + SHAFT_L, 48, C_ENC, M_STEEL))
    parts.append(cyl("enc_pul", E_X, E_Y, WASH_D / 2, POCKET_Z, POCKET_Z + WASH_T, 48, C_ENC, M_STEEL))
    nut = prism("enc_somun_M7", hexagon(E_X, E_Y, NUT_AF), POCKET_Z + WASH_T, POCKET_Z + WASH_T + NUT_T, 'Z', C_ENC, M_STEEL)
    boolean(nut, cyl("nh", E_X, E_Y, BUSH_D / 2 + 0.01, POCKET_Z, POCKET_Z + 5, 48))
    parts.append(nut)
    # düğme: Ø20 × 12,5, alt etek boşluğu Ø15 × 3, mil deliği Ø6 × 9, set vidası deliği
    k = loft("dugme_Ada5527", [[(x, y, z) for x, y in circle(E_X, E_Y, rr, 128)] for rr, z in
                                ((KNOB_D / 2 - 0.4, KNOB_Z0), (KNOB_D / 2, KNOB_Z0 + 0.4), (KNOB_D / 2, KNOB_Z1 - 1.2),
                                 (KNOB_D / 2 - 0.35, KNOB_Z1 - 0.35), (KNOB_D / 2 - 1.2, KNOB_Z1))], C_ENC, M_BLK)
    cut_all(k, [cyl("etek", E_X, E_Y, KNOB_SKIRT_D / 2, KNOB_Z0 - 1, KNOB_Z0 + KNOB_SKIRT_H, 96),
                cyl("bore", E_X, E_Y, SHAFT_D / 2 + 0.02, KNOB_Z0, KNOB_Z0 + KNOB_BORE, 48),
                cyl_axis("setv", (E_X, E_Y, KNOB_Z0 + KNOB_SETSCREW_Z), (E_X + 12, E_Y, KNOB_Z0 + KNOB_SETSCREW_Z), 1.0, 24)])
    # tırtıl (görsel): 48 sığ yiv
    for i in range(48):
        a = 2 * math.pi * i / 48
        g = box("tirtil", -0.25, 0.25, -0.3, 0.3, KNOB_Z0 + 1.2, KNOB_Z1 - 1.6)
        g.location = (E_X + (KNOB_D / 2) * math.cos(a), E_Y + (KNOB_D / 2) * math.sin(a), 0); g.rotation_euler = (0, 0, a)
        apply_tf(g); boolean(k, g)
    parts.append(k)
    return parts

def build_battery():
    b = []
    for L, nm, m in ((BAT_L_MAX, "pil_18650_L69_korumali(en kotu)", M_BAT),):
        o = prism(nm, circle(BAT_X, BAT_Z, BAT_D / 2, 96), BAT_Y0, BAT_Y0 + L, 'Y', C_BAT, m); b.append(o)
    o = prism("pil_18650_L65.2_(nominal, gorsel)", circle(BAT_X, BAT_Z, BAT_D / 2 - 0.05, 96), BAT_Y0, BAT_Y0 + BAT_L_NOM, 'Y', C_BAT, M_BAT)
    o.hide_set(True); o.hide_render = True
    return b

# =============================================================== GÖRSEL: kapaklar, switch'ler, kablolar
def build_visuals():
    for n, (x, y) in list(MX.items()) + [("SW2", SW2)]:
        # basit tuş kapağı: 18 × 18 taban, 12,5 × 13 üst, 6 mm (dinlenme konumu: alt 11,6)
        # tuş kapağı (görsel): geniş taban altta, dar üst yüz yukarıda, üstte silindirik çukur (dish), alt etek içi boş
        z0 = CAP_Z1 - 6.0
        cap = loft("kapak_" + n, [[(x + u, y + v, z0) for u, v in rrect(-9, -9, 9, 9, CAP_R, 4)],
                                  [(x + u, y + v, z0 + 1.0) for u, v in rrect(-8.8, -8.8, 8.8, 8.8, CAP_R + 0.2, 4)],
                                  [(x + u, y + v, CAP_Z1) for u, v in rrect(-6.4, -6.6, 6.4, 6.2, 2.0, 4)]], C_VIS, M_CAP)
        dish = cyl_axis("dish", (x - 12, y - 0.2, CAP_Z1 + 30 - 0.7), (x + 12, y - 0.2, CAP_Z1 + 30 - 0.7), 30.0, 128)
        boolean(cap, dish)
        ic = loft("ic", [[(x + u, y + v, z0 - 0.1) for u, v in rrect(-7.8, -7.8, 7.8, 7.8, 0.8, 4)],
                         [(x + u, y + v, z0 + 3.5) for u, v in rrect(-6.0, -6.0, 6.0, 6.0, 0.8, 4)]])
        boolean(cap, ic)
        # switch (MX/HE): plaka altı 14×14, üst gövde 15,6×15,6 (6,6 mm), sap
        zb = KART_T
        box("sw_alt_" + n, x - 7, x + 7, y - 7, y + 7, zb, PLATE_TOP, C_VIS, M_SW)
        box("sw_ust_" + n, x - 7.8, x + 7.8, y - 7.8, y + 7.8, PLATE_TOP, PLATE_TOP + 6.6 - 0.0, C_VIS, M_SW)
    # kablolar (yol gösterimi)
    pins_z = MOUNT_Z - ENC_BODY[2] - 3.5
    path = [(E_X, E_Y - ENC_BODY[1] / 2 + 1.0, pins_z + 0.5), (E_X, 79.0, -7.6), (67.0, 76.5, -7.6), (64.2, 73.0, -2.2)]
    for i, (a, b) in enumerate(zip(path[:-1], path[1:])):
        cyl_axis(f"kablo_encoder_J3_{i}", a, b, 0.8, 16, C_VIS, M_CABLE)
    path = [(BAT_X - 3, BAT_Y0 - 0.5, -2.0), (BAT_X - 3, BAT_Y0 - 1.0, -7.6), (68.5, 1.8, -7.6), (64.0, 6.7, -3.0)]
    for i, (a, b) in enumerate(zip(path[:-1], path[1:])):
        cyl_axis(f"kablo_pil_J1_{i}", a, b, 0.8, 16, C_VIS, M_CABLE)

def build_led_diffuser():
    """İsteğe bağlı: şeffaf/beyaz PETG yarık tıpaları (alttan takılır, tabla üstüyle aynı hizada)."""
    objs = []
    for n, (lx, ly) in LEDS.items():
        cx, L = (LS_X0 + LS_X1) / 2, LS_X1 - LS_X0
        t = prism("led_tipa_" + n, stadium(cx, ly, L - 0.1, 0.9, 8), Z_TOP - 0.8, Z_TOP, 'Z', C_KASA, M_LEDW)
        f = prism("f", rrect(LS_X0 + 0.05, ly - 0.65, LS_X1 - 0.05, ly + 0.65, 0.2, 2), Z_TOP - 1.6, Z_TOP - 0.82, 'Z')
        boolean(t, prism("g", stadium(cx, ly, L - 0.1, 0.9, 8), Z_TOP - 0.83, Z_TOP - 0.79, 'Z'), 'UNION')
        boolean(t, f, 'UNION'); objs.append(t)
    return objs

# =============================================================== ÜRET
bot = build_bottom()
top = build_top()
plate = build_plate()
enc = build_encoder()
bat = build_battery()
build_visuals()
dif = build_led_diffuser()
K = keepouts()
for o in K.values(): o.hide_set(True); o.hide_render = True

# --- STL dışa aktarım (baskı yönünde)
def export_stl(objs, path, flip=False):
    tmp = []
    for o in objs:
        d = dup(o, o.name + "_exp")
        if flip:
            d.data.transform(Matrix.Rotation(math.pi, 4, 'X'))
        tmp.append(d)
    zmin = min(min((d.matrix_world @ v.co).z for v in d.data.vertices) for d in tmp)
    for d in tmp:
        d.data.transform(Matrix.Translation((0, 0, -zmin)))
    bpy.ops.object.select_all(action='DESELECT')
    for d in tmp: d.select_set(True)
    bpy.context.view_layer.objects.active = tmp[0]
    bpy.ops.wm.stl_export(filepath=path, export_selected_objects=True, apply_modifiers=True, ascii_format=False, global_scale=1.0, use_scene_unit=False)
    for d in tmp: delete(d)

export_stl([top], os.path.join(HERE, "ust_kapak.stl"), flip=True)
export_stl([bot], os.path.join(HERE, "alt_kapak.stl"))
export_stl([plate], os.path.join(HERE, "switch_plate.stl"))
export_stl(dif, os.path.join(HERE, "led_tipa_x4.stl"), flip=True)

# --- parametre dökümü
info = dict(dis_olcu_mm=[round(X_R - X_L, 2), round(Y_B - Y_F, 2), round(Z_TOP - Z_BOT, 2)],
            X_L=X_L, X_R=X_R, Y_F=Y_F, Y_B=Y_B, Z_BOT=Z_BOT, Z_S=Z_S, Z_TOP=Z_TOP,
            encoder=dict(E_X=E_X, E_Y=E_Y, mount_z=MOUNT_Z, pocket_floor_z=POCKET_Z, knob_z0=KNOB_Z0, knob_z1=KNOB_Z1,
                         shaft_cut_L_from_mount=SHAFT_L, bushing_top=MOUNT_Z + BUSH_L, nut_top=POCKET_Z + WASH_T + NUT_T),
            battery=dict(x=BAT_X, z=BAT_Z, y0=BAT_Y0, stop_y=BAY_STOP_Y), posts=POSTS, screws=SCREWS, feet=FEET,
            plate=[PL_X0, PL_Y0, PL_X1, PL_Y1, PL_R], key_open=key_open_rect(), sw2_open=sw2_open_rect())
json.dump(info, open(os.path.join(HERE, "parametreler.json"), "w"), indent=1, ensure_ascii=False)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "kasa_v2.blend"))
print("KAYDEDILDI kasa_v2.blend", json.dumps(info["dis_olcu_mm"]))
