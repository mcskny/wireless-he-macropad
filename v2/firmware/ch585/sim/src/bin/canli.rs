//! Yerel tarayıcı ile gerçek klavye ELF'i arasındaki HTTP köprüsü.
#[path = "../dongle.rs"]
mod dongle;
#[path = "ble_studio_link/mod.rs"]
mod ble_studio_link;
use ch585_core::peripherals::sys::PowerMode;
use ch585_core::rf::{RfMedium, RfMediumConfig};
use ch585_core::soc::Ch585Machine;
use ch585_core::ble_stub::BleCentralState;
use macropad_sim::{kullanimlar, Kart, Kaynak, Profil, TUS};
use std::collections::{BTreeMap, VecDeque};
use std::fmt::Write as _;
use std::fs::File;
use std::io::{self, BufRead, BufReader, Read, Write};
use std::net::{TcpListener, TcpStream};
use std::path::{Path, PathBuf};
use std::sync::{mpsc, Arc, Mutex};
use std::thread::{self, JoinHandle};
use std::time::{Duration, Instant};

pub const WEB: &str = concat!(env!("CARGO_MANIFEST_DIR"), "/web");
pub const ELF: &str = concat!(env!("CARGO_MANIFEST_DIR"), "/../build/klavye/klavye.elf");

// HTTP indeksi ANA_KEY_n sırasıdır (0 = MX2); Kart, DIG_KEY_n / fiziksel
// tarama sırasını kullanır (0 = MX3). Netlistte U15/U16 bu iki sırayı çaprazlar.
const KART_TUSU: [usize; TUS] = [1, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11];

pub const ELF22: &str = concat!(env!("CARGO_MANIFEST_DIR"), "/../build/klavye22/klavye.elf");

enum Komut {
    Kaynak(Kaynak),
    Tus(usize, f32, u64),
    Usb(bool),
    Pil(f32),
    Enc(i32),
    Katman(bool),
    EncBtn(bool),
    Reset,
    Studio([u8; 64]),
    Ble(bool),
    Rf(bool),
}

fn studio(op: u8, value: u8, rgb: &[u8]) -> Komut {
    let mut pkt = [0; 64];
    pkt[..5].copy_from_slice(&[0x57, 1, op, 0, value]);
    pkt[5..5 + rgb.len()].copy_from_slice(rgb);
    Komut::Studio(pkt)
}

// Komutlar düz JSON nesneleridir. RGB, NEO1..NEO12 sırasında 36 bayttır.
fn komut(body: &[u8]) -> Option<Komut> {
    let s = std::str::from_utf8(body)
        .ok()?
        .trim()
        .strip_prefix('{')?
        .strip_suffix('}')?;
    let mut fields = BTreeMap::new();
    for item in s.split(',') {
        let (key, value) = item.split_once(':')?;
        let key = key.trim().strip_prefix('"')?.strip_suffix('"')?;
        if fields.insert(key, value.trim()).is_some() {
            return None;
        }
    }
    fn sayi(s: &str) -> Option<f32> {
        // JSON sayı grameri, NaN/Inf ve baştaki sıfırlar dahil geçersiz değerleri eler.
        let signed = s.split(['e', 'E']).next()?;
        let mantissa = signed.strip_prefix('-').unwrap_or(signed);
        let (tam, kesir) = mantissa
            .split_once('.')
            .map_or((mantissa, None), |(a, b)| (a, Some(b)));
        if tam.is_empty()
            || !tam.bytes().all(|b| b.is_ascii_digit())
            || (tam.starts_with('0') && tam.len() > 1)
            || kesir.is_some_and(|k| k.is_empty() || !k.bytes().all(|b| b.is_ascii_digit()))
        {
            return None;
        }
        s.parse::<f32>().ok().filter(|n| n.is_finite())
    }
    if fields.contains_key("tus") {
        let id = fields
            .remove("id")
            .map_or(Some(0), |v| v.parse::<u64>().ok())?;
        if fields.len() != 2 {
            return None;
        }
        let i = sayi(fields.get("tus")?)?;
        let mm = sayi(fields.get("mm")?)?;
        return (i.fract() == 0.0 && (0.0..TUS as f32).contains(&i) && (0.0..=3.9).contains(&mm))
            .then_some(Komut::Tus(i as usize, mm, id));
    }
    if fields.len() != 1 {
        return None;
    }
    let (key, v) = fields.pop_first()?;
    match key {
        "cc_mv" => match v {
            "410" => Some(Komut::Kaynak(Kaynak::Varsayilan)),
            "920" => Some(Komut::Kaynak(Kaynak::A1_5)),
            "1680" => Some(Komut::Kaynak(Kaynak::A3)),
            _ => None,
        },
        "usb" => Some(Komut::Usb(v.parse().ok()?)),
        "pil" => sayi(v)
            .filter(|n| (0.0..=4500.0).contains(n))
            .map(Komut::Pil),
        // Görevdeki +1 kısaltması da kabul edilir.
        "enc" => match v {
            "1" | "+1" => Some(Komut::Enc(1)),
            "-1" => Some(Komut::Enc(-1)),
            _ => None,
        },
        "layer" if matches!(v, "0" | "1" | "2" | "3") => {
            Some(studio(0x13, v.parse().ok()?, &[]))
        }
        "light_profile" => {
            let hex = v.strip_prefix('"')?.strip_suffix('"')?;
            if hex.len() != 14 || !hex.bytes().all(|b| b.is_ascii_hexdigit()) { return None; }
            let mut frame = [0u8; 12];
            frame[..5].copy_from_slice(&[1, 1, 0, 0, 7]);
            for (i, byte) in frame[5..].iter_mut().enumerate() {
                *byte = u8::from_str_radix(&hex[2*i..2*i+2], 16).ok()?;
            }
            if frame[5] > 9 || frame[10] > 7 || frame[11] > 100 { return None; }
            Some(studio(0x14, frame.len() as u8, &frame))
        }
        "rgb_live" if v == "false" => Some(studio(0x17, 0, &[])),
        "rgb_hex" => {
            let hex = v.strip_prefix('"')?.strip_suffix('"')?;
            if hex.len() != 72 || !hex.bytes().all(|b| b.is_ascii_hexdigit()) {
                return None;
            }
            let mut rgb = [0; 36];
            for (i, val) in rgb.iter_mut().enumerate() {
                *val = u8::from_str_radix(&hex[i * 2..i * 2 + 2], 16).ok()?;
            }
            Some(studio(0x17, 1, &rgb))
        }
        "layer_btn" => Some(Komut::Katman(v.parse().ok()?)),
        "enc_btn" => Some(Komut::EncBtn(v.parse().ok()?)),
        "ble_connect" => Some(Komut::Ble(v.parse().ok()?)),
        "rf_connect" => Some(Komut::Rf(v.parse().ok()?)),
        "reset" if v == "true" => Some(Komut::Reset),
        _ => None,
    }
}

