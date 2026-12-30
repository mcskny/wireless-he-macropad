#!/bin/bash
# Plaka köpüğü + pil köpüğü: KiCad'den parça konumlarını alır (geçici kopya), DXF + 3D için JSON üretir.
# Kullanım: v2/case/kopuk/kopuk_uret.sh
set -e
H=$(cd "$(dirname "$0")" && pwd)
K="$H/../../hardware/kicad_v2"
PY=/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3
D=$(mktemp -d)
cp "$K"/macropad.kicad_pcb "$K"/macropad.kicad_pro "$K"/macropad.kicad_dru "$D"/
"$PY" "$H/../fusion_paketi/sadece_klavye.py" "$D/macropad.kicad_pcb" 2>&1 | grep -v -e assert -e "memory leak"
"$PY" "$H/parca_konum.py" "$D/macropad.kicad_pcb" "$H/parcalar.json" 2>&1 | grep -v -e assert -e "memory leak"
rm -rf "$D"
"$H/../.venv/bin/python" "$H/kopuk_dxf.py"
