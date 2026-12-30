"""1,5 A şarj deneme kartı şeması: USB-C girişi (CC algılamalı), BQ25300 (ICHG kademeli 0,40/0,75/1,15/1,50 A),
18650 pil girişi (DW01A + 2×AO3400A koruma, NTC), güç yolu (AO3401A + B5819W + RT9080 3,3 V) ve CH585M işlemci.
Parçalar ve pin atamaları ana karttaki (macropad v2) ile aynı; yeni olanlar: ICHG kademe dirençleri + 2N7002,
CC1/CC2 → ADC, JST-XH pil girişi, NTC girişi. Bağlantılar pin uçlarındaki etiketlerle.
Çalıştırma: python3 uretici/uret_sema.py"""
import re, uuid, sys, os, json
sys.path.insert(0, os.path.dirname(__file__))
from sexp import sembol, blok
L = "/Applications/KiCad/KiCad.app/Contents/SharedSupport/symbols"
PRJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ANA_SCH = os.path.normpath(os.path.join(PRJ, "..", "kicad_v2", "macropad.kicad_sch"))
AD = "sarj_1p5a"
U = lambda: str(uuid.uuid4())
ANA = open(ANA_SCH, encoding="utf-8").read()

def ust_ogeler(b):
    out = []; i = b.index('(', 1)
    while True:
        j = b.find('(', i)
        if j < 0: break
        e = blok(b, j); out.append(e); i = j + len(e)
    return out

def duz_sembol(lib, ad):
    s = sembol(f"{L}/{lib}.kicad_sym", ad)
    m = re.search(r'\(extends "([^"]+)"\)', s)
    if m:
        eb = m.group(1); p = sembol(f"{L}/{lib}.kicad_sym", eb)
        co = [e for e in ust_ogeler(s) if e.startswith('(property')]
        og = [re.sub(r'\(symbol "%s_' % re.escape(eb), '(symbol "%s_' % ad, e) for e in ust_ogeler(p) if not e.startswith('(property')]
        s = f'(symbol "{ad}"\n' + "\n".join(co + og) + ")"
    return s.replace(f'(symbol "{ad}"', f'(symbol "{lib}:{ad}"', 1)

def gomulu(lid):   # ana şemanın lib_symbols bölümündeki özel sembol
    i = ANA.find(f'(symbol "{lid}"')
    if i < 0: raise KeyError(lid)
    return blok(ANA, i)

def pinler(sym):
    out = {}
    for m in re.finditer(r'\(pin \w+ \w+\s*\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)', sym):
        rest = sym[m.end():m.end() + 600]
        no = re.search(r'\(number "([^"]*)"', rest).group(1)
        out[no] = (float(m.group(1)), float(m.group(2)), float(m.group(3)))
    return out

OZEL = {"ch585", "BQ25300RTER", "AP2112K-3.3TRG1", "macropad"}
LIBS = {}
def kullan(lib, ad):
    k = f"{lib}:{ad}"
    if k not in LIBS: LIBS[k] = gomulu(k) if lib in OZEL else duz_sembol(lib, ad)
    return k

SHEET = U()
parca, etiket, nc, metin, tel = [], [], [], [], []
DIS = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}
ETK_ACI = {(-1, 0): (180, "right bottom"), (1, 0): (0, "left bottom"), (0, -1): (90, "left bottom"), (0, 1): (270, "right bottom")}
pwr = [0]
def oz(ad, deger, x, y, gizli=False):
    return f'(property "{ad}" "{deger}" (at {x:.2f} {y:.2f} 0){" (hide yes)" if gizli else ""} (effects (font (size 1.27 1.27))))'
