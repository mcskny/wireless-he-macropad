//! Dalga 3 uçtan uca donanım/firmware simülasyon testleri.
//!
//! Kapsam:
//!   d1_sr165_katman_ve_butonlar        : 74HC165 bit-bang, layer_btn, enc_btn, dijital Hall, PB18..21 katman LED'leri
//!   d2_enkoder_adim_ve_rapor           : Kuadratür enkoder (+4/-4) -> Consumer HID (Vol+/Vol-)
//!   d3_sk6812_rgb_ve_sarj_siniri       : PB10 TMR1+DMA kare çözümü (k.rgb), şarj parlaklık sınırı, 3000 mV 5V kesme
//!   d4_pil_politikasi_ve_vbus_guvenligi: VBUS çek-tak, PB7 güvenliği, düşük pil davranışı ve toparlanma
//!   d5_derin_uyku_ve_pb0_uyanma        : VBUS=0 boşta kalma -> PowerMode::Sleep, akım düşüşü, PB0 düşen kenar uyanma
//!   d6_dongle_usb_hs_ve_vendor         : dongle.elf USB HS (1A86:FE11), 4 HID, D20 (PB8), LSI, Vendor PING/GET_INFO

#[allow(dead_code)]
#[path = "../src/dongle.rs"]
mod dongle;

use ch585_core::peripherals::sys::PowerMode;
use macropad_sim::*;

fn klavye_elf_yolu() -> String {
    std::env::var("KLAVYE_ELF").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../build/klavye/klavye.elf").to_string()
    })
}

fn dongle_elf_yolu() -> String {
    std::env::var("DONGLE_ELF").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../build/dongle/dongle.elf").to_string()
    })
}

fn ac_klavye(usb: bool) -> Kart {
    let elf = std::fs::read(klavye_elf_yolu()).expect("klavye.elf yok; önce make PROJE=klavye");
    let mut k = Kart::yeni(&elf);
    k.usb(usb);
    k.calis_us(150_000);
    k
}

fn katman_led_maskesi(k: &Kart) -> u8 {
    ((k.m.bus.gpio.effective_pb_pin() >> 18) & 0x0F) as u8
}

fn consumer_raporlari(k: &Kart) -> Vec<u16> {
    k.m.bus
        .usbhs
        .in_packets
        .iter()
        .filter(|p| p.ep == 2 && p.is_in && p.data.len() >= 2)
        .map(|p| u16::from_le_bytes([p.data[0], p.data[1]]))
        .collect()
}

