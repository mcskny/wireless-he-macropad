#!/bin/bash
# 12 SK6812MINI (NEO1–NEO12) için 3D model: indirilen 5050 STEP'i 0,7 ölçekle (5,0 → 3,5 mm) footprint'lere
# yerleştirip KiCad'den yalnızca LED'leri GLB olarak dışa aktarır. Asıl PCB'ye dokunmaz (geçici kopya).
# Kullanım: ./led_glb.sh [STEP]   -> neopixel_ledler.glb
set -e
STEP="${1:-$HOME/Downloads/SK6812--3DModel-STEP-1.STEP}"
H=$(cd "$(dirname "$0")" && pwd)
K="$H/../../hardware/kicad_v2"
PY=/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3
D=$(mktemp -d)
[ "$STEP" = "$H/SK6812_5050.step" ] || cp "$STEP" "$H/SK6812_5050.step"
cp "$K"/macropad.kicad_pcb "$K"/macropad.kicad_pro "$K"/macropad.kicad_dru "$D"/
"$PY" "$H/../fusion_paketi/sadece_klavye.py" "$D/macropad.kicad_pcb" 2>&1 | grep -v -e assert -e "memory leak"
python3 "$H/led_model_ata.py" "$D/macropad.kicad_pcb" "$H/SK6812_5050.step"
cp "$K"/macropad.kicad_pro "$D"/
/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli pcb export glb --no-board-body --component-filter "NEO*" \
  --user-origin 68.604x163.03mm -f -o "$H/neopixel_ledler.glb" "$D/macropad.kicad_pcb" 2>&1 | grep -i -E "bulunamad|eklenemedi|error" | grep -v NSCocoa || true
rm -rf "$D"; ls -la "$H/neopixel_ledler.glb"
