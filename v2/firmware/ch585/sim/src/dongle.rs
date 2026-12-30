//! Macropad v2 USB Dongle (U40 = CH585M QFN-48) donanım devre modeli.
//!
//! Donanım özellikleri (`v2/firmware/ch585/dongle/dongle_pins.h` & `dongle_config.h`):
//! - USB 2.0 HS: J10 USB-C -> PB12 (U2D-) / PB13 (U2D+)
//! - Durum LED'i D20: PB8 -> R83 (1 kOhm) -> D20 anot (1 = YANIK)
//! - Harici 32.768 kHz LSE kristali YOK (dahili 32 kHz LSI kullanılır)
//! - USB FS (PB10/PB11) kapalı kalır

use ch585_core::soc::Ch585Machine;

/// D20 durum LED pini (PB8, aktif HIGH)
pub const PB_LED_D20: u8 = 8;

pub struct Dongle {
    pub m: Ch585Machine,
    pub usb_takili: bool,
}

impl Dongle {
    pub fn yeni(elf: &[u8]) -> Self {
        let mut m = Ch585Machine::new();
        // Dongle PCB'de harici 32.768 kHz LSE kristali yoktur.
        m.bus.sys.lse_failed = true;
        m.load_elf(elf).expect("dongle ELF yüklenemedi");
        let mut d = Self {
            m,
            usb_takili: false,
        };
        d.usb(true);
        d
    }

    pub fn usb(&mut self, takili: bool) {
        self.usb_takili = takili;
        if takili {
            self.m.bus.usbhs.attach();
        } else {
            self.m.bus.usbhs.detach();
        }
    }

    /// Emülasyonu `us` mikrosaniye ilerlet.
    pub fn calis_us(&mut self, us: u64) {
        let hedef = self.m.bus.total_time_ns + us * 1000;
        while self.m.bus.total_time_ns < hedef {
            self.m.step();
        }
    }

    /// D20 durum LED'i (PB8) yanık mı?
    pub fn led_d20(&self) -> bool {
        (self.m.bus.gpio.effective_pb_pin() & (1 << PB_LED_D20)) != 0
    }

    /// 32 kHz saat kaynağı dahili LSI mi? (`RB_CLK_OSC32K_XT` bit 2 == 0)
    pub fn lsi_aktif(&self) -> bool {
        (self.m.bus.sys.ck32k_config & 0x04) == 0
    }

    /// USB cihaz tanımlayıcısından (VID, PID) çiftini çözer.
    pub fn vid_pid(&self) -> Option<(u16, u16)> {
        let d = &self.m.bus.usbhs.device_desc;
        if d.len() < 12 {
            return None;
        }
        let vid = u16::from_le_bytes([d[8], d[9]]);
        let pid = u16::from_le_bytes([d[10], d[11]]);
        Some((vid, pid))
    }

    /// EP4 Vendor/Raw HID üzerinden 64 baytlık komut gönderip yanıtını okur.
    pub fn vendor(&mut self, typ: u8, seq: u8, payload: &[u8]) -> Option<Vec<u8>> {
        self.m.bus.usbhs.in_packets.clear();
        let mut p = vec![0u8; 64];
        p[..4].copy_from_slice(&[0x57, 0x01, typ, seq]);
        let n = payload.len().min(60);
        p[4..4 + n].copy_from_slice(&payload[..n]);
        self.m.bus.usbhs.queue_out_packet(4, p);
        self.calis_us(20_000);
        self.m
            .bus
            .usbhs
            .in_packets
            .iter()
            .find(|pkt| pkt.ep == 4 && pkt.is_in && pkt.data.len() >= 4 && pkt.data[2] >= 0x90)
            .map(|pkt| pkt.data.clone())
    }
}
