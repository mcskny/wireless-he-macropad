#!/bin/bash
# Kartta 3D modeli eksik parçalar (dosya yolu bulunamayan ya da modeli hiç olmayan) için GLB üretir.
# Geçici PCB kopyasında bu parçalara model atanır (parca_model_ata.py), yalnız onlar dışa aktarılır.
# Asıl PCB'ye dokunmaz. Kullanım: ./parca_glb.sh  -> eksik_parcalar.glb
set -e
H=$(cd "$(dirname "$0")" && pwd)
K="$H/../../hardware/kicad_v2"
PY=/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3
D=$(mktemp -d)
cp "$K"/macropad.kicad_pcb "$K"/macropad.kicad_pro "$K"/macropad.kicad_dru "$D"/
"$PY" "$H/../fusion_paketi/sadece_klavye.py" "$D/macropad.kicad_pcb" 2>&1 | grep -v -e assert -e "memory leak"
python3 "$H/parca_model_ata.py" "$D/macropad.kicad_pcb"
cp "$K"/macropad.kicad_pro "$D"/
REFS=$(python3 "$H/parca_model_ata.py" --refs)
/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli pcb export glb --no-board-body --component-filter "$REFS" \
  --user-origin 68.604x163.03mm -f -o "$H/eksik_parcalar.glb" "$D/macropad.kicad_pcb" 2>&1 | grep -i -E "bulunamad|eklenemedi|error" | grep -v NSCocoa || true
rm -rf "$D"; ls -la "$H/eksik_parcalar.glb"
