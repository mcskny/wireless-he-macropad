# CH585M USBHS IAP / Bootloader Tasarım Planı (Adım 22)

> **Durum:** Tasarım belgesi (kod yazılmadı). Donanım üzerinde test edilmemiş süreler, hızlar ve gözlemler `doğrulanmadı` olarak işaretlenmiştir.
> **Revizyon 24.11 (Sonnet Ö6–Ö9, K-20..K-22):** komut kodları `0x16/0x96`, bootloader PID'leri ayrıldı, DataFlash `0x6000` A/B imaj durumu + ayrı `enter_iap_req` sayfası + fail-closed, imaj başlığı + `board_id`, 2–3 s kurtarma penceresi, adres/ofset ve BLE_SNV düzeltmeleri.
> **Adres terimi:** *Fiziksel/CPU adresi* = bellek haritasındaki adres (Code Flash `0x00000000..0x0006FFFF`, DataFlash `0x00070000..0x00077FFF`). *DataFlash ofseti* = `EEPROM_*` / `FLASH_ROM_*` API'sine verilen `0x0000..0x7FFF` değeri. Tablolarda ikisi ayrı sütunda yazılır; kodda karıştırılmamalıdır (doğrulanmadı: `FLASH_ROM_*` API'sinin Code Flash için ofset mi fiziksel adres mi beklediği SDK örnekleriyle donanımda sınanmalı).
> **Hedef donanım:** Klavye kartı (`U1 = CH585M`) ve USB Dongle (`U40 = CH585M`).

---

## 1. SDK `USBHS_IAP` ve `OnlyUpdateApp_*` İnceleme Bulguları

`v2/firmware/ch585/sdk/EVT/EXAM/IAP/USBHS_IAP/` ve `BLE/OnlyUpdateApp_*` örneklerinden doğrudan doğrulanan değerler:

| Özellik | SDK `USBHS_IAP` Değeri | Kaynak Dosya | Macropad v2 İçin Değerlendirme |
|---|---|---|---|
| Bootloader Flash aralığı | `ORIGIN = 0x00000000, LENGTH = 4K` | `USBHS_IAP/Ld/Link.ld` | Ek güvenlikler (CRC-32, 2–3 s kurtarma penceresi, DataFlash A/B durum) için **8 KB (`0x2000`)** önerilir. |
| Uygulama başlangıç adresi | `APP_CODE_START_ADDR = 0x00001000` | `USBHS_IAP/src/iap.h` | 8 KB bootloader ile **`0x00002000`** olur. |
| Uygulama bitiş adresi | `APP_CODE_END_ADDR = 0x00070000` | `USBHS_IAP/src/iap.h` | CH585M 448 KB Code Flash sonu (`0x0006FFFF`). |
| DataFlash bayrak adresi | `IAP_FLAG_DATAFLASH_ADD = 0` | `USBHS_IAP/src/iap.h` | **ÇAKIŞIR!** Bizde `0x0000..0x1FFF` `flash_cfg` Slot A/B'dir. **`0x6000`** kullanılmalı. |
| Buton kontrolü (`USE_EEPROM_FLAG=0`) | `PB4` (pull-up, LOW = IAP) | `USBHS_IAP/src/Main.c` | **ÇAKIŞIR!** Klavyede `PB4` = `DIG_EN_N` (Q6 gate). Klavyede `PB22` (`SW1`) kullanılmalı. |
| USB VID / PID | `0x1A86` / `0x5537` | `USBHS_IAP/src/usb_desc.h` | Uygulama PID'sinden (`0x1A86:0xFE10`) farklıdır; karışmaz. |
| USB arayüz sınıfı | Vendor Bulk (`0xFF/0x80/0x55`), EP2 64 B | `USBHS_IAP/src/iap.c` | WebHID ile açılamaz; Web Studio için **HID Vendor (64 B)** veya **WebUSB + WCID** gerekir. |
| Sistem saati | `62.4 MHz` HSI+PLL (`mySetSysClock`) | `USBHS_IAP/src/Main.c` | Polling modu (`R8_USB2_INT_EN = 0`), `__HIGH_CODE` RAM döngüsü. |
| Zaman aşımı | `g_tcnt > 3000000` (~60 sn) → `jumpApp()` | `USBHS_IAP/src/Main.c` | Dongle'da kurtarma penceresi için koşullu **2–3 s** bekleme eklenmelidir (bkz. 3.2; normal açılışta bekleme yok). |
| BLE SNV adresi | SDK varsayılanı `0x77000 - FLASH_ROM_MAX_SIZE` = ofset `0x7000` (4 KB) | `BLE/HAL/include/CONFIG.h` | **Projede farklı:** `klavye/CONFIG.h:20,91-99` → `BLE_SNV_ADDR = 0x77E00 - FLASH_ROM_MAX_SIZE` = ofset `0x7E00..0x7FFF` (512 B, `BLOCK 256 × NUM 2`). `0x7000..0x7FFF` bölgesi rezerve kalır (üst küme); `0x7000..0x7DFF` BLE tarafından kullanılmaz ama IAP/uygulama da yazmaz. |