fn alinti(s: &str) -> String {
    let mut out = String::from("\"");
    for c in s.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\t' => out.push_str("\\t"),
            '\r' => out.push_str("\\r"),
            c if c < ' ' => write!(out, "\\u{:04x}", c as u32).unwrap(),
            c => out.push(c),
        }
    }
    out.push('"');
    out
}

#[derive(Default)]
struct Hid {
    tuslar: Vec<u8>,
    metin: String,
    modifier: u8,
}

impl Hid {
    fn oku(&mut self, k: &mut Kart) {
        for p in k.m.bus.usbhs.in_packets.drain(..) {
            if p.ep != 1 || !p.is_in || p.data.len() != 16 {
                continue;
            }
            self.modifier = p.data[0];
            let shift = self.modifier & 0x22 != 0;
            let yeni = kullanimlar(&p.data);
            for &id in yeni.iter().filter(|id| !self.tuslar.contains(id)) {
                if self.modifier & !0x22 != 0 {
                    continue;
                }
                let c = match id {
                    4..=29 => (if shift { b'A' } else { b'a' } + id - 4) as char,
                    30..=39 => {
                        (if shift { b"!@#$%^&*()" } else { b"1234567890" })[(id - 30) as usize]
                            as char
                    }
                    40 => '\n',
                    42 => {
                        self.metin.pop();
                        continue;
                    }
                    43 => '\t',
                    44 => ' ',
                    _ => continue,
                };
                self.metin.push(c);
                if self.metin.len() > 64 {
                    self.metin.remove(0);
                }
            }
            self.tuslar = yeni;
        }
    }
}

/// EP4 onayı gelene kadar kartı ilerletirken normal klavye raporlarını da işle.
fn studio_uygula(k: &mut Kart, h: &mut Hid, mut pkt: [u8; 64]) -> &'static str {
    if !k.vbus || !k.m.bus.usbhs.enumerated {
        return "409 Conflict";
    }
    if pkt[2] == 0x14 {
        if pkt[4] != 12 || pkt[5] != 1 || pkt[6] != 1 || pkt[9] != 7 {
            return "400 Bad Request";
        }
        let tx_id = u16::from(pkt[3]) + 1;
        pkt[7..9].copy_from_slice(&tx_id.to_le_bytes());
    }
    k.m.bus
        .usbhs
        .in_packets
        .retain(|p| !(p.ep == 4 && p.is_in && p.data.len() >= 4 && p.data[3] == pkt[3]));
    k.m.bus.usbhs.queue_out_packet(4, pkt.to_vec());
    for _ in 0..48 {
        k.calis_us(1_000);
        let status = k.m.bus.usbhs.in_packets.iter().find_map(|p| {
            let d = &p.data;
            if p.ep != 4 || !p.is_in || d.len() < 6 || d[..2] != pkt[..2] || d[3] != pkt[3] {
                return None;
            }
            if d[2] == (pkt[2] | 0x80) {
                let valid = if pkt[2] == 0x14 {
                    d.len() >= 12
                        && d[5] >= 6
                        && d[6] == 1
                        && d[7] == 5
                        && d[8..10] == pkt[7..9]
                        && d[10] >= 1
                        && d[11] == 0
                } else {
                    d[5] == pkt[4]
                };
                Some(if d[4] == 0 && valid {
                    "200 OK"
                } else {
                    "502 Bad Gateway"
                })
            } else if d[2] == 0xff && d[4] == pkt[2] {
                Some("502 Bad Gateway")
            } else {
                None
            }
        });
        h.oku(k);
        if let Some(result) = status {
            return result;
        }
    }
    "504 Gateway Timeout"
}

