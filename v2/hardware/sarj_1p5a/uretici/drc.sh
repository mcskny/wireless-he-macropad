#!/bin/zsh
cd "$(dirname "$0")/.."
O="${TMPDIR:-/tmp}/sarj_drc.json"
/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli pcb drc --schematic-parity --format json --severity-all -o $O sarj_1p5a.kicad_pcb >/dev/null 2>&1
python3 - $O <<'P'
import json,collections,sys
d=json.load(open(sys.argv[1]))
print("DRC:",dict(collections.Counter((v['severity'],v['type']) for v in d['violations'])))
print("bağlantısız",len(d['unconnected_items']),"parity",len(d['schematic_parity']),dict(collections.Counter(v['type'] for v in d['schematic_parity'])))
for v in d['violations']:
    if v['type'] in ('courtyards_overlap','clearance','shorting_items','solder_mask_bridge','copper_edge_clearance','holes_co_located','hole_clearance','silk_over_copper','silk_overlap','text_height','footprint_type_mismatch') and v['severity']=='error' or v['type'] in ('courtyards_overlap','copper_edge_clearance','shorting_items','hole_clearance'):
        print("  ",v['type'],[i['description'][:40] for i in v['items']])
for v in d['schematic_parity'][:10]: print("  P",v['description'][:90])
P
