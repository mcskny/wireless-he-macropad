//! Kablosuz uçtan uca simülasyon testleri (BLE HID + 2,4 GHz RF Klavye <-> Dongle).
//!
//! Kapsam:
//!   k_ble_hid_uctan_uca               : build/klavye_ble/klavye.elf pil modunda (VBUS=false, Rev 2.1 Kart),
//!                                       Sanal BLE Central reklam -> bağlan -> eşleş/bond -> CCCD ->
//!                                       MX3 ('a'=0x04) bas/bırak NKRO bildirimi, UnknownMMIO=[]
//!   k_rf24g_klavye_ve_dongle_uctan_uca: build/klavye_rf/klavye.elf (pil + Rev 2.1 Kart) <->
//!                                       build/dongle_rf/dongle.elf (USB HS takılı) ortak RfMedium,
//!                                       eşleşme/bağlantı -> tuş bas/bırak -> dongle USB HID NKRO +
//!                                       Studio EP4 katman komutu aktarımı, UnknownMMIO=[]

#[allow(dead_code)]
#[path = "../src/dongle.rs"]
mod dongle;

use ch585_core::ble_stub::BleCentralState;
use ch585_core::rf::{RfMedium, RfMediumConfig};
use ch585_core::soc::Ch585Machine;
use macropad_sim::*;

fn klavye_ble_elf_yolu() -> String {
    std::env::var("KLAVYE_BLE_ELF").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../build/klavye_ble/klavye.elf").to_string()
    })
}

fn klavye_rf_elf_yolu() -> String {
    std::env::var("KLAVYE_RF_ELF").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../build/klavye_rf/klavye.elf").to_string()
    })
}

fn dongle_rf_elf_yolu() -> String {
    std::env::var("DONGLE_RF_ELF").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../build/dongle_rf/dongle.elf").to_string()
    })
}

fn katman_led_maskesi(k: &Kart) -> u8 {
    ((k.m.bus.gpio.effective_pb_pin() >> 18) & 0x0F) as u8
}

/// İki çipi (Rev 2.1 Kart + USB Dongle) ortak 2,4 GHz RfMedium üzerinde senkron ilerletir.
struct RfIkili {
    k: Kart,
    d: dongle::Dongle,
    rf: RfMedium,
    scratch: [Ch585Machine; 2],
    quantum_us: u64,
}

impl RfIkili {
    fn yeni(klavye_elf: &[u8], dongle_elf: &[u8]) -> Self {
        let mut k = Kart::yeni(klavye_elf);
        k.m.set_mac_address([0x58, 0x50, 0x00, 0x12, 0x34, 0x11]);
        k.usb(false);

        let mut d = dongle::Dongle::yeni(dongle_elf);
        d.m.set_mac_address([0x58, 0x50, 0x00, 0x12, 0x34, 0x22]);

        let rf = RfMedium::new(RfMediumConfig {
            delay_us: 25,
            jitter_us: 0,
            packet_loss_pct: 0.0,
            base_rssi_dbm: -42,
            ..Default::default()
        });

        Self {
            k,
            d,
            rf,
            scratch: [Ch585Machine::new(), Ch585Machine::new()],
            quantum_us: 50,
        }
    }

    fn calis_us(&mut self, toplam_us: u64) {
        let mut kalan = toplam_us;
        while kalan > 0 {
            let adim = kalan.min(self.quantum_us);
            self.k.calis_us(adim);
            self.d.m.run_us(adim);

            std::mem::swap(&mut self.k.m, &mut self.scratch[0]);
            std::mem::swap(&mut self.d.m, &mut self.scratch[1]);
            let now_ns = self.scratch[0]
                .bus
                .total_time_ns
                .max(self.scratch[1].bus.total_time_ns);
            self.rf.step(now_ns, &mut self.scratch);
            self.scratch[0].dispatch_pending_ble_callback();
            self.scratch[1].dispatch_pending_ble_callback();
            std::mem::swap(&mut self.k.m, &mut self.scratch[0]);
            std::mem::swap(&mut self.d.m, &mut self.scratch[1]);

            kalan -= adim;
        }
    }

