#!/usr/bin/env python3
"""base.kicad_sch -> work/macropad.kicad_sch : LCSC alanlari + SIPARIS/KABLO BOM-only blogu.

usage: bom_apply.py [IN] [OUT]     (IN varsayilan: ./base.kicad_sch, OUT: ./work/macropad.kicad_sch)
Tekrar calistirilabilir: her zaman IN'den baslar; IN'de zaten LCSC alani varsa yeniden yazar (idempotent).
Kurallar lcsc_db.json icinde (value_rules / lib_rules / footprint_rules).
Yalnizca metin ekleme/yeniden adlandirma yapar; baglanti (wire/label/pin) degismez.
"""
import json, os, re, sys, uuid

HERE = os.path.dirname(os.path.abspath(__file__))
IN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "base.kicad_sch")
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "work", "macropad.kicad_sch")
DB = json.load(open(os.path.join(HERE, "lcsc_db.json")))
NS = uuid.UUID("b0a00000-0000-4000-8000-000000b0a000")


def U(k): return str(uuid.uuid5(NS, k))


# BOM-only kalemler: (ref, aciklama, LCSC, MPN, adet)
BOM_ITEMS = [
    ("BOM1", "JST SH 5P kablo 200 mm tek uclu", "C19184204", "SH1.0-5P-200-D-A", 1),
    ("BOM2", "JST SHR-05V-S-B housing", "C268102", "SHR-05V-S-B", 2),
    ("BOM3", "JST SSH-003T-P0.2-H crimp terminal", "C263995", "SSH-003T-P0.2-H", 10),
]
BLOCK = (15.24, 490.0, 125.0, 552.0)  # x1,y1,x2,y2 (bos alan, sayfa altinda)
TITLE = "SİPARİŞ / KABLO (yalnızca BOM)"

s = open(IN, encoding="utf-8").read()


def match_close(t, i):
    """t[i]=='(' -> kapanan ')' indeksi (string'lere duyarli)"""
    d = 0; j = i; n = len(t); instr = False
    while j < n:
        c = t[j]
        if instr:
            if c == "\\": j += 1
            elif c == '"': instr = False
        else:
            if c == '"': instr = True
            elif c == "(": d += 1
            elif c == ")":
                d -= 1
                if d == 0: return j
        j += 1
    raise ValueError


def props_of(blk):
    out = {}
    for m in re.finditer(r'\n\t\t\(property "((?:[^"\\]|\\.)*)" "((?:[^"\\]|\\.)*)"', blk):
        out[m.group(1)] = m.group(2)
    return out


def pick_lcsc(p, blk):
    val, fp = p.get("Value", ""), p.get("Footprint", "")
    lib = re.search(r'\(lib_id "([^"]*)"', blk).group(1)
    for rx, c in DB["value_rules"]:
        if re.search(rx, val): return c
    for k, c in DB["lib_rules"]:
        if k in lib: return c
    for k, c in DB["footprint_rules"]:
        if k in fp: return c
    return None


def prop_text(name, val, x, y):
    return (f'\t\t(property "{name}" "{val}"\n\t\t\t(at {x} {y} 0)\n\t\t\t(hide yes)\n\t\t\t(show_name no)\n'
            f'\t\t\t(do_not_autoplace no)\n\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size 1.27 1.27)\n\t\t\t\t)\n\t\t\t)\n\t\t)\n')


# ---- lib_symbols sonu
ls0 = s.index("(lib_symbols")
ls1 = match_close(s, ls0)
body0 = ls1 + 1

log = []
out = [s[:body0]]
pos = body0
for m in re.finditer(r'\n\t\(symbol\n\t\t\(lib_(?:id|name)', s[body0:]):
    st = body0 + m.start() + 1
    if st < pos: continue
    en = match_close(s, st) + 1
    blk = s[st:en]
    p = props_of(blk)
    ref = p.get("Reference", "")
    if ref.startswith("#") or ref.startswith("BOM"):
        continue
    code = pick_lcsc(p, blk)
    old = p.get("LCSC") or p.get("LCSC Part") or p.get("JLCPCB") or p.get("JLCPCB Part #")
    final = code or old
    new = blk
    # mevcut LCSC benzeri alanlari sil
    for k in ("LCSC", "LCSC Part", "JLCPCB", "JLCPCB Part #"):
        new = re.sub(r'\n\t\t\(property "%s" "[^"]*"\n(?:\t\t\t.*\n)*?\t\t\)(?=\n)' % re.escape(k), "", new)
    if final:
        at = re.search(r'\n\t\t\(at ([-\d.]+) ([-\d.]+)', new)
        ins = prop_text("LCSC", final, at.group(1), at.group(2)).rstrip("\n")
        # ilk (pin / instances) oncesine ekle
        mm = re.search(r'\n\t\t\((?:pin "|instances)', new)
        new = new[:mm.start()] + "\n" + ins + new[mm.start():]
        if old and old != final: log.append(f"{ref}: LCSC {old} -> {final} (kural)")
        elif not old: log.append(f"{ref}: LCSC {final} eklendi")
    out.append(s[pos:st]); out.append(new); pos = en
out.append(s[pos:])
s = "".join(out)

# ---- BOM-only lib symbol + instance
root_uuid = re.search(r'^\t\(uuid "([^"]+)"', s, re.M).group(1)
proj = re.search(r'\(project "([^"]+)"', s).group(1)
LIBID = "BOM_Only:BOM_Item"