/// İki işlemciyi ve radyo ortamını aynı 50 µs dilimde ilerlet.
fn rf_adim(k: &mut Kart, d: &mut dongle::Dongle, rf: &mut RfMedium, scratch: &mut [Ch585Machine; 2]) {
    k.calis_us(50);
    d.m.run_us(50);
    std::mem::swap(&mut k.m, &mut scratch[0]);
    std::mem::swap(&mut d.m, &mut scratch[1]);
    let now = scratch[0].bus.total_time_ns.max(scratch[1].bus.total_time_ns);
    rf.step(now, scratch);
    scratch[0].dispatch_pending_ble_callback();
    scratch[1].dispatch_pending_ble_callback();
    std::mem::swap(&mut k.m, &mut scratch[0]);
    std::mem::swap(&mut d.m, &mut scratch[1]);
}

/// Dongle EP4 yanıtı ve kartın gerçek katmanı birlikte doğrulanır.
fn studio_rf_uygula(k: &mut Kart, d: &mut dongle::Dongle, rf: &mut RfMedium,
                    scratch: &mut [Ch585Machine; 2], h: &mut Hid, mut pkt: [u8; 64]) -> &'static str {
    if !matches!(pkt[2], 0x13 | 0x14) || rf.link_dropped || !d.m.bus.usbhs.enumerated
        || !k.m.bus.ble.rf.bound_connected || !d.m.bus.ble.rf.bound_connected {
        return "409 Conflict";
    }
    if pkt[2] == 0x14 {
        if pkt[4] != 12 || pkt[5] != 1 || pkt[6] != 1 || pkt[9] != 7 {
            return "400 Bad Request";
        }
        // İşlem kimliği sıfır olamaz; her HTTP komutunun sıra numarasından türet.
        let tx_id = u16::from(pkt[3]) + 1;
        pkt[7..9].copy_from_slice(&tx_id.to_le_bytes());
    }
    // Aynı sıra numaralı eski yanıt yeni isteği yanlışlıkla onaylamasın.
    d.m.bus.usbhs.in_packets.retain(|p| !(p.ep == 4 && p.is_in && p.data.len() >= 4 && p.data[3] == pkt[3]));
    d.m.bus.usbhs.queue_out_packet(4, pkt.to_vec());
    let mut onay = false;
    for _ in 0..6000 {
        rf_adim(k, d, rf, scratch);
        if rf.link_dropped || !k.m.bus.ble.rf.bound_connected || !d.m.bus.ble.rf.bound_connected {
            return "409 Conflict";
        }
        if let Some(index) = d.m.bus.usbhs.in_packets.iter().position(|p| {
            p.ep == 4 && p.is_in && p.data.len() >= 6 && p.data[..2] == pkt[..2] && p.data[3] == pkt[3]
                && (p.data[2] == (pkt[2] | 0x80) || p.data[2] == 0xff)
        }) {
            let response = d.m.bus.usbhs.in_packets.remove(index).data;
            let valid = if pkt[2] == 0x13 {
                response[5] == pkt[4]
            } else {
                response.len() >= 12 && response[5] >= 6 && response[6] == 1
                    && response[7] == 5 && response[8..10] == pkt[7..9]
                    && response[10] >= 1 && response[11] == 0
            };
            if response[2] != (pkt[2] | 0x80) || response[4] != 0 || !valid {
                return "502 Bad Gateway";
            }
            onay = true;
        }
        h.oku(k);
        let (led, hatali) = k.katman_ledleri();
        if onay && (pkt[2] == 0x14 || (!hatali && led.iter().enumerate().all(|(i, &v)| v == (i == pkt[4] as usize)))) {
            return "200 OK";
        }
    }
    if onay { "502 Bad Gateway" } else { "504 Gateway Timeout" }
}

/// Son 64 manyetik eşik geçişi. Zaman damgası komut karta uygulanırken alınır.
#[derive(Default)]
struct KtmGunlugu {
    son_id: u64,
    olaylar: VecDeque<String>,
}

impl KtmGunlugu {
    fn tus(&mut self, kart: &mut Kart, tus: usize, mm: f32) {
        let pin = KART_TUSU[tus];
        let once = kart.ktm_aktif(pin);
        kart.tus(pin, mm);
        let aktif = kart.ktm_aktif(pin);
        if once == aktif {
            return;
        }
        let esik = if aktif { kart.ayar.ktm_tetik_mm[pin] } else { kart.ayar.ktm_birak_mm[pin] };
        self.son_id += 1;
        if self.olaylar.len() == 64 {
            self.olaylar.pop_front();
        }
        self.olaylar.push_back(format!(
            r#"{{"id":{},"tus":{tus},"zaman_us":{},"aktif":{aktif},"mm":{mm},"esik_mm":{esik},"dig":{}}}"#,
            self.son_id, kart.m.bus.total_time_ns / 1000, kart.dig_vcc_acik()
        ));
    }
}

// Son tamamlanan taramayı ELF sembollerinden oku; sembolsüz ELF de kullanılabilir.
fn firmware_verisi<'a>(k: &'a Kart, ad: &str, len: usize) -> Option<&'a [u8]> {
    let offset = k.m.addr_by_sym.get(ad)?.checked_sub(0x2000_0000)? as usize;
    k.m.bus.sram.get(offset..offset.checked_add(len)?)
}

