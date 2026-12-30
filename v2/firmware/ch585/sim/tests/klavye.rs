//! Klavye firmware'i (build/klavye/klavye.elf) + kart modeli testleri.
//! Çalıştırma (v2/firmware/ch585/sim içinde): cargo test --release -- --nocapture --test-threads=1
//! Başka ELF: KLAVYE_ELF=/yol/klavye.elf cargo test ...
use ch585_core::peripherals::gpio::ExtPinDrive;
use macropad_sim::*;

fn elf_yolu() -> String {
    std::env::var("KLAVYE_ELF").unwrap_or_else(|_| concat!(env!("CARGO_MANIFEST_DIR"), "/../build/klavye/klavye.elf").to_string())
}

fn ac(usb: bool) -> Kart {
    let elf = std::fs::read(elf_yolu()).expect("klavye.elf yok; önce make PROJE=klavye");
    let mut k = Kart::yeni(&elf);
    k.usb(usb);
    k.calis_us(150_000);
    k
}

fn son_rapor(k: &Kart) -> Option<Vec<u8>> {
    k.m.bus.usbhs.in_packets.iter().rev().find(|p| p.ep == 1 && p.is_in).map(|p| p.data.clone())
}
fn basili(k: &Kart) -> Vec<u8> {
    son_rapor(k).map(|r| kullanimlar(&r)).unwrap_or_default()
}

fn vendor(k: &mut Kart, typ: u8, seq: u8, payload: &[u8]) -> Option<Vec<u8>> {
    k.m.bus.usbhs.in_packets.clear();
    let mut p = vec![0u8; 64];
    p[..4].copy_from_slice(&[0x57, 0x01, typ, seq]);
    p[4..4 + payload.len()].copy_from_slice(payload);
    k.m.bus.usbhs.queue_out_packet(4, p);
    k.calis_us(20_000);
    k.m.bus.usbhs.in_packets.iter().find(|p| p.ep == 4 && p.is_in && p.data.len() >= 4 && p.data[2] >= 0x90).map(|p| p.data.clone())
}

#[test]
fn k1_acilis_usb() {
    let k = ac(true);
    let u = k.uart2();
    println!("{u}");
    assert!(u.contains("CHIP=0x93") && u.contains("REST_CAL N=16"));
    assert!(u.contains("VBAT=3"), "pil ~3,7 V okunmalı");
    assert!(k.m.bus.usbhs.enumerated);
    assert_eq!(k.m.bus.usbhs.hid_report_descs.len(), 4);
    assert!(k.analog_acik(), "firmware VCC_ANALOG'u (PB16) açmadı");
    assert!(k.dig_vcc_acik(), "firmware DIG_VCC'yi (PB4 LOW) açmadı");
    assert!(k.m.bus.unknown_mmio.is_empty(), "{:08X?}", k.m.bus.unknown_mmio);
    assert!(k.uyari.is_empty(), "{:?}", k.uyari);
}

#[test]
fn k2_her_tus_tam_basis() {
    let mut k = ac(true);
    let mut hata = vec![];
    for i in 0..TUS {
        k.tus(i, 3.9);
        k.calis_us(20_000);
        let b = basili(&k);
        k.tus(i, 0.0);
        k.calis_us(20_000);
        let s = basili(&k);
        println!("tuş {i:2}: bas {b:02X?} bırak {s:02X?}");
        if b != vec![0x04 + i as u8] || !s.is_empty() {
            hata.push(i);
        }
    }
    assert!(hata.is_empty(), "{hata:?}");
}

#[test]
fn k3_yol_taramasi_tetik_ve_histerezis() {
    let mut k = ac(true);
    let i = 4;
    let mut tetik = None;
    let mut mm = 0.0f32;
    while mm <= 3.9 {
        k.tus(i, mm);
        k.calis_us(3_000);
        if !basili(&k).is_empty() {
            tetik = Some(mm);
            break;
        }
        mm += 0.05;
    }
    let mut birak = None;
    while mm >= 0.0 {
        k.tus(i, mm);
        k.calis_us(3_000);
        if basili(&k).is_empty() {
            birak = Some(mm);
            break;
        }
        mm -= 0.05;
    }
    println!(
        "analog: tetik {tetik:?} mm, bırakma {birak:?} mm | alan dinlenme {:.1} mT, dipte {:.0} mT",
        k.alan_mt(0.0),
        k.alan_mt(3.9)
    );
    assert!(tetik.is_some() && birak.is_some() && birak < tetik);
}

