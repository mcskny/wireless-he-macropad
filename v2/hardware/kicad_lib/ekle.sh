#!/bin/zsh
# LCSC parça numarasından KiCad sembol + footprint + 3D model ekler.
# Kullanım:  ./ekle.sh C42381469 [C55155770 ...]
# Hepsi tek kütüphaneye gider: macropad.kicad_sym, macropad.pretty, macropad.3dshapes
# KiCad'e bu kütüphaneyi BİR KEZ eklemen yeterli; sonraki parçalar otomatik görünür.

DIR="${0:A:h}"
TOOL="$DIR/.venv/bin/easyeda2kicad"
LIB="$DIR/macropad"
LOG="$DIR/parcalar.md"

if [[ $# -eq 0 ]]; then
  echo "Kullanım: ./ekle.sh <LCSC no> [<LCSC no> ...]   örn: ./ekle.sh C42381469"
  exit 1
fi

if [[ ! -x "$TOOL" ]]; then
  echo "easyeda2kicad bulunamadı. Kurmak için:"
  echo "  python3 -m venv \"$DIR/.venv\" && \"$DIR/.venv/bin/pip\" install easyeda2kicad"
  exit 1
fi

[[ -f "$LOG" ]] || printf "# Eklenen parçalar\n\n| LCSC | Footprint | Eklenme |\n|---|---|---|\n" > "$LOG"

for id in "$@"; do
  id="${id:u}"
  [[ "$id" == C* ]] || id="C$id"
  echo "==> $id ekleniyor..."
  out=$("$TOOL" --full --lcsc_id="$id" --output "$LIB" --overwrite 2>&1)
  echo "$out" | grep -E "Created|ERROR|WARNING|exists"
  fp=$(echo "$out" | sed -n 's/.*Footprint name: //p' | head -1)
  if [[ -n "$fp" ]]; then
    grep -qE "^\| *$id\b" "$LOG" || echo "| $id | $fp | $(date +%Y-%m-%d) |" >> "$LOG"
    echo "    tamam: macropad:$fp"
  else
    echo "    !! $id eklenemedi (numarayı kontrol et)"
  fi
done

echo
echo "KiCad'de bir kez ekle (sonra gerek yok):"
echo "  Sembol:    $LIB.kicad_sym"
echo "  Footprint: $LIB.pretty"