    /// Dongle EP4 OUT üzerinden 64 B Vendor komutu yollar ve eşleşen yanıtı (msg_type >= 0x90) bekler.
    fn dongle_vendor(&mut self, typ: u8, seq: u8, payload: &[u8], timeout_us: u64) -> Option<Vec<u8>> {
        self.d.m.bus.usbhs.in_packets.clear();
        let mut p = vec![0u8; 64];
        p[..4].copy_from_slice(&[0x57, 0x01, typ, seq]);
        let n = payload.len().min(60);
        p[4..4 + n].copy_from_slice(&payload[..n]);
        self.d.m.bus.usbhs.queue_out_packet(4, p);

        let mut gecen = 0u64;
        while gecen < timeout_us {
            let parca = 5_000u64.min(timeout_us - gecen);
            self.calis_us(parca);
            gecen += parca;
            if let Some(pkt) = self
                .d
                .m
                .bus
                .usbhs
                .in_packets
                .iter()
                .find(|pkt| pkt.ep == 4 && pkt.is_in && pkt.data.len() >= 4 && pkt.data[2] >= 0x90 && pkt.data[3] == seq)
            {
                return Some(pkt.data.clone());
            }
        }
        None
    }

    fn dongle_son_kbd_raporu(&self) -> Option<Vec<u8>> {
        self.d
            .m
            .bus
            .usbhs
            .in_packets
            .iter()
            .rev()
            .find(|p| p.ep == 1 && p.is_in && p.data.len() == 16)
            .map(|p| p.data.clone())
    }
}

