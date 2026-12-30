//! Tarayıcı Web Worker içinde çalışan CH585M kart simülatörü WASM köprüsü.
#![allow(clippy::missing_safety_doc)]

#[allow(dead_code)]
#[path = "../../sim/src/dongle.rs"]
mod dongle;
#[allow(dead_code)]
#[path = "../../sim/src/bin/ble_studio_link/mod.rs"]
mod ble_studio_link;

use ch585_core::ble_stub::BleCentralState;
use ch585_core::peripherals::sys::PowerMode;
use ch585_core::rf::{RfMedium, RfMediumConfig};
use ch585_core::soc::Ch585Machine;
use macropad_sim::{kullanimlar, Kart, Kaynak, Profil, TUS};
use std::collections::{BTreeMap, VecDeque};
use std::fmt::Write as _;

const ELF: &[u8] = include_bytes!("../../build/klavye_ble_rf/klavye.elf");
const DONGLE_ELF: &[u8] = include_bytes!("../../build/dongle_rf/dongle.elf");
const KART_TUSU: [usize; TUS] = [1, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11];

enum Komut {
    Kaynak(Kaynak),
    Tus(usize, f32, u64),
    Usb(bool),
    Pil(f32),
    Enc(i32),
    Katman(bool),
    EncBtn(bool),
    Ble(bool),
    Rf(bool),
    Reset,
    Studio([u8; 64]),
}

fn studio(op: u8, value: u8, rgb: &[u8]) -> Komut {
    let mut pkt = [0; 64];
    pkt[..5].copy_from_slice(&[0x57, 1, op, 0, value]);
    pkt[5..5 + rgb.len()].copy_from_slice(rgb);
    Komut::Studio(pkt)
}

fn status_str_to_code(s: &str) -> u32 {
    if s.starts_with("200") {
        200
    } else if s.starts_with("400") {
        400
    } else if s.starts_with("409") {
        409
    } else if s.starts_with("501") {
        501
    } else if s.starts_with("502") {
        502
    } else if s.starts_with("503") {
        503
    } else {
        504
    }
}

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
        "enc" => match v {
            "1" | "+1" => Some(Komut::Enc(1)),
            "-1" => Some(Komut::Enc(-1)),
            _ => None,
        },
        "layer" if matches!(v, "0" | "1" | "2" | "3") => Some(studio(0x13, v.parse().ok()?, &[])),
        "light_profile" => {
            let hex = v.strip_prefix('"')?.strip_suffix('"')?;
            if hex.len() != 14 || !hex.bytes().all(|b| b.is_ascii_hexdigit()) {
                return None;
            }
            let mut frame = [0u8; 12];
            frame[..5].copy_from_slice(&[1, 1, 0, 0, 7]);
            for (i, byte) in frame[5..].iter_mut().enumerate() {
                *byte = u8::from_str_radix(&hex[2 * i..2 * i + 2], 16).ok()?;
            }
            if frame[5] > 9 || frame[10] > 7 || frame[11] > 100 {
                return None;
            }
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
    fn ingest_kbd_report(&mut self, data: &[u8]) {
        if data.len() != 16 {
            return;
        }
        self.modifier = data[0];
        let shift = self.modifier & 0x22 != 0;
        let yeni = kullanimlar(data);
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

    fn oku(&mut self, k: &mut Kart) {
        let usb_pkts: Vec<_> = k
            .m
            .bus
            .usbhs
            .in_packets
            .drain(..)
            .filter(|p| p.ep == 1 && p.is_in && p.data.len() == 16)
            .collect();
        for p in usb_pkts {
            self.ingest_kbd_report(&p.data);
        }
        let ble_pkts: Vec<_> = k
            .m
            .bus
            .ble
            .hid_reports
            .drain(..)
            .filter(|r| r.len() == 16)
            .collect();
        for r in ble_pkts {
            self.ingest_kbd_report(&r);
        }
    }

    fn oku_ikili(&mut self, k: &mut Kart, d: &mut dongle::Dongle) {
        self.oku(k);
        let rf_pkts: Vec<_> = d
            .m
            .bus
            .usbhs
            .in_packets
            .drain(..)
            .filter(|p| p.ep == 1 && p.is_in && p.data.len() == 16)
            .collect();
        for p in rf_pkts {
            self.ingest_kbd_report(&p.data);
        }
    }
}

fn rf_adim(
    k: &mut Kart,
    d: &mut dongle::Dongle,
    rf: &mut RfMedium,
    scratch: &mut [Ch585Machine; 2],
) {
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

fn studio_uygula(k: &mut Kart, h: &mut Hid, mut pkt: [u8; 64]) -> u32 {
    if !k.vbus || !k.m.bus.usbhs.enumerated {
        return 409;
    }
    if pkt[2] == 0x14 {
        if pkt[4] != 12 || pkt[5] != 1 || pkt[6] != 1 || pkt[9] != 7 {
            return 400;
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
                Some(if d[4] == 0 && valid { 200 } else { 502 })
            } else if d[2] == 0xff && d[4] == pkt[2] {
                Some(502)
            } else {
                None
            }
        });
        h.oku(k);
        if let Some(result) = status {
            return result;
        }
    }
    504
}