ESLEME = {}
def yerlestir(lib, ad, ref, deger, x, y, netler, fp="", dnp=False, ek=None, uz=2.54):
    lid = kullan(lib, ad); pp = pinler(LIBS[lid]); su = U()
    if not fp and not ref.startswith('#'):
        m_ = re.search(r'\(property "Footprint" "([^"]*)"', LIBS[lid]); fp = m_.group(1) if m_ else ''
    eksik = set(pp) - set(netler)
    if eksik and not ref.startswith('#'): raise ValueError(f"{ref}: bağlanmamış pin {sorted(eksik)}")
    if not ref.startswith('#'):
        adlar = {}
        for m in re.finditer(r'\(pin \w+ \w+\s*\(at [-\d.]+ [-\d.]+ [-\d.]+\)', LIBS[lid]):
            r_ = LIBS[lid][m.end():m.end() + 600]
            adlar[re.search(r'\(number "([^"]*)"', r_).group(1)] = re.search(r'\(name "([^"]*)"', r_).group(1)
        ESLEME[ref] = dict(uuid=su, fp=fp, deger=deger, dnp=dnp, netler=dict(netler), pin_ad=adlar, ek=dict(ek or {}))
    p = [f'(symbol (lib_id "{lid}") (at {x:.2f} {y:.2f} 0) (unit 1) (exclude_from_sim no) (in_bom {"no" if ref.startswith(("#","TP")) else "yes"}) (on_board {"no" if ref.startswith("#") else "yes"}) (dnp {"yes" if dnp else "no"}) (uuid {su})',
         oz("Reference", ref, x + 3.5, y - 4.5, ref.startswith("#")), oz("Value", deger, x + 3.5, y + 4.5, ref.startswith("#PWR")),
         oz("Footprint", fp, x, y, True), oz("Datasheet", "", x, y, True)]
    for k, v in (ek or {}).items(): p.append(oz(k, v, x, y, True))
    p += [f'(pin "{no}" (uuid {U()}))' for no in pp]
    p.append(f'(instances (project "{AD}" (path "/{SHEET}" (reference "{ref}") (unit 1)))))')
    parca.append("\n".join(p))
    for no, net in netler.items():
        px, py, pa = pp[no]; ax, ay = x + px, y - py
        if net is None:
            nc.append(f'(no_connect (at {ax:.2f} {ay:.2f}) (uuid {U()}))'); continue
        d = DIS[int(pa) % 360]; bx, by = ax + d[0] * uz, ay + d[1] * uz
        tel.append(f'(wire (pts (xy {ax:.2f} {ay:.2f}) (xy {bx:.2f} {by:.2f})) (stroke (width 0) (type default)) (uuid {U()}))')
        if net == "GND":
            pwr[0] += 1; yerlestir("power", "GND", f"#PWR{pwr[0]:03d}", "GND", bx, by, {})
        else:
            aci, jst = ETK_ACI[d]
            etiket.append(f'(label "{net}" (at {bx:.2f} {by:.2f} {aci}) (fields_autoplaced yes) (effects (font (size 1.27 1.27)) (justify {jst})) (uuid {U()}))')
def bayrak(net, x, y):
    pwr[0] += 1; yerlestir("power", "PWR_FLAG", f"#FLG{pwr[0]:03d}", "PWR_FLAG", x, y, {})
    if net == "GND":
        pwr[0] += 1; yerlestir("power", "GND", f"#PWR{pwr[0]:03d}", "GND", x, y, {})
    else:
        etiket.append(f'(label "{net}" (at {x:.2f} {y:.2f} 0) (fields_autoplaced yes) (effects (font (size 1.27 1.27)) (justify left bottom)) (uuid {U()}))')
def yazi(t, x, y, boy=2.0, kalin=True):
    metin.append(f'(text "{t}" (exclude_from_sim no) (at {x:.2f} {y:.2f} 0) (effects (font (size {boy} {boy}){" (bold yes)" if kalin else ""}) (justify left bottom)) (uuid {U()}))')