// RV32 klavye ELF'indeki transport_mgr_get_active ile aynı alanlar.
fn aktif_tasiyici(k: &Kart) -> Option<u32> {
    let tm = firmware_verisi(k, "g_tm", 69)?;
    Some(if tm[68] == 0 { 0 } else { u32::from_le_bytes(tm[64..68].try_into().ok()?) })
}

#[derive(Default)]
struct HizIzleyici {
    son: VecDeque<f64>,
    toplam: u64,
    yavas: u64,
}

impl HizIzleyici {
    fn kaydet(&mut self, hiz: f64) {
        if self.son.len() == 60 { self.son.pop_front(); }
        self.son.push_back((hiz * 10000.0).round() / 10000.0);
        self.toplam += 1;
        if hiz < 0.98 { self.yavas += 1; }
    }
}

fn durum(k: &Kart, h: &Hid, hiz: &HizIzleyici, oran: f64, fps: f64, tus_id: &[u64; TUS], ktm_gunlugu: &KtmGunlugu, wireless: Option<(bool,bool,bool)>) -> String {
    let (led, hatali) = k.katman_ledleri();
    // Kablosuz durum desenleri katman LED'lerini geçici olarak devralabilir.
    let katman = if let Some(layer) = firmware_verisi(k, "g_vstate", 5).map(|v| v[4]).filter(|v| *v < 4) {
        layer.to_string()
    } else if !hatali && led.iter().filter(|&&on| on).count() == 1 {
        led.iter().position(|&on| on).unwrap().to_string()
    } else {
        "null".into()
    };
    let kopru =
        k.m.bus
            .ble
            .event_log
            .last()
            .map_or("null".into(), |e| alinti(e));
    let ktm = KART_TUSU.map(|i| k.ktm_aktif(i));
    let yol = KART_TUSU.map(|i| k.tus_mm[i]);
    let seq = firmware_verisi(k, "s_frame_seq", 4)
        .map(|v| u32::from_le_bytes(v.try_into().unwrap()));
    let adc = firmware_verisi(k, "s_latest_dma", TUS * 2)
        .filter(|_| seq.is_some_and(|n| n > 0))
        .map(|v| KART_TUSU.map(|i| u16::from_le_bytes([v[2*i], v[2*i+1]])));
    let uart = k.uart2();
    let mut lines: Vec<_> = uart.lines().rev().take(8).map(alinti).collect();
    lines.reverse();
    let mut warnings = k.uyari.iter().map(|s| alinti(s)).collect::<Vec<_>>();
    if hatali {
        warnings.push(alinti("Charlieplex sürüşü geçersiz (PB18–20)"));
    }
    format!(
        concat!(
            r#"{{"zaman_us":{},"oran":{:.5},"hiz_son":{:?},"hiz_toplam":{},"hiz_yavas":{},"tus_mm":{:?},"ktm":{:?},"led":{:?},"rgb":{:?},"kare":{},"pencere_disi":{},"#,
            r#""active_transport":{},"wireless_ready":{},"ble_connected":{},"rf_enabled":{},"rf_connected":{},"ble_advertising":{},"ble_slot":{},"profile_bank":{},"fw_light":{},"ktm_alan_mt":{:?},"adc_seq":{},"adc_raw":{},"ktm_olaylari":[{}],"ktm_tetik_mm":{:?},"ktm_birak_mm":{:?},"rev":{},"katman":{},"guc_modu":"{}","ortalama_ua":{:.2},"kopru_olayi":{},"rgb_fps":{:.3},"tus_id":{:?},"#,
            r#""ichg_ma":{},"cc_mv":{},"mux_cc":{},"pa14_mv":{},"usb_tanindi":{},"hid":{:?},"modifier":{},"metin":{},"uart":[{}],"vbus":{},"sarj":{},"pil_mv":{},"v5":{},"analog":{},"dig":{},"layer_btn":{},"enc_btn":{},"uyarilar":[{}]}}"#
        ),
        k.m.bus.total_time_ns / 1000,
        oran, hiz.son, hiz.toplam, hiz.yavas,
        yol,
        ktm,
        led,
        k.rgb.renkler,
        k.rgb.kare,
        k.rgb.pencere_disi,
        aktif_tasiyici(k).map_or("null".into(), |v| v.to_string()),
        wireless.is_some(),
        matches!(k.m.bus.ble.central_state, BleCentralState::Connected | BleCentralState::PairedBonded),
        wireless.is_some_and(|w| w.0),
        wireless.is_some_and(|w| w.1),
        wireless.is_some_and(|w| w.2) && k.m.bus.ble.advertising_enabled,
        firmware_verisi(k, "g_active_ble_slot", 1).map_or("null".into(), |v| v[0].to_string()),
        firmware_verisi(k, "g_active_profile_bank", 1).map_or("null".into(), |v| v[0].to_string()),
        firmware_verisi(k, "g_cfg_data", 775)
            .map_or_else(|| "null".into(), |v| format!("[{},{},{},{},{}]", v[770], v[771], v[772], v[773], v[774])),
        KART_TUSU.map(|i| macropad_sim::manyetik_veri::alan_tus(k.ktm_alan_modeli.unwrap_or(false), i, k.tus_mm[i])),
        seq.map_or_else(|| "null".into(), |v| v.to_string()),
        adc.map_or_else(|| "null".into(), |v| format!("{v:?}")),
        ktm_gunlugu.olaylar.iter().map(String::as_str).collect::<Vec<_>>().join(","),
        KART_TUSU.map(|i| k.ayar.ktm_tetik_mm[i]),
        KART_TUSU.map(|i| k.ayar.ktm_birak_mm[i]),
        if k.profil == Profil::Rev22 { 22 } else { 21 },
        katman,
        if k.m.bus.power_mode == PowerMode::Idle
            && firmware_verisi(k, "g_pm_mode", 1) == Some(&[0])
        {
            "Active".to_string()
        } else {
            format!("{:?}", k.m.bus.power_mode)
        },
        k.m.bus.estimated_avg_current_ua(),
        kopru,
        fps,
        tus_id,
        if k.profil == Profil::Rev22 {
            k.ichg_ma().to_string()
        } else {
            "null".into()
        },
        k.kaynak.cc_mv(),
        k.mux_cc(),
        k.pa14_mv(),
        k.vbus && k.m.bus.usbhs.enumerated,
        h.tuslar,
        h.modifier,
        alinti(&h.metin),
        lines.join(","),
        k.vbus,
        k.sarj_ediyor(),
        k.pil_mv,
        k.v5_acik(),
        k.analog_acik(),
        k.dig_vcc_acik(),
        k.layer_btn,
        k.enc_btn,
        warnings.join(",")
    )
}

