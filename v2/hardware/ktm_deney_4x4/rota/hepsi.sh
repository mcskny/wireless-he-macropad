#!/bin/bash
# Tüm zincir: park → yerleşim → DSN → Freerouting 2.6 → aktarma (+onarım, GND döküm) → DRC özeti
set -e
D=$(cd "$(dirname "$0")/.." && pwd); K=$D/kicad; R=$D/rota
J=/usr/lib/jvm/java-25-openjdk-amd64/bin/java; FR=$HOME/araclar/freerouting-2.6.0.jar
cp $D/arsiv/deney4x4_park.kicad_pcb $K/deney4x4.kicad_pcb
( cd $D && /usr/bin/python3 sema/yerlesim.py ) 2>&1 | grep -v "memory leak" | head -1
cp $K/deney4x4.kicad_pcb $D/arsiv/deney4x4_rota_oncesi.kicad_pcb
/usr/bin/python3 -c "import pcbnew;b=pcbnew.LoadBoard('$K/deney4x4.kicad_pcb');pcbnew.ExportSpecctraDSN(b,'$R/kart.dsn')" 2>/dev/null
$J -jar $FR -de $R/kart.dsn -do $R/kart.ses -mp 100 -mt 8 --gui.enabled=false > $R/fr.log 2>&1
grep -o "incomplete connections: [0-9]*, clearance violations: [0-9]*" $R/fr.log | tail -1
( cd $K && /usr/bin/python3 ../rota/aktar.py ../arsiv/deney4x4_rota_oncesi.kicad_pcb ../rota/kart.ses deney4x4.kicad_pcb ${GENIS:-0.15} ) 2>&1 | grep -v "memory leak" | tail -2
kicad-cli pcb drc --schematic-parity --severity-all --format json -o $R/drc.json $K/deney4x4.kicad_pcb > /dev/null 2>&1
python3 - $R/drc.json <<'PY'
import json,sys,collections;d=json.load(open(sys.argv[1]))
print(dict(collections.Counter((v['severity'],v['type']) for v in d['violations'])));print('bağlantısız',len(d['unconnected_items']),'parity',len(d['schematic_parity']))
for v in [v for v in d['violations'] if v['severity']=='error'][:8]: print(' ',v['type'],[(i['description'][:50],round(i['pos']['x'],2),round(i['pos']['y'],2)) for i in v['items']])
PY