#[test]
fn k_ble_hid_uctan_uca() {
    let elf = std::fs::read(klavye_ble_elf_yolu())
        .expect("klavye_ble/klavye.elf yok; önce make PROJE=klavye BOARD_BLE_ENABLE=1 OUT=build/klavye_ble");
    let mut k = Kart::yeni(&elf);
    k.usb(false);

    // 1. Açılış + pilde BLE reklam başlangıcı (LSE + REST_CAL + transport_mgr -> ble_hid_start)
    k.calis_us(250_000);
    println!("BLE UART2:\n{}", k.uart2());
    println!("BLE events: {:?}", k.m.bus.ble.event_log);
    assert!(!k.vbus && !k.m.bus.usbhs.enumerated, "pil modunda USB kapalı kalmalı");
    assert!(
        k.m.bus.ble.advertising_enabled,
        "BLE reklamı başlamış olmalı; events={:?}",
        k.m.bus.ble.event_log
    );

    // 2. Sanal BLE Central taraması
    let scan = k.m.ble_scan().expect("BLE reklamı taranabilmeli");
    println!(
        "BLE scan: name={:?}, adv={}B, scan_rsp={}B",
        scan.device_name,
        scan.adv_data.len(),
        scan.scan_rsp_data.len()
    );
    assert!(scan.advertising);
    assert_eq!(scan.device_name.as_deref(), Some("Macropad v2"));

    // 3. Bağlan
    assert!(k.m.ble_connect([0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01]));
    k.calis_us(30_000);
    assert_eq!(k.m.bus.ble.central_state, BleCentralState::Connected);

    // 4. Eşleş / Bond -> DataFlash SNV kaydı (0x77000)
    assert!(k.m.ble_pair_and_bond());
    k.calis_us(20_000);
    assert_eq!(k.m.bus.ble.central_state, BleCentralState::PairedBonded);
    assert_eq!(k.m.bus.ble.bonds.len(), 1, "BLE bond kaydı oluşmalı");
    assert_eq!(
        &k.m.bus.flash[0x77000..0x77008],
        b"CH58BOND",
        "BLE bond kaydı DataFlash SNV (0x77000) alanına yazılmalı"
    );

    // 5. GATT HID bildirim CCCD'lerini etkinleştir
    let cccd_cnt = k.m.ble_enable_notifications();
    println!("BLE CCCD enabled count: {cccd_cnt}");
    assert!(cccd_cnt >= 4, "BAS + HID (KBD/CON/GP/BOOT) CCCD en az 4 olmalı, gelen: {cccd_cnt}");
    k.calis_us(30_000);

    // İlk senkron boş raporları temizle
    k.m.bus.ble.timestamped_hid_reports.clear();
    k.m.bus.ble.hid_reports.clear();

    // 6. MX3 (fiziksel tuş indeksi 0 -> HID 'a' = 0x04) tam basış
    k.tus(0, 3.9);
    k.calis_us(40_000);
    let bas_raporlari: Vec<Vec<u8>> = k
        .m
        .bus
        .ble
        .timestamped_hid_reports
        .iter()
        .filter(|r| r.data.len() == 16)
        .map(|r| r.data.clone())
        .collect();
    println!("BLE basış NKRO raporları: {bas_raporlari:02X?}");
    assert!(
        bas_raporlari.iter().any(|r| kullanimlar(r) == vec![0x04]),
        "MX3 basışı BLE HID NKRO bildiriminde 'a' (0x04) üretmeli, gelen: {bas_raporlari:02X?}"
    );

    // 7. MX3 bırakma -> boş NKRO raporu
    k.m.bus.ble.timestamped_hid_reports.clear();
    k.tus(0, 0.0);
    k.calis_us(40_000);
    let birak_raporlari: Vec<Vec<u8>> = k
        .m
        .bus
        .ble
        .timestamped_hid_reports
        .iter()
        .filter(|r| r.data.len() == 16)
        .map(|r| r.data.clone())
        .collect();
    println!("BLE bırakma NKRO raporları: {birak_raporlari:02X?}");
    assert!(
        birak_raporlari.iter().any(|r| kullanimlar(r).is_empty() && r[0] == 0),
        "MX3 bırakılınca boş BLE HID NKRO raporu gitmeli, gelen: {birak_raporlari:02X?}"
    );

    assert!(
        k.m.bus.unknown_mmio.is_empty(),
        "BLE unknown_mmio boş olmalı: {:08X?}",
        k.m.bus.unknown_mmio
    );
    assert!(k.uyari.is_empty(), "BLE kart uyarıları: {:?}", k.uyari);
}

