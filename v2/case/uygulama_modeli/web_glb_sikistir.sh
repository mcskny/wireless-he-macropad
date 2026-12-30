#!/bin/bash
# Web Studio GLB'sini küçültür: aynı geometrileri tek kopyaya indirir (dedup, malzemeler ayrı kalır —
# uygulama renkleri malzeme adına göre veriyor) + Draco sıkıştırma (model3d.js DRACOLoader kullanıyor).
# Düğüm birleştirme (join/flatten/instance) YOK: uygulamaların düğüm adı sözleşmesi korunur.
# Kullanım: ./web_glb_sikistir.sh  -> v2/studio/assets/macropad.glb
set -e
H=$(cd "$(dirname "$0")" && pwd); OUT="$H/../../studio/assets/macropad.glb"; T=$(mktemp -d)
G="npx -y @gltf-transform/cli@4.1.1"
$G dedup --materials false "$H/macropad_v2.glb" "$T/a.glb"
$G draco "$T/a.glb" "$OUT"
rm -rf "$T"; ls -la "$OUT"