### SDK `USBHS_IAP` Kodundaki Bilinen Riskler / Hatalar
1. **Tampon Taşması (`iap.c:615-616`):** `USBHS_EP2_Tx_Buf` boyutu `DEF_USB_EP2_HS_SIZE = 64` (`[0..63]`) olduğu hâlde `myDevEP2_IN_Deal()` içinde `USBHS_EP2_Tx_Buf[64]` ve `[65]` indislerine yazılıyor. Özel bootloader yazılırken mutlaka düzeltilmelidir.
2. **Konfigürasyon Tanımlayıcı Ezilmesi (`iap.c:186-187`):** FS/HS kontrolünden sonra `pUSBHS_Descr = MyCfgDescr;` tekrar atanıyor.
3. **Doğrulamasız Zıplama (`iap.c:592`):** `CMD_IAP_END` CRC-32 veya imaj bütünlüğü kontrolü yapmadan doğrudan `jumpApp()` çağırıyor.
4. **Tam Alan Silme (`iap.c:568`):** `CMD_IAP_ERASE` her seferinde `0x1000..0x70000` (444 KB) tamamını siliyor; elektrik kesintisinde imaj tamamen gider. Yalnız gereken 4 KB bloklar silinmeli veya imaj başlığı silme öncesi geçersiz kılınmalıdır.

---

## 2. CH585M Bellek Haritası (448 KB Code Flash + 32 KB DataFlash)

### 2.1 Code Flash (`0x00000000 .. 0x0006FFFF`, 448 KB)

Silme birimi `EEPROM_BLOCK_SIZE = 4096 B` (4 KB), yazma birimi en az 4 B (önerilen 256 B sayfa).

```
0x00000000 ┌──────────────────────────────────────────────────────────┐
           │  USBHS IAP Bootloader (8 KB = 2 × 4 KB blok)             │
           │  0x00000000 .. 0x00001FFF                                │
           │  • Kendi vektör tablosu (RAM'e kopyalanır)               │
           │  • Korunur: CMD_IAP_ERASE / PROM bu alana YAZAMAZ        │
0x00002000 ├──────────────────────────────────────────────────────────┤
           │  Uygulama (APP) Alanı (440 KB = 110 × 4 KB blok)         │
           │  0x00002000 .. 0x0006FFFF                                │
           │  • 0x00002000: .init (_start -> j handle_reset)          │
           │  • .highcode_init (RAM'e kopyalanan .vector dahil)       │
           │  • .highcode, .text, .rodata, .data LMA                  │
           │  • 0x00002000..0x0000203F: imaj başlığı (bkz. 2.4)       │
0x00070000 └──────────────────────────────────────────────────────────┘
```

