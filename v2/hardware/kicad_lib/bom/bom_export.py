#!/usr/bin/env python3
"""KiCad .kicad_sch -> Robotistan Pro BOM CSV.

usage: bom_export.py [SCH] [OUT_DIR]
  SCH      varsayilan: ./work/macropad.kicad_sch
  OUT_DIR  varsayilan: ../../production/eski_bom (bu betige gore)
Cikti: BOM_robotistan.csv  (LCSC kodu belli / onerilen satirlar)
       BOM_eksik_LCSC.csv  (LCSC yok ve oneri yok)
Kurallar:
 - gruplama: LCSC kodu; yoksa lcsc_db.json onerisi (Not = "onerilen: ..."); yoksa deger+footprint (eksik dosyasi)
 - "Adet" alani varsa o sembolun adedi (carpan) olur, yoksa 1
 - dnp=yes veya Value'da "DNP" olanlar ve in_bom=no olanlar (MX* vb.) BOM'a girmez
 - on_board=no ama in_bom=yes (BOM-only kablo/konnektor) girer
 - Turkce karakterler ASCII'ye cevrilir (Robotistan proje dosyasi kurali)
Basliklar Robotistan ornek BOM'u ile ayni: Comment, Designator, Footprint, RobotistanPro Part,
Manufacturer Part Number (MPN); ek: Adet, Not.
"""
import csv, json, os, re, sys, unicodedata
from collections import OrderedDict
from decimal import Decimal

HERE = os.path.dirname(os.path.abspath(__file__))
SCH = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "work", "macropad.kicad_sch")
OUTD = sys.argv[2] if len(sys.argv) > 2 else os.path.normpath(os.path.join(HERE, "..", "..", "production", "eski_bom"))
DB = json.load(open(os.path.join(HERE, "lcsc_db.json")))

TR = str.maketrans({"ı": "i", "İ": "I", "ş": "s", "Ş": "S", "ğ": "g", "Ğ": "G", "ç": "c", "Ç": "C", "ö": "o", "Ö": "O",
                    "ü": "u", "Ü": "U", "Ω": "R", "µ": "u", "±": "+-", "—": "-", "–": "-", "≥": ">="})


def asc(x):
    x = x.translate(TR)
    x = unicodedata.normalize("NFKD", x)
    return x.encode("ascii", "ignore").decode()


# ---------------------------------------------------------------- s-expr
def parse(s):
    toks = re.findall(r'"(?:\\.|[^"\\])*"|\(|\)|[^\s()"]+', s)
    st = [[]]
    for t in toks:
        if t == "(": st.append([])
        elif t == ")":
            x = st.pop(); st[-1].append(x)
        else: st[-1].append(t)
    return st[0]


def unq(t):
    return t[1:-1].replace('\\"', '"').replace("\\\\", "\\") if isinstance(t, str) and t.startswith('"') else t


def find(n, k): return [x for x in n if isinstance(x, list) and x and x[0] == k]


def yn(s, k, d="yes"):
    f = find(s, k)
    return f[0][1] if f else d


# ---------------------------------------------------------------- deger
MULT = {"p": Decimal("1e-12"), "n": Decimal("1e-9"), "u": Decimal("1e-6"), "m": Decimal("1e-3"),
        "k": Decimal("1e3"), "M": Decimal("1e6"), "": Decimal(1)}


def pval(v):
    v = v.replace("DNP", "").replace(",", ".").strip()
    m = re.match(r"^([\d.]+)\s*([pnumkKM]?)\s*[FRHΩ]*\w*$", v)
    if not m: return None
    return Decimal(m.group(1)) * MULT[m.group(2).replace("K", "k")]


def size_of(fp):
    m = re.search(r"(0201|0402|0603|0805|1206|1210)", fp)
    return m.group(1) if m else None


PASS = {}
for kind, size, val, code in DB["passives"]:
    PASS[(kind, size, pval(val))] = code


def propose(kind, val, fp, lib):
    if lib in ("Device:R", "Device:C"):
        k = lib[-1]
        pv, sz = pval(val), size_of(fp)
        c = PASS.get((k, sz, pv)) if pv is not None and sz else None
        if c: return c, "passif: deger+boyut eslesti; voltaj/tolerans semada belirtilmemis, dogrula"
    for rx, c, why in DB["suggest_footprint"]:
        if rx in fp: return c, why
    if val in DB["suggest_value"]:
        c, why = DB["suggest_value"][val]; return c, why
    return None, None


def pick(val, lib, fp):
    for rx, c in DB["value_rules"]:
        if re.search(rx, val): return c
    for k, c in DB["lib_rules"]:
        if k in lib: return c
    for k, c in DB["footprint_rules"]:
        if k in fp: return c
    return None