#[test]
fn k_rf24g_klavye_ve_dongle_uctan_uca() {
    let klavye_elf = std::fs::read(klavye_rf_elf_yolu())
        .expect("klavye_rf/klavye.elf yok; önce make PROJE=klavye BOARD_RF_ENABLE=1 OUT=build/klavye_rf");
    let dongle_elf = std::fs::read(dongle_rf_elf_yolu()).expect(
        "dongle_rf/dongle.elf yok; önce make PROJE=dongle DONGLE_RF_ENABLE=1 DONGLE_STUDIO_BRIDGE_ENABLE=1 OUT=build/dongle_rf",
    );

    let mut ikili = RfIkili::yeni(&klavye_elf, &dongle_elf);

    // 1. Her iki çipi aç (klavye pilde 2.4G RF + eşleşme yayını, dongle USB HS tanınma)
    ikili.calis_us(200_000);
    println!("RF klavye UART2:\n{}", ikili.k.uart2());
    println!("RF klavye events: {:?}", ikili.k.m.bus.ble.rf.event_log);
    println!("RF dongle events: {:?}", ikili.d.m.bus.ble.rf.event_log);
    assert!(ikili.d.m.bus.usbhs.enumerated, "dongle USB HS tanınmalı");
    assert!(!ikili.k.vbus && !ikili.k.m.bus.usbhs.enumerated, "klavye pil modunda olmalı");

    // 2. Dongle EP4 üzerinden RF eşleştirme taraması başlat (STUDIO_VMSG_CMD_RF_CTRL=0x15, PAIR_START=0x01)
    let pair_rsp = ikili
        .dongle_vendor(0x15, 1, &[0x01, 0x00, 0x00], 40_000)
        .expect("dongle RF_CTRL PAIR_START yanıtı gelmedi");
    println!("RF_CTRL PAIR_START rsp: {:02X?}", &pair_rsp[..16]);
    assert_eq!(pair_rsp[2], 0x95, "RF_CTRL yanıtı 0x95 olmalı");
    assert_eq!(pair_rsp[4], 0x00, "PAIR_START status OK olmalı");

    // 3. Ortak RfMedium üzerinde eşleşme + hızlı paket akışı oturmasını bekle
    ikili.calis_us(80_000);
    println!(
        "Eşleşme sonrası: kbd_bound={}, dng_bound={}, sent={}, delivered={}, kbd_tx={}, dng_rx={}",
        ikili.k.m.bus.ble.rf.bound_connected,
        ikili.d.m.bus.ble.rf.bound_connected,
        ikili.rf.total_sent,
        ikili.rf.total_delivered,
        ikili.k.m.bus.ble.rf.tx_count,
        ikili.d.m.bus.ble.rf.rx_count
    );
    assert!(ikili.k.m.bus.ble.rf.bound_connected, "klavye RF eşleşmiş olmalı");
    assert!(ikili.d.m.bus.ble.rf.bound_connected, "dongle RF eşleşmiş olmalı");
    assert!(ikili.rf.total_delivered >= 10, "en az 10 RF paketi teslim edilmeli");

    // 4. Klavye MX3 (indeks 0 -> katman 0 'a' = 0x04) basış -> Dongle USB HID EP1 NKRO
    ikili.d.m.bus.usbhs.in_packets.clear();
    ikili.k.tus(0, 3.9);
    ikili.calis_us(50_000);
    let bas_kbd = ikili
        .dongle_son_kbd_raporu()
        .expect("dongle USB EP1 klavye raporu gelmedi");
    println!("RF->Dongle basış EP1 NKRO: {bas_kbd:02X?}, kullanimlar={:02X?}", kullanimlar(&bas_kbd));
    assert_eq!(
        kullanimlar(&bas_kbd),
        vec![0x04],
        "MX3 basışı dongle EP1'de 'a' (0x04) üretmeli"
    );

    // 5. Klavye MX3 bırakma -> Dongle USB HID EP1 boş NKRO raporu
    ikili.d.m.bus.usbhs.in_packets.clear();
    ikili.k.tus(0, 0.0);
    ikili.calis_us(50_000);
    let birak_kbd = ikili
        .dongle_son_kbd_raporu()
        .expect("dongle bırakma EP1 klavye raporu gelmedi");
    println!("RF->Dongle bırakma EP1 NKRO: {birak_kbd:02X?}, kullanimlar={:02X?}", kullanimlar(&birak_kbd));
    assert!(
        kullanimlar(&birak_kbd).is_empty() && birak_kbd[0] == 0,
        "MX3 bırakılınca dongle EP1'de boş NKRO raporu gitmeli"
    );

    // 6. Studio EP4 üzerinden katman değiştirme komutu (CMD_SET_LAYER=0x13, katman=2) ->
    //    Dongle -> RF kontrol çerçevesi -> Klavye katman=2 (PB20/D10) -> ACK -> Dongle EP4 RSP_SET_LAYER (0x93)
    assert_eq!(katman_led_maskesi(&ikili.k), 0b0001, "başlangıçta klavye katman 0 (PB18) olmalı");
    let layer_rsp = ikili
        .dongle_vendor(0x13, 2, &[2u8], 250_000)
        .expect("Studio CMD_SET_LAYER yanıtı zaman aşımına uğradı");
    println!("Studio SET_LAYER(2) rsp: {:02X?}", &layer_rsp[..8]);
    assert_eq!(layer_rsp[2], 0x93, "CMD_SET_LAYER yanıtı RSP_SET_LAYER (0x93) olmalı");
    assert_eq!(layer_rsp[4], 0x00, "SET_LAYER status OK olmalı");
    assert_eq!(layer_rsp[5], 2u8, "SET_LAYER aktif katman 2 dönmeli");

    // Klavye katman LED'i (D10 = PB20 = 0b0100) güncellenmiş olmalı
    assert_eq!(
        katman_led_maskesi(&ikili.k),
        0b0100,
        "klavye RF üzerinden katman 2 (PB20/D10) durumuna geçmiş olmalı"
    );

    // Dongle RF_CTRL GET_STATUS (0x15, subcmd=0x00) ile link_up, bound, kbd_active_layer=2 ve peer MAC doğrula
    let st_rsp = ikili
        .dongle_vendor(0x15, 3, &[0x00], 40_000)
        .expect("dongle RF_CTRL GET_STATUS yanıtı gelmedi");
    println!("Studio RF_CTRL GET_STATUS rsp: {:02X?}", &st_rsp[..24]);
    assert_eq!(st_rsp[2], 0x95);
    assert_eq!(st_rsp[4], 0x00, "GET_STATUS status OK olmalı");
    assert_ne!(st_rsp[7] & 0x01, 0, "STUDIO_RF_FLAG_LINK_UP etkin olmalı");
    assert_ne!(st_rsp[7] & 0x02, 0, "STUDIO_RF_FLAG_BOUND etkin olmalı");
    assert_eq!(st_rsp[9], 2u8, "dongle kbd_active_layer=2 raporlamalı");
    assert_eq!(
        &st_rsp[18..24],
        &[0x58, 0x50, 0x00, 0x12, 0x34, 0x11],
        "dongle peer_addr klavye MAC adresiyle eşleşmeli"
    );

    // Katman 0'a geri dön (CMD_SET_LAYER=0x13, katman=0) ve MX3 -> 'a' (0x04) akışının sürdüğünü doğrula
    let layer0_rsp = ikili
        .dongle_vendor(0x13, 4, &[0u8], 250_000)
        .expect("Studio CMD_SET_LAYER(0) yanıtı zaman aşımına uğradı");
    assert_eq!(layer0_rsp[2], 0x93);
    assert_eq!(layer0_rsp[4], 0x00);
    assert_eq!(layer0_rsp[5], 0u8);
    assert_eq!(katman_led_maskesi(&ikili.k), 0b0001, "klavye tekrar katman 0 (PB18/D8) olmalı");

    ikili.d.m.bus.usbhs.in_packets.clear();
    ikili.k.tus(0, 3.9);
    ikili.calis_us(50_000);
    let tekrar_kbd = ikili
        .dongle_son_kbd_raporu()
        .expect("katman 0 dönüşü sonrası MX3 basış raporu gelmedi");
    assert_eq!(
        kullanimlar(&tekrar_kbd),
        vec![0x04],
        "katman 0 dönüşü sonrası MX3 dongle EP1'de tekrar 'a' (0x04) üretmeli"
    );
    ikili.k.tus(0, 0.0);
    ikili.calis_us(50_000);
    let tekrar_birak = ikili
        .dongle_son_kbd_raporu()
        .expect("katman 0 dönüşü sonrası MX3 bırakma raporu gelmedi");
    assert!(
        kullanimlar(&tekrar_birak).is_empty() && tekrar_birak[0] == 0,
        "katman 0 dönüşü sonrası MX3 bırakılınca boş rapor gitmeli"
    );

    assert!(
        ikili.k.m.bus.unknown_mmio.is_empty(),
        "klavye RF unknown_mmio boş olmalı: {:08X?}",
        ikili.k.m.bus.unknown_mmio
    );
    assert!(
        ikili.d.m.bus.unknown_mmio.is_empty(),
        "dongle RF unknown_mmio boş olmalı: {:08X?}",
        ikili.d.m.bus.unknown_mmio
    );
    assert!(ikili.k.uyari.is_empty(), "klavye RF uyarıları: {:?}", ikili.k.uyari);
}
