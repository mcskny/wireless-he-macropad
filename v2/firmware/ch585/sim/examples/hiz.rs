//! Rev 2.1, USB bağlı, sınırlayıcısız: cargo run --release --example hiz
use ch585_core::peripherals::sys::PowerMode;
use macropad_sim::Kart;
use std::time::Instant;

fn olc(k: &mut Kart, etiket: &str, kart_modeli: bool) {
    let bas = Instant::now();
    let t0 = k.m.bus.total_time_ns;
    let idle0 = k.m.bus.time_ns_by_mode[PowerMode::Idle as usize];
    let atlama0 = k.m.bus.sleep_skipped_ns;
    for _ in 0..250 {
        if kart_modeli {
            k.calis_us(2_000);
        } else {
            k.m.run_us(2_000);
        }
    }
    let dt = (k.m.bus.total_time_ns - t0) as f64;
    let hiz = dt / 1e9 / bas.elapsed().as_secs_f64();
    let idle = k.m.bus.time_ns_by_mode[PowerMode::Idle as usize] - idle0;
    println!(
        "{etiket}: {hiz:.3}×, Idle %{:.1}, atlanan {} µs",
        idle as f64 * 100.0 / dt,
        (k.m.bus.sleep_skipped_ns - atlama0) / 1000
    );
}

fn main() {
    let elf = std::fs::read(concat!(
        env!("CARGO_MANIFEST_DIR"),
        "/../build/klavye/klavye.elf"
    ))
    .unwrap();
    for kart_modeli in [true, false] {
        let mut k = Kart::yeni(&elf);
        k.usb(true);
        k.calis_us(120_000);
        olc(
            &mut k,
            if kart_modeli {
                "Açılış, kart"
            } else {
                "Açılış, yalnız çekirdek"
            },
            kart_modeli,
        );
        // Her iki geç karşılaştırmayı da aynı firmware ve kart durumundan başlat.
        let mut k = Kart::yeni(&elf);
        k.usb(true);
        k.calis_us(3_000_000);
        olc(
            &mut k,
            if kart_modeli {
                "3 s sonra, kart"
            } else {
                "3 s sonra, yalnız çekirdek"
            },
            kart_modeli,
        );
    }
}