# ---------------------------------------------------------------- oku
def all_symbols(path, seen=None):
    """kok sema + hiyerarsik alt sayfalar (sheet -> Sheetfile), ozyinelemeli"""
    seen = seen if seen is not None else set()
    path = os.path.abspath(path)
    if path in seen: return []
    seen.add(path)
    tree = parse(open(path, encoding="utf-8").read())[0]
    out = list(find(tree, "symbol"))
    for sh in find(tree, "sheet"):
        props = {unq(q[1]): unq(q[2]) for q in find(sh, "property")}
        f = props.get("Sheetfile") or props.get("Sheet file")
        if f: out += all_symbols(os.path.join(os.path.dirname(path), f), seen)
    return out


rows = []
excluded = {"dnp": [], "in_bom_no": []}
for s in all_symbols(SCH):
    p = {unq(q[1]): unq(q[2]) for q in find(s, "property")}
    ref = p.get("Reference", "")
    if not ref or ref.startswith("#"): continue
    lib = unq(find(s, "lib_id")[0][1])
    val, fp = p.get("Value", ""), p.get("Footprint", "")
    if yn(s, "in_bom") == "no" or "TestPoint" in fp:  # test pedleri parca degil, sadece bakir
        excluded["in_bom_no"].append(ref); continue
    if yn(s, "dnp", "no") == "yes" or "DNP" in val:
        excluded["dnp"].append(ref); continue
    qty = int(float(p.get("Adet", "1") or 1))
    lc = p.get("LCSC") or p.get("LCSC Part") or p.get("JLCPCB") or ""
    lc = lc.strip()
    rows.append(dict(ref=ref, val=val, fp=fp.split(":")[-1], lib=lib, qty=qty, lc=lc,
                     mpn=p.get("MPN") or p.get("MP") or "", mfr=p.get("Manufacturer") or p.get("MF") or "",
                     fpfull=fp))

groups = OrderedDict()
for r in rows:
    code, note = r["lc"], ""
    if not code:
        code, note = propose(None, r["val"], r["fpfull"], r["lib"])
        if code: note = "onerilen: " + note
    if code:
        key = ("L", code, r["fp"] if note else "")
    else:
        key = ("M", r["val"], r["fp"])
    g = groups.setdefault(key, dict(code=code, note=note, refs=[], qty=0, val=r["val"], vals=[], fp=r["fp"], mpn=r["mpn"]))
    v = re.sub(r"\s+x\d+$", "", r["val"])
    if v not in g["vals"]: g["vals"].append(v)
    g["refs"].append(r["ref"]); g["qty"] += r["qty"]
    if not g["mpn"]: g["mpn"] = r["mpn"]


def refkey(x):
    m = re.match(r"([A-Za-z]+)(\d+)", x)
    return (m.group(1), int(m.group(2))) if m else (x, 0)


parts = DB["parts"]
main, eksik = [], []
for key, g in groups.items():
    g["refs"].sort(key=refkey)
    if g["code"]:
        info = parts.get(g["code"], {})
        mpn = info.get("mpn") or g["mpn"]
        note = g["note"]
        if not info and not note: note = "LCSC kodu semadan (lcsc_db.json'da dogrulama kaydi yok)"
        main.append(dict(Comment=" / ".join(g["vals"]), Designator=",".join(g["refs"]), Footprint=g["fp"],
                         **{"RobotistanPro Part": g["code"], "Manufacturer Part Number (MPN)": mpn},
                         Adet=g["qty"], Not=note))
    else:
        eksik.append(dict(Comment=" / ".join(g["vals"]), Designator=",".join(g["refs"]), Footprint=g["fp"], Adet=g["qty"],
                          Not="LCSC secilmeli" + (" (MPN: %s)" % g["mpn"] if g["mpn"] else "")))
main.sort(key=lambda r: (r["Not"].startswith("onerilen"), refkey(r["Designator"].split(",")[0])))
eksik.sort(key=lambda r: refkey(r["Designator"].split(",")[0]))


def write(path, fields, data):
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for r in data: w.writerow({k: asc(str(v)) for k, v in r.items()})


os.makedirs(OUTD, exist_ok=True)
F1 = ["Comment", "Designator", "Footprint", "RobotistanPro Part", "Manufacturer Part Number (MPN)", "Adet", "Not"]
F2 = ["Comment", "Designator", "Footprint", "Adet", "Not"]
write(os.path.join(OUTD, "BOM_robotistan.csv"), F1, main)
write(os.path.join(OUTD, "BOM_eksik_LCSC.csv"), F2, eksik)
kes = [r for r in main if not r["Not"].startswith("onerilen")]
ons = [r for r in main if r["Not"].startswith("onerilen")]
print("BOM_robotistan.csv: %d satir (kesin %d, onerilen %d), toplam adet %d" % (
    len(main), len(kes), len(ons), sum(r["Adet"] for r in main)))
print("BOM_eksik_LCSC.csv: %d satir, adet %d" % (len(eksik), sum(r["Adet"] for r in eksik)))
print("dislanan: DNP=%s ; in_bom=no: %d adet" % (",".join(sorted(excluded["dnp"], key=refkey)), len(excluded["in_bom_no"])))
