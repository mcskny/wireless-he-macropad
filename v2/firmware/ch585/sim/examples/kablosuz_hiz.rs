//! Canlı kablosuz döngünün USB bağlı, radyo eşleşmemiş referansı. Hız sınırlayıcı ve HTTP yok.
use ch585_core::{
    rf::{RfMedium, RfMediumConfig},
    soc::Ch585Machine,
};
use macropad_sim::Kart;
use std::time::{Duration, Instant};
#[allow(dead_code)]
#[path = "../src/dongle.rs"]
mod dongle;
fn main() {
    let root = concat!(env!("CARGO_MANIFEST_DIR"), "/../build");
    let mut k = Kart::yeni(&std::fs::read(format!("{root}/klavye_ble_rf/klavye.elf")).unwrap());
    k.usb(true);
    let mut d =
        dongle::Dongle::yeni(&std::fs::read(format!("{root}/dongle_rf/dongle.elf")).unwrap());
    let mut rf = RfMedium::new(RfMediumConfig {
        delay_us: 25,
        ..Default::default()
    });
    let mut s = [Ch585Machine::new(), Ch585Machine::new()];
    for phase in 0..2 {
        let begin = Instant::now();
        let (mut tk, mut td, mut tr) = (Duration::ZERO, Duration::ZERO, Duration::ZERO);
        for _ in 0..40000 {
            let t = Instant::now();
            k.calis_us(50);
            tk += t.elapsed();
            let t = Instant::now();
            d.m.run_us(50);
            td += t.elapsed();
            let t = Instant::now();
            std::mem::swap(&mut k.m, &mut s[0]);
            std::mem::swap(&mut d.m, &mut s[1]);
            let now = s[0].bus.total_time_ns.max(s[1].bus.total_time_ns);
            rf.step(now, &mut s);
            s[0].dispatch_pending_ble_callback();
            s[1].dispatch_pending_ble_callback();
            std::mem::swap(&mut k.m, &mut s[0]);
            std::mem::swap(&mut d.m, &mut s[1]);
            tr += t.elapsed();
        }
        let t = begin.elapsed().as_secs_f64();
        println!(
            "phase {phase}: 2 simulated sec / {t:.3}s = {:.3}x k {:.3}s d {:.3}s rf+swap {:.3}s",
            2.0 / t,
            tk.as_secs_f64(),
            td.as_secs_f64(),
            tr.as_secs_f64()
        );
    }
}