> **Not (4 KB vs 8 KB):** SDK örneği 4 KB (`0x1000`) kullanır; ancak CRC-32 hesaplama, DataFlash A/B durum yönetimi, kurtarma penceresi ve HID tanımlayıcıları eklendiğinde 4 KB sınırı dar kalabilir. `8 KB` (`0x2000`) ayırmak 4 KB silme bloğu hizalamasını korur ve APP için `440 KB` bırakır (`klavye` şu an ~24,3 KB'tır; ölçüm `_derleme/klavye_build.log`; 8 KB kararını değiştirmez).

### 2.2 Vektör Tablosu ve `Link.ld` Gereksinimleri

`sdk/EVT/EXAM/SRC/Startup/startup_CH585.S` incelemesine göre:
- `.vector` bölümü Flash'ta doğrudan çalıştırılmaz; `handle_reset` içinde `.highcode_init` ile **RAM'e (`0x20000000+`, 1024 B hizalı)** kopyalanır ve `mtvec = _vector_base | 3` olarak ayarlanır.
- Bu sayede `APP` kodu `0x00002000` adresinden başladığında donanımsal vektör tablosu hizalama sorunu oluşmaz.
- `v2/firmware/ch585/Makefile` şu an tek `$(SDK)/SRC/Ld/Link.ld` (`ORIGIN = 0x00000000, LENGTH = 448K`) kullanmaktadır. IAP devreye alındığında:
  - **Bootloader `Link.ld`:** `FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 8K`
  - **Uygulama `Link.ld` (ör. `Link_app.ld`):** `FLASH (rx) : ORIGIN = 0x00002000, LENGTH = 440K`
  - **Zıplama öncesi temizlik (`jumpApp()`):** Bootloader zıplamadan önce tüm kesmeleri kapatmalı (`SYS_DisableAllIrq()` / `mstatus` temizliği), `R8_USB2_CTRL = USBHS_UD_RST_SIE`, `R16_PIN_CONFIG &= ~RB_PIN_USB2_EN`, `R8_USBHS_PLL_CTRL = 0` yapmalı ve `SysTick->CTLR = 0` ile zamanlayıcıyı durdurmalıdır. `APP`'nin `handle_reset`'i `sp`, `gp`, `.bss`, `.data` ve `mtvec`'i sıfırdan kuracaktır.

### 2.3 DataFlash (fiziksel `0x00070000 .. 0x00077FFF`, 32 KB — ofset `0x0000 .. 0x7FFF`)

`common/flash_cfg.h` ve `CONFIG.h` ile **sıfır çakışma** garantili bölünme:

| Ofset Aralığı | Fiziksel Adres | Boyut | Kullanım | Sahip / Kural |
|---|---|---|---|---|
| `0x0000 .. 0x0FFF` | `0x70000 .. 0x70FFF` | 4 KB | `flash_cfg` Slot A (Ping-Pong) | `common/flash_cfg.c` |
| `0x1000 .. 0x1FFF` | `0x71000 .. 0x71FFF` | 4 KB | `flash_cfg` Slot B (Ping-Pong) | `common/flash_cfg.c` |
| `0x2000 .. 0x5FFF` | `0x72000 .. 0x75FFF` | 16 KB | Gelecek profil / makro genişlemesi | Boş (`FLASH_CFG_SAFE_LIMIT = 0x6000`) |
| **`0x6000 .. 0x6FFF`** | **`0x76000 .. 0x76FFF`** | **4 KB** | **IAP imaj durumu (A/B) + `enter_iap_req` sayfası** | **Bootloader + APP IAP köprüsü** |
| `0x7000 .. 0x7FFF` | `0x77000 .. 0x77FFF` | 4 KB | Rezerve; içinde `BLE_SNV` = `0x7E00..0x7FFF` (512 B, `klavye/CONFIG.h`) | CH58x BLE yığını (**DOKUNMA**) |

#### `0x6000..0x6FFF` yerleşimi (4 KB silme bloğu, 256 B sayfalar)

Silme birimi 4 KB olduğundan bölge tek bloktur; sayfa güncellemeleri yalnız bootloader'da, tüm bölgeyi RAM'e okuyup silip yeniden yazarak yapılır. **Doğrulanmadı:** CH585 DataFlash'ta 256 B sayfaya silmeden yeniden yazma kısıtları (donanımda sınanacak); gerekirse A/B durumları ayrı 4 KB bloklara taşınır.

| Ofset (`0x6000` +) | Boyut | İçerik |
|---|---|---|
| `0x000 .. 0x0FF` | 256 B | **İmaj durumu A** (`iap_state_t`; `seq` küçük olan eskidir) |
| `0x100 .. 0x1FF` | 256 B | **İmaj durumu B** (ping-pong; her güncelleme eski olana yazar, `seq` artar) |
| `0x200 .. 0x2FF` | 256 B | **`enter_iap_req` sayfası** (yalnız APP yazar, bootloader okuyup siler) |
| `0x300 .. 0xFFF` | 3,25 KB | Rezerve (`0xFF`) |

```c
typedef struct {
    uint32_t magic;          /* 0x49415032 ("IAP2") */
    uint32_t seq;            /* artan sayac; A/B'den buyuk gecerli olan secilir */
    uint32_t board_id;       /* 1 = Klavye, 2 = Dongle (imaj basligiyla ayni) */
    uint32_t fw_ver;
    uint32_t app_size;       /* <= 440*1024 */
    uint32_t app_crc32;      /* IEEE 802.3 (0xEDB88320), imaj govdesi uzerinden */
    uint32_t boot_fail_cnt;  /* ardisik onaylanmamis/WDT boot sayisi */
    uint32_t state;          /* 0xA5A5A5A5 gecerli, 0x5A5A5A5A guncelleniyor, 0xFFFFFFFF bos */
    uint32_t crc32;          /* onceki alanlarin CRC-32'si */
} iap_state_t;               /* 256 B sayfaya dolgulanir */

typedef struct {
    uint32_t magic;          /* 0x49524551 ("IREQ") */
    uint32_t enter_iap_req;  /* 0x55AA5A5A = APP tarafindan IAP istendi */
    uint32_t board_id;       /* istegi yazan kart; bootloader kendi board_id'siyle karsilastirir */
    uint32_t crc32;
} enter_iap_req_t;
```

- **Fail-closed kuralı:** A ve B sayfasının ikisi de geçersizse (magic/crc/`state` uyuşmazlığı), `board_id` uyuşmazlığı, imaj başlığı veya `app_crc32` hatası durumunda bootloader **asla `jumpApp()` yapmaz**; IAP modunda kalır. İki sayfa da boşsa (`0xFF`) "boşsa zıpla" yoktur; yine IAP modunda kalınır.
- **`enter_iap_req` ayrı sayfa:** APP'nin yazdığı istek, bootloader'ın güncellediği imaj durumunu bozamaz. Bootloader isteği okuyup `board_id` eşleşiyorsa IAP'de kalır ve isteği siler.
- **Neden DataFlash'ta CRC + boyut?** APP ham `.bin` olarak (yalnız `Link.ld` `ORIGIN` kaydırılarak) yüklenebilir; yükleme sonunda bootloader yeni durumu eski olan A/B sayfasına yazar, eski durum doğrulama bitene kadar geçerli kalır.

### 2.4 İmaj başlığı (sabit ofset)

Her imajın başında, `0x00002000`'dan itibaren **sabit ofsetli 64 B** başlık bulunur (linker `.image_header` bölümü; `_start` `0x00002040`'a kayar — doğrulanmadı: `startup_CH585.S` giriş adresi/hizalama `Link_app.ld` ile sınanmalı):