R06, R04, C06, C04, C08 = "Resistor_SMD:R_0603_1608Metric", "Resistor_SMD:R_0402_1005Metric", "Capacitor_SMD:C_0603_1608Metric", "Capacitor_SMD:C_0402_1005Metric", "Capacitor_SMD:C_0805_2012Metric"
def R(ref, deger, x, y, a, b, fp=R06, dnp=False): yerlestir("Device", "R", ref, deger, x, y, {"1": a, "2": b}, fp, dnp)
def C(ref, deger, x, y, a, b, fp=C06): yerlestir("Device", "C", ref, deger, x, y, {"1": a, "2": b}, fp)
def TP(ref, net, x, y): yerlestir("Connector", "TestPoint", ref, net, x, y, {"1": net}, "TestPoint:TestPoint_Pad_D1.5mm")
G = 2.54
def g(n): return n * G

# ======================= 1) USB-C girişi =======================
yazi("1) USB-C GIRISI - CC1/CC2 ADC ile okunur (kaynak 500 mA / 1,5 A / 3 A)", g(4), g(6))
usb = {"A1": "GND", "A12": "GND", "B1": "GND", "B12": "GND", "A4": "VBUS", "A9": "VBUS", "B4": "VBUS", "B9": "VBUS",
       "A5": "CC1", "B5": "CC2", "A6": "D+", "B6": "D+", "A7": "D-", "B7": "D-", "A8": None, "B8": None, "SH": "GND"}
yerlestir("Connector", "USB_C_Receptacle_USB2.0_16P", "J2", "USB_C_Receptacle_USB2.0_16P", g(12), g(24), usb, "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12")
R("R21", "5.1k", g(24), g(14), "GND", "CC1"); R("R22", "5.1k", g(28), g(14), "GND", "CC2")
R("R52", "1k", g(24), g(20), "CC1", "CC1_ADC"); R("R53", "1k", g(28), g(20), "CC2", "CC2_ADC")
yerlestir("Power_Protection", "USBLC6-2SC6", "U31", "USBLC6-2SC6", g(26), g(30), {"1": "D-", "2": "GND", "3": "D+", "4": "IO13", "5": "VBUS", "6": "IO12"}, "Package_TO_SOT_SMD:SOT-23-6")
C("C12", "2.2u", g(34), g(14), "VBUS", "GND")
R("R51", "100k", g(38), g(14), "VBUS", "GND", R04)
R("R49", "100k", g(34), g(22), "VBUS", "VBUS_SENSE", R04); R("R50", "100k", g(38), g(22), "VBUS_SENSE", "GND", R04)
C("C57", "100n", g(42), g(22), "VBUS_SENSE", "GND", C04)
bayrak("VBUS", g(44), g(12)); TP("TP1", "VBUS", g(46), g(16)); TP("TP2", "CC1", g(46), g(20)); TP("TP3", "CC2", g(46), g(24))

# ======================= 2) BQ25300 şarj =======================
yazi("2) BQ25300 - ICHG kademeli", g(54), g(6))
yazi("R29 tek 0,40 A | +Q7 0,75 A | +Q8 1,15 A | Q7+Q8 1,50 A (KICHG +/-10%)", g(54), g(8), 1.4, False)
bq = {"1": "VBUS", "2": "REGN", "3": "BQ_STAT", "4": "ICHG", "5": None, "6": "CHG_EN", "7": "BQ_TS", "8": None, "9": "VSET",
      "10": "batt+", "11": "GND", "12": "GND", "13": "SW", "14": "SW", "15": "BTST", "16": "PMID", "17": "GND"}