fn studio_rf_uygula(
    k: &mut Kart,
    d: &mut dongle::Dongle,
    rf: &mut RfMedium,
    scratch: &mut [Ch585Machine; 2],
    h: &mut Hid,
    mut pkt: [u8; 64],
) -> u32 {
    if !matches!(pkt[2], 0x13 | 0x14)
        || rf.link_dropped
        || !d.m.bus.usbhs.enumerated
        || !k.m.bus.ble.rf.bound_connected
        || !d.m.bus.ble.rf.bound_connected
    {
        return 409;
    }
    if pkt[2] == 0x14 {
        if pkt[4] != 12 || pkt[5] != 1 || pkt[6] != 1 || pkt[9] != 7 {
            return 400;
        }
        let tx_id = u16::from(pkt[3]) + 1;
        pkt[7..9].copy_from_slice(&tx_id.to_le_bytes());
    }
    d.m.bus
        .usbhs
        .in_packets
        .retain(|p| !(p.ep == 4 && p.is_in && p.data.len() >= 4 && p.data[3] == pkt[3]));
    d.m.bus.usbhs.queue_out_packet(4, pkt.to_vec());
    let mut onay = false;
    for _ in 0..6000 {
        rf_adim(k, d, rf, scratch);
        if rf.link_dropped || !k.m.bus.ble.rf.bound_connected || !d.m.bus.ble.rf.bound_connected {
            return 409;
        }
        if let Some(index) = d.m.bus.usbhs.in_packets.iter().position(|p| {
            p.ep == 4
                && p.is_in
                && p.data.len() >= 6
                && p.data[..2] == pkt[..2]
                && p.data[3] == pkt[3]
                && (p.data[2] == (pkt[2] | 0x80) || p.data[2] == 0xff)
        }) {
            let response = d.m.bus.usbhs.in_packets.remove(index).data;
            let valid = if pkt[2] == 0x13 {
                response[5] == pkt[4]
            } else {
                response.len() >= 12
                    && response[5] >= 6
                    && response[6] == 1
                    && response[7] == 5
                    && response[8..10] == pkt[7..9]
                    && response[10] >= 1
                    && response[11] == 0
            };
            if response[2] != (pkt[2] | 0x80) || response[4] != 0 || !valid {
                return 502;
            }
            onay = true;
        }
        h.oku_ikili(k, d);
        let (led, hatali) = k.katman_ledleri();
        if onay
            && (pkt[2] == 0x14
                || (!hatali
                    && led
                        .iter()
                        .enumerate()
                        .all(|(i, &v)| v == (i == pkt[4] as usize))))
        {
            return 200;
        }
    }
    if onay { 502 } else { 504 }
}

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
        let esik = if aktif {
            kart.ayar.ktm_tetik_mm[pin]
        } else {
            kart.ayar.ktm_birak_mm[pin]
        };
        self.son_id += 1;
        if self.olaylar.len() == 64 {
            self.olaylar.pop_front();
        }
        self.olaylar.push_back(format!(
            r#"{{"id":{},"tus":{tus},"zaman_us":{},"aktif":{aktif},"mm":{mm},"esik_mm":{esik},"dig":{}}}"#,
            self.son_id,
            kart.m.bus.total_time_ns / 1000,
            kart.dig_vcc_acik()
        ));
    }
}