#[test]
fn d1_sr165_katman_ve_butonlar() {
    let mut k = ac_klavye(true);
    assert!(
        k.sr_yukleme > 0 && k.sr_saat > 0,
        "firmware 74HC165 bit-bang taramasını başlatmalı (yukleme={}, saat={})",
        k.sr_yukleme,
        k.sr_saat
    );
    assert_eq!(katman_led_maskesi(&k), 0b0001, "başlangıç katmanı 0 (D8/PB18) olmalı");

    // 1) LAYER_BTN bas-bırak -> basılıyken katman sabit, bırakınca 0 -> 1 -> 2
    k.layer_btn = true;
    k.calis_us(40_000);
    assert_eq!(katman_led_maskesi(&k), 0b0001, "layer_btn basılıyken katman 0 kalmalı");
    k.layer_btn = false;
    k.calis_us(40_000);
    assert_eq!(katman_led_maskesi(&k), 0b0010, "layer_btn bırakılınca katman 1 (D9/PB19) olmalı");

    k.layer_btn = true;
    k.calis_us(40_000);
    assert_eq!(katman_led_maskesi(&k), 0b0010, "ikinci layer_btn basılıyken katman 1 kalmalı");
    k.layer_btn = false;
    k.calis_us(40_000);
    assert_eq!(katman_led_maskesi(&k), 0b0100, "ikinci layer_btn bırakılınca katman 2 (D10/PB20) olmalı");

    // 2) ENC_BTN bas-bırak -> Consumer HID Mute (0x00E2) darbesi ve sıfırlanması
    k.m.bus.usbhs.in_packets.clear();
    k.enc_btn = true;
    k.calis_us(40_000);
    let mut con = consumer_raporlari(&k);
    println!("d1 enc_btn consumer raporları: {con:04X?}");
    assert!(
        con.contains(&0x00E2),
        "enc_btn basışı Consumer Mute (0x00E2) üretmeli, gelen: {con:04X?}"
    );
    k.enc_btn = false;
    k.calis_us(40_000);
    con = consumer_raporlari(&k);
    assert_eq!(
        con.last().copied(),
        Some(0x0000),
        "Mute darbesi sonrası Consumer raporu 0x0000 olmalı"
    );

    // 3) Dijital Hall (KTM1301TA) basışı: K0 (U29.A -> bit8=0) ve K11 (U30.D -> bit3=0)
    k.tus(0, 3.0);
    k.tus(11, 3.0);
    k.calis_us(10_000);
    assert!(k.ktm_aktif(0) && k.ktm_aktif(11));
    let sr = k.sr_paralel();
    assert_eq!(sr & (1 << 8), 0, "K0 dijital bit (U29.A) aktif LOW olmalı");
    assert_eq!(sr & (1 << 3), 0, "K11 dijital bit (U30.D) aktif LOW olmalı");
    assert_eq!(
        k.m.bus.gpio.effective_pb_pin() & (1 << PB_WAKEUP),
        0,
        "KTM basılıyken PB0 WAKEUP LOW olmalı"
    );

    k.tus(0, 0.0);
    k.tus(11, 0.0);
    k.calis_us(10_000);
    assert_ne!(
        k.m.bus.gpio.effective_pb_pin() & (1 << PB_WAKEUP),
        0,
        "tuşlar bırakılınca PB0 WAKEUP HIGH olmalı"
    );

    assert!(k.m.bus.unknown_mmio.is_empty(), "unknown_mmio: {:08X?}", k.m.bus.unknown_mmio);
    assert!(k.uyari.is_empty(), "uyarılar: {:?}", k.uyari);
}

#[test]
fn d2_enkoder_adim_ve_rapor() {
    let mut k = ac_klavye(true);

    // +4 çeyrek-adım = 1 CW detent -> Consumer Volume Increment (0x00E9)
    k.m.bus.usbhs.in_packets.clear();
    k.enc(4);
    k.calis_us(30_000);
    let cw = consumer_raporlari(&k);
    println!("d2 enc(+4) consumer raporları: {cw:04X?}");
    assert!(
        cw.contains(&0x00E9),
        "enc(+4) Volume Increment (0x00E9) üretmeli, gelen: {cw:04X?}"
    );
    assert_eq!(
        cw.last().copied(),
        Some(0x0000),
        "Vol+ darbesi sonrası Consumer raporu serbest (0x0000) olmalı"
    );

    // -4 çeyrek-adım = 1 CCW detent -> Consumer Volume Decrement (0x00EA)
    k.m.bus.usbhs.in_packets.clear();
    k.enc(-4);
    k.calis_us(30_000);
    let ccw = consumer_raporlari(&k);
    println!("d2 enc(-4) consumer raporları: {ccw:04X?}");
    assert!(
        ccw.contains(&0x00EA),
        "enc(-4) Volume Decrement (0x00EA) üretmeli, gelen: {ccw:04X?}"
    );
    assert_eq!(
        ccw.last().copied(),
        Some(0x0000),
        "Vol- darbesi sonrası Consumer raporu serbest (0x0000) olmalı"
    );

    assert!(k.m.bus.unknown_mmio.is_empty(), "unknown_mmio: {:08X?}", k.m.bus.unknown_mmio);
    assert!(k.uyari.is_empty(), "uyarılar: {:?}", k.uyari);
}