| Ofset | Alan | Açıklama |
|---|---|---|
| `0x00` | `magic` (u32) | `0x474D4950` ("PIMG") |
| `0x04` | `board_id` (u32) | 1 = Klavye, 2 = Dongle |
| `0x08` | `fw_ver` (u32) | `major<<16 \| minor<<8 \| patch` |
| `0x0C` | `size` (u32) | başlık dahil imaj boyutu |
| `0x10` | `crc` (u32) | başlık hariç (`0x40..size`) CRC-32 |
| `0x14..0x3F` | rezerve | `0xFF` |

- `IAP_CMD_BEGIN`: host `board_id` taşır; bootloader kendi `board_id`'siyle eşleşmezse `USB_VERR_BAD_ARG` döner ve **hiçbir blok silmez** (klavye imajının dongle'a yazılması engellenir).
- `jumpApp()`: başlık `magic`, `board_id == BOOT_BOARD_ID`, `size <= 440 KB`, CRC-32 ve durum sayfasındaki `app_crc32`/`board_id` ile tutarlılık denetlenir; biri başarısızsa zıplamaz (fail-closed).

---

## 3. Klavye vs Dongle Kurtarma (Anti-Brick) Analizi

### 3.1 Donanım Giriş Karşılaştırması

| Kurtarma Mekanizması | Klavye Kartı (`U1`) | Dongle (`U40`) |
|---|---|---|
| Fiziksel `BOOT` düğmesi | **Var:** `SW1` (`PB22` → GND) | **Yok** (`TP6` alt yüzde çıplak ped) |
| `UART1` ISP (`PA8/PA9`) | **Var** (`U26`/`C56` yokken) | **Yok** (pedlere çıkmaz) |
| `RVSWD` (`PB14/PB15`) | **Var:** `J4` header (kolay erişim) | **Kısıtlı:** `TP3/TP4` alt yüzde 1×1 mm ped |
| Durum LED'i | `D8–D11` (`PB18–PB21`) | `D20` (`PB8`, aktif HIGH) |
| USB-C Portu | `J2` → USB HS (`PB12/PB13`) | `J10` → USB HS (`PB12/PB13`) |

