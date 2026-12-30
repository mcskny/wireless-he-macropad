//! Aynı HTTP işleyicisi ve çalışan ELF. Testin TCP port iznine ihtiyacı yoktur.
#[allow(dead_code)]
#[path = "../src/bin/canli.rs"]
mod canli;
use macropad_sim::Profil;
use std::io::{Cursor, Read, Write};
use std::time::{Duration, Instant};

struct Kanal {
    istek: Cursor<Vec<u8>>,
    cevap: Vec<u8>,
}
impl Read for Kanal {
    fn read(&mut self, buf: &mut [u8]) -> std::io::Result<usize> {
        self.istek.read(buf)
    }
}
impl Write for Kanal {
    fn write(&mut self, buf: &[u8]) -> std::io::Result<usize> {
        self.cevap.write(buf)
    }
    fn flush(&mut self) -> std::io::Result<()> {
        Ok(())
    }
}
fn request(api: &canli::Api, body: Option<&str>) -> (u16, String) {
    let req = match body {
        None => "GET /durum HTTP/1.1\r\n\r\n".into(),
        Some(b) => format!("POST /komut HTTP/1.1\r\nContent-Type: application/json\r\nContent-Length: {}\r\n\r\n{}", b.len(), b),
    };
    let mut kanal = Kanal {
        istek: Cursor::new(req.into_bytes()),
        cevap: Vec::new(),
    };
    canli::istek(&mut kanal, api).unwrap();
    let r = String::from_utf8(kanal.cevap).unwrap();
    let status = r.split_whitespace().nth(1).unwrap().parse().unwrap();
    (status, r.split_once("\r\n\r\n").unwrap().1.into())
}
fn http(api: &canli::Api, body: Option<&str>) -> String {
    let (status, json) = request(api, body);
    assert_eq!(status, if body.is_some() { 202 } else { 200 });
    json
}
fn sayi(s: &str, alan: &str) -> u64 {
    s.split_once(&format!("\"{alan}\":"))
        .unwrap()
        .1
        .split(',')
        .next()
        .unwrap()
        .parse()
        .unwrap()
}
fn bekle(api: &canli::Api, kosul: impl Fn(&str) -> bool) -> String {
    let start = Instant::now();
    loop {
        let s = http(api, None);
        if kosul(&s) {
            return s;
        }
        assert!(start.elapsed() < Duration::from_secs(25), "{s}");
        std::thread::sleep(Duration::from_millis(25));
    }
}

#[test]
fn canli_rgb_profilleri() {
    for (elf, profil) in [(canli::ELF, Profil::Rev21), (canli::ELF22, Profil::Rev22)] {
        let (api, worker) = canli::profille_baslat(std::fs::read(elf).unwrap(), profil);
        let sonuc = std::panic::catch_unwind(|| {
            let start = Instant::now();
            let s = bekle(&api, |s| {
                s.contains("[0, 45, 64]") && s.contains("\"usb_tanindi\":true")
            });
            assert!(
                s.contains("\"katman\":0")
                    && s.contains("\"guc_modu\":")
                    && s.contains("\"rgb_fps\":")
            );
            assert_eq!(
                sayi(&s, "rev"),
                if profil == Profil::Rev21 { 21 } else { 22 }
            );
            if profil == Profil::Rev22 {
                http(&api, Some(r#"{"cc_mv":1680}"#));
                let r = bekle(&api, |s| s.contains("\"cc_mv\":1680"));
                assert!(r.contains("\"dig\":true") && !r.contains("\"ichg_ma\":null"));
            }
            http(&api, Some(r#"{"layer_btn":true}"#));
            let s = bekle(&api, |s| s.contains("\"layer_btn\":true"));
            assert!(s.contains("\"katman\":0"));
            let n = sayi(&s, "kare");
            http(&api, Some(r#"{"layer_btn":false}"#));
            let s = bekle(&api, |s| s.contains("\"katman\":1") && sayi(s, "kare") > n);
            println!(
                "{profil:?}: {} kare / {} µs / {:.3} s, ihlal={}",
                sayi(&s, "kare"),
                sayi(&s, "zaman_us"),
                start.elapsed().as_secs_f64(),
                sayi(&s, "pencere_disi")
            );
            assert_eq!(sayi(&s, "pencere_disi"), 0);
            let idle = Instant::now();
            std::thread::sleep(Duration::from_millis(1500));
            let idle_end = http(&api, None);
            println!(
                "{profil:?} sabit katmanda: {} yeni kare / {:.3} s, {} µs emülasyon",
                sayi(&idle_end, "kare") - sayi(&s, "kare"),
                idle.elapsed().as_secs_f64(),
                sayi(&idle_end, "zaman_us") - sayi(&s, "zaman_us")
            );
            http(&api, Some(r#"{"pil":3000}"#));
            let r = bekle(&api, |s| {
                s.contains("\"v5\":false") && s.matches("[0, 0, 0]").count() == 12
            });
            assert!(r.contains("\"rgb\":["));
        });
        drop(api);
        worker.join().unwrap();
        if let Err(e) = sonuc {
            std::panic::resume_unwind(e);
        }
    }
}

#[test]
fn studio_usb_katman_rgb() {
    for (elf, profil) in [(canli::ELF, Profil::Rev21), (canli::ELF22, Profil::Rev22)] {
        let (api, worker) = canli::profille_baslat(std::fs::read(elf).unwrap(), profil);
        bekle(&api, |s| {
            s.contains("\"usb_tanindi\":true") && s.contains("[0, 45, 64]")
        });
        let post = |body: &str| request(&api, Some(body)).0;
        assert_eq!(post(r#"{"layer":4}"#), 400);
        assert_eq!(post(r#"{"rgb_hex":"ab"}"#), 400);
        assert_eq!(post(r#"{"layer":3}"#), 200);
        let layer = bekle(&api, |s| {
            s.contains("\"katman\":3") && s.matches("[55, 10, 50]").count() == 12
        });
        let frame = |s: &str| {
            s.split_once("\"rgb\":")
                .unwrap()
                .1
                .split_once(",\"kare\":")
                .unwrap()
                .0
                .to_owned()
        };
        let firmware_rgb = frame(&layer);
        // 12 pikselin her birine farklı renk. Şarj parlaklık sınırını hesaba kat.
        let rgb: Vec<[u8; 3]> = (0..12).map(|i| [255, 20 * i, 255 - 20 * i]).collect();
        let hex: String = rgb.iter().flatten().map(|b| format!("{b:02x}")).collect();
        assert_eq!(post(&format!(r#"{{"rgb_hex":"{hex}"}}"#)), 200);
        let s = bekle(&api, |s| {
            let actual = frame(s);
            let Some(max) = actual
                .trim_start_matches('[')
                .split(',')
                .next()
                .and_then(|v| v.parse::<u16>().ok())
            else {
                return false;
            };
            let expected: Vec<_> = rgb
                .iter()
                .map(|pixel| pixel.map(|c| (c as u16 * max + 127) / 255))
                .collect();
            max > 0 && actual == format!("{expected:?}")
        });
        assert_eq!(sayi(&s, "pencere_disi"), 0);
        assert_eq!(post(r#"{"rgb_live":false}"#), 200);
        bekle(&api, |s| frame(s) == firmware_rgb);
        http(&api, Some(r#"{"usb":false}"#));
        bekle(&api, |s| s.contains("\"vbus\":false"));
        assert_eq!(post(r#"{"layer":1}"#), 409);
        drop(api);
        worker.join().unwrap();
    }
}