#[test]
fn d3_sk6812_rgb_ve_sarj_siniri() {
    let mut k = ac_klavye(true);
    // İlk RGB karesi ve 80 µs latch kilidi tamamlansın
    k.calis_us(80_000);

    assert!(k.sarj_ediyor(), "USB takılıyken şarj aktif olmalı");
    assert!(k.v5_acik(), "pil 3700 mV iken 5V boost açık olmalı");
    assert!(
        k.rgb.kare >= 1,
        "PB10 TMR1+DMA üzerinden en az 1 SK6812 karesi çözümlenmeli (kare={})",
        k.rgb.kare
    );
    assert_eq!(
        k.rgb.pencere_disi, 0,
        "SK6812 zamanlama penceresi dışı bit olmamalı"
    );

    // Katman 0 varsayılan rengi (0, 180, 255); kullanıcı parlaklığı 128, şarjda tavan 64:
    // scale_u8(180, 64) = 45, scale_u8(255, 64) = 64
    let sarjda = k.rgb.renkler;
    println!(
        "d3 şarjda RGB: kare={}, led0={:?}, pencere_disi={}",
        k.rgb.kare, sarjda[0], k.rgb.pencere_disi
    );
    for (i, &c) in sarjda.iter().enumerate() {
        assert_eq!(c, [0, 45, 64], "LED {i} şarj sınırında [0, 45, 64] olmalı, gelen: {c:?}");
    }

    // Şarj bitince (STAT=HIGH) parlaklık tavanı kalkar -> 128 -> [0, 90, 128]
    let onceki_kare = k.rgb.kare;
    k.sarj_bitti = true;
    k.calis_us(80_000);
    assert!(!k.sarj_ediyor());
    assert!(
        k.rgb.kare > onceki_kare,
        "şarj bitince yeni parlaklıkla kare gönderilmeli"
    );
    let sarjsiz = k.rgb.renkler;
    println!(
        "d3 şarjsız RGB: kare={}, led0={:?}, pencere_disi={}",
        k.rgb.kare, sarjsiz[0], k.rgb.pencere_disi
    );
    for (i, &c) in sarjsiz.iter().enumerate() {
        assert_eq!(c, [0, 90, 128], "LED {i} şarjsız [0, 90, 128] olmalı, gelen: {c:?}");
    }
    assert!(sarjsiz[0][2] > sarjda[0][2], "şarjda parlaklık sınırı şarjsızdan düşük olmalı");

    // Düşük pil (3000 mV < 3100 mV): IIR filtresi oturduktan sonra 5V boost kapanmalı ve PB10=LOW kalmalı
    k.pil(3000.0);
    k.calis_us(150_000);
    let pb = k.m.bus.gpio.effective_pb_pin();
    assert!(!k.v5_acik(), "3000 mV düşük pilde 5V boost kapanmalı");
    assert_eq!(pb & (1 << PB_TPS_EN), 0, "PB17 TPS_EN LOW olmalı");
    assert_eq!(pb & (1 << PB_NEOPIXEL), 0, "5V kapalıyken PB10 LOW olmalı");
    assert_eq!(k.rgb.renkler, [[0; 3]; TUS], "5V kapalıyken LED renkleri sönmeli");
    assert_eq!(k.rgb.pencere_disi, 0);

    assert!(k.m.bus.unknown_mmio.is_empty(), "unknown_mmio: {:08X?}", k.m.bus.unknown_mmio);
    assert!(k.uyari.is_empty(), "uyarılar: {:?}", k.uyari);
}