yerlestir("BQ25300RTER", "BQ25300RTER", "Z1", "BQ25300RTER", g(66), g(24), bq, "ssfsf:QFN50P300X300X80-17N-D", ek={"LCSC": "C2763848"})
C("C16", "10u", g(80), g(12), "PMID", "GND", C08); C("C14", "2.2u", g(84), g(12), "REGN", "GND")
C("C13", "47n", g(88), g(12), "BTST", "SW")
yerlestir("Device", "L", "L2", "2.2u", g(94), g(16), {"1": "SW", "2": "batt+"}, "fssffff:SRN4030HA2R2Y", ek={"MPN": "CKCS4030-2.2uH/M (Isat 4,4 A)"})
C("C15", "10u", g(100), g(12), "batt+", "GND", C08); C("C19", "10u", g(104), g(12), "batt+", "GND", C08)
R("R34", "10k", g(80), g(22), "VSET", "GND")
R("R66", "100k", g(84), g(22), "CHG_EN", "GND", R04)
R("R33", "1.5k", g(88), g(22), "BQ_STAT", "LED_K")
yerlestir("Device", "LED", "D7", "KIRMIZI", g(92), g(22), {"1": "LED_K", "2": "VBUS"}, "LED_SMD:LED_0603_1608Metric")
yerlestir("Device", "D_Schottky", "D12", "BAT54WS", g(100), g(26), {"1": "BQ_STAT", "2": "CHG_STAT"}, "Diode_SMD:D_SOD-323")
# ICHG kademeleri
yazi("ICHG = 40 000 / R  (A, ohm). R29 100k + R54 115k (Q7) + R55 53,6k (Q8) paralel = 26,8k -> 1,49 A", g(54), g(34), 1.4, False)
R("R29", "100k 1%", g(58), g(40), "ICHG", "GND")
R("R54", "115k 1%", g(66), g(40), "ICHG", "ICHG_A_D"); R("R55", "53.6k 1%", g(78), g(40), "ICHG", "ICHG_B_D")
yerlestir("Transistor_FET", "2N7002", "Q7", "2N7002", g(70), g(48), {"1": "ICHG_A", "2": "GND", "3": "ICHG_A_D"}, "Package_TO_SOT_SMD:SOT-23")
yerlestir("Transistor_FET", "2N7002", "Q8", "2N7002", g(82), g(48), {"1": "ICHG_B", "2": "GND", "3": "ICHG_B_D"}, "Package_TO_SOT_SMD:SOT-23")
R("R56", "100k", g(62), g(52), "ICHG_A", "GND", R04); R("R57", "100k", g(74), g(52), "ICHG_B", "GND", R04)
TP("TP4", "ICHG", g(90), g(40)); TP("TP5", "BQ_TS", g(90), g(44))
# NTC
yazi("NTC: pil uzerine yapistirilan 10k 103AT, J3 ile. TS bolucusu (R32/R31) datasheet'e gore DOGRULANMADI", g(54), g(58), 1.4, False)
R("R32", "10k", g(58), g(64), "REGN", "BQ_TS")
R("R31", "10k", g(66), g(64), "BQ_TS", "GND", dnp=True)
yerlestir("Connector_Generic", "Conn_01x02", "J3", "NTC 10k 103AT", g(76), g(64), {"1": "BQ_TS", "2": "GND"}, "Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical")

# ======================= 3) Pil girişi ve koruma =======================
yazi("3) PIL - M35A (maks. 1,7 A), JST-XH 3 A, DW01A koruma", g(4), g(70))
yerlestir("Connector_Generic", "Conn_01x02", "J1", "18650 JST-XH", g(10), g(80), {"1": "batt-", "2": "batt+"}, "Connector_JST:JST_XH_B2B-XH-A_1x02_P2.50mm_Vertical")
yerlestir("Battery_Management", "DW01A", "U32", "DW01A", g(24), g(84), {"1": "Q4_G", "2": "CS", "3": "Q3_G", "4": None, "5": "DW_VCC", "6": "batt-"}, "Package_TO_SOT_SMD:SOT-23-6")
R("R27", "100R", g(18), g(92), "DW_VCC", "batt+"); C("C11", "0.1u", g(22), g(96), "DW_VCC", "batt-")
R("R28", "1k", g(30), g(92), "CS", "GND")
yerlestir("Transistor_FET", "AO3400A", "Q3", "AO3400A", g(36), g(80), {"1": "Q3_G", "2": "GND", "3": "Q34_D"}, "Package_TO_SOT_SMD:SOT-23")
yerlestir("Transistor_FET", "AO3400A", "Q4", "AO3400A", g(44), g(80), {"1": "Q4_G", "2": "batt-", "3": "Q34_D"}, "Package_TO_SOT_SMD:SOT-23")
R("R47", "1M", g(36), g(92), "batt+", "VBAT_SENSE", R04); R("R48", "470k", g(40), g(92), "VBAT_SENSE", "GND", R04)
C("C56", "100n", g(44), g(92), "VBAT_SENSE", "GND", C04)
bayrak("batt+", g(10), g(100)); bayrak("batt-", g(16), g(100)); bayrak("DW_VCC", g(22), g(100)); TP("TP6", "batt+", g(48), g(88)); TP("TP7", "batt-", g(48), g(92))

