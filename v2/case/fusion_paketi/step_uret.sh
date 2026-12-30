#!/bin/bash
# Asıl KiCad PCB'sinden sadece klavye kartının STEP'ini üretir (dongle/mouse bite silinir).
# Kullanım: ./step_uret.sh   -> klavye_karti.step
set -e
H=$(cd "$(dirname "$0")" && pwd)
K="$H/../../hardware/kicad_v2"
D=$(mktemp -d)
cp "$K"/macropad.kicad_pcb "$K"/macropad.kicad_pro "$K"/macropad.kicad_dru "$D"/
cp "$K"/*.STEP "$K"/*.step "$K"/*.stp "$D"/ 2>/dev/null || true   # ${KIPRJMOD} modelleri (USB-C vb.)
/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3 "$H/sadece_klavye.py" "$D/macropad.kicad_pcb" 2>&1 | grep -v -e assert -e "memory leak"
cp "$K"/macropad.kicad_pro "$D"/
/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli pcb export step --subst-models --user-origin 68.604x163.03mm -f -o "$H/klavye_karti.step" "$D/macropad.kicad_pcb" 2>&1 | grep "eklenemedi" || true
rm -rf "$D"; echo "tamam: $H/klavye_karti.step"
