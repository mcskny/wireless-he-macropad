# CH585 emülatörü — nasıl kullanılır (29.11.2026)

## Kısaca ne
- **Emülatör** = CH585M çipinin bilgisayarda çalışan sanal hâli. Ayrı bir proje olarak yaşıyor ve sürekli güncelleniyor: **https://github.com/mcskny/ch585-emulator** (herkese açık, dal `main`, Rust crate `ch585-core`).
- **Kart simülatörü** (`v2/firmware/ch585/sim/`, crate `macropad-sim`) = bizim macropad kartımızın devre modeli (tuşlar, Hall sensörleri, LED'ler, pil, USB). Emülatörü kütüphane olarak kullanır ve içinde gerçek `klavye.elf` / `dongle.elf` çalıştırır.
- **WASM sürümü** (`v2/firmware/ch585/sim_wasm/`) = aynı simülatörün tarayıcıda çalışan hâli.

## Emülatör nereden geliyor
29.11.2026'dan beri **GitHub'dan çekiliyor**, yerel klasörden değil:
```toml
# v2/firmware/ch585/sim/Cargo.toml ve v2/firmware/ch585/sim_wasm/Cargo.toml
ch585-core = { git = "https://github.com/mcskny/ch585-emulator", branch = "main" }
```
- Hangi commit'in kullanıldığı `sim/Cargo.lock` ve `sim_wasm/Cargo.lock` içinde **sabitli** (şu an `0dc69b2`). Emülatör GitHub'da güncellense bile biz `emulator_guncelle.sh` çalıştırana kadar eski sürümde kalırız. Böylece emülatördeki bir değişiklik testlerimizi habersizce bozmaz.
- Yerel `ch585-emulator` klasörü artık **gerekmiyor**. Cargo emülatörü kendi önbelleğine indiriyor (`~/.cargo/git/`).

## Günlük kullanım
Depo kökünden çalıştırılır (gerekirse önce `source ~/.cargo/env`):

| Ne yapmak istiyorum | Komut |
|---|---|
| Emülatörün yeni sürümü var mı? | `v2/firmware/ch585/sim/emulator_guncelle.sh --kontrol` |
| **Emülatörü en son sürüme güncelle + test et** | `v2/firmware/ch585/sim/emulator_guncelle.sh` |
| Simülatör testleri | `cd v2/firmware/ch585/sim && cargo test --release --no-fail-fast -- --test-threads=1` |
| Canlı 3B kart simülatörü (tarayıcıda) | `cd v2/firmware/ch585/sim && cargo run --release --bin canli -- --rev 21 --port 8775` → tarayıcıda `http://127.0.0.1:8775` |
| WASM derlemesi | `cd v2/firmware/ch585/sim_wasm && cargo build --release --target wasm32-unknown-unknown` → `target/wasm32-unknown-unknown/release/macropad_sim_wasm.wasm` |

Önce `v2/firmware/ch585/` içinde firmware ELF'lerini derle (`make PROJE=klavye` vb.), çünkü simülatör `v2/firmware/ch585/build/` altındaki ELF'leri çalıştırıyor.

## Güncelleme sonrası test düşerse
1. Önce kimin hatası olduğuna bak: **çip davranışı** mı (emülatör), yoksa **kart modeli / firmware** mi (bizim taraf)?
2. Çip hatasıysa emülatör kaynağını **değiştirme**. `v2/firmware/ch585/EMULATOR_EKSIKLERI.md` dosyasına istek olarak yaz; emülatör kendi projesinde düzeltilir.
3. O arada eski sürüme dönmek için: `git checkout v2/firmware/ch585/sim/Cargo.lock v2/firmware/ch585/sim_wasm/Cargo.lock`
4. Testler geçtiyse güncellemeyi commit et (betik sonunda komutu yazar): `git add v2/firmware/ch585/sim*/Cargo.lock && git commit -m "Update ch585-emulator to <commit>"`.

## Emülatörün yerel (henüz GitHub'a gönderilmemiş) hâliyle denemek
Yalnız emülatör projesinde çalışırken gerekir. Dosya değiştirmeden, tek komutluk geçersiz kılma:
```bash
cd v2/firmware/ch585/sim && cargo test --release --config 'patch."https://github.com/mcskny/ch585-emulator".ch585-core.path="/path/to/ch585-emulator/crates/ch585-core"' -- --test-threads=1
```
Bu komut `Cargo.lock`'u yerel yola çevirir. **İş bitince geri al:** `git checkout v2/firmware/ch585/sim/Cargo.lock` (ya da `cargo fetch`). Geçersiz kılmayı Cargo.toml'a yazma, değişen lock'u commit etme. Asıl yol her zaman GitHub. `emulator_guncelle.sh` bu durumu fark edip lock'u kendisi düzeltir.

## Kurallar
- Emülatör kaynağı ayrı depoda tutulur. Çekirdek değişikliği isteği → `v2/firmware/ch585/EMULATOR_EKSIKLERI.md`.
- Kart modeli ve entegrasyon → bu klasör (`v2/firmware/ch585/sim/`).
- Emülatörü güncellemek bilinçli bir adımdır: `emulator_guncelle.sh` → testler.
- Ayrıntılı emülatör belgesi (CPU, çevre birimleri, BLE/RF, CLI): `ch585-emulator` deposunun README'si.