fn firmware_verisi<'a>(k: &'a Kart, ad: &str, len: usize) -> Option<&'a [u8]> {
    let offset = k.m.addr_by_sym.get(ad)?.checked_sub(0x2000_0000)? as usize;
    k.m.bus.sram.get(offset..offset.checked_add(len)?)
}

fn aktif_tasiyici(k: &Kart) -> Option<u32> {
    let tm = firmware_verisi(k, "g_tm", 69)?;
    Some(if tm[68] == 0 {
        0
    } else {
        u32::from_le_bytes(tm[64..68].try_into().ok()?)
    })
}

fn guc_modu_etiketi(k: &Kart) -> String {
    if k.m.bus.power_mode == PowerMode::Idle
        && firmware_verisi(k, "g_pm_mode", 1) == Some(&[0])
    {
        "Active".into()
    } else {
        format!("{:?}", k.m.bus.power_mode)
    }
}

#[derive(Default)]
struct HizIzleyici {
    son: VecDeque<f64>,
    toplam: u64,
    yavas: u64,
}

impl HizIzleyici {
    fn kaydet(&mut self, hiz: f64) {
        if self.son.len() == 60 {
            self.son.pop_front();
        }
        self.son.push_back((hiz * 10000.0).round() / 10000.0);
        self.toplam += 1;
        if hiz < 0.98 {
            self.yavas += 1;
        }
    }
}