#[test]
fn d4_pil_politikasi_ve_vbus_guvenligi() {
    let mut k = ac_klavye(true);
    k.calis_us(50_000);
    assert!(k.sarj_ediyor(), "USB takılıyken şarj açık olmalı");
    assert!(k.v5_acik(), "3700 mV pilde 5V boost açık olmalı");

    // VBUS çekildiğinde şarj durmalı ve PB7 (CHG_EN) asla HIGH sürülmemeli
    k.usb(false);
    k.calis_us(100_000);
    assert!(!k.sarj_ediyor());
    assert!(
        (k.m.bus.gpio.pb_dir & (1 << PB_CHG_EN)) == 0
            || (k.m.bus.gpio.pb_out & (1 << PB_CHG_EN)) == 0,
        "VBUS=0 iken PB7 CHG_EN HIGH sürülemez"
    );
    assert!(k.uyari.is_empty(), "VBUS çekince uyarı oluştu: {:?}", k.uyari);

    // VBUS tekrar takılınca USB yeniden tanınmalı ve şarj açılmalı
    k.usb(true);
    k.calis_us(220_000);
    assert!(k.m.bus.usbhs.enumerated, "VBUS tekrar takılınca USBHS tanınmalı");
    assert!(k.sarj_ediyor(), "VBUS tekrar takılınca şarj açılmalı");

    // Düşük pil (3000 mV) + VBUS=0 (kritik düşük pil eşiği < 3050 mV)
    k.pil(3000.0);
    k.usb(false);
    k.calis_us(150_000);
    assert!(!k.v5_acik(), "düşük pilde 5V boost kapalı olmalı");
    assert!(k.uyari.is_empty(), "düşük pil + VBUS=0 uyarı: {:?}", k.uyari);

    // Pil toparlanıp (3800 mV) USB takılınca sistem tekrar normale dönmeli
    k.pil(3800.0);
    k.usb(true);
    k.calis_us(220_000);
    assert!(k.m.bus.usbhs.enumerated);
    assert!(k.v5_acik(), "pil 3800 mV olunca 5V boost yeniden açılmalı");
    assert!(k.sarj_ediyor());

    assert!(k.m.bus.unknown_mmio.is_empty(), "unknown_mmio: {:08X?}", k.m.bus.unknown_mmio);
    assert!(k.uyari.is_empty(), "uyarılar: {:?}", k.uyari);
}

#[test]
fn d5_derin_uyku_ve_pb0_uyanma() {
    let mut k = ac_klavye(false);
    assert!(!k.vbus && !k.m.bus.usbhs.enumerated);
    assert!(k.analog_acik() && k.dig_vcc_acik());

    let aktif_ua = k.m.bus.estimated_avg_current_ua();

    // BOARD_SLEEP_IDLE_MS = 2000 ms, BOARD_SLEEP_DEEP_MS = 5000 ms -> 5.6 s boşta kal
    k.calis_us(5_600_000);

    let sleep_ns = k.m.bus.time_ns_by_mode[PowerMode::Sleep as usize];
    let uyku_sonrasi_ua = k.m.bus.estimated_avg_current_ua();
    println!(
        "d5 derin uyku: mode={:?}, sleep_ms={:.1}, aktif_ua={:.1}, ortalama_ua={:.1}, analog={}, dig={}, v5={}",
        k.m.bus.power_mode,
        sleep_ns as f64 / 1e6,
        aktif_ua,
        uyku_sonrasi_ua,
        k.analog_acik(),
        k.dig_vcc_acik(),
        k.v5_acik()
    );
    assert!(
        sleep_ns > 0,
        "5.6 s boşta kalınca PowerMode::Sleep'e girilmiş olmalı (sleep_ns=0)"
    );
    assert!(
        uyku_sonrasi_ua < aktif_ua,
        "uykuda ortalama akım düşmeli (aktif={aktif_ua:.1} uA, sonra={uyku_sonrasi_ua:.1} uA)"
    );
    assert!(
        k.dig_vcc_acik(),
        "derin uykuda DIG_VCC (PB4=LOW) KTM1301TA uyanması için açık kalmalı"
    );
    assert!(!k.v5_acik(), "derin uykuda 5V boost kapalı olmalı");

    // PB0 WAKEUP düşen kenarı ile uyanma (KTM1301TA tuş basımı)
    let onceki_uart_len = k.uart2().len();
    let onceki_rst = k.m.bus.sys.reset_flag;
    k.tus(3, 3.0);
    k.calis_us(150_000);
    assert_eq!(
        k.m.bus.sys.reset_flag, onceki_rst,
        "PB0 uyanması sonrası beklenmeyen MCU reseti oluştu (once={}, sonra={})",
        onceki_rst, k.m.bus.sys.reset_flag
    );
    assert!(k.analog_acik(), "PB0 uyanması sonrası VCC_ANALOG (PB16) tekrar açılmalı");
    assert!(k.dig_vcc_acik(), "PB0 uyanması sonrası DIG_VCC açık olmalı");
    assert!(
        matches!(k.m.bus.power_mode, PowerMode::Active | PowerMode::Idle),
        "tuş basılıyken derin uykudan çıkılmış olmalı (Active/Idle), gelen: {:?}",
        k.m.bus.power_mode
    );

    // Taramaya geri dönüldüğünü UART2 telemetrisinin ilerlemesiyle doğrula
    let yeni_uart = k.uart2();
    assert!(
        yeni_uart.len() > onceki_uart_len,
        "uyanma sonrası tarama ve UART2 telemetrisi devam etmeli"
    );

    k.tus(3, 0.0);
    k.calis_us(30_000);

    assert!(k.m.bus.unknown_mmio.is_empty(), "unknown_mmio: {:08X?}", k.m.bus.unknown_mmio);
    assert!(k.uyari.is_empty(), "uyarılar: {:?}", k.uyari);
}

