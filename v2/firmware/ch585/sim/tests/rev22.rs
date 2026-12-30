use ch585_core::peripherals::adc::AdcWaveform;
use macropad_sim::{rev22::charlieplex, Kart, Kaynak, Profil, ADC_VANA};

#[test]
fn charlieplex_yonleri_ve_hatalar() {
    for (i, (dir, out)) in [(3, 1), (3, 2), (6, 2), (6, 4)].into_iter().enumerate() {
        let (led, hata) = charlieplex(dir, out | !dir);
        assert_eq!(led, std::array::from_fn(|n| n == i));
        assert!(!hata);
    }
    assert_eq!(charlieplex(0, 7), ([false; 4], false));
    for (dir, out) in [(1, 1), (3, 3), (5, 1), (7, 2)] {
        assert!(charlieplex(dir, out).1);
    }
}

#[test]
fn ichg_ve_pa14() {
    let elf = std::fs::read(concat!(
        env!("CARGO_MANIFEST_DIR"),
        "/../build/klavye/klavye.elf"
    ))
    .unwrap();
    let mut k = Kart::profille(&elf, Profil::Rev22);
    k.m.bus.gpio.pb_dir = (1 << 4) | (1 << 11) | (1 << 16) | (1 << 21);
    for (n, ma) in [400, 750, 1150, 1500].into_iter().enumerate() {
        k.m.bus.gpio.pb_out = (((n & 1) << 4) | ((n >> 1) << 11)) as u32;
        assert_eq!(k.ichg_ma(), ma);
        assert!(k.dig_vcc_acik());
    }
    k.m.bus.gpio.pb_out = 1 << 16;
    assert_eq!(k.pa14_mv(), 1650.0);
    k.m.bus.gpio.pb_out |= 1 << 21;
    assert_eq!(k.pa14_mv(), 0.0);
    k.usb(true);
    for (kaynak, mv) in [
        (Kaynak::Varsayilan, 205),
        (Kaynak::A1_5, 460),
        (Kaynak::A3, 840),
    ] {
        k.kaynak = kaynak;
        k.tus(0, 0.0);
        assert!(matches!(k.m.bus.adc.channels[ADC_VANA], AdcWaveform::Dc(v) if v == mv));
    }
}