fn durum(
    k: &Kart,
    h: &Hid,
    hiz: &HizIzleyici,
    oran: f64,
    fps: f64,
    tus_id: &[u64; TUS],
    ktm_gunlugu: &KtmGunlugu,
    wireless: Option<(bool, bool, bool)>,
) -> String {
    let (led, hatali) = k.katman_ledleri();
    let katman = if let Some(layer) = firmware_verisi(k, "g_vstate", 5)
        .map(|v| v[4])
        .filter(|v| *v < 4)
    {
        layer.to_string()
    } else if !hatali && led.iter().filter(|&&on| on).count() == 1 {
        led.iter().position(|&on| on).unwrap().to_string()
    } else {
        "null".into()
    };
    let kopru = k
        .m
        .bus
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
        .map(|v| KART_TUSU.map(|i| u16::from_le_bytes([v[2 * i], v[2 * i + 1]])));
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
        oran,
        hiz.son,
        hiz.toplam,
        hiz.yavas,
        yol,
        ktm,
        led,
        k.rgb.renkler,
        k.rgb.kare,
        k.rgb.pencere_disi,
        aktif_tasiyici(k).map_or("null".into(), |v| v.to_string()),
        wireless.is_some(),
        matches!(
            k.m.bus.ble.central_state,
            BleCentralState::Connected | BleCentralState::PairedBonded
        ),
        wireless.is_some_and(|w| w.0),
        wireless.is_some_and(|w| w.1),
        wireless.is_some_and(|w| w.2) && k.m.bus.ble.advertising_enabled,
        firmware_verisi(k, "g_active_ble_slot", 1).map_or("null".into(), |v| v[0].to_string()),
        firmware_verisi(k, "g_active_profile_bank", 1).map_or("null".into(), |v| v[0].to_string()),
        firmware_verisi(k, "g_cfg_data", 775)
            .map_or_else(|| "null".into(), |v| format!("[{},{},{},{},{}]", v[770], v[771], v[772], v[773], v[774])),
        KART_TUSU.map(|i| {
            macropad_sim::manyetik_veri::alan_tus(k.ktm_alan_modeli.unwrap_or(false), i, k.tus_mm[i])
        }),
        seq.map_or_else(|| "null".into(), |v| v.to_string()),
        adc.map_or_else(|| "null".into(), |v| format!("{v:?}")),
        ktm_gunlugu
            .olaylar
            .iter()
            .map(String::as_str)
            .collect::<Vec<_>>()
            .join(","),
        KART_TUSU.map(|i| k.ayar.ktm_tetik_mm[i]),
        KART_TUSU.map(|i| k.ayar.ktm_birak_mm[i]),
        if k.profil == Profil::Rev22 { 22 } else { 21 },
        katman,
        guc_modu_etiketi(k),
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

fn yeni_kart(vbus: bool) -> Kart {
    let mut k = Kart::profille(ELF, Profil::Rev21);
    k.m.set_mac_address([0x58, 0x50, 0, 0x12, 0x34, 0x11]);
    k.ktm_alan_modeli = Some(true);
    k.ayar.ktm_tetik_mm.fill(0.62094);
    k.ayar.ktm_birak_mm.fill(0.01297);
    k.usb(vbus);
    k
}

fn yeni_dongle() -> dongle::Dongle {
    let mut d = dongle::Dongle::yeni(DONGLE_ELF);
    d.m.set_mac_address([0x58, 0x50, 0, 0x12, 0x34, 0x22]);
    d
}

fn queue_dongle_pair_start(d: &mut dongle::Dongle) {
    let mut pkt = vec![0u8; 64];
    pkt[..7].copy_from_slice(&[0x57, 1, 0x15, 1, 1, 0, 0]);
    d.m.bus.usbhs.queue_out_packet(4, pkt);
}

fn init_ikili(
    k: &mut Kart,
    d: &mut dongle::Dongle,
    rf: &mut RfMedium,
    scratch: &mut [Ch585Machine; 2],
) {
    for _ in 0..1000 {
        rf_adim(k, d, rf, scratch);
    }
    if !d.m.bus.ble.rf.bound_active && !d.m.bus.ble.rf.bound_connected {
        queue_dongle_pair_start(d);
    }
    for _ in 0..200 {
        rf_adim(k, d, rf, scratch);
    }
}

struct SimState {
    k: Kart,
    d: dongle::Dongle,
    rf: RfMedium,
    scratch: [Ch585Machine; 2],
    h: Hid,
    tus_id: [u64; TUS],
    ktm_gunlugu: KtmGunlugu,
    hiz: HizIzleyici,
    durum_json: String,
    flash_snapshot: Vec<u8>,
    start_ms: f64,
    base_ns: u64,
    last_snapshot_ms: f64,
    ornek_ms: f64,
    ornek_kare: u64,
    ornek_ns: u64,
    fps: f64,
    oran: f64,
    seq: u8,
    rf_cmd_pending_us: u64,
}

impl SimState {
    fn overlay_dataflash(m: &mut Ch585Machine, df: &[u8]) {
        let n = df.len().min(0x2000);
        if n > 0 {
            m.bus.flash[Ch585Machine::DATAFLASH_BASE..Ch585Machine::DATAFLASH_BASE + n]
                .copy_from_slice(&df[..n]);
            m.bus.flash_version = m.bus.flash_version.wrapping_add(1);
        }
    }

    fn refresh_flash_snapshot(&mut self) {
        self.flash_snapshot.resize(0x4000, 0xFF);
        self.flash_snapshot[..0x2000].copy_from_slice(&self.k.m.dataflash_bytes()[..0x2000]);
        self.flash_snapshot[0x2000..0x4000].copy_from_slice(&self.d.m.dataflash_bytes()[..0x2000]);
    }

    fn new_inner(now_ms: f64, initial_flash: Option<&[u8]>) -> Self {
        let mut k = yeni_kart(true);
        let mut d = yeni_dongle();
        if let Some(df) = initial_flash {
            Self::overlay_dataflash(&mut k.m, &df[..df.len().min(0x2000)]);
            if df.len() > 0x2000 {
                Self::overlay_dataflash(&mut d.m, &df[0x2000..df.len().min(0x4000)]);
            }
        }
        let mut rf = RfMedium::new(RfMediumConfig {
            delay_us: 25,
            ..Default::default()
        });
        let mut scratch = [Ch585Machine::new(), Ch585Machine::new()];
        init_ikili(&mut k, &mut d, &mut rf, &mut scratch);

        let mut h = Hid::default();
        h.oku_ikili(&mut k, &mut d);
        let tus_id = [0; TUS];
        let ktm_gunlugu = KtmGunlugu::default();
        let hiz = HizIzleyici::default();
        let base_ns = k.m.bus.total_time_ns;
        let wireless = Some((
            !rf.link_dropped,
            k.m.bus.ble.rf.bound_connected && d.m.bus.ble.rf.bound_connected && !rf.link_dropped,
            true,
        ));
        let durum_json = durum(&k, &h, &hiz, 1.0, 0.0, &tus_id, &ktm_gunlugu, wireless);
        let mut st = Self {
            ornek_kare: k.rgb.kare,
            ornek_ns: base_ns,
            k,
            d,
            rf,
            scratch,
            h,
            tus_id,
            ktm_gunlugu,
            hiz,
            durum_json,
            flash_snapshot: Vec::new(),
            start_ms: now_ms,
            base_ns,
            last_snapshot_ms: now_ms,
            ornek_ms: now_ms,
            fps: 0.0,
            oran: 1.0,
            seq: 0,
            rf_cmd_pending_us: 0,
        };
        st.refresh_flash_snapshot();
        st
    }

    fn trim_uart(&mut self) {
        let log = &mut self.k.m.bus.uarts[2].tx_log;
        if log.len() > 16384 {
            let cut = log[..8192]
                .iter()
                .rposition(|&b| b == b'\n')
                .map_or(8192, |i| i + 1);
            log.drain(..cut);
        }
    }

    fn refresh(&mut self) {
        let wireless = Some((
            !self.rf.link_dropped,
            self.k.m.bus.ble.rf.bound_connected
                && self.d.m.bus.ble.rf.bound_connected
                && !self.rf.link_dropped,
            true,
        ));
        self.durum_json = durum(
            &self.k,
            &self.h,
            &self.hiz,
            self.oran,
            self.fps,
            &self.tus_id,
            &self.ktm_gunlugu,
            wireless,
        );
    }

    fn step(&mut self, now_ms: f64, us: u32) {
        let step_us = u64::from(us);
        if !self.rf.link_dropped
            && self.k.m.bus.ble.rf.bound_active
            && !self.k.m.bus.ble.rf.bound_connected
            && self.d.m.bus.usbhs.enumerated
            && !self.d.m.bus.ble.rf.bound_active
            && !self.d.m.bus.ble.rf.bound_connected
            && self.rf_cmd_pending_us == 0
        {
            if self.d.m.bus.ble.rf.bound_success_count > 0
                && self.d.m.bus.ble.rf.peer_info != [0; 6]
            {
                let dev_id = self.d.m.bus.ble.rf.dev_id;
                let peer_info = self.d.m.bus.ble.rf.peer_info;
                if let Some(entry) = self.d.m.bus.ble.rf.speed_list.first_mut() {
                    entry.device_id = dev_id;
                    entry.peer_info = peer_info;
                }
            } else {
                queue_dongle_pair_start(&mut self.d);
                self.rf_cmd_pending_us = 100_000;
            }
        }
        let rf_needed = (!self.rf.link_dropped
            && (self.k.m.bus.ble.rf.bound_active
                || self.k.m.bus.ble.rf.bound_connected
                || !self.d.m.bus.usbhs.enumerated
                || self.rf_cmd_pending_us > 0))
            || (self.rf.link_dropped
                && (self.k.m.bus.ble.rf.bound_connected || self.d.m.bus.ble.rf.bound_connected));
        if rf_needed {
            let mut rem = step_us;
            while rem >= 50 {
                rf_adim(&mut self.k, &mut self.d, &mut self.rf, &mut self.scratch);
                rem -= 50;
            }
            if rem > 0 {
                rf_adim(&mut self.k, &mut self.d, &mut self.rf, &mut self.scratch);
            }
            self.rf_cmd_pending_us = self.rf_cmd_pending_us.saturating_sub(step_us);
            self.h.oku_ikili(&mut self.k, &mut self.d);
        } else {
            self.k.calis_us(step_us);
            self.h.oku(&mut self.k);
        }
        self.trim_uart();

        let wall_s = ((now_ms - self.start_ms) / 1000.0).max(0.001);
        let sim_s = (self.k.m.bus.total_time_ns.saturating_sub(self.base_ns)) as f64 / 1e9;
        self.oran = sim_s / wall_s;

        let dt_ms = now_ms - self.ornek_ms;
        if dt_ms >= 1000.0 {
            let dt_s = dt_ms / 1000.0;
            self.fps = self.k.rgb.kare.saturating_sub(self.ornek_kare) as f64 / dt_s;
            let sim_dt_s =
                self.k.m.bus.total_time_ns.saturating_sub(self.ornek_ns) as f64 / 1e9;
            self.hiz.kaydet(sim_dt_s / dt_s);
            self.ornek_ms = now_ms;
            self.ornek_kare = self.k.rgb.kare;
            self.ornek_ns = self.k.m.bus.total_time_ns;
        }

        if now_ms - self.last_snapshot_ms >= 32.0 {
            self.refresh();
            self.last_snapshot_ms = now_ms;
        }
    }

    fn apply(&mut self, body: &[u8], now_ms: f64) -> u32 {
        let Some(cmd) = komut(body) else {
            return 400;
        };
        let status = match cmd {
            Komut::Studio(mut pkt) => {
                self.seq = self.seq.wrapping_add(1);
                pkt[3] = self.seq;
                match aktif_tasiyici(&self.k) {
                    Some(2) => studio_rf_uygula(
                        &mut self.k,
                        &mut self.d,
                        &mut self.rf,
                        &mut self.scratch,
                        &mut self.h,
                        pkt,
                    ),
                    Some(3) => status_str_to_code(ble_studio_link::uygula(&mut self.k, pkt)),
                    Some(1) | None if matches!(pkt[2], 0x13 | 0x14 | 0x17) => {
                        studio_uygula(&mut self.k, &mut self.h, pkt)
                    }
                    _ => 409,
                }
            }
            Komut::Tus(i, mm, id) => {
                self.ktm_gunlugu.tus(&mut self.k, i, mm);
                self.tus_id[i] = id;
                200
            }
            Komut::Kaynak(kaynak) => {
                self.k.kaynak = kaynak;
                200
            }
            Komut::Enc(n) => {
                self.k.enc(4 * n);
                200
            }
            Komut::Pil(mv) => {
                self.k.pil(mv);
                200
            }
            Komut::Katman(v) => {
                self.k.layer_btn = v;
                200
            }
            Komut::EncBtn(v) => {
                self.k.enc_btn = v;
                200
            }
            Komut::Usb(v) => {
                if v != self.k.vbus {
                    self.k.usb(v);
                    self.h.tuslar.clear();
                    self.h.modifier = 0;
                    if !v
                        && !self.rf.link_dropped
                        && !self.d.m.bus.ble.rf.bound_active
                        && !self.d.m.bus.ble.rf.bound_connected
                    {
                        queue_dongle_pair_start(&mut self.d);
                        self.rf_cmd_pending_us = 100_000;
                    }
                }
                200
            }
            Komut::Ble(connect) => {
                let ok = if connect {
                    if self.k.m.ble_scan().is_some()
                        && self.k.m.ble_connect([0xaa, 0xbb, 0xcc, 0xdd, 0xee, 1])
                    {
                        self.k.calis_us(30_000);
                        let paired = self.k.m.ble_pair_and_bond();
                        self.k.calis_us(20_000);
                        paired && self.k.m.ble_enable_notifications() > 0
                    } else {
                        false
                    }
                } else {
                    self.k.m.ble_disconnect(0x13)
                };
                if ok { 200 } else { 409 }
            }
            Komut::Rf(connect) => {
                self.rf.link_dropped = !connect;
                if connect {
                    if self.d.m.bus.ble.rf.bound_success_count > 0
                        && self.d.m.bus.ble.rf.peer_info != [0; 6]
                    {
                        let dev_id = self.d.m.bus.ble.rf.dev_id;
                        let peer_info = self.d.m.bus.ble.rf.peer_info;
                        if let Some(entry) = self.d.m.bus.ble.rf.speed_list.first_mut() {
                            entry.device_id = dev_id;
                            entry.peer_info = peer_info;
                        }
                    }
                    if !self.d.m.bus.ble.rf.bound_active && !self.d.m.bus.ble.rf.bound_connected {
                        queue_dongle_pair_start(&mut self.d);
                        self.rf_cmd_pending_us = 100_000;
                    }
                }
                200
            }
            Komut::Reset => {
                let df = self.k.m.dataflash_bytes()[..0x2000].to_vec();
                let d_df = self.d.m.dataflash_bytes()[..0x2000].to_vec();
                let (vbus, mv, kaynak) = (self.k.vbus, self.k.pil_mv, self.k.kaynak);
                self.k = yeni_kart(vbus);
                Self::overlay_dataflash(&mut self.k.m, &df);
                self.k.kaynak = kaynak;
                self.k.pil(mv);
                self.d = yeni_dongle();
                Self::overlay_dataflash(&mut self.d.m, &d_df);
                self.rf = RfMedium::new(RfMediumConfig {
                    delay_us: 25,
                    ..Default::default()
                });
                self.scratch = [Ch585Machine::new(), Ch585Machine::new()];
                init_ikili(&mut self.k, &mut self.d, &mut self.rf, &mut self.scratch);
                self.h = Hid::default();
                self.h.oku_ikili(&mut self.k, &mut self.d);
                self.start_ms = now_ms;
                self.base_ns = self.k.m.bus.total_time_ns;
                self.last_snapshot_ms = now_ms;
                self.ornek_ms = now_ms;
                self.ornek_kare = self.k.rgb.kare;
                self.ornek_ns = self.base_ns;
                self.hiz = HizIzleyici::default();
                self.fps = 0.0;
                self.oran = 1.0;
                self.tus_id = [0; TUS];
                self.ktm_gunlugu.olaylar.clear();
                self.rf_cmd_pending_us = 0;
                200
            }
        };
        self.refresh();
        self.last_snapshot_ms = now_ms;
        status
    }
}

use std::cell::UnsafeCell;

struct StateCell(UnsafeCell<Option<SimState>>);
unsafe impl Sync for StateCell {}

static STATE: StateCell = StateCell(UnsafeCell::new(None));

#[no_mangle]
pub unsafe extern "C" fn alloc(len: usize) -> *mut u8 {
    let mut buf = Vec::<u8>::with_capacity(len);
    let ptr = buf.as_mut_ptr();
    std::mem::forget(buf);
    ptr
}

#[no_mangle]
pub unsafe extern "C" fn dealloc(ptr: *mut u8, len: usize) {
    if !ptr.is_null() {
        let _ = Vec::from_raw_parts(ptr, 0, len);
    }
}

#[no_mangle]
pub unsafe extern "C" fn sim_init(now_ms: f64) {
    *STATE.0.get() = Some(SimState::new_inner(now_ms, None));
}

#[no_mangle]
pub unsafe extern "C" fn sim_init_with_flash(now_ms: f64, ptr: *const u8, len: usize) {
    let df = if !ptr.is_null() && len > 0 {
        Some(std::slice::from_raw_parts(ptr, len.min(0x4000)))
    } else {
        None
    };
    *STATE.0.get() = Some(SimState::new_inner(now_ms, df));
}

#[no_mangle]
pub unsafe extern "C" fn sim_flash_version() -> u32 {
    (*STATE.0.get()).as_ref().map_or(0, |st| {
        st.k.m.bus
            .flash_version
            .wrapping_add(st.d.m.bus.flash_version) as u32
    })
}

#[no_mangle]
pub unsafe extern "C" fn sim_dataflash_ptr() -> *const u8 {
    let Some(st) = (*STATE.0.get()).as_mut() else {
        return std::ptr::null();
    };
    st.refresh_flash_snapshot();
    st.flash_snapshot.as_ptr()
}

#[no_mangle]
pub unsafe extern "C" fn sim_dataflash_len() -> usize {
    (*STATE.0.get())
        .as_mut()
        .map_or(0, |st| {
            st.refresh_flash_snapshot();
            st.flash_snapshot.len()
        })
}

#[no_mangle]
pub unsafe extern "C" fn sim_step(now_ms: f64, us: u32) {
    if let Some(st) = (*STATE.0.get()).as_mut() {
        st.step(now_ms, us);
    }
}

#[no_mangle]
pub unsafe extern "C" fn sim_komut(ptr: *const u8, len: usize, now_ms: f64) -> u32 {
    let Some(st) = (*STATE.0.get()).as_mut() else {
        return 503;
    };
    if ptr.is_null() {
        return 400;
    }
    let body = std::slice::from_raw_parts(ptr, len);
    st.apply(body, now_ms)
}

#[no_mangle]
pub unsafe extern "C" fn sim_durum_ptr() -> *const u8 {
    (*STATE.0.get())
        .as_ref()
        .map_or(std::ptr::null(), |st| st.durum_json.as_ptr())
}

#[no_mangle]
pub unsafe extern "C" fn sim_durum_len() -> usize {
    (*STATE.0.get())
        .as_ref()
        .map_or(0, |st| st.durum_json.len())
}