# ======================= 4) Güç yolu ve 3,3 V =======================
yazi("4) GUC YOLU - USB varken D13, yokken Q5 (pil); RT9080 3,3 V", g(54), g(70))
yerlestir("Transistor_FET", "AO3401A", "Q5", "AO3401A", g(60), g(80), {"1": "VBUS", "2": "LDO_IN", "3": "batt+"}, "Package_TO_SOT_SMD:SOT-23")
yerlestir("Device", "D_Schottky", "D13", "B5819W", g(68), g(80), {"1": "LDO_IN", "2": "VBUS"}, "Diode_SMD:D_SOD-123")
C("C32", "2.2u", g(74), g(80), "LDO_IN", "GND"); C("C58", "1u", g(78), g(80), "LDO_IN", "GND")
yerlestir("AP2112K-3.3TRG1", "AP2112K-3.3TRG1", "U36", "RT9080-33GJ5", g(88), g(82), {"1": "LDO_IN", "2": "GND", "3": "LDO_IN", "5": "3.3v"}, "AP2112K_3_3TRG1:SOT95P285X140-5N")
C("C33", "2.2u", g(98), g(80), "3.3v", "GND"); C("C52", "2.2u", g(102), g(80), "3.3v", "GND", C04)
bayrak("LDO_IN", g(74), g(90)); bayrak("3.3v", g(98), g(90)); bayrak("GND", g(104), g(90)); TP("TP8", "3.3v", g(102), g(92))

# ======================= 5) CH585M =======================
yazi("5) CH585M - pin atamalari ana kartla ayni", g(112), g(6))
yazi("yeni: PA4/A0=CC1_ADC, PA5/A1=CC2_ADC, PB21=ICHG_A, PB20=ICHG_B, PB19=LED_DURUM", g(112), g(8), 1.4, False)
mcu = {str(n): None for n in range(1, 50)}
mcu.update({"1": "+1V3", "35": "+1V3", "2": "VSW", "3": "3.3v", "49": "GND", "33": "VINTA", "31": "XTAL32M_O", "32": "XTAL32M_I",
            "47": "XTAL32K_O", "48": "XTAL32K_I", "6": "VBAT_SENSE", "7": "VBUS_SENSE", "8": "CHG_STAT", "17": "CHG_EN",
            "11": "SWD_TCK", "12": "SWD_TIO", "13": "IO13", "14": "IO12", "25": "RST", "26": "BOOT",
            "36": "CC1_ADC", "37": "CC2_ADC", "27": "ICHG_A", "28": "ICHG_B", "29": "LED_DURUM"})
