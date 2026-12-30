//! 28.12 eşit KTM yerleşimi: 12 tuş, gerçek klavye.elf, derin uyku -> yavaş basış -> uyanma -> bırakma -> yeniden uyku.
use ch585_core::peripherals::sys::PowerMode;
use macropad_sim::*;
const T: [f32; 12] = [1.911, 1.931, 1.911, 1.917, 1.916, 1.917, 1.917, 1.917, 1.917, 1.911, 1.928, 1.911];
const B: [f32; 12] = [1.476, 1.501, 1.475, 1.48, 1.479, 1.48, 1.481, 1.481, 1.48, 1.475, 1.497, 1.475];
const AD: [&str; 12] = ["MX3", "MX2", "MX1", "MX6", "MX5", "MX4", "MX9", "MX8", "MX7", "MX12", "MX11", "MX10"];
fn ac(usb: bool) -> Kart {
    let elf = std::fs::read(std::env::var("KLAVYE_ELF").unwrap_or_else(|_| concat!(env!("CARGO_MANIFEST_DIR"), "/../build/klavye/klavye.elf").into())).unwrap();
    let mut k = Kart::yeni(&elf);
    k.ktm_alan_modeli = Some(false); // eşik mm değil, alan modeli (4,5 / 3,6 mT)
    k.usb(usb); k.calis_us(150_000); k
}
fn uyudu(k: &mut Kart) -> bool { for _ in 0..80 { k.calis_us(100_000); if !k.analog_acik() && matches!(k.m.bus.power_mode, PowerMode::Sleep) { return true; } } false }
fn wake(k: &Kart) -> bool { k.m.bus.gpio.effective_pb_pin() & 1 == 0 }
fn dene(i: usize) {
    let mut k = ac(false);
    assert!(uyudu(&mut k), "{}: ilk uyku yok", AD[i]);
    let rst = k.m.bus.sys.reset_flag;
    let (mut tetik, mut mm) = (None, 0.0f32);
    while mm < 3.9 { mm += 0.02; k.tus(i, mm); k.calis_us(2_000); if wake(&k) { tetik = Some(mm); break; } }
    let tetik = tetik.expect("uyanmadı");
    // hızlı basış yerine uyanma gecikmesi: hattın inişinden analog beslemenin açılışına
    k.calis_us(100_000); assert!(k.analog_acik(), "{}: analog açılmadı", AD[i]);
    let u0 = k.uart2().len();
    k.tus(i, 3.9); k.calis_us(100_000); assert!(k.uart2().len() > u0);
    let (mut birak, mut mm) = (None, 3.9f32);
    while mm > 0.0 { mm -= 0.02; k.tus(i, mm.max(0.0)); k.calis_us(2_000); if !wake(&k) { birak = Some(mm); break; } }
    let birak = birak.expect("bırakmadı"); k.tus(i, 0.0);
    let yeniden = uyudu(&mut k);
    // ikinci uyanma: tek adımda tam basış, gecikme
    k.tus(i, 3.9); let mut us = 0; while !k.analog_acik() && us < 50_000 { k.calis_us(50); us += 50; }
    assert!((tetik - T[i]).abs() < 0.03 && (birak - B[i]).abs() < 0.03, "{}: {tetik} / {birak}", AD[i]);
    println!("SONUC {:5} uyanma {:.2} mm  birakma {:.2} mm  yeniden_uyku {}  analog_acilis {} us  reset {}  uyari {}", AD[i], tetik, birak, yeniden, us, k.m.bus.sys.reset_flag != rst, k.uyari.len());
    assert!(yeniden && us < 50_000 && k.uyari.is_empty());
}
macro_rules! t { ($($n:ident $i:expr),*) => { $(#[test] fn $n() { dene($i); })* } }
t!(a0 0, a1 1, a2 2, a3 3, a4 4, a5 5, a6 6, a7 7, a8 8, a9 9, b0 10, b1 11);
#[test]
fn varsayilan_esikler_ve_bosta_alan() {
    let k = ac(true);
    for i in 0..12 {
        assert!((k.ayar.ktm_tetik_mm[i] - T[i]).abs() < 0.002 && (k.ayar.ktm_birak_mm[i] - B[i]).abs() < 0.002);
        assert!(manyetik_veri::alan_tus(false, i, 0.0) < 1.8, "boşta alan bırakma eşiğine yakın");
    }
}
#[test]
fn usb_12_tus() {
    let mut k = ac(true); let mut ok = 0;
    let rap = |k: &Kart| k.m.bus.usbhs.in_packets.iter().rev().find(|p| p.ep == 1 && p.is_in).map(|p| kullanimlar(&p.data)).unwrap_or_default();
    for i in 0..12 { k.tus(i, 3.9); k.calis_us(20_000); let b = rap(&k); k.tus(i, 0.0); k.calis_us(20_000); if b == vec![4 + i as u8] && rap(&k).is_empty() { ok += 1; } }
    let e = 4; let mut mm = 0.0f32; while rap(&k).is_empty() && mm < 3.9 { mm += 0.02; k.tus(e, mm); k.calis_us(3_000); }
    println!("SONUC USB dogru tus {}/12, MX5 analog basma {:.2} mm", ok, mm); assert_eq!(ok, 12);
}