#[test]
fn k4_ktm_uyanma_hatti_ve_histerezis() {
    let mut k = ac(true);
    let wake = |k: &Kart| k.m.bus.gpio.effective_pb_pin() & 1 != 0;
    assert!(wake(&k), "boştayken WAKEUP (PB0) HIGH olmalı");
    k.tus(7, 1.5);
    k.calis_us(1_000);
    assert!(wake(&k), "1,5 mm < 1,92 mm tetik: WAKEUP HIGH kalmalı");
    k.tus(7, 2.1);
    k.calis_us(1_000);
    assert!(!wake(&k), "2,1 mm: KTM tetikledi, WAKEUP LOW olmalı");
    k.tus(7, 1.7);
    k.calis_us(1_000);
    assert!(!wake(&k), "1,7 mm > 1,48 bırakma: histerezis, hâlâ LOW");
    k.tus(7, 1.0);
    k.calis_us(1_000);
    assert!(wake(&k), "1,0 mm: bıraktı, HIGH");
    println!("KTM tetik 1,92 / bırakma 1,48 mm, WAKEUP doğru");
}

#[test]
fn k5_74hc165_bitbang_modeli() {
    // Firmware henüz 74HC165'i okumuyor; modeli MCU pinlerini doğrudan sürerek sına.
    let mut k = ac(true);
    k.tus(0, 3.0); // K0 → U29.A
    k.tus(11, 3.0); // K11 → U30.D
    k.layer_btn = true; // U30.F
    k.calis_us(100);
    let g = &mut k.m.bus.gpio;
    g.pb_dir |= (1 << PB_SR_LATCH) | (1 << PB_SR_SCK);
    g.pb_out &= !((1 << PB_SR_LATCH) | (1 << PB_SR_SCK)); // SH/~LD LOW: yükle
    k.kart_adim();
    k.m.bus.gpio.pb_out |= 1 << PB_SR_LATCH; // kaydırma kipi
    k.kart_adim();
    let mut bitler = vec![];
    for _ in 0..16 {
        let ext = k.m.bus.gpio.ext_pb[PB_SR_DATA as usize];
        bitler.push(matches!(ext, ExtPinDrive::High) as u8);
        k.m.bus.gpio.pb_out |= 1 << PB_SR_SCK;
        k.kart_adim();
        k.m.bus.gpio.pb_out &= !(1 << PB_SR_SCK);
        k.kart_adim();
    }
    println!("165 çıkış (U29.H→A, U30.H→A): {bitler:?}");
    // U29: H..A = K7..K0 → K0 basılı → son bit (A) 0
    assert_eq!(&bitler[0..8], &[1, 1, 1, 1, 1, 1, 1, 0]);
    // U30: H,G = GND(0), F = LAYER(basılı 0), E = ENC(1), D = K11 (0), C,B,A = 1
    assert_eq!(&bitler[8..16], &[0, 0, 0, 1, 0, 1, 1, 1]);
}

#[test]
fn k6_vendor_ve_durum_ledleri() {
    let mut k = ac(true);
    assert_eq!(vendor(&mut k, 0x10, 1, &[]).map(|p| p[2]), Some(0x90));
    assert_eq!(vendor(&mut k, 0x12, 2, &[]).map(|p| p[2]), Some(0x92));
    for l in 0..4u8 {
        assert_eq!(vendor(&mut k, 0x13, 3 + l, &[l]).map(|p| p[2]), Some(0x93));
    }
    assert_eq!(vendor(&mut k, 0x13, 9, &[9]).map(|p| p[2]), Some(0xFF));
}

#[test]
fn k7_usb_cek_tak_ve_sarj() {
    let mut k = ac(true);
    k.calis_us(50_000);
    println!("USB takılı: şarj={} uyarı={:?}", k.sarj_ediyor(), k.uyari);
    assert!(k.sarj_ediyor(), "USB varken şarj açık olmalı (CHG_EN LOW/boş)");
    k.usb(false);
    k.calis_us(100_000);
    assert!(!k.sarj_ediyor());
    k.usb(true);
    k.calis_us(250_000);
    assert!(k.m.bus.usbhs.enumerated, "yeniden takınca tanınmadı");
    k.m.bus.usbhs.in_packets.clear();
    k.tus(5, 3.9);
    k.calis_us(20_000);
    assert_eq!(basili(&k), vec![0x09]);
    assert!(k.uyari.is_empty(), "{:?}", k.uyari);
}

#[test]
fn k8_analog_besleme_ve_pil() {
    let mut k = ac(true);
    // Analog ray %5 düşük (LP5907 sapması) → oransal ölçüm, sahte basış yok
    k.ayar.vcc_analog_mv = 3135.0;
    k.tus(0, 0.0);
    k.calis_us(60_000);
    assert!(basili(&k).is_empty(), "besleme düşüşü sahte basış üretti");
    // Pil 3,4 V
    k.pil(3400.0);
    k.calis_us(250_000);
    let son = k.uart2().lines().rev().find(|l| l.starts_with("T=")).unwrap_or("").to_string();
    let u = k.m.bus.usbhs.in_packets.iter().filter(|p| p.ep == 4 && p.data[2] == 0x02).count();
    println!("vendor metin paketi {u}, son UART satırı: {son}");
}

#[test]
fn k9_pilde_usb_kapali() {
    let k = ac(false);
    assert!(!k.m.bus.usbhs.enumerated);
    assert!(k.uyari.is_empty(), "{:?}", k.uyari);
}