> **Kritik Çıkarım:** CH585M'nin dahili ROM bootloader'ı USB HS (`PB12/PB13`) portunu desteklemez. Dongle'da buton ve UART1 olmadığı için, USBHS IAP bootloader'ı **tek kullanıcı kurtarma yoludur**.

### 3.2 Dongle (ve Klavye) İçin Çok Katmanlı Tuğla Önleme (Anti-Brick) Mimarisi

1. **Katman 1 — Koşullu 2–3 s USBHS Kurtarma Penceresi (özellikle Dongle için):**
   - Sabit 300 ms yerine pencere (**2–3 s**, `doğrulanmadı` — host USB enumeration + WebHID açılışıyla sahada ayarlanacak) yalnız şu koşullarda açılır: **POR (güç açılışı) reset**, **geçersiz/eksik imaj**, veya **WDT sayacı** eşiği (`boot_fail_cnt >= 3`, bkz. Katman 3). Normal yazılım reseti/warm boot'ta pencere açılmaz, açılış gecikmez.
   - Pencerede USBHS (`PB12/PB13`) başlatılır; hosttan IAP el sıkışması gelirse cihaz IAP'de kalır, gelmezse USBHS kapatılıp imaj doğrulamasına geçilir.
   - **Yedek:** dongle'da `TP6/PB22` pedi GND'ye çekilirse (pull-up açık, 10 ms LOW) pencere beklemeden süresiz IAP modu; USB enumeration başarısız olsa bile çalışır. Klavyede aynı yol `SW1` ile.
   - *Faydası:* APP kilitlense veya `USB_VMSG_CMD_ENTER_IAP`'a yanıt vermese de dongle'ı çıkarıp, Web Studio açıkken tekrar takarak (POR) pencerede kurtarılabilir.

2. **Katman 2 — İmaj Bütünlük Kontrolü (CRC-32 + Vektör Kontrolü):**
   - Bootloader zıplamadan önce:
     - `0x00002000` adresindeki ilk 32-bit word `0xFFFFFFFF` (silinmiş) veya `0x00000000` olmamalıdır.
     - `0x6000` bölgesindeki geçerli (A/B'den `seq`'i büyük) `iap_state_t` ve imaj başlığı (`board_id` dahil) tutarlıysa, `[0x00002000 .. 0x00002000 + app_size)` aralığının IEEE 802.3 CRC-32'si `app_crc32` ile eşleşmelidir (440 KB için tahmin ~15–30 ms, `doğrulanmadı`).
   - Doğrulama başarısızsa veya durum sayfaları geçersizse **asla `jumpApp()` yapılmaz** (fail-closed); cihaz süresiz olarak IAP modunda kalır.

3. **Katman 3 — WDT / Bootloop Geri Dönüşü:**
   - Bootloader `jumpApp()` öncesi `boot_fail_cnt`'yi artırmak yerine (her normal açılışta DataFlash silmemek için!) `SYS_GetLastResetSta()` ile son reset nedenini okur.
   - Eğer son reset **IWDG (`RST_FLAG_WDOG`)** ise RAM'de `.noinit` bölgesindeki (veya `0x6000` bölgesindeki durum sayfası) sayaç artırılır; 3 ardışık WDT resetinde bootloader pencereyi açar ve otomatik olarak IAP modunda kalır.
   - *Not:* Güç kesilmesinde RAM sıfırlanır; ancak güç kesintisi (POR) zaten Katman 1 penceresini açar.

