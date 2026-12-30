"""TÜBİTAK deney kartı şeması: XIAO ESP32-S3, 4 tuş (analog DRV5055A4 + dijital DRV5021A3), iki P-MOSFET hattı.
Bağlantılar pin uçlarındaki yerel net etiketleriyle; güç sembolleri pin uçlarında."""
import re, uuid, sys, os
sys.path.insert(0, os.path.dirname(__file__))
from sexp import sembol, blok
L = "/usr/share/kicad/symbols"
PRJ = os.path.abspath(os.path.join(os.path.dirname(__file__), "../kicad"))
AD = "deney4x4"
U = lambda: str(uuid.uuid4())

def ust_ogeler(b):
    """blok içindeki üst düzey (...) öğeleri sırayla döndür"""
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
        ebeveyn = m.group(1)
        p = sembol(f"{L}/{lib}.kicad_sym", ebeveyn)
        cocuk_ozellik = [e for e in ust_ogeler(s) if e.startswith('(property')]
        ogeler = [e for e in ust_ogeler(p) if not e.startswith('(property')]
        ogeler = [re.sub(r'\(symbol "%s_' % re.escape(ebeveyn), '(symbol "%s_' % ad, e) for e in ogeler]
        govde = cocuk_ozellik + ogeler
        s = f'(symbol "{ad}"\n' + "\n".join(govde) + ")"
    return s.replace(f'(symbol "{ad}"', f'(symbol "{lib}:{ad}"', 1)

def pinler(sym):
    out = {}
    for m in re.finditer(r'\(pin \w+ \w+\s*\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)', sym):
        rest = sym[m.end():m.end() + 500]
        no = re.search(r'\(number "([^"]*)"', rest).group(1)
        out[no] = (float(m.group(1)), float(m.group(2)), float(m.group(3)))
    return out

# --- XIAO ESP32-S3 (proje kütüphanesi) : sol 1..7 = D0..D6, sağ alttan üste 8..14 = D7,D8,D9,D10,3V3,GND,5V
def xiao_sembol():
    sol = [("1","D0"),("2","D1"),("3","D2"),("4","D3"),("5","D4"),("6","D5"),("7","D6")]
    sag = [("8","D7"),("9","D8"),("10","D9"),("11","D10"),("12","3V3"),("13","GND"),("14","5V")]
    tip = {"3V3":"power_out","GND":"power_in","5V":"power_out"}
    def pin(no, ad, x, y, a):
        return (f'(pin {tip.get(ad,"bidirectional")} line (at {x} {y} {a}) (length 2.54)'
                f' (name "{ad}" (effects (font (size 1.27 1.27)))) (number "{no}" (effects (font (size 1.27 1.27)))))')
    ps = [pin(no, ad, -12.7, 7.62 - 2.54*i, 0) for i, (no, ad) in enumerate(sol)]
    ps += [pin(no, ad, 12.7, -7.62 + 2.54*i, 180) for i, (no, ad) in enumerate(sag)]
    return ('(symbol "XIAO_ESP32S3" (pin_names (offset 1.016)) (exclude_from_sim no) (in_bom yes) (on_board yes)\n'
            '(property "Reference" "U" (at 0 11.43 0) (effects (font (size 1.27 1.27))))\n'
            '(property "Value" "XIAO_ESP32S3" (at 0 -11.43 0) (effects (font (size 1.27 1.27))))\n'
            '(property "Footprint" "Tubitak:XIAO_ESP32S3_Soket" (at 0 0 0) (hide yes) (effects (font (size 1.27 1.27))))\n'
            '(property "Datasheet" "https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/" (at 0 0 0) (hide yes) (effects (font (size 1.27 1.27))))\n'
            '(property "Description" "Seeed Studio XIAO ESP32-S3 (başlıkla takılır)" (at 0 0 0) (hide yes) (effects (font (size 1.27 1.27))))\n'
            '(symbol "XIAO_ESP32S3_0_1" (rectangle (start -10.16 10.16) (end 10.16 -10.16) (stroke (width 0.254) (type default)) (fill (type background))))\n'
            '(symbol "XIAO_ESP32S3_1_1"\n' + "\n".join(ps) + '))')

