"""Geçici PCB kopyasında SK6812MINI 3D model yolunu indirilen STEP ile değiştirir, ölçeği 0,7 yapar."""
import re, sys
p, step = sys.argv[1], sys.argv[2]
s = open(p, encoding="utf-8").read()
pat = re.compile(
    r'\(model "\$\{KICAD10_3DMODEL_DIR\}/LED_SMD\.3dshapes/LED_SK6812MINI_PLCC4_3\.5x3\.5mm_P1\.75mm\.step"'
    r'(\s*\(offset\s*\(xyz [^)]*\)\s*\)\s*\(scale\s*)\(xyz 1 1 1\)')
s, n = pat.subn(lambda m: f'(model "{step}"' + m.group(1) + "(xyz 0.7 0.7 0.7)", s)
open(p, "w", encoding="utf-8").write(s)
print("LED modeli atandi:", n)