4. **Katman 4 — Klavye Fiziksel `BOOT` (`SW1` / `PB22`) Kısayolu:**
   - Klavyede açılışta `PB22` (dahili pull-up açık) 10 ms boyunca `LOW` okunursa, zaman aşımı olmadan doğrudan IAP modunda kalınır (Katman 1 yedeği).
   - Dongle'da `TP6` (`PB22`) alt yüzde çıplak pedtir; GND'ye çekilirse aynı mantık çalışır (yedek yol).

5. **Katman 5 — Bootloader Kendini Koruma:**
   - Bootloader `CMD_IAP_ERASE` ve `CMD_IAP_PROM` adreslerini kesinlikle `0x00002000 <= addr < 0x00070000` (Code Flash fiziksel adresi) aralığına sınırlar; DataFlash'ta yalnız `0x6000..0x6FFF` ofsetine yazar. `0x00000000..0x00001FFF` aralığına hiçbir IAP komutu yazamaz.

---

## 4. Web Studio / Vendor HID Üzerinden IAP Protokol Taslağı

### 4.1 Taşıyıcı Seçimi: Neden HID Vendor (Bulk Yerine)?
- SDK `USBHS_IAP` örneği **Vendor Bulk** (`0xFF/0x80/0x55`) kullanır. Tarayıcı tabanlı **Web Studio** (`WebHID` API) yalnızca HID arayüzlerini açabilir; Vendor Bulk için `WebUSB` + Windows'ta Zadig/WinUSB sürücüsü gerekir.
- **Öneri:** Bootloader USBHS tanımlayıcısı, uygulama ile uyumlu biçimde **tek arayüzlü 64 B HID Vendor** (Usage Page `0xFF00`, EP1/EP2 IN+OUT 64 B) olarak tasarlanmalıdır. Böylece:
  - Windows, macOS ve Linux'ta **sıfır sürücü** ile çalışır.
  - **Web Studio doğrudan WebHID** üzerinden hem normal çalışmayı hem de firmware güncellemeyi yönetebilir.
  - Bootloader PID'leri uygulamadan ve birbirinden ayrı tutulur: **klavye bootloader `0x1A86:0xFE12`**, **dongle bootloader `0x1A86:0xFE13`** (uygulama PID'leri: klavye `0xFE10`, dongle `0xFE11`; **tüm değerler `doğrulanmadı`** — VID/PID politikası ve çakışma denetimi ayrıca onaylanmalı). Eski taslaktaki `0xFE11` dongle uygulama PID'siyle çakışıyordu.

### 4.2 Uygulama → Bootloader Geçiş Komutu (`usb_vendor_proto.h`)

`0x15`, `STUDIO_VMSG_CMD_RF_CTRL` (`dongle/studio_bridge.h`) tarafından kullanıldığından IAP komutu **`0x16`** olur (`usb_vendor_proto.h` `0x10..0x1F` / `0x90..0x9F` aralığı):

- **İstek:** `USB_VMSG_CMD_ENTER_IAP` = **`0x16`**
  - Byte `0..3`: `[0x57, 0x01, 0x16, seq]`
  - Byte `4..7`: Sabit güvenlik anahtarı `0x49, 0x41, 0x50, 0x21` (`"IAP!"`, `0x21504149` LE) — rastgele paketle tetiklenmeyi önler.
  - Byte `8`: `target` (`0x00` = doğrudan USB bağlı cihaz; `0x01` = gelecek RF köprüsü, şimdilik `USB_VERR_UNSUPPORTED`).
  - Byte `9..63`: `0x00`.
- **Yanıt:** `USB_VMSG_RSP_ENTER_IAP` = **`0x96`**
  - Byte `0..3`: `[0x57, 0x01, 0x96, seq]`
  - Byte `4`: `status` (`USB_VERR_OK` veya `USB_VERR_BAD_ARG`)
  - Byte `5..6`: `reboot_delay_ms` (LE, ör. `100` ms)