LIBS = {}
def kullan(lib, ad):
    k = f"{lib}:{ad}"
    if k not in LIBS:
        LIBS[k] = xiao_sembol().replace('(symbol "XIAO_ESP32S3"', '(symbol "Tubitak:XIAO_ESP32S3"', 1) if lib == "Tubitak" else duz_sembol(lib, ad)
    return k

SHEET = U()
parca, etiket, nc, metin, tel = [], [], [], [], []
# pin açısı: gövdeye doğru yön (lib koordinatı, y yukarı). Dış yön = tersi; şemada y aşağı.
DIS = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}   # şema koordinatında dışa birim vektör
ETK_ACI = {(-1, 0): (180, "right bottom"), (1, 0): (0, "left bottom"), (0, -1): (90, "left bottom"), (0, 1): (270, "right bottom")}
pwr_say = [0]
def oz(ad, deger, x, y, gizli=False):
    h = " (hide yes)" if gizli else ""
    return f'(property "{ad}" "{deger}" (at {x:.2f} {y:.2f} 0){h} (effects (font (size 1.27 1.27))))'

ESLEME = {}
def yerlestir(lib, ad, ref, deger, x, y, netler, fp="", dnp=False, gizli_deger=False):
    x, y = round(x / 1.27) * 1.27, round(y / 1.27) * 1.27
    lid = kullan(lib, ad)
    pp = pinler(LIBS[lid])
    su = U()
    if not fp and not ref.startswith('#'):   # boşsa kütüphanedeki varsayılan footprint
        m_ = re.search(r'\(property "Footprint" "([^"]*)"', LIBS[lid]); fp = m_.group(1) if m_ else ''
    bom = not ref.startswith(('#', 'H', 'TP'))
    if not ref.startswith('#'): ESLEME[ref] = dict(uuid=su, fp=fp or re.search(r'\(property "Footprint" "([^"]*)"', LIBS[lid]).group(1), deger=deger, dnp=dnp, netler={k: v for k, v in netler.items()})
    p = [f'(symbol (lib_id "{lid}") (at {x:.2f} {y:.2f} 0) (unit 1) (exclude_from_sim no) (in_bom {"yes" if bom else "no"}) (on_board {"no" if ref.startswith("#") else "yes"}) (dnp {"yes" if dnp else "no"}) (uuid {su})',
         oz("Reference", ref, x + 3.5, y - 3.5, ref.startswith("#")), oz("Value", deger, x + 3.5, y + 3.5, gizli_deger),
         oz("Footprint", fp, x, y, True), oz("Datasheet", "", x, y, True), oz("LCSC", "", x, y, True)]
    p += [f'(pin "{no}" (uuid {U()}))' for no in pp]
    p.append(f'(instances (project "{AD}" (path "/{SHEET}" (reference "{ref}") (unit 1)))))')
    parca.append("\n".join(p))
    for no, net in netler.items():
        px, py, pa = pp[no]; ax, ay = x + px, y - py
        if net is None:
            nc.append(f'(no_connect (at {ax:.2f} {ay:.2f}) (uuid {U()}))'); continue
        d = DIS[int(pa) % 360]
        uz = 5.08 if lib == "Tubitak" else 2.54
        bx, by = ax + d[0] * uz, ay + d[1] * uz          # kısa tel ucu
        tel.append(f'(wire (pts (xy {ax:.2f} {ay:.2f}) (xy {bx:.2f} {by:.2f})) (stroke (width 0) (type default)) (uuid {U()}))')
        if net in ("GND", "+3V3", "PWR_FLAG"):
            pwr_say[0] += 1
            yerlestir("power", net, f"#{'FLG' if net=='PWR_FLAG' else 'PWR'}{pwr_say[0]:02d}", net, bx, by, {}, gizli_deger=False)
        else:
            aci, jst = ETK_ACI[d]
            etiket.append(f'(label "{net}" (at {bx:.2f} {by:.2f} {aci}) (fields_autoplaced yes) (effects (font (size 1.27 1.27)) (justify {jst})) (uuid {U()}))')

