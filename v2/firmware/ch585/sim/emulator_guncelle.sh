#!/bin/bash
# CH585 emülatörünü (github.com/mcskny/ch585-emulator, dal main) en son sürüme günceller,
# sonra macropad-sim testlerini ve WASM derlemesini çalıştırır.
# Kullanım:  v2/firmware/ch585/sim/emulator_guncelle.sh          (güncelle + test)
#            v2/firmware/ch585/sim/emulator_guncelle.sh --kontrol (yalnız: yeni sürüm var mı?)
set -euo pipefail
cd "$(dirname "$0")/.."   # v2/firmware/ch585
[ -f ~/.cargo/env ] && source ~/.cargo/env
URL=https://github.com/mcskny/ch585-emulator
# Lock yerel yola çevrilmişse (geçersiz kılma kullanıldıysa) GitHub kaynağına geri al
for d in sim sim_wasm; do grep -q 'ch585-emulator?branch=main#' $d/Cargo.lock || (cd $d && cargo fetch -q); done
simdiki=$(grep -o 'ch585-emulator?branch=main#[0-9a-f]*' sim/Cargo.lock | cut -d'#' -f2 | cut -c1-7)
son=$(git ls-remote "$URL" refs/heads/main | cut -c1-7)
echo "Kullanılan emülatör: $simdiki   GitHub'daki son: $son"
if [ "$simdiki" = "$son" ]; then echo "Zaten güncel."; [ "${1:-}" = "--kontrol" ] && exit 0; fi
[ "${1:-}" = "--kontrol" ] && { echo "Yeni sürüm var. Güncellemek için betiği seçeneksiz çalıştır."; exit 0; }
(cd sim && cargo update -p ch585-core)
(cd sim_wasm && cargo update -p ch585-core)
echo "== macropad-sim testleri"
(cd sim && cargo test --release --no-fail-fast -- --test-threads=1 2>&1 | grep -E '^test result|FAILED|panicked|^error' || true)
echo "== WASM derlemesi"
(cd sim_wasm && cargo build --release --target wasm32-unknown-unknown 2>&1 | tail -2)
echo "Bitti. Testler geçtiyse commit et: git add v2/firmware/ch585/sim*/Cargo.lock && git commit -m 'Update ch585-emulator to $son'"
echo "Bir test düştüyse: emülatör hatası mı, kart modeli mi? Çip hatasını v2/firmware/ch585/EMULATOR_EKSIKLERI.md'ye yaz; geri dönmek için: git checkout v2/firmware/ch585/sim*/Cargo.lock"