yerlestir("ch585", "CH585M_C42381469", "U1", "CH585M", g(142), g(36), mcu, "ch585:QFN-48_L5.0-W5.0-P0.35-TL-EP3.7-1", ek={"LCSC": "C42381469"})
# besleme ve iç regülatör
yerlestir("Device", "L", "L4", "10uH", g(114), g(66), {"1": "VSW", "2": "+1V3"}, "Inductor_SMD:L_0805_2012Metric")
C("C49", "4.7u", g(120), g(66), "+1V3", "GND", C04); C("C50", "0.1u", g(124), g(66), "+1V3", "GND", C04)
C("C51", "0.47u", g(128), g(66), "VINTA", "GND", C04)
C("C53", "0.1u", g(132), g(66), "3.3v", "GND", C04); C("C6", "0.1u", g(136), g(66), "3.3v", "GND"); C("C7", "0.1u", g(140), g(66), "3.3v", "GND")
# kristaller
yerlestir("macropad", "CJ13-320001210A20", "X2", "CJ13-320001210A20", g(116), g(78), {"1": "XTAL32M_I", "2": "GND", "3": "XTAL32M_O", "4": "GND"}, "macropad:OSC-SMD_4P-L3.2-W2.5-CJ13-320001210A20")
yerlestir("macropad", "CM8V-T1A-32.768KHZ-12.5PF-20PPM-TA-QA", "X1", "32.768kHz", g(128), g(78), {"1": "XTAL32K_I", "2": "XTAL32K_O"}, "macropad:CRYSTAL-SMD_L2.0-W1.2")
R("R58", "1k", g(138), g(78), "LED_DURUM", "LED2_A"); yerlestir("Device", "LED", "D14", "YESIL", g(144), g(78), {"1": "GND", "2": "LED2_A"}, "LED_SMD:LED_0603_1608Metric")
# reset, boot, SWD
C("C8", "0.1u", g(114), g(90), "RST", "GND")
yerlestir("Switch", "SW_Push", "SW3", "RESET", g(120), g(90), {"1": "GND", "2": "RST"}, "Button_Switch_SMD:SW_Push_1P1T_NO_CK_KMR2")
yerlestir("Switch", "SW_Push", "SW1", "BOOT", g(128), g(90), {"1": "GND", "2": "BOOT"}, "Button_Switch_SMD:SW_Push_1P1T_NO_CK_KMR2")
yerlestir("Connector_Generic", "Conn_01x05", "J4", "SWD", g(140), g(90), {"1": "3.3v", "2": "SWD_TIO", "3": "SWD_TCK", "4": "RST", "5": "GND"}, "Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical")
yazi("Firmware: acilista ICHG_A/B = 0 (0,40 A). CC: >1,23 V (3 A kaynak) -> ICHG_A+B = 1,5 A; 0,66-1,23 V (1,5 A kaynak) -> yalniz ICHG_B = 1,15 A; <0,66 V (USB 500/900 mA) -> 0,40 A. 0,75 A (ICHG_A) yedek/isi kademesi.", g(4), g(106), 1.4, False)
yazi("USB yokken CHG_EN'i HIGH yapma. CHG_STAT icin ic pull-up acik olmali. NTC/TS esikleri ve KICHG toleransi dogrulanmadi; 1,5 A'da en kotu 1,65 A < M35A 1,7 A.", g(4), g(109), 1.4, False)

# ======================= yaz =======================
lib = "\n".join(LIBS[k] for k in sorted(LIBS))
sch = f"""(kicad_sch (version 20250114) (generator "eeschema") (generator_version "9.0") (uuid {SHEET}) (paper "A3")
(title_block (title "1,5 A sarj deneme karti") (company "macropad v2") (comment 1 "BQ25300 + USB-C CC algilama + 18650 + CH585M"))
(lib_symbols
{lib}
)
{chr(10).join(metin)}
{chr(10).join(tel)}
{chr(10).join(etiket)}
{chr(10).join(nc)}
{chr(10).join(parca)}
(sheet_instances (path "/" (page "1")))
)
"""
os.makedirs(PRJ, exist_ok=True)
open(f"{PRJ}/{AD}.kicad_sch", "w", encoding="utf-8").write(sch)
pro = json.load(open(os.path.normpath(os.path.join(PRJ, "..", "kicad_v2", "macropad.kicad_pro"))))
pro["meta"]["filename"] = f"{AD}.kicad_pro"
pro.pop("sheets", None); pro.pop("text_variables", None)
json.dump(pro, open(f"{PRJ}/{AD}.kicad_pro", "w"), indent=2)
json.dump({"sheet": SHEET, "parcalar": ESLEME}, open(f"{PRJ}/uretici/esleme.json", "w"), indent=1, ensure_ascii=False)
print("parça", len(ESLEME), "etiket", len(etiket), "nc", len(nc), "sembol", len(LIBS))