def bayrak(net, x, y):   # PWR_FLAG + etiket aynı noktada
    x, y = round(x / 1.27) * 1.27, round(y / 1.27) * 1.27
    pwr_say[0] += 1
    yerlestir("power", "PWR_FLAG", f"#FLG{pwr_say[0]:02d}", "PWR_FLAG", x, y, {})
    etiket.append(f'(label "{net}" (at {x:.2f} {y:.2f} 0) (fields_autoplaced yes) (effects (font (size 1.27 1.27)) (justify left bottom)) (uuid {U()}))')

def yazi(t, x, y, boy=2.0):
    metin.append(f'(text "{t}" (exclude_from_sim no) (at {x:.2f} {y:.2f} 0) (effects (font (size {boy} {boy}) (bold yes)) (justify left bottom)) (uuid {U()}))')

R06, C06, R08 = "Resistor_SMD:R_0603_1608Metric", "Capacitor_SMD:C_0603_1608Metric", "Resistor_SMD:R_0805_2012Metric"
JP, TP, SOT = "Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical", "TestPoint:TestPoint_Pad_D1.5mm", "Package_TO_SOT_SMD:SOT-23"

# The switch footprint is mechanical, with no electrical contacts.
yazi('XIAO, GUÇ HATLARI VE OLÇUM', 20, 15)
yerlestir('Tubitak','XIAO_ESP32S3','U1','XIAO_ESP32S3',45,45,{str(i+1): n for i,n in enumerate(['S0','S1','S2','S3','DIG_OUT','ANA_EN_N','DIG_EN_N','ADC_CS','SCK','MISO','MOSI','+3V3','GND',None])})
for idx,name in enumerate(('ANA','DIG')):
 y=40+idx*55
 pre=f'{name}_SW'; mid=f'{name}_MEAS'; en=f'{name}_EN_N'
 yerlestir('Transistor_FET','AO3401A',f'Q{idx+1}','AO3401A',105,y,{'1':en,'2':'+3V3','3':pre},SOT)
 yerlestir('Device','R',f'R{idx+1}','100k',125,y,{'1':'+3V3','2':en},R06)
 yerlestir('Connector_Generic','Conn_01x02',f'JP{idx+1}','Ampermetre',150,y,{'1':pre,'2':mid},JP)
 yerlestir('Device','R',f'R{idx+3}','0R',170,y,{'1':pre,'2':mid},R06)
 if name=='DIG':
  yerlestir('Device','R','R5','10R',190,y,{'1':mid,'2':'VCC_DIG'},R06)
  for i,net in enumerate((mid,'VCC_DIG')): yerlestir('Connector','TestPoint',f'TP{i+1}',net,210+i*15,y-5,{'1':net},TP)
 else:
  # Jumper and bridge terminate directly at the analog rail.
  # Naming the node VCC_ANA avoids an additional component.
  for d in (ESLEME[f'JP{idx+1}']['netler'],ESLEME[f'R{idx+3}']['netler']):
   for k,v in d.items():
    if v==mid: d[k]='VCC_ANA'
  etiket[:]=[e.replace('"ANA_MEAS"','"VCC_ANA"') for e in etiket]
 yerlestir('Device','C',f'C{idx+1}','10uF',250,y,{'1':f'VCC_{name}','2':'GND'},C06)
 bayrak(f'VCC_{name}',270,y)