- **Geçiş Adımları (Uygulama Tarafı):**
  1. Anahtar doğrulanır, aktif RF/BLE/ADC/RGB işlemleri durdurulur (klavyede `PB16=0`, `PB17=0`, `PB10=0`).
  2. DataFlash `0x6200` ofsetindeki (`enter_iap_req` sayfası) `enter_iap_req_t` (`enter_iap_req = 0x55AA5A5A`, `board_id`) yazılır ve okunarak doğrulanır.
  3. `USB_VMSG_RSP_ENTER_IAP` hosta gönderilir ve ~50 ms beklenir.
  4. USBHS kapatılır (`R8_USB2_CTRL = USBHS_UD_RST_SIE`, `RB_PIN_USB2_EN = 0`).
  5. `SYS_ResetExecute()` ile yazılım reseti atılır.

### 4.3 Bootloader İçi IAP Paket Çerçevesi (64 B HID)

Mevcut `USB_VENDOR_MAGIC (0x57)` çerçevesi veya sadeleştirilmiş bootloader komutları kullanılabilir:

| Komut | Kod | Yük (Payload) | Açıklama |
|---|---|---|---|
| `IAP_CMD_INFO` | `0xA0` | — | Bootloader sürümü, hedef kart (`klavye`/`dongle`), max APP boyutu (`440 KB`), blok boyutu (`4096 B`) döner. |
| `IAP_CMD_BEGIN` | `0xA1` | `board_id (u32)`, `app_size (u32)`, `app_crc32 (u32)` | `board_id` eşleşmezse reddedilir; hedef boyut kontrol edilir (`<= 440 KB`), yalnız gereken `ceil(app_size / 4096)` blok silinir. |
| `IAP_CMD_WRITE` | `0xA2` | `offset (u32)`, `len (u8 <= 52)`, `data[52]` | RAM'deki 256 B tampon doldukça `FLASH_ROM_WRITE` çağrılır. |
| `IAP_CMD_VERIFY_BOOT` | `0xA3` | — | Kalan tamponu yazar, tüm APP alanı üzerinden CRC-32 hesaplar; `app_crc32` ile ve imaj başlığı `board_id`'si eşleşirse eski A/B durum sayfasını günceller (`seq+1`), `OK` döner ve `jumpApp()` (veya `SYS_ResetExecute()`) yapar. |
| `IAP_CMD_ABORT` | `0xA4` | — | Yazmayı iptal eder, IAP modunda bekler. |

---

## 5. Kart Gelince Yapılacak Doğrulama Adımları (`doğrulanmadı`)

Fiziksel CH585M klavye ve dongle kartları geldiğinde aşağıdaki adımlar sırayla test edilmelidir:
1. **İlk Yükleme (`XIAO ESP32-S3 + minichlink`):** Bootloader `.bin` dosyası `0x00000000` adresine yazılır (`doğrulanmadı`).
2. **Kurtarma Penceresi Ölçümü:** USBHS enumeration + WebHID açılış süresinin 2–3 s pencereye sığıp sığmadığı ve `TP6/PB22` yedeğinin çalıştığı ölçülür (`doğrulanmadı`).
3. **CRC-32 Hızı:** 440 KB Flash üzerinde 62,4 MHz'de CRC-32 hesaplama süresi ölçülür (`doğrulanmadı`).
4. **DataFlash İzolasyon Testi:** IAP sırasında `0x0000..0x1FFF` (`flash_cfg`) ve `0x7000..0x7FFF` (`BLE_SNV`, ofset `0x7E00..0x7FFF`) alanlarının değişmediği `FLASH_ROM_VERIFY` / okuma ile doğrulanır (`doğrulanmadı`).
5. **`board_id` + Tuğla Kurtarma Testi:** Klavye imajının dongle bootloader'ında `BEGIN` ile reddedildiği ve A+B durum sayfaları bozulunca fail-closed kalındığı da sınanır (`doğrulanmadı`). Bilerek bozuk CRC'li bir imaj yüklenip cihazın `jumpApp()` yapmadığı ve USBHS IAP modunda kaldığı doğrulanır (`doğrulanmadı`).
6. **Web Studio Akışı:** WebHID üzerinden `USB_VMSG_CMD_ENTER_IAP` → yeniden bağlanma → yazma → `APP` açılışı uçtan uca test edilir (`doğrulanmadı`).