#[test]
fn d6_dongle_usb_hs_ve_vendor() {
    let elf = std::fs::read(dongle_elf_yolu()).expect("dongle.elf yok; önce make PROJE=dongle");
    let mut d = dongle::Dongle::yeni(&elf);
    d.calis_us(150_000);

    assert!(d.m.bus.usbhs.enumerated, "dongle USB HS tanınmalı");
    assert_eq!(
        d.vid_pid(),
        Some((0x1A86, 0xFE11)),
        "dongle VID=1A86 PID=FE11 olmalı, gelen: {:04X?}",
        d.vid_pid()
    );
    assert_eq!(
        d.m.bus.usbhs.hid_report_descs.len(),
        4,
        "dongle 4 HID arayüzü sunmalı"
    );
    assert!(d.lsi_aktif(), "dongle dahili 32 kHz LSI kullanmalı (LSE yok)");

    // D20 (PB8): DONGLE_STATE_DISCONNECTED -> 500 ms YANIK / 500 ms SÖNÜK
    let led_bas = d.led_d20();
    d.calis_us(500_000);
    let led_sonra = d.led_d20();
    println!("d6 dongle D20 (PB8): 150ms={led_bas}, 650ms={led_sonra}");
    assert!(led_bas, "t=150 ms'de D20 (PB8) yanık olmalı");
    assert!(!led_sonra, "t=650 ms'de D20 (PB8) sönük olmalı (500 ms yanıp sönme)");

    // Vendor PING (0x10) -> PONG (0x90) + echo doğrulama
    let echo = [0xDE, 0xAD, 0xBE, 0xEF];
    let pong = d
        .vendor(0x10, 1, &echo)
        .expect("dongle Vendor PING yanıtı gelmedi");
    assert_eq!(pong[0], 0x57);
    assert_eq!(pong[1], 0x01);
    assert_eq!(pong[2], 0x90, "PING yanıtı 0x90 (RSP_PONG) olmalı");
    assert_eq!(pong[3], 1);
    assert_eq!(pong[4], 0x00, "PING status OK olmalı");
    assert_eq!(&pong[8..12], &echo, "PING echo token eşleşmeli");

    // Vendor GET_INFO (0x12) -> RSP_INFO (0x92), chip_id=0x93, hw_rev=0xD2
    let info = d
        .vendor(0x12, 2, &[])
        .expect("dongle Vendor GET_INFO yanıtı gelmedi");
    assert_eq!(info[2], 0x92, "GET_INFO yanıtı 0x92 (RSP_INFO) olmalı");
    assert_eq!(info[3], 2);
    assert_eq!(info[4], 0x00, "GET_INFO status OK olmalı");
    assert_eq!(info[5], 0x93, "chip_id CH585 (0x93) olmalı");
    assert_eq!(info[6], 0xD2, "dongle hw_rev 0xD2 olmalı");
    assert_eq!(info[7], 12, "HALL_KEYS=12");
    assert_eq!(info[8], 4, "HALL_LAYERS=4");

    assert!(
        d.m.bus.unknown_mmio.is_empty(),
        "dongle unknown_mmio: {:08X?}",
        d.m.bus.unknown_mmio
    );
}