type IsEmri = (Komut, Option<mpsc::Sender<&'static str>>);

#[derive(Clone)]
pub struct Api {
    ktm_on: bool,
    durum: Arc<Mutex<String>>,
    tx: mpsc::SyncSender<IsEmri>,
}

/// Kart tek iş parçacığına aittir. Son API bırakılınca alıcı kapanır ve işçi sonlanır.
pub fn baslat(elf: Vec<u8>) -> (Api, JoinHandle<()>) {
    profille_baslat(elf, Profil::Rev21)
}

pub fn profille_baslat(elf: Vec<u8>, profil: Profil) -> (Api, JoinHandle<()>) {
    ktm_ile_baslat(elf, profil, false, false)
}

fn ktm_ile_baslat(elf: Vec<u8>, profil: Profil, ktm_on: bool, wireless: bool) -> (Api, JoinHandle<()>) {
    let (tx, rx) = mpsc::sync_channel::<IsEmri>(128);
    let (ready, first) = mpsc::sync_channel(1);
    let worker = thread::spawn(move || {
        let yeni_kart = || {
            let mut kart = Kart::profille(&elf, profil);
            kart.ktm_alan_modeli = Some(ktm_on);
            if ktm_on {
                // Ön yüz adayı: tek mıknatıs, tipik eşikler (ktm_tarama/sonuc.json).
                kart.ayar.ktm_tetik_mm.fill(0.62094);
                kart.ayar.ktm_birak_mm.fill(0.01297);
            }
            kart
        };
        let mut k = yeni_kart();
        k.m.set_mac_address([0x58,0x50,0,0x12,0x34,0x11]);
        let mut dongle = wireless.then(|| {
            let image = std::fs::read(concat!(env!("CARGO_MANIFEST_DIR"), "/../build/dongle_rf/dongle.elf")).expect("RF dongle ELF bulunamadı");
            let mut d = dongle::Dongle::yeni(&image);
            d.m.set_mac_address([0x58,0x50,0,0x12,0x34,0x22]);d
        });
        let mut rf = RfMedium::new(RfMediumConfig { delay_us:25, ..Default::default() });
        let mut scratch = [Ch585Machine::new(),Ch585Machine::new()];
        k.usb(true);
        let mut h = Hid::default();
        let mut tus_id = [0; TUS];
        let mut ktm_gunlugu = KtmGunlugu::default();
        let mut hiz = HizIzleyici::default();
        let json = Arc::new(Mutex::new(durum(&k, &h, &hiz, 0.0, 0.0, &tus_id, &ktm_gunlugu, wireless.then_some((true,false,true)))));
        if ready.send(json.clone()).is_err() {
            return;
        }
        let mut start = Instant::now();
        let mut base = k.m.bus.total_time_ns;
        let mut last = start;
        let mut fps = 0.0;
        let mut ornek = (start, 0, base);
        let mut seq = 0u8;
        loop {
            match rx.try_recv() {
                Ok((Komut::Studio(mut pkt), Some(ack))) => {
                    seq = seq.wrapping_add(1);
                    pkt[3] = seq;
                    let result = match aktif_tasiyici(&k) {
                        Some(2) => match dongle.as_mut() {
                            Some(d) => studio_rf_uygula(&mut k, d, &mut rf, &mut scratch, &mut h, pkt),
                            None => "409 Conflict",
                        },
                        Some(3) => ble_studio_link::uygula(&mut k, pkt),
                        Some(1) | None if matches!(pkt[2], 0x13 | 0x14 | 0x17) => studio_uygula(&mut k, &mut h, pkt),
                        _ => "409 Conflict",
                    };
                    let _ = ack.send(result);
                }
                Ok((Komut::Tus(i, mm, id), _)) => {
                    ktm_gunlugu.tus(&mut k, i, mm);
                    tus_id[i] = id;
                }
                Ok((Komut::Kaynak(kaynak), _)) => k.kaynak = kaynak,
                Ok((Komut::Enc(n), _)) => k.enc(4 * n), // bir mekanik çentik = dört kuadratür geçişi
                Ok((Komut::Pil(mv), _)) => k.pil(mv),
                Ok((Komut::Katman(v), _)) => k.layer_btn = v,
                Ok((Komut::EncBtn(v), _)) => k.enc_btn = v,
                Ok((Komut::Usb(v), _)) if v != k.vbus => {
                    k.usb(v);
                    h.tuslar.clear();
                    h.modifier = 0;
                }
                Ok((Komut::Ble(connect), ack)) => {
                    let ok=if connect {
                        if k.m.ble_scan().is_some() && k.m.ble_connect([0xaa,0xbb,0xcc,0xdd,0xee,1]) {
                            k.calis_us(30_000);
                            let paired=k.m.ble_pair_and_bond();
                            k.calis_us(20_000);
                            paired && k.m.ble_enable_notifications()>0
                        } else {false}
                    } else {k.m.ble_disconnect(0x13)};
                    if let Some(ack)=ack {let _=ack.send(if ok {"200 OK"} else {"409 Conflict"});}
                }
                Ok((Komut::Rf(connect), ack)) => {
                    let ok=if let Some(d)=dongle.as_mut() {
                        rf.link_dropped=!connect;
                        if connect {
                            let mut pkt=vec![0u8;64];
                            pkt[..7].copy_from_slice(&[0x57,1,0x15,1,1,0,0]);
                            d.m.bus.usbhs.queue_out_packet(4,pkt);
                        }
                        true
                    } else {false};
                    if let Some(ack)=ack {let _=ack.send(if ok {"200 OK"} else {"409 Conflict"});}
                }
                Ok((Komut::Reset, _)) => {
                    let (vbus, mv, kaynak) = (k.vbus, k.pil_mv, k.kaynak);
                    k = yeni_kart();
                    k.kaynak = kaynak;
                    k.pil(mv);
                    k.usb(vbus);
                    h = Hid::default();
                    start = Instant::now();
                    base = k.m.bus.total_time_ns;
                    last = start;
                    ornek = (start, 0, base);
                    hiz = HizIzleyici::default();
                    fps = 0.0;
                    tus_id = [0; TUS];
                    ktm_gunlugu.olaylar.clear();
                }
                Err(mpsc::TryRecvError::Disconnected) => break,
                _ => {}
            }
            if let Some(d)=dongle.as_mut(){
                for _ in 0..40 {
                    rf_adim(&mut k, d, &mut rf, &mut scratch);
                }
            } else {k.calis_us(2_000);}
            h.oku(&mut k);
            let log = &mut k.m.bus.uarts[2].tx_log;
            if log.len() > 16384 {
                let cut = log[..8192]
                    .iter()
                    .rposition(|&b| b == b'\n')
                    .map_or(8192, |i| i + 1);
                log.drain(..cut);
            }
            let elapsed = Duration::from_nanos(k.m.bus.total_time_ns - base);
            if let Some(wait) = elapsed.checked_sub(start.elapsed()) {
                thread::sleep(wait);
            }
            if last.elapsed() >= Duration::from_millis(32) {
                let ratio = elapsed.as_secs_f64() / start.elapsed().as_secs_f64();
                let dt = ornek.0.elapsed();
                if dt >= Duration::from_secs(1) {
                    fps = (k.rgb.kare - ornek.1) as f64 / dt.as_secs_f64();
                    hiz.kaydet(Duration::from_nanos(k.m.bus.total_time_ns - ornek.2).as_secs_f64() / dt.as_secs_f64());
                    ornek = (ornek.0 + dt, k.rgb.kare, k.m.bus.total_time_ns);
                }
                let snapshot = durum(&k, &h, &hiz, ratio, fps, &tus_id, &ktm_gunlugu, dongle.as_ref().map(|d| (!rf.link_dropped, k.m.bus.ble.rf.bound_connected && d.m.bus.ble.rf.bound_connected && !rf.link_dropped, true)));
                *json.lock().unwrap() = snapshot;
                last = Instant::now();
            }
        }
    });
    let durum = first.recv().expect("Kart başlatılamadı");
    (Api { durum, tx, ktm_on }, worker)
}

fn baslik(w: &mut impl Write, status: &str, mime: &str, n: u64) -> io::Result<()> {
    write!(w,"HTTP/1.1 {status}\r\nContent-Type: {mime}\r\nContent-Length: {n}\r\nCache-Control: no-cache\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n")
}

fn cevap(w: &mut impl Write, status: &str, json: &str) -> io::Result<()> {
    baslik(
        w,
        status,
        "application/json; charset=utf-8",
        json.len() as u64,
    )?;
    w.write_all(json.as_bytes())
}

pub fn istek(mut stream: impl Read + Write, api: &Api) -> io::Result<()> {
    let mut r = BufReader::new(&mut stream);
    let mut bytes = Vec::new();
    loop {
        let remaining = 8192 - bytes.len();
        let n = (&mut r)
            .take(remaining as u64)
            .read_until(b'\n', &mut bytes)?;
        if n == 0 || bytes.len() == 8192 {
            return cevap(&mut stream, "400 Bad Request", "{}");
        }
        if bytes.ends_with(b"\r\n\r\n") {
            break;
        }
    }
    let Ok(head) = std::str::from_utf8(&bytes) else {
        return cevap(&mut stream, "400 Bad Request", "{}");
    };
    let mut lines = head.lines();
    let first = lines
        .next()
        .unwrap_or_default()
        .split_whitespace()
        .collect::<Vec<_>>();
    let [method, path, "HTTP/1.1" | "HTTP/1.0"] = first.as_slice() else {
        return cevap(&mut stream, "400 Bad Request", "{}");
    };
    let path = path.split('?').next().unwrap_or("");
    match (*method, path) {
        ("POST", "/komut") => {
            let mut len = None;
            let mut json = false;
            for line in lines {
                let Some((key, value)) = line.split_once(':') else {
                    continue;
                };
                if key.eq_ignore_ascii_case("content-length") {
                    if len.is_some() {
                        return cevap(&mut stream, "400 Bad Request", "{}");
                    }
                    len = value.trim().parse::<usize>().ok();
                }
                if key.eq_ignore_ascii_case("content-type") {
                    json = value
                        .split(';')
                        .next()
                        .unwrap_or("")
                        .trim()
                        .eq_ignore_ascii_case("application/json");
                }
            }
            if !json {
                return cevap(&mut stream, "415 Unsupported Media Type", "{}");
            }
            let Some(n @ 1..=256) = len else {
                return cevap(&mut stream, "400 Bad Request", "{}");
            };
            let mut body = vec![0; n];
            r.read_exact(&mut body)?;
            match komut(&body) {
                Some(c @ (Komut::Studio(_) | Komut::Ble(_) | Komut::Rf(_))) => {
                    let (tx, rx) = mpsc::channel();
                    let status = if api.tx.try_send((c, Some(tx))).is_ok() {
                        rx.recv_timeout(Duration::from_secs(4)).unwrap_or("504 Gateway Timeout")
                    } else {
                        "503 Service Unavailable"
                    };
                    cevap(&mut stream, status, "{}")
                }
                Some(c) => {
                    let status = if api.tx.try_send((c, None)).is_ok() {
                        "202 Accepted"
                    } else {
                        "503 Service Unavailable"
                    };
                    cevap(&mut stream, status, "{}")
                }
                None => cevap(&mut stream, "400 Bad Request", "{}"),
            }
        }
        ("GET", "/durum") => {
            let json = api.durum.lock().unwrap().clone();
            cevap(&mut stream, "200 OK", &json)
        }
        ("GET", p) => {
            let (file, mime) = match p {
                "/studio" => {
                    return stream.write_all(b"HTTP/1.1 302 Found\r\nLocation: /studio/\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                }
                "/studio/" => ("studio/index.html", "text/html; charset=utf-8"),
                asset if asset.starts_with("/studio/") => {
                    let relative = &asset[1..];
                    if relative.split('/').any(|part| part.is_empty() || part.starts_with('.') || !part.bytes().all(|b| b.is_ascii_alphanumeric() || b"._-".contains(&b))) {
                        return cevap(&mut stream, "404 Not Found", "{}");
                    }
                    let mime = match Path::new(relative).extension().and_then(|s| s.to_str()) {
                        Some("html") => "text/html; charset=utf-8",
                        Some("js") => "text/javascript",
                        Some("css") => "text/css",
                        Some("json") => "application/json",
                        Some("glb") => "model/gltf-binary",
                        Some("svg") => "image/svg+xml",
                        Some("png") => "image/png",
                        Some("wasm") => "application/wasm",
                        _ => return cevap(&mut stream, "404 Not Found", "{}"),
                    };
                    (relative, mime)
                }
                "/" | "/index.html" => ("index.html", "text/html; charset=utf-8"),
                "/style.css" => ("style.css", "text/css"),
                "/app.js" | "/scene.js" | "/glb.js" | "/manyetik.js" | "/yerel-3d.js" | "/yerel-model.js" => {
                    (&p[1..], "text/javascript")
                }
                "/parcalar.json" => ("parcalar.json", "application/json"),
                "/model/kart.glb" | "/model/kart_hafif.glb" => (&p[1..], "model/gltf-binary"),
                "/model/kart_ust.png" => (&p[1..], "image/png"),
                _ => return cevap(&mut stream, "404 Not Found", "{}"),
            };
            let mut root = PathBuf::from(WEB);
            if api.ktm_on && (file.starts_with("model/") || file == "parcalar.json") {
                root.push("ktm_on");
            }
            let Ok(mut f) = File::open(root.join(file)) else {
                return cevap(&mut stream, "404 Not Found", "{}");
            };
            baslik(&mut stream, "200 OK", mime, f.metadata()?.len())?;
            io::copy(&mut f, &mut stream)?;
            Ok(())
        }
        _ => cevap(&mut stream, "405 Method Not Allowed", "{}"),
    }
}

fn baglanti(s: TcpStream, api: &Api) -> io::Result<()> {
    s.set_read_timeout(Some(Duration::from_secs(2)))?;
    s.set_write_timeout(Some(Duration::from_secs(5)))?;
    istek(s, api)
}

fn main() -> io::Result<()> {
    let mut args = std::env::args().skip(1);
    let mut profil = Profil::Rev21;
    let mut wireless = false;
    let mut ktm_on = false;
    let mut port = 8775u16;
    let mut elf = None;
    let usage = || {
        io::Error::new(
            io::ErrorKind::InvalidInput,
            "Kullanım: canli [elf] [--rev 21|22] [--port 8775] [--ktm-on]",
        )
    };
    while let Some(s) = args.next() {
        if s == "--rev" {
            profil = match args.next().as_deref() {
                Some("21") => Profil::Rev21,
                Some("22") => Profil::Rev22,
                _ => return Err(usage()),
            };
        } else if s == "--wireless" {
            wireless = true;
        } else if s == "--ktm-on" {
            ktm_on = true;
        } else if s == "--port" {
            port = args
                .next()
                .ok_or_else(usage)?
                .parse()
                .map_err(|_| usage())?;
        } else if !s.starts_with('-') && elf.is_none() {
            elf = Some(PathBuf::from(s));
        } else {
            return Err(usage());
        }
    }
    if ktm_on && profil != Profil::Rev21 { return Err(usage()); }
    let image = std::fs::read(elf.unwrap_or_else(|| {
        if wireless {
            concat!(env!("CARGO_MANIFEST_DIR"), "/../build/klavye_ble_rf/klavye.elf").into()
        } else if profil == Profil::Rev22 {
            ELF22.into()
        } else {
            ELF.into()
        }
    }))?;
    let listener = TcpListener::bind(("127.0.0.1", port))?;
    let (api, worker) = ktm_ile_baslat(image, profil, ktm_on, wireless);
    eprintln!("Macropad v2  http://{}/", listener.local_addr()?);
    let (tx, rx) = mpsc::sync_channel::<TcpStream>(16);
    let rx = Arc::new(Mutex::new(rx));
    let result = thread::scope(|scope| {
        for _ in 0..4 {
            let (rx, api) = (rx.clone(), api.clone());
            scope.spawn(move || loop {
                let s = rx.lock().unwrap().recv();
                match s {
                    Ok(s) => {
                        let _ = baglanti(s, &api);
                    }
                    Err(_) => break,
                }
            });
        }
        let result = listener.incoming().try_for_each(|s| {
            tx.send(s?)
                .map_err(|_| io::Error::other("HTTP işçisi kapandı"))
        });
        drop(tx);
        result
    });
    drop(api);
    worker.join().expect("Kart işçisi durdu");
    result
}

#[cfg(test)]
mod rf_studio_tests {
    use super::*;

    #[test]
    fn rf_studio_layer_ve_isik_profili() {
        let root = concat!(env!("CARGO_MANIFEST_DIR"), "/../build");
        let elf = std::fs::read(format!("{root}/klavye_rf/klavye.elf")).unwrap();
        let dongle_elf = std::fs::read(format!("{root}/dongle_rf/dongle.elf")).unwrap();
        let mut k = Kart::yeni(&elf);
        k.m.set_mac_address([0x58, 0x50, 0, 0x12, 0x34, 0x11]);
        k.usb(false);
        let mut d = dongle::Dongle::yeni(&dongle_elf);
        d.m.set_mac_address([0x58, 0x50, 0, 0x12, 0x34, 0x22]);
        let mut rf = RfMedium::new(RfMediumConfig { delay_us: 25, ..Default::default() });
        let mut scratch = [Ch585Machine::new(), Ch585Machine::new()];
        let mut h = Hid::default();
        for _ in 0..4000 { rf_adim(&mut k, &mut d, &mut rf, &mut scratch); }
        let mut pair = [0u8; 64];
        pair[..7].copy_from_slice(&[0x57, 1, 0x15, 1, 1, 0, 0]);
        d.m.bus.usbhs.queue_out_packet(4, pair.to_vec());
        for _ in 0..2400 { rf_adim(&mut k, &mut d, &mut rf, &mut scratch); }
        assert!(k.m.bus.ble.rf.bound_connected && d.m.bus.ble.rf.bound_connected, "kbd {:?} dongle {:?}", k.m.bus.ble.rf.event_log, d.m.bus.ble.rf.event_log);
        let mut layer = [0u8; 64];
        layer[..5].copy_from_slice(&[0x57, 1, 0x13, 2, 2]);
        assert_eq!(studio_rf_uygula(&mut k, &mut d, &mut rf, &mut scratch, &mut h, layer), "200 OK");
        assert_eq!(k.katman_ledleri().0, [false, false, true, false]);
        let mut light = [0u8; 64];
        light[..17].copy_from_slice(&[0x57, 1, 0x14, 3, 12, 1, 1, 0, 0, 7, 1, 255, 255, 0, 0, 0, 0]);
        assert_eq!(studio_rf_uygula(&mut k, &mut d, &mut rf, &mut scratch, &mut h, light), "200 OK");
        rf.link_dropped = true;
        assert_eq!(studio_rf_uygula(&mut k, &mut d, &mut rf, &mut scratch, &mut h, layer), "409 Conflict");
    }
}