yerlestir('power','PWR_FLAG','#FLG999','PWR_FLAG',290,45,{})
yerlestir('power','GND','#PWR999','GND',290,45,{})
# mux pin numbering from CD74HC4067SM KiCad symbol / TI datasheet
for a,typ in enumerate(('ANA','DIG')):
 y=55+65*a
 nets={'1':'ADC_CH0' if typ=='ANA' else 'DIG_OUT','10':'S0','11':'S1','12':'GND','13':'S3','14':'S2','15':'GND','24':f'VCC_{typ}'}
 for n,p in enumerate([9,8,7,6,5,4,3,2,23,22,21,20,19,18,17,16]): nets[str(p)]=f'{typ}_K{n//4+1}{n%4+1}'
 yerlestir('74xx','CD74HC4067SM',f'U{a+2}','CD74HC4067SM',350,y,nets,'Package_SO:SSOP-24_5.3x8.2mm_P0.65mm')
 yerlestir('Device','C',f'C{a+3}','100nF',390,y,{'1':f'VCC_{typ}','2':'GND'},C06)
yerlestir('Analog_ADC','MCP3202','U4','MCP3202',450,55,{'1':'ADC_CS','2':'ADC_CH0','3':'ADC_CH1','4':'GND','5':'MOSI','6':'MISO','7':'SCK','8':'VCC_ANA'},'Package_SO:SOIC-8_3.9x4.9mm_P1.27mm')
yerlestir('Device','C','C5','100nF',485,55,{'1':'VCC_ANA','2':'GND'},C06)
yerlestir('Device','R','R6','10k',505,50,{'1':'VCC_ANA','2':'ADC_CH1'},R06)
yerlestir('Device','R','R7','10k',525,50,{'1':'ADC_CH1','2':'GND'},R06)
for s in range(1,5):
 for c in range(1,5):
  x=35+(c-1)*135; y=180+(s-1)*55; key=f'{s}{c}'
  yazi('K'+key,x-10,y-14,1.6)
  yerlestir('Sensor_Magnetic','DRV5055A4xDBZxQ1','UA'+key,'DRV5055A4',x,y,{'1':'VCC_ANA','2':'ANA_K'+key,'3':'GND'},SOT)
  yerlestir('Device','C','CA'+key,'100nF',x+18,y,{'1':'VCC_ANA','2':'GND'},C06)
  yerlestir('Device','C','CF'+key,'1nF',x+32,y,{'1':'ANA_K'+key,'2':'GND'},C06,dnp=True)
  yerlestir('Sensor_Magnetic','DRV5033AJxDBZ','UD'+key,'KTM1301TA-ST3',x+65,y,{'1':'VCC_DIG','2':'DIG_K'+key,'3':'GND'},SOT)
  yerlestir('Device','C','CD'+key,'100nF',x+83,y,{'1':'VCC_DIG','2':'GND'},C06)
  yerlestir('Mechanical','MountingHole','SW'+key,'Geon Raptor HE',x+105,y,{},'Tubitak:Hall_MX_Mechanical')
for i in range(4): yerlestir('Mechanical','MountingHole',f'H{i+1}','M3',40+i*30,440,{},'MountingHole:MountingHole_3.2mm_M3')
out=(f'(kicad_sch (version 20260306) (generator "eeschema") (generator_version "10.0") (uuid {SHEET}) (paper "A1")\n'
 '(title_block (title "4x4 Hall sensor test") (comment 1 "XIAO ESP32-S3, dual 16-channel mux"))\n'
 '(lib_symbols\n'+'\n'.join(LIBS.values())+')\n'+'\n'.join(metin+tel+etiket+nc+parca)+'\n(sheet_instances (path "/" (page "1")))\n(embedded_fonts no))\n')
open(f'{PRJ}/{AD}.kicad_sch','w').write(out)
import json
json.dump(dict(sheet=SHEET,parcalar=ESLEME),open(f'{PRJ}/.sema_esleme.json','w'),indent=1)
print('components',len(ESLEME))
