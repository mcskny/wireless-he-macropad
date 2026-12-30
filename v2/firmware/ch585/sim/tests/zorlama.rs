//! Yazılımı zorlama: BLE + 2,4 GHz + USB geçişleri, ışık modları, kopma, paket kaybı, uyku, rastgele senaryo.
//! cargo test --release --test zorlama -- --nocapture   (ZTOHUM=.. rastgele tohum)
#[allow(dead_code)]
#[path = "../src/dongle.rs"]
mod dongle;
use ch585_core::ble_stub::BleCentralState as BS;
use ch585_core::peripherals::sys::PowerMode;
use ch585_core::rf::{RfMedium, RfMediumConfig};
use ch585_core::soc::Ch585Machine;
use macropad_sim::*;

fn elf(ad: &str) -> Vec<u8> { std::fs::read(format!("{}/../build/{ad}", env!("CARGO_MANIFEST_DIR"))).expect(ad) }
struct R(u64);
impl R { fn n(&mut self, a: u64, b: u64) -> u64 { self.0 ^= self.0 << 13; self.0 ^= self.0 >> 7; self.0 ^= self.0 << 17; a + self.0 % (b - a) } }

struct Z { k: Kart, d: dongle::Dongle, rf: RfMedium, s: [Ch585Machine; 2], central: bool, rst: String, hata: Vec<String>, tag: u8, ad: &'static str, son_ble: u64, reklam: u64 }
impl Z {
    fn yeni(ad: &'static str, kayip: f32) -> Self {
        let mut k = Kart::yeni(&elf("klavye_ble_rf/klavye.elf"));
        k.m.set_mac_address([0x58, 0x50, 0, 0x12, 0x34, 0x11]); k.usb(false);
        let mut d = dongle::Dongle::yeni(&elf("dongle_rf/dongle.elf"));
        d.m.set_mac_address([0x58, 0x50, 0, 0x12, 0x34, 0x22]);
        let rf = RfMedium::new(RfMediumConfig { delay_us: 25, packet_loss_pct: kayip, jitter_us: if kayip > 0.0 { 15 } else { 0 }, base_rssi_dbm: -42, ..Default::default() });
        let mut z = Z { k, d, rf, s: [Ch585Machine::new(), Ch585Machine::new()], central: true, rst: String::new(), hata: vec![], tag: 0, ad, son_ble: 0, reklam: 0 };
        z.git(300); z.rst = format!("{:?}", z.k.m.bus.sys.reset_flag); z
    }
    fn ns(&self) -> u64 { self.k.m.bus.total_time_ns / 1_000_000 }
    fn not(&mut self, s: String) { let t = self.ns(); println!("NOT [{}] {t} ms: {s}", self.ad); self.hata.push(s); }
    fn us(&mut self, us: u64) {
        let mut kalan = us;
        while kalan > 0 {
            let a = kalan.min(50); self.k.calis_us(a); self.d.m.run_us(a);
            std::mem::swap(&mut self.k.m, &mut self.s[0]); std::mem::swap(&mut self.d.m, &mut self.s[1]);
            let n = self.s[0].bus.total_time_ns.max(self.s[1].bus.total_time_ns);
            self.rf.step(n, &mut self.s); self.s[0].dispatch_pending_ble_callback(); self.s[1].dispatch_pending_ble_callback();
            std::mem::swap(&mut self.k.m, &mut self.s[0]); std::mem::swap(&mut self.d.m, &mut self.s[1]);
            kalan -= a;
        }
    }
    /// ms ilerlet; sanal telefon/PC 20 ms'de bir reklamı görüp bağlanır.
    fn git(&mut self, ms: u64) {
        let mut g = 0;
        while g < ms {
            let a = 5.min(ms - g); self.us(a * 1000); g += a; if !self.k.m.bus.ble.advertising_enabled { self.reklam = self.ns(); }
            if self.central && self.ns() > self.son_ble + 20 {
                self.son_ble = self.ns();
                let st = self.k.m.bus.ble.central_state;
                if !matches!(st, BS::Connected | BS::PairedBonded) && self.k.m.bus.ble.advertising_enabled && self.ns() >= self.reklam + 40 /* reklam aralığı 30-50 ms: gerçek radyoda bağlantı ilk reklamdan önce gelemez */ {
                    if self.k.m.ble_connect([0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 1]) { self.us(5000); self.k.m.ble_pair_and_bond(); self.us(5000); self.k.m.ble_enable_notifications(); }
                }
            }
        }
    }
    fn ver(&self, ad: &str, n: usize) -> Vec<u8> { let o = (self.k.m.addr_by_sym[ad] - 0x2000_0000) as usize; self.k.m.bus.sram[o..o + n].to_vec() }
    fn aktif(&self) -> u32 { let t = self.ver("g_tm", 69); if t[68] == 0 { 0 } else { u32::from_le_bytes(t[64..68].try_into().unwrap()) } }
    fn katman(&self) -> usize { (((self.k.m.bus.gpio.effective_pb_pin() >> 18) & 15) as u8).trailing_zeros() as usize }
    fn host(&self, t: u32) -> Vec<u8> {
        match t {
            1 => self.k.m.bus.usbhs.in_packets.iter().rev().find(|p| p.ep == 1 && p.is_in && p.data.len() == 16).map(|p| kullanimlar(&p.data)),
            2 => self.d.m.bus.usbhs.in_packets.iter().rev().find(|p| p.ep == 1 && p.is_in && p.data.len() == 16).map(|p| kullanimlar(&p.data)),
            3 => self.k.m.bus.ble.timestamped_hid_reports.iter().rev().find(|r| r.data.len() == 16).map(|r| kullanimlar(&r.data)),
            _ => None,
        }.unwrap_or_default()
    }
    fn takili(&mut self, neden: &str) { let usb = self.k.vbus; for (t, a) in [(1, "USB"), (2, "2,4G alıcı"), (3, "BLE")] { let h = self.host(t); if !h.is_empty() && (t != 1 || usb) { self.not(format!("TAKILI TUŞ {a} {h:02X?} ({neden})")); } } }
    fn pair_rf(&mut self) { let mut p = vec![0u8; 64]; p[..7].copy_from_slice(&[0x57, 1, 0x15, 77, 1, 0, 0]); self.d.m.bus.usbhs.queue_out_packet(4, p); self.git(150); }
    fn ctrl(&mut self, rf: bool, typ: u8, data: &[u8]) -> Option<Vec<u8>> {
        self.tag = self.tag.wrapping_add(1).max(1); let tag = self.tag; let mut p = vec![0u8; 64];
        p[..10].copy_from_slice(&[0x57, 1, 0x14, tag, 5 + data.len() as u8, 1, typ, tag, tag / 3, data.len() as u8]); p[10..10 + data.len()].copy_from_slice(data);
        let m = if rf { &mut self.d.m } else { &mut self.k.m }; let n = m.bus.usbhs.in_packets.len(); m.bus.usbhs.queue_out_packet(4, p);
        for _ in 0..60 { self.us(5000); let m = if rf { &self.d.m } else { &self.k.m };
            if let Some(q) = m.bus.usbhs.in_packets.get(n..).and_then(|v| v.iter().find(|q| q.ep == 4 && q.is_in && q.data.len() > 4 && q.data[2] >= 0x90 && q.data[3] == tag)) { return Some(q.data.clone()); } }
        None
    }
    fn kisayol(&mut self, tus: usize, bas_ms: u64) { self.k.layer_btn = true; self.git(60); self.k.tus(tus, 3.9); self.git(bas_ms); self.k.tus(tus, 0.0); self.git(30); self.k.layer_btn = false; }
    fn bekle_aktif(&mut self, h: u32, ms: u64) -> Option<u64> { let b = self.ns(); while self.ns() < b + ms { if self.aktif() == h { return Some(self.ns() - b); } self.git(10); } None }
    fn bagli(&self, t: u32) -> bool { match t { 1 => self.k.m.bus.usbhs.enumerated, 2 => self.k.m.bus.ble.rf.bound_connected && self.d.m.bus.ble.rf.bound_connected && !self.rf.link_dropped, 3 => self.k.m.bus.ble.central_state == BS::PairedBonded, _ => false } }
    fn bekle_bagli(&mut self, t: u32, ms: u64) -> Option<u64> { let b = self.ns(); while self.ns() < b + ms { if self.bagli(t) { return Some(self.ns() - b); } self.git(10); } None }
    /// Üst katmanlarda varsayılan tuş yok; yazma denemesi öncesi katman 0'a dön.
    fn katman0(&mut self) { for _ in 0..4 { if self.katman() == 0 { return; } let once = self.katman(); self.k.layer_btn = true; self.git(80); self.k.layer_btn = false; self.git(150); if self.katman() == once { self.not(format!("katman {once} ilerlemedi")); return; } } }
    /// Aktif yolda birkaç tuşun gidip geldiğini doğrula.
    fn yaz(&mut self, neden: &str) -> bool {
        let t = self.aktif(); let mut iyi = true;
        for i in [1usize, 4, 7] {
            self.k.tus(i, 3.9); let mut ok = false; for _ in 0..16 { self.git(10); if self.host(t).len() == 1 { ok = true; break; } }
            self.k.tus(i, 0.0); let mut bos = false; for _ in 0..16 { self.git(10); if self.host(t).is_empty() { bos = true; break; } }
            if !ok || !bos { iyi = false; let kt = self.katman(); let b = self.bagli(t); let s = self.ver("s_ble", 24); self.not(format!("[ble durum {} tutamak {:02X}{:02X} yönetici {:?}] tuş {i} yol", s[8], s[15], s[14], &self.ver("g_tm", 72)[68..]) + &format!(" {i} yol {t}: bas={ok} bırak={bos} katman={kt} bağlı={b} ({neden})")); }
        }
        iyi
    }
    fn saglik(&mut self) {
        let r = format!("{:?}", self.k.m.bus.sys.reset_flag); if r != self.rst { let e = self.rst.clone(); self.not(format!("RESET {e} -> {r}")); self.rst = r; }
        if !self.k.m.bus.unknown_mmio.is_empty() { let u = format!("{:08X?}", self.k.m.bus.unknown_mmio); self.not(format!("klavye bilinmeyen adres {u}")); }
        if !self.d.m.bus.unknown_mmio.is_empty() { let u = format!("{:08X?}", self.d.m.bus.unknown_mmio); self.not(format!("dongle bilinmeyen adres {u}")); }
        if !self.k.uyari.is_empty() { let u = format!("{:?}", self.k.uyari); self.not(format!("kart uyarısı {u}")); self.k.uyari.clear(); }
        self.k.m.bus.usbhs.in_packets.drain(..self.k.m.bus.usbhs.in_packets.len().saturating_sub(400));
    }
    fn son(mut self) { self.saglik(); println!("SONUC [{}] süre {} ms, not {}", self.ad, self.ns(), self.hata.len()); assert!(self.hata.is_empty(), "{:#?}", self.hata); }
}

#[test]
fn z01_isik_modlari_usb() {
    let mut z = Z::yeni("ışık-usb", 0.0); z.k.sarj_bitti = true; z.k.usb(true); z.bekle_aktif(1, 1500); z.git(1000);
    for tur in 0..3 { for mode in 0..10u8 { for (par, hiz, bay) in [(255u8, 50u8, 0u8), (40, 100, 2), (128, 1, 4), (255, 80, 6)] {
        let r = z.ctrl(false, 1, &[mode, par, 200, 60, 20, bay, hiz]);
        if r.as_ref().map(|r| r[2]) != Some(0x94) { z.not(format!("mod {mode} hız {hiz} bayrak {bay}: cevap {:02X?}", r.map(|r| r[..8].to_vec()))); }
        z.git(60); let k0 = z.k.rgb.kare; let p0 = z.k.rgb.pencere_disi; let mut goruntu = std::collections::HashSet::new(); let mut yanan = 0u32;
        for _ in 0..12 { z.git(if tur == 0 { 60 } else { 34 }); goruntu.insert(z.k.rgb.renkler); yanan = yanan.max(z.k.rgb.renkler.iter().flatten().map(|v| *v as u32).sum()); if mode == 4 { z.k.tus(5, 3.9); z.git(20); z.k.tus(5, 0.0); } }
        let dk = z.k.rgb.kare - k0;
        if z.k.rgb.pencere_disi != p0 { z.not(format!("mod {mode}: LED veri zamanlaması {} kez pencere dışı", z.k.rgb.pencere_disi - p0)); }
        if mode == 0 { if yanan != 0 || z.k.v5_acik() { z.not(format!("kapalı modda ışık {yanan} v5 {}", z.k.v5_acik())); } }
        else { if yanan == 0 { z.not(format!("mod {mode} par {par} hız {hiz} bayrak {bay}: hiç yanmadı, kare {dk}")); }
               if mode >= 5 && goruntu.len() < 2 && hiz > 1 { z.not(format!("mod {mode} hız {hiz} bayrak {bay}: hareket yok")); } }
        if tur == 0 && par == 255 && bay == 0 { println!("BILGI mod {mode}: kare {dk}, farklı görüntü {}, en parlak toplam {yanan}, v5 {}", goruntu.len(), z.k.v5_acik()); }
    } } z.yaz("ışık turu sonu"); }
    for (ad, p) in [("mod 10", vec![10u8, 1, 1, 1, 1, 0, 50]), ("hız 101", vec![1, 1, 1, 1, 1, 0, 101]), ("kısa", vec![1, 1, 1])] {
        let r = z.ctrl(false, 1, &p); println!("BILGI geçersiz {ad}: {:02X?}", r.as_ref().map(|r| r[..12].to_vec())); if r.is_none() { z.not(format!("geçersiz {ad}: cevap yok")); } }
    z.takili("ışık"); z.son();
}
#[test]
fn z02_isik_hizli_yagmur() {
    let mut z = Z::yeni("ışık-yağmur", 0.0); z.k.sarj_bitti = true; z.k.usb(true); z.bekle_aktif(1, 1500); z.git(300); let mut r = R(0x1234_5678_9ABC); let p0 = z.k.rgb.pencere_disi;
    for i in 0..400 { let d = [r.n(0, 10) as u8, r.n(0, 256) as u8, r.n(0, 256) as u8, r.n(0, 256) as u8, r.n(0, 256) as u8, (r.n(0, 4) * 2 + (i % 25 == 0) as u64) as u8, r.n(1, 101) as u8];
        if z.ctrl(false, 1, &d).is_none() { z.not(format!("komut {i} {d:?} cevapsız")); } if i % 7 == 0 { let t = r.n(0, 12) as usize; z.k.tus(t, 3.9); z.git(r.n(1, 30)); z.k.tus(t, 0.0); } }
    z.ctrl(false, 1, &[1, 255, 10, 200, 90, 0, 50]); z.git(200); let c = z.k.rgb.renkler; if c.iter().any(|x| *x != c[0]) || c[0] == [0; 3] { z.not(format!("yağmur sonrası sabit renk bozuk {c:?}")); }
    if z.k.rgb.pencere_disi != p0 { z.not(format!("LED zamanlaması {} hata", z.k.rgb.pencere_disi - p0)); } z.yaz("yağmur sonu"); z.takili("yağmur"); z.son();
}
fn gec(z: &mut Z, bas: u64) -> bool {
    let once = z.aktif(); let hedef = if once == 3 { 2 } else { 3 }; z.kisayol(0, bas);
    match z.bekle_aktif(hedef, 3000) { None => { let m = z.aktif(); z.not(format!("geçiş olmadı {once} -> {hedef}, kaldı {m}, basış {bas} ms")); false } Some(_) => true }
}
#[test]
fn z03_24g_ble_gecis_40() {
    let mut z = Z::yeni("2,4G-BLE", 0.0); z.pair_rf(); let mut r = R(77); let (mut enb, mut enr) = (0, 0); let ilk = z.aktif(); println!("BILGI açılış yolu {ilk}");
    for i in 0..40 { if !gec(&mut z, r.n(30, 400)) { continue; } let t = z.aktif();
        match z.bekle_bagli(t, 4000) { None => z.not(format!("tur {i}: yol {t} 4 sn'de bağlanmadı")), Some(ms) => { if t == 3 { enb = enb.max(ms) } else { enr = enr.max(ms) } z.git(80); z.yaz(&format!("tur {i}")); } }
        z.takili(&format!("tur {i}")); z.saglik(); }
    println!("BILGI en uzun bağlanma: BLE {enb} ms, 2,4G {enr} ms"); z.son();
}
#[test]
fn z04_basili_tusla_gecis() {
    let mut z = Z::yeni("basılı-tuş-geçiş", 0.0); z.pair_rf(); let mut r = R(4242);
    for i in 0..20 { let t = r.n(3, 9) as usize; z.k.tus(t, 3.9); z.git(r.n(20, 200)); let once = z.aktif();
        z.k.layer_btn = true; z.git(r.n(15, 80)); z.k.tus(0, 3.9); z.git(r.n(20, 200)); z.k.tus(0, 0.0); z.k.layer_btn = false; z.git(r.n(0, 1500)); z.k.tus(t, 0.0);
        let h = if once == 3 { 2 } else { 3 }; if z.bekle_aktif(h, 3500).is_none() { z.not(format!("tur {i}: basılı tuş bırakılınca geçiş gelmedi {once}->{h}")); } z.bekle_bagli(z.aktif(), 4000); z.git(150); z.takili(&format!("tur {i} tuş {t}")); z.yaz(&format!("tur {i}")); }
    z.son();
}
#[test]
fn z05_ble_yuva_ve_eslestirme() {
    let mut z = Z::yeni("BLE-yuva", 0.0); if z.aktif() != 3 { gec(&mut z, 100); } z.bekle_bagli(3, 4000);
    for i in 0..24usize { let y = (i * 2 + i / 5) % 3; z.kisayol(9 + y, 80); z.git(300); let s = z.ver("g_active_ble_slot", 1)[0]; if s as usize != y { z.not(format!("yuva {y} istendi, {s} seçildi")); }
        if z.bekle_bagli(3, 4000).is_none() { z.not(format!("tur {i} yuva {y}: bağlanmadı")); } z.git(100); z.takili("yuva"); z.yaz(&format!("tur {i} yuva {y}")); }
    for i in 0..4 { z.k.layer_btn = true; z.git(3300); z.k.layer_btn = false; z.git(1500); if z.bekle_bagli(3, 5000).is_none() { z.not(format!("eşleştirme {i} sonrası bağlanmadı")); } z.git(100); z.yaz(&format!("eşleştirme {i}")); }
    z.saglik(); z.son();
}
#[test]
fn z06_ble_kopma_basiliyken() {
    let mut z = Z::yeni("BLE-kopma", 0.0); if z.aktif() != 3 { gec(&mut z, 100); } z.bekle_bagli(3, 4000); z.git(100);
    for i in 0..15 { z.k.tus(5, 3.9); z.git(60); z.central = false; z.k.m.ble_disconnect(if i % 2 == 0 { 0x13 } else { 0x08 }); z.git(40 + i * 60); if i % 3 != 0 { z.k.tus(5, 0.0); z.git(50); } z.central = true;
        if z.bekle_bagli(3, 6000).is_none() { z.not(format!("kopma {i}: geri bağlanmadı")); } z.git(200); if i % 3 != 0 { z.takili(&format!("kopma {i}")); } z.k.tus(5, 0.0); z.git(100); z.takili(&format!("kopma {i} bırakınca")); z.yaz(&format!("kopma {i}")); }
    z.son();
}
#[test]
fn z07_usb_tak_cikar() {
    let mut z = Z::yeni("USB-tak-çıkar", 0.0); z.pair_rf(); let mut r = R(909);
    for i in 0..20 { if i == 8 { gec(&mut z, 100); z.bekle_bagli(z.aktif(), 4000); } let tut = i % 2 == 1; if tut { z.k.tus(4, 3.9); z.git(80); }
        z.k.usb(true); if z.bekle_aktif(1, 2500).is_none() { let a = z.aktif(); z.not(format!("tak {i}: USB'ye geçmedi, yol {a}")); } z.git(r.n(100, 700)); if tut { z.k.tus(4, 0.0); z.git(100); } z.takili(&format!("tak {i}")); z.yaz(&format!("tak {i}"));
        if tut { z.k.tus(4, 3.9); z.git(80); } z.k.usb(false); z.git(r.n(100, 600)); if tut { z.k.tus(4, 0.0); } z.git(200); let a = z.aktif(); if a < 2 { z.not(format!("çıkar {i}: kablosuza dönmedi, yol {a}")); continue; }
        if z.bekle_bagli(a, 5000).is_none() { z.not(format!("çıkar {i}: yol {a} bağlanmadı")); } z.git(150); for t in [2, 3] { if !z.host(t).is_empty() { let h = z.host(t); z.not(format!("çıkar {i}: yol {t} takılı {h:02X?}")); } } z.yaz(&format!("çıkar {i}")); z.saglik(); }
    z.son();
}
fn rf_kayip(ad: &'static str, p: f32) {
    let mut z = Z::yeni(ad, p); if z.aktif() != 2 { gec(&mut z, 100); } z.pair_rf(); if z.bekle_bagli(2, 5000).is_none() { z.not("eşleşmedi".into()); } let mut enc = 0u64; let (mut kac, mut n) = (0, 0);
    for i in 0..60 { let t = 1 + i % 11; let b = z.ns(); z.k.tus(t, 3.9); let mut ok = false; while z.ns() < b + 300 { z.git(5); if z.host(2).len() == 1 { ok = true; break; } } n += 1; if ok { enc = enc.max(z.ns() - b) } else { kac += 1; }
        z.k.tus(t, 0.0); let b = z.ns(); while z.ns() < b + 500 && !z.host(2).is_empty() { z.git(5); } z.takili(&format!("kayıp %{p} tur {i}")); }
    println!("BILGI kayıp %{p}: {n} basışın {kac} tanesi 300 ms içinde ulaşmadı, en geç {enc} ms"); if kac > 0 { z.not(format!("%{p} kayıpta {kac}/{n} basış ulaşmadı")); } z.son();
}
#[test] fn z08_rf_kayip_10() { rf_kayip("2,4G-kayıp10", 10.0) }
#[test] fn z09_rf_kayip_30() { rf_kayip("2,4G-kayıp30", 30.0) }
#[test]
fn z10_rf_kopma() {
    let mut z = Z::yeni("2,4G-kopma", 0.0); if z.aktif() != 2 { gec(&mut z, 100); } z.pair_rf(); z.bekle_bagli(2, 4000);
    for i in 0..15 { z.k.tus(6, 3.9); z.git(60); z.rf.link_dropped = true; let b = z.ns(); let mut acildi = None; while z.ns() < b + 1500 { z.git(10); if z.host(2).is_empty() { acildi = Some(z.ns() - b); break; } }
        if acildi.is_none() { z.not(format!("kopma {i}: menzilden çıkınca alıcı tuşu 1,5 sn bırakmadı")); } else if i == 0 { println!("BILGI kopunca alıcı tuşu {} ms'de bıraktı", acildi.unwrap()); }
        z.git(i * 120); z.k.tus(6, 0.0); z.git(50); z.rf.link_dropped = false; z.git(400); z.takili(&format!("kopma {i}")); z.yaz(&format!("kopma {i}")); }
    z.son();
}
#[test]
fn z11_uyku_uyan_iki_yol() {
    let mut z = Z::yeni("uyku", 0.0); z.pair_rf();
    for i in 0..6 { if i == 3 || (i == 0 && z.aktif() != 2) { gec(&mut z, 100); } let t = z.aktif(); z.bekle_bagli(t, 4000); z.git(200); let s0 = z.k.m.bus.time_ns_by_mode[PowerMode::Sleep as usize]; z.git(6500); let uy = (z.k.m.bus.time_ns_by_mode[PowerMode::Sleep as usize] - s0) / 1_000_000;
        let b = z.ns(); z.k.tus(4, 3.9); let mut ok = None; while z.ns() < b + 3000 { z.git(5); if z.host(t).len() == 1 { ok = Some(z.ns() - b); break; } } println!("BILGI uyku {i} yol {t}: uyuma {uy} ms, ortalama akım {:.0} uA, analog {},", z.k.m.bus.estimated_avg_current_ua(), z.k.analog_acik()); println!("BILGI uyku {i}: ilk tuş {ok:?} ms, bağlı {}", z.bagli(t));
        if ok.is_none() { z.not(format!("uyku {i} yol {t}: ilk tuş 3 sn'de ulaşmadı")); } z.k.tus(4, 0.0); z.git(300); z.takili(&format!("uyku {i}")); if z.bekle_bagli(t, 4000).is_none() { z.not(format!("uyku {i}: bağlantı dönmedi")); } z.git(100); z.yaz(&format!("uyku {i}")); }
    z.saglik(); z.son();
}
#[test]
fn z12_katman_ve_isik_kablosuz() {
    let mut z = Z::yeni("katman-ışık-2,4G", 0.0); if z.aktif() != 2 { gec(&mut z, 100); } z.pair_rf(); z.bekle_bagli(2, 4000); z.git(200);
    for i in 0..30u8 { let once = z.katman(); z.k.layer_btn = true; z.git(80); z.k.layer_btn = false; z.git(120); let s = z.katman(); if s != (once + 1) % 4 { z.not(format!("katman {once} -> {s}")); }
        let m = i % 10; let r = z.ctrl(true, 1, &[m, 200, 0, 120, 255, 0, 60]); if r.as_ref().map(|r| r[2]) != Some(0x94) { z.not(format!("2,4G ışık mod {m}: {:02X?}", r.map(|r| r[..8].to_vec()))); } z.git(150); let c: u32 = z.k.rgb.renkler.iter().flatten().map(|v| *v as u32).sum(); if (m == 0) != (c == 0) && m != 4 && m != 2 && m < 7 { z.not(format!("2,4G mod {m}: parlaklık {c}")); } }
    while z.katman() != 0 { z.k.layer_btn = true; z.git(80); z.k.layer_btn = false; z.git(120); } z.yaz("katman sonu"); z.son();
}
fn rastgele(ad: &'static str, tohum: u64) {
    let mut z = Z::yeni(ad, 3.0); z.pair_rf(); let mut r = R(tohum); let mut iz: Vec<String> = vec![];
    for tur in 0..12 { for _ in 0..14 { let e = r.n(0, 12); let s = match e {
            0 | 1 => { let t = r.n(0, 12) as usize; z.k.tus(t, r.n(0, 40) as f32 / 10.0); format!("tuş{t}") } 2 => { z.k.layer_btn = !z.k.layer_btn; format!("layer={}", z.k.layer_btn) }
            3 => { let v = !z.k.vbus; z.k.usb(v); format!("usb={v}") } 4 => { z.kisayol(0, r.n(5, 300)); "geçiş".into() } 5 => { let y = r.n(9, 12) as usize; z.kisayol(y, r.n(5, 200)); format!("yuva{}", y - 9) }
            6 => { z.k.m.ble_disconnect(0x08); "ble-kop".into() } 7 => { z.rf.link_dropped = !z.rf.link_dropped; format!("rf-kop={}", z.rf.link_dropped) } 8 => { z.k.enc(if r.n(0, 2) == 0 { 1 } else { -1 }); "enkoder".into() }
            9 => { z.k.enc_btn = !z.k.enc_btn; "enk-düğme".into() } 10 => { if z.k.vbus && z.aktif() == 1 { let d = [r.n(0, 10) as u8, 200, 90, 50, 200, 1, 60]; z.ctrl(false, 1, &d); } "ışık".into() } _ => { z.git(r.n(500, 2500)); "bekle".into() } };
            iz.push(s); z.git(r.n(1, 250)); }
        for i in 0..12 { z.k.tus(i, 0.0); } z.k.layer_btn = false; z.k.enc_btn = false; z.rf.link_dropped = false; z.git(2500); let a = z.aktif(); let son = iz.split_off(iz.len().saturating_sub(14)).join(",");
        if a == 0 { z.not(format!("tur {tur}: yol yok [{son}]")); } else if z.bekle_bagli(a, 6000).is_none() { z.not(format!("tur {tur}: yol {a} toparlanmadı [{son}]")); } else { z.git(200); let n0 = z.hata.len(); z.takili(&format!("tur {tur}")); z.katman0(); z.yaz(&format!("tur {tur}")); if z.hata.len() > n0 { println!("IZ {son}"); } } z.saglik(); }
    z.son();
}
fn tohum(i: u64) -> u64 { std::env::var("ZTOHUM").ok().and_then(|v| v.parse().ok()).unwrap_or(1000u64) + i * 7919 }
#[test] fn z13_rastgele_a() { rastgele("rastgele-a", tohum(1)) }
#[test] fn z14_rastgele_b() { rastgele("rastgele-b", tohum(2)) }
#[test] fn z15_rastgele_c() { rastgele("rastgele-c", tohum(3)) }
#[test] fn z16_rastgele_d() { rastgele("rastgele-d", tohum(4)) }
#[test]
#[ignore]
fn u1_bosta_uyku_olcumu() {
    let olc = |z: &mut Z, ad: &str| { let m0 = z.k.m.bus.time_ns_by_mode; let t0 = z.ns(); let (mut a, mut n) = (0u32, 0u32); let mut kes = vec![]; let mut once = true;
        for _ in 0..3000 { z.git(10); n += 1; let v = z.k.analog_acik(); if v { a += 1; } if v != once { kes.push(z.ns() - t0); once = v; } }
        let m = z.k.m.bus.time_ns_by_mode; let t = z.ns() - t0; let i = z.ver("g_pm", 84);
        println!("UYKU {ad}: {t} ms boşta, analog sensör beslemesi zamanın %{} açık, derin uyku %{:.1}, MCU modları ms {:?}, MCU tahmini ort {:.0} uA, analog değişim {:?}, pm {:02X?}", a * 100 / n, (m[PowerMode::Sleep as usize] - m0[PowerMode::Sleep as usize]) as f64 / 1e4 / t as f64, m.iter().zip(m0.iter()).map(|(x, y)| (x - y) / 1_000_000).collect::<Vec<_>>(), z.k.m.bus.estimated_avg_current_ua(), &kes[..kes.len().min(6)], &i[..12]); };
    std::thread::scope(|s| {
        s.spawn(|| { let mut z = Z::yeni("u", 0.0); z.pair_rf(); z.bekle_bagli(2, 4000); z.git(500); olc(&mut z, "2,4G bağlı"); z.rf.link_dropped = true; z.git(3000); olc(&mut z, "2,4G alıcı yok"); z.rf.link_dropped = false; z.k.tus(4, 3.9); z.git(1500); let h = z.host(2); println!("UYKU 2,4G alıcı dönünce ilk tuş {h:02X?}, bağlı {}", z.bagli(2)); });
        s.spawn(|| { let mut z = Z::yeni("u", 0.0); gec(&mut z, 100); z.bekle_bagli(3, 4000); z.git(500); olc(&mut z, "BLE bağlı"); });
        s.spawn(|| { let mut z = Z::yeni("u", 0.0); z.central = false; gec(&mut z, 100); z.git(500); olc(&mut z, "BLE telefon yok (reklam)"); });
        s.spawn(|| { let mut z = Z::yeni("u", 0.0); olc(&mut z, "2,4G hiç eşleşmemiş"); });
        s.spawn(|| { for p in [0.0f32, 10.0, 30.0, 60.0] { let mut z = Z::yeni("u", p); z.pair_rf(); z.bekle_bagli(2, 6000); let (a, b) = (z.rf.total_sent, z.rf.total_delivered); z.git(2000); println!("KAYIP ayar %{p}: gönderilen {}, ulaşan {}", z.rf.total_sent - a, z.rf.total_delivered - b); } });
    });
}