def lp(name, val, x, y, hide=True, size=1.27, extra=""):
    return (f'\t\t\t(property "{name}" "{val}"\n\t\t\t\t(at {x} {y} 0)\n{extra}\t\t\t\t(show_name no)\n\t\t\t\t(do_not_autoplace no)\n'
            + ('\t\t\t\t(hide yes)\n' if hide else '') +
            f'\t\t\t\t(effects\n\t\t\t\t\t(font\n\t\t\t\t\t\t(size {size} {size})\n\t\t\t\t\t)\n\t\t\t\t)\n\t\t\t)\n')


libsym = ('\t\t(symbol "%s"\n\t\t\t(exclude_from_sim yes)\n\t\t\t(in_bom yes)\n\t\t\t(on_board no)\n\t\t\t(in_pos_files no)\n'
          '\t\t\t(duplicate_pin_numbers_are_jumpers no)\n' % LIBID
          + lp("Reference", "BOM", -38.1, 0, hide=False)
          + lp("Value", "BOM_Item", 0, 0, hide=False)
          + lp("Footprint", "", 0, 0) + lp("Datasheet", "", 0, 0)
          + lp("Description", "Yalnizca BOM kalemi (karta konmaz)", 0, 0)
          + '\t\t\t(symbol "BOM_Item_0_1"\n\t\t\t\t(rectangle\n\t\t\t\t\t(start -40.64 3.81)\n\t\t\t\t\t(end 40.64 -3.81)\n'
            '\t\t\t\t\t(stroke\n\t\t\t\t\t\t(width 0.254)\n\t\t\t\t\t\t(type default)\n\t\t\t\t\t)\n'
            '\t\t\t\t\t(fill\n\t\t\t\t\t\t(type none)\n\t\t\t\t\t)\n\t\t\t\t)\n\t\t\t)\n'
          + '\t\t\t(embedded_fonts no)\n\t\t)\n')
if f'(symbol "{LIBID}"' not in s:
    k = match_close(s, s.index("(lib_symbols"))
    # ')' ' den once bir satir basi
    k = s.rindex("\n", 0, k) + 1
    s = s[:k] + libsym + s[k:]

x1, y1, x2, y2 = BLOCK
cx = (x1 + x2) / 2
add = []
add.append(f'\t(rectangle\n\t\t(start {x1} {y1})\n\t\t(end {x2} {y2})\n\t\t(stroke\n\t\t\t(width 0.2)\n\t\t\t(type dash)\n\t\t)\n'
           f'\t\t(fill\n\t\t\t(type none)\n\t\t)\n\t\t(uuid "{U("rect")}")\n\t)\n')
add.append(f'\t(text "{TITLE}"\n\t\t(exclude_from_sim no)\n\t\t(at {x1 + 2.54} {y1 + 2.54} 0)\n\t\t(effects\n\t\t\t(font\n\t\t\t\t(size 2.54 2.54)\n\t\t\t\t(bold yes)\n\t\t\t)\n'
           f'\t\t\t(justify left top)\n\t\t)\n\t\t(uuid "{U("title")}")\n\t)\n')
add.append(f'\t(text "Adet alani BOM disa aktarimda carpan olarak kullanilir (bom_export.py)."\n\t\t(exclude_from_sim no)\n\t\t(at {x1 + 2.54} {y2 - 2.54} 0)\n\t\t(effects\n\t\t\t(font\n\t\t\t\t(size 1.27 1.27)\n\t\t\t)\n'
           f'\t\t\t(justify left bottom)\n\t\t)\n\t\t(uuid "{U("note")}")\n\t)\n')


def ip(name, val, x, y, hide=True, size=1.27):
    return (f'\t\t(property "{name}" "{val}"\n\t\t\t(at {x} {y} 0)\n\t\t\t(show_name no)\n\t\t\t(do_not_autoplace no)\n'
            + ('\t\t\t(hide yes)\n' if hide else '') +
            f'\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size {size} {size})\n\t\t\t\t)\n\t\t\t)\n\t\t)\n')


for i, (ref, desc, lc, mpn, qty) in enumerate(BOM_ITEMS):
    y = round(y1 + 18 + i * 12.7, 2)
    add.append('\t(symbol\n\t\t(lib_id "%s")\n\t\t(at %s %s 0)\n\t\t(unit 1)\n\t\t(body_style 1)\n\t\t(exclude_from_sim yes)\n'
               '\t\t(in_bom yes)\n\t\t(on_board no)\n\t\t(in_pos_files no)\n\t\t(dnp no)\n\t\t(uuid "%s")\n'
               % (LIBID, cx, y, U("sym" + ref))
               + ip("Reference", ref, round(cx - 38.1, 2), y, hide=False)
               + ip("Value", f"{desc}  x{qty}", cx, y, hide=False)
               + ip("Footprint", "", cx, y) + ip("Datasheet", "", cx, y)
               + ip("Description", "Yalnizca BOM kalemi", cx, y)
               + ip("LCSC", lc, cx, y) + ip("MPN", mpn, cx, y) + ip("Adet", str(qty), cx, y)
               + '\t\t(instances\n\t\t\t(project "%s"\n\t\t\t\t(path "/%s"\n\t\t\t\t\t(reference "%s")\n\t\t\t\t\t(unit 1)\n\t\t\t\t)\n\t\t\t)\n\t\t)\n\t)\n'
               % (proj, root_uuid, ref))
    log.append(f"{ref}: BOM-only {lc} x{qty}")
k = s.index("\n\t(sheet_instances") + 1
# onceki calistirmadan kalan blogu temizlemeye gerek yok: IN her zaman temiz base
if U("rect") not in s:
    s = s[:k] + "".join(add) + s[k:]
open(OUT, "w", encoding="utf-8").write(s)
print("\n".join(log))
print("yazildi:", OUT)
