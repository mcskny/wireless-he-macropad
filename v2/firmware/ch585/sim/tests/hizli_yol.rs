//! Kart modelinin tek-adım referansıyla karşılaştırması ve sınırlayıcısız hız ölçümü.
use ch585_core::peripherals::sys::PowerMode;
use macropad_sim::{
    kullanimlar, Kart, Profil, PB_NEOPIXEL, PB_SR_DATA, PB_SR_LATCH, PB_SR_SCK, PB_WAKEUP, TUS,
};
use std::{path::Path, time::Instant};

fn kart(profil: Profil) -> Kart {
    let klasor = match profil {
        Profil::Rev21 => "klavye",
        Profil::Rev22 => "klavye22",
    };
    let yol = Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("../build")
        .join(klasor)
        .join("klavye.elf");
    Kart::profille(&std::fs::read(yol).unwrap(), profil)
}

#[derive(PartialEq, Debug)]
struct Iz {
    hid: Vec<(u8, Vec<u8>)>,
    sr_bitleri: Vec<bool>,
    rgb_kenarlari: Vec<(u64, bool)>,
    uyanma: Vec<bool>,
    renkler: [[u8; 3]; TUS],
}

fn senaryo(profil: Profil, ilerlet: fn(&mut Kart, u64)) -> Iz {
    let mut k = kart(profil);
    k.m.bus.logic.max_samples = 200_000;
    k.usb(true);
    ilerlet(&mut k, 120_000);
    k.tus(0, 3.9);
    ilerlet(&mut k, 20_000);
    k.tus(0, 0.0);
    ilerlet(&mut k, 20_000);
    k.layer_btn = true;
    ilerlet(&mut k, 40_000);
    k.layer_btn = false;
    ilerlet(&mut k, 40_000);

    let hid: Vec<_> =
        k.m.bus
            .usbhs
            .in_packets
            .iter()
            .filter(|p| p.is_in && matches!(p.ep, 1 | 2))
            .map(|p| (p.ep, p.data.clone()))
            .collect();
    let tuslar: Vec<_> = hid
        .iter()
        .filter(|(ep, _)| *ep == 1)
        .map(|(_, data)| kullanimlar(data))
        .collect();
    assert!(
        tuslar.windows(2).any(|r| r[0] == [4] && r[1].is_empty()),
        "A bas/bırak raporları: {tuslar:?}"
    );
    assert!(k.rgb.kare >= 2);
    assert_eq!(k.rgb.pencere_disi, 0);

    let mut iz = Iz {
        hid,
        sr_bitleri: vec![],
        rgb_kenarlari: vec![],
        uyanma: vec![],
        renkler: k.rgb.renkler,
    };
    let ornekler = &k.m.bus.logic.samples;
    for cift in ornekler.windows(2) {
        let once = cift[0].pb;
        let sonra = cift[1].pb;
        let fark = once ^ sonra;
        if fark & (1 << PB_NEOPIXEL) != 0 {
            iz.rgb_kenarlari
                .push((cift[1].time_ns, sonra & (1 << PB_NEOPIXEL) != 0));
        }
        if fark & (1 << PB_WAKEUP) != 0 {
            iz.uyanma.push(sonra & (1 << PB_WAKEUP) != 0);
        }
        if once & (1 << PB_SR_SCK) == 0
            && sonra & (1 << PB_SR_SCK) != 0
            && sonra & (1 << PB_SR_LATCH) != 0
        {
            iz.sr_bitleri.push(once & (1 << PB_SR_DATA) != 0);
        }
    }
    assert!(iz.rgb_kenarlari.len() >= 2 * 24 * TUS);
    assert!(iz.sr_bitleri.contains(&true) && iz.sr_bitleri.contains(&false));
    assert!(iz.uyanma.windows(2).any(|cift| cift == [false, true]));
    iz
}

#[test]
fn iki_revizyonda_hid_sr_rgb_ve_uyanma_izleri() {
    for profil in [Profil::Rev21, Profil::Rev22] {
        let eski = senaryo(profil, Kart::calis_us_referans);
        let yeni = senaryo(profil, Kart::calis_us);
        assert_eq!(yeni.hid, eski.hid, "{profil:?}: HID paketleri");
        assert_eq!(yeni.uyanma, eski.uyanma, "{profil:?}: PB0 uyanma sırası");
        assert_eq!(yeni.renkler, eski.renkler, "{profil:?}: RGB");
        for (ad, ayni, sayi) in [
            (
                "74HC165",
                yeni.sr_bitleri == eski.sr_bitleri,
                yeni.sr_bitleri.len(),
            ),
            (
                "RGB kenar zamanı",
                yeni.rgb_kenarlari == eski.rgb_kenarlari,
                yeni.rgb_kenarlari.len(),
            ),
        ] {
            assert!(ayni, "{profil:?}: {ad} farklı ({sayi} örnek)");
        }
    }
}

#[test]
#[ignore = "Makine yüküne duyarlı kabul ölçümü; release derlemede tek başına çalıştır"]
fn iki_revizyonda_aktif_tarama_hizi() {
    for profil in [Profil::Rev21, Profil::Rev22] {
        let mut hiz = [0.0; 3];
        for olcum in &mut hiz {
            let mut k = kart(profil);
            k.usb(true);
            k.calis_us(120_000);
            let bas = Instant::now();
            k.tus(0, 3.9);
            k.calis_us(100_000);
            k.tus(0, 0.0);
            k.calis_us(100_000);
            *olcum = 0.2 / bas.elapsed().as_secs_f64();
            assert!(matches!(k.m.bus.power_mode, PowerMode::Active | PowerMode::Idle));
        }
        hiz.sort_by(f64::total_cmp);
        eprintln!("{profil:?}: {hiz:.3?} ×");
        assert!(hiz[1] >= 1.0, "{profil:?}: ortanca hız {:.3}×", hiz[1]);
    }
}
