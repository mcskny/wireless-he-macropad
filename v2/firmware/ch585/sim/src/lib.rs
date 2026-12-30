//! Macropad v2 klavye kartı (Rev 2.1 / 2.2) devre modeli.
//!
//! Genel CH585M emülatörü (`ch585-core`) projeyi bilmez; kartın çevre devreleri burada, emülatörün açık
//! API'si üzerinden modellenir: MCU çıkışları değiştiğinde veya devrenin zamanlayıcısı dolduğunda dış devrelerin
//! çıkışları pinlere ve ADC girişlerine yazılır.
//!
//! Kaynaklar: ana şema (`v2/hardware/kicad_v2/macropad.kicad_sch`, netlist 24.11) ve `board_pins.h`.
//! **Doğrulanmamış model değerleri** `Ayarlar` içinde, hepsi değiştirilebilir.
pub mod manyetik_veri;

use ch585_core::ext::{ExternalDevice, PinChangeEvent, PinContext, PinWatchMask};
use ch585_core::peripherals::adc::AdcWaveform;
use ch585_core::peripherals::gpio::Gpio;
use ch585_core::peripherals::gpio::{ExtPinDrive, ExtPull};
use ch585_core::soc::Ch585Machine;

pub mod rev22;
pub mod ws2812;
pub use rev22::{Kaynak, Profil};

pub const TUS: usize = 12;
/// Tuş indeksi → ADC kanalı (U15–U26 DRV5055A4 → AINx; şema)
pub const TUS_ADC: [usize; TUS] = [1, 0, 10, 9, 8, 7, 6, 5, 3, 2, 11, 12];
pub const ADC_VANA: usize = 4; // PA14, R52/R53 100k/100k → VCC_ANALOG/2
pub const ADC_VBAT: usize = 13; // PA9, R47/R48 1M/470k

// Port B pinleri (şema)
pub const PB_WAKEUP: u8 = 0; // D1–D6 ortak anot, R38 100k PU
pub const PB_ENC_A: u8 = 1;
pub const PB_ENC_B: u8 = 2;
pub const PB_SR_DATA: u8 = 3; // U29.QH
pub const PB_DIG_EN_N: u8 = 4; // Q6 kapısı, R67 100k PU; LOW = DIG_VCC açık
pub const PB_SR_LATCH: u8 = 5; // U29/U30 SH/~LD
pub const PB_SR_SCK: u8 = 6; // U29/U30 CLK
pub const PB_CHG_EN: u8 = 7; // BQ25300 EN, R66 100k PD; HIGH = şarj kapalı
pub const PB_CHG_STAT: u8 = 8; // BQ25300 STAT açık-drenaj; LOW = şarj
pub const PB_VBUS: u8 = 9; // R49/R50 bölücü
pub const PB_NEOPIXEL: u8 = 10;
pub const PB_ANALOG_EN: u8 = 16; // LP5907 EN, R6 100k PD
pub const PB_TPS_EN: u8 = 17; // TPS61023 EN, R30 100k PD

/// Doğrulanmamış model ayarları.
#[derive(Clone, Debug)]
pub struct Ayarlar {
    /// Tuş toplam yolu (mm)
    pub yol_mm: f32,
    /// Mıknatıs–DRV5055 alanı: B(mm) = b_alt · (d_alt / (d_alt + yol − mm))³  [dipol yaklaşımı]
    pub b_alt_mt: f32,
    pub d_alt_mm: f32,
    /// DRV5055A4 duyarlılığı (mV/mT, 3,3 V'ta) ve doğrusal sınır (mT)
    pub drv_mv_per_mt: f32,
    pub drv_sinir_mt: f32,
    /// Mıknatıs kutbu: +1 basınca gerilim artar, −1 azalır
    pub kutup: f32,
    /// Tuş başına DRV5055 sıfır-alan ofseti (mV)
    pub drv_ofset_mv: [f32; TUS],
    /// KTM1301TA tetik / bırakma yolu (mm) — tuş başına
    pub ktm_tetik_mm: [f32; TUS],
    pub ktm_birak_mm: [f32; TUS],
    pub vcc_analog_mv: f32,
}

impl Default for Ayarlar {
    fn default() -> Self {
        Self {
            yol_mm: 3.9,
            b_alt_mt: 189.0,
            d_alt_mm: 2.36,
            drv_mv_per_mt: 12.5,
            drv_sinir_mt: 169.0,
            kutup: 1.0,
            drv_ofset_mv: [0.0; TUS],
            // 28.12 eşit yerleşim: komşu mıknatıslar boşta, tipik 4,5 / 3,6 mT (DIG_KEY sırası)
            ktm_tetik_mm: [1.911, 1.931, 1.911, 1.917, 1.916, 1.917, 1.917, 1.917, 1.917, 1.911, 1.928, 1.911],
            ktm_birak_mm: [1.476, 1.501, 1.475, 1.480, 1.479, 1.480, 1.481, 1.481, 1.480, 1.475, 1.497, 1.475],
            vcc_analog_mv: 3300.0,
        }
    }
}

pub struct Kart {
    pub m: Ch585Machine,
    devre: KartDevresi,
}

// Kartın mevcut alan erişimini korurken çekirdeği ve dış devreyi ayrı ödünç alabilmek için.
impl std::ops::Deref for Kart {
    type Target = KartDevresi;
    fn deref(&self) -> &KartDevresi {
        &self.devre
    }
}
impl std::ops::DerefMut for Kart {
    fn deref_mut(&mut self) -> &mut KartDevresi {
        &mut self.devre
    }
}

pub struct KartDevresi {
    pub profil: Profil,
    pub kaynak: Kaynak,
    pub ayar: Ayarlar,
    pub rgb: ws2812::Ws2812,
    son_neo: bool,
    son_neo_izle_ns: u64,
    /// Tuş yolları (mm, 0 = serbest)
    pub tus_mm: [f32; TUS],
    ktm_aktif: [bool; TUS],
    pub ktm_alan_modeli: Option<bool>,
    pub enc_btn: bool,
    pub layer_btn: bool,
    pub vbus: bool,
    pub pil_mv: f32,
    pub pil_takili: bool,
    pub sarj_bitti: bool,
    // 74HC165 zinciri: bit15 = U29.QH (ilk çıkan), bit0 = U30.A
    sr: u16,
    son_clk: bool,
    enc_kuyruk: i32,
    enc_faz: u8,
    enc_son_ns: u64,
    son_analog_ns: u64,
    /// Kart olay sayaçları (testler için)
    pub sr_yukleme: u32,
    pub sr_saat: u32,
    pub uyari: Vec<String>,
}

fn bit(v: u32, i: u8) -> bool {
    v & (1 << i) != 0
}

impl Kart {
    pub fn yeni(elf: &[u8]) -> Self {
        Self::profille(elf, Profil::Rev21)
    }

    pub fn profille(elf: &[u8], profil: Profil) -> Self {
        let mut m = Ch585Machine::new();
        m.load_elf(elf).expect("ELF yüklenemedi");
        let mut k = Kart {
            m,
            devre: KartDevresi {
                profil,
                kaynak: Kaynak::Varsayilan,
                ayar: Ayarlar::default(),
                rgb: ws2812::Ws2812::default(),
                son_neo: false,
                son_neo_izle_ns: 0,
                tus_mm: [0.0; TUS],
                ktm_aktif: [false; TUS],
                ktm_alan_modeli: None,
                enc_btn: false,
                layer_btn: false,
                vbus: false,
                pil_mv: 3700.0,
                pil_takili: true,
                sarj_bitti: false,
                sr: 0,
                son_clk: false,
                enc_kuyruk: 0,
                enc_faz: 0,
                enc_son_ns: 0,
                son_analog_ns: 0,
                sr_yukleme: 0,
                sr_saat: 0,
                uyari: vec![],
            },
        };
        // Karttaki sabit dirençler
        let g = &mut k.m.bus.gpio;
        g.set_ext_pull('B', PB_WAKEUP, ExtPull::PullUp); // R38
        if profil == Profil::Rev21 {
            g.set_ext_pull('B', PB_DIG_EN_N, ExtPull::PullUp); // R67
        } else {
            for pin in [4, 11, 21] {
                g.set_ext_pull('B', pin, ExtPull::PullDown);
            }
        }
        g.set_ext_pull('B', PB_CHG_EN, ExtPull::PullDown); // R66
        g.set_ext_pull('B', PB_ANALOG_EN, ExtPull::PullDown); // R6
        g.set_ext_pull('B', PB_TPS_EN, ExtPull::PullDown); // R30
        k.usb(false);
        k.guncelle_analog();
        k.guncelle_dijital();
        k
    }

    /// MCU'nun sürdüğü pin seviyesi (çıkış değilse çekme direncine göre)
    /// PB pininin MCU tarafından sürülen seviyesi (çevre birimi çıkışı dahil), 24 bitlik tarama yapmadan.
    #[inline]
    fn pb_cikis_hizli(&self, i: u8) -> bool {
        let g = &self.m.bus.gpio;
        let b = 1u32 << i;
        if g.periph_out_pb_mask & b != 0 {
            g.periph_out_pb_val & b != 0
        } else if g.pb_dir & b != 0 {
            g.pb_out & b != 0
        } else {
            false
        }
    }

    pub fn dig_vcc_acik(&self) -> bool {
        self.devre.dig_vcc_acik(&self.m.bus.gpio)
    }
    pub fn analog_acik(&self) -> bool {
        self.devre.analog_acik(&self.m.bus.gpio)
    }
    pub fn v5_acik(&self) -> bool {
        self.devre.v5_acik(&self.m.bus.gpio)
    }
    pub fn sarj_ediyor(&self) -> bool {
        self.devre.sarj_ediyor(&self.m.bus.gpio)
    }
    pub fn sr_paralel(&self) -> u16 {
        self.devre.sr_paralel(&self.m.bus.gpio)
    }
    pub fn pa14_mv(&self) -> f32 {
        self.devre.pa14_mv(&self.m.bus.gpio)
    }
    fn mcu_pb(&self, i: u8) -> bool {
        self.devre.mcu_pb(&self.m.bus.gpio, i)
    }
    fn guncelle_analog(&mut self) {
        self.devre.guncelle_analog(&mut self.m);
    }
    fn guncelle_dijital(&mut self) {
        self.devre.guncelle_dijital(&mut self.m);
    }
    fn adim_sr(&mut self) {
        self.devre.adim_sr(&mut self.m);
    }
    fn denetle(&mut self) {
        self.devre.denetle(&mut self.m);
    }
    fn adim_enc(&mut self, now: u64) {
        self.devre.adim_enc(&mut self.m, now);
    }
    pub fn kart_adim(&mut self) {
        self.adim_sr();
    }
    pub fn calis_us(&mut self, us: u64) {
        if us == 0 {
            return;
        }
        // Dışarıdan değiştirilebilen pil, düğme ve ayar alanlarını süre diliminin başında örnekle.
        self.guncelle_analog();
        self.guncelle_dijital();
        self.adim_sr();
        self.m.run_us_with(us, &mut self.devre);
    }

    /// Yeni yürütme yolunun sonuçlarını eski komut-adımlı kartla karşılaştırmak için.
    #[doc(hidden)]
    pub fn calis_us_referans(&mut self, us: u64) {
        let hedef = self.m.bus.total_time_ns + us * 1000;
        let mut son_an = self.analog_acik();
        let mut son_mux = self.mux_cc();
        let mut son_dig = self.dig_vcc_acik();
        while self.m.bus.total_time_ns < hedef {
            self.m.step();
            self.adim_sr();
            let now = self.m.bus.total_time_ns;
            let veri = self.pb_cikis_hizli(PB_NEOPIXEL);
            if veri != self.son_neo {
                self.son_neo = veri;
                let guc = self.v5_acik();
                self.rgb.izle(now, veri, guc);
            } else if now >= self.son_neo_izle_ns + 50_000 {
                // kenar yokken seyrek örnek: kare kilidi (>= 80 µs LOW) ve 5 V değişimi için yeter
                self.son_neo_izle_ns = now;
                let guc = self.v5_acik();
                self.rgb.izle(now, veri, guc);
            }
            let an = self.analog_acik();
            let dg = self.dig_vcc_acik();
            let mux = self.mux_cc();
            if mux != son_mux || an != son_an || dg != son_dig || now >= self.son_analog_ns + 20_000
            {
                self.son_analog_ns = now;
                son_mux = mux;
                son_an = an;
                son_dig = dg;
                self.guncelle_analog();
                self.guncelle_dijital();
                self.adim_enc(now);
                self.denetle();
            }
        }
    }

    // --- Dış dünya ---
    pub fn tus(&mut self, i: usize, mm: f32) {
        self.tus_mm[i] = mm;
        self.guncelle_analog();
        self.guncelle_dijital();
    }
    pub fn usb(&mut self, takili: bool) {
        self.vbus = takili;
        self.m.set_pin_drive(
            'B',
            PB_VBUS,
            if takili {
                ExtPinDrive::High
            } else {
                ExtPinDrive::Low
            },
        );
        if takili {
            self.m.bus.usbhs.attach();
        } else {
            self.m.bus.usbhs.detach();
        }
        self.guncelle_dijital();
    }
    pub fn pil(&mut self, mv: f32) {
        self.pil_mv = mv;
        self.guncelle_analog();
    }
    pub fn enc(&mut self, adim: i32) {
        self.enc_kuyruk += adim;
    }
    pub fn uart2(&self) -> String {
        String::from_utf8_lossy(&self.m.bus.uarts[2].tx_log).to_string()
    }
    pub fn ktm_aktif(&self, i: usize) -> bool {
        self.ktm_aktif[i]
    }
}

/// NKRO bitmapinden basılı HID kullanım kodları (bayt0 = modifier, bayt k bit b = kullanım 8(k−1)+b)
pub fn kullanimlar(r: &[u8]) -> Vec<u8> {
    let mut v = vec![];
    for (k, &byte) in r.iter().enumerate().skip(1) {
        for b in 0..8 {
            if byte & (1 << b) != 0 {
                v.push((8 * (k - 1) + b) as u8);
            }
        }
    }
    v
}

/// Aynı elektriksel modeli hem doğrudan kart işlemlerinde hem çekirdek geri çağrılarında kullanır.
trait KartIo {
    fn gpio(&self) -> &Gpio;
    fn drive(&mut self, pin: u8, value: ExtPinDrive);
    fn adc_mv(&mut self, channel: usize, mv: i32);
}

impl KartIo for Ch585Machine {
    fn gpio(&self) -> &Gpio {
        &self.bus.gpio
    }
    fn drive(&mut self, pin: u8, value: ExtPinDrive) {
        self.set_pin_drive('B', pin, value);
    }
    fn adc_mv(&mut self, channel: usize, mv: i32) {
        self.bus.adc.channels[channel] = AdcWaveform::Dc(mv);
    }
}

impl KartIo for PinContext<'_> {
    fn gpio(&self) -> &Gpio {
        PinContext::gpio(self)
    }
    fn drive(&mut self, pin: u8, value: ExtPinDrive) {
        self.set_pin_drive('B', pin, value);
    }
    fn adc_mv(&mut self, channel: usize, mv: i32) {
        self.set_adc_mv(channel, mv);
    }
}

impl KartDevresi {
    fn mcu_pb(&self, g: &Gpio, i: u8) -> bool {
        if bit(g.pb_dir, i) {
            return bit(g.pb_out, i);
        }
        match g.ext_pull_pb[i as usize] {
            ExtPull::PullUp => true,
            ExtPull::PullDown => false,
            ExtPull::None => bit(g.pb_pu, i),
        }
    }

    fn dig_vcc_acik(&self, g: &Gpio) -> bool {
        self.profil == Profil::Rev22 || !self.mcu_pb(g, PB_DIG_EN_N)
    }
    fn analog_acik(&self, g: &Gpio) -> bool {
        self.mcu_pb(g, PB_ANALOG_EN)
    }
    fn v5_acik(&self, g: &Gpio) -> bool {
        self.mcu_pb(g, PB_TPS_EN) && self.pil_takili && self.pil_mv > 3000.0
    }
    fn sarj_ediyor(&self, g: &Gpio) -> bool {
        self.vbus && self.pil_takili && !self.mcu_pb(g, PB_CHG_EN) && !self.sarj_bitti
    }

    /// DRV5055 alanı (mT) tuş yoluna göre
    pub fn alan_mt(&self, mm: f32) -> f32 {
        let a = &self.ayar;
        let d = a.d_alt_mm + (a.yol_mm - mm.clamp(0.0, a.yol_mm));
        a.b_alt_mt * (a.d_alt_mm / d).powi(3)
    }

    /// DRV5055 çıkışı (mV) — oransal: VCC/2 + duyarlılık·B·(VCC/3,3 V), doyumlu
    pub fn drv_mv(&self, i: usize, vcc: f32) -> f32 {
        if vcc <= 0.0 {
            return 0.0;
        }
        let a = &self.ayar;
        let b = self.alan_mt(self.tus_mm[i]).min(a.drv_sinir_mt);
        let v = vcc / 2.0 + a.kutup * a.drv_mv_per_mt * b * (vcc / 3300.0) + a.drv_ofset_mv[i];
        v.clamp(30.0, vcc - 30.0)
    }

    fn guncelle_analog(&mut self, io: &mut impl KartIo) {
        let vcc = if self.analog_acik(io.gpio()) {
            self.ayar.vcc_analog_mv
        } else {
            0.0
        };
        for i in 0..TUS {
            let mv = self.drv_mv(i, vcc);
            io.adc_mv(TUS_ADC[i], mv as i32);
        }
        io.adc_mv(ADC_VANA, self.pa14_mv(io.gpio()) as i32);
        let vbat = if self.pil_takili { self.pil_mv } else { 0.0 };
        io.adc_mv(ADC_VBAT, (vbat * 470.0 / 1470.0) as i32);
    }

    /// KTM çıkışı: true = LOW (mıknatıs algılandı). DIG_VCC kapalıyken çıkış 0 V'a düşer (geri besleme).
    fn ktm_low(&self, g: &Gpio, i: usize) -> bool {
        !self.dig_vcc_acik(g) || self.ktm_aktif[i]
    }

    fn guncelle_dijital(&mut self, io: &mut impl KartIo) {
        for i in 0..TUS {
            let mm = self.tus_mm[i];
            let (tetik, birak) = match self.ktm_alan_modeli {
                Some(on) => { let alan = manyetik_veri::alan_tus(on, i, mm); (alan >= 4.5, alan <= 3.6) },
                None => (mm >= self.ayar.ktm_tetik_mm[i], mm <= self.ayar.ktm_birak_mm[i]),
            };
            if tetik {
                self.ktm_aktif[i] = true;
            } else if birak {
                self.ktm_aktif[i] = false;
            }
        }
        let herhangi = (0..TUS).any(|i| self.ktm_low(io.gpio(), i));
        io.drive(
            PB_WAKEUP,
            if herhangi {
                ExtPinDrive::Low
            } else {
                ExtPinDrive::Floating
            },
        );
        // BQ25300 STAT (açık-drenaj); MCU iç pull-up'ı ile okunur
        let stat = if self.sarj_ediyor(io.gpio()) {
            ExtPinDrive::Low
        } else {
            ExtPinDrive::Floating
        };
        io.drive(PB_CHG_STAT, stat);
    }

    /// 74HC165 paralel girişleri (SH/~LD LOW iken yüklenir). Bit düzeni: bit15 = U29.H ... bit8 = U29.A, bit7 = U30.H ... bit0 = U30.A
    fn sr_paralel(&self, g: &Gpio) -> u16 {
        let lvl = |low: bool| if low { 0u16 } else { 1u16 };
        let mut u29 = 0u16; // A..H = K0..K7
        for i in 0..8 {
            u29 |= lvl(self.ktm_low(g, i)) << i;
        }
        let mut u30 = 0u16; // A..D = K8..K11, E = ENC_BTN, F = LAYER_BTN, G,H = GND
        for i in 0..4 {
            u30 |= lvl(self.ktm_low(g, 8 + i)) << i;
        }
        u30 |= lvl(self.enc_btn) << 4; // düğmeler aktif LOW (doğrulanmadı)
        u30 |= lvl(self.layer_btn) << 5;
        // u29 A..H → bit8..bit15 (H en üstte), u30 A..H → bit0..bit7
        (u29 << 8) | u30
    }

    fn adim_sr(&mut self, io: &mut impl KartIo) {
        let g = io.gpio();
        let latch = self.mcu_pb(g, PB_SR_LATCH);
        let clk = self.mcu_pb(g, PB_SR_SCK);
        if !latch {
            let p = self.sr_paralel(g);
            if self.sr != p || self.sr_yukleme == 0 {
                self.sr_yukleme += 1;
            }
            self.sr = p;
        } else if clk && !self.son_clk {
            self.sr <<= 1; // U30.SER = GND
            self.sr_saat += 1;
        }
        self.son_clk = clk;
        // QH = bit15 (U29.H)
        let qh = self.sr & 0x8000 != 0;
        io.drive(
            PB_SR_DATA,
            if qh {
                ExtPinDrive::High
            } else {
                ExtPinDrive::Low
            },
        );
    }

    fn adim_enc(&mut self, io: &mut impl KartIo, now: u64) {
        if self.enc_kuyruk == 0 || now < self.enc_son_ns + 1_000_000 {
            return;
        }
        self.enc_son_ns = now;
        if self.enc_kuyruk > 0 {
            self.enc_faz = (self.enc_faz + 1) & 3;
            self.enc_kuyruk -= 1;
        } else {
            self.enc_faz = (self.enc_faz + 3) & 3;
            self.enc_kuyruk += 1;
        }
        let (a, b) =
            [(false, false), (true, false), (true, true), (false, true)][self.enc_faz as usize];
        io.drive(
            PB_ENC_A,
            if a {
                ExtPinDrive::Low
            } else {
                ExtPinDrive::High
            },
        );
        io.drive(
            PB_ENC_B,
            if b {
                ExtPinDrive::Low
            } else {
                ExtPinDrive::High
            },
        );
    }

    fn denetle(&mut self, io: &mut impl KartIo) {
        let g = io.gpio();
        // 5 V kapalıyken NeoPixel verisi HIGH → U34/LED'lere geri besleme
        if !self.v5_acik(g) && self.mcu_pb(g, PB_NEOPIXEL) && bit(g.pb_dir, PB_NEOPIXEL) {
            let u = "5 V kapalıyken PB10 HIGH (NeoPixel geri besleme)".to_string();
            if !self.uyari.contains(&u) {
                self.uyari.push(u);
            }
        }
        if !self.vbus && self.mcu_pb(g, PB_CHG_EN) && bit(g.pb_dir, PB_CHG_EN) {
            let u = "VBUS yokken CHG_EN HIGH (BQ25300 geri besleme)".to_string();
            if !self.uyari.contains(&u) {
                self.uyari.push(u);
            }
        }
    }

    fn pa14_mv(&self, g: &Gpio) -> f32 {
        if self.profil == Profil::Rev22 && self.mcu_pb(g, 21) {
            if self.vbus {
                self.kaynak.cc_mv() as f32 / 2.0
            } else {
                0.0
            }
        } else if self.analog_acik(g) {
            self.ayar.vcc_analog_mv / 2.0
        } else {
            0.0
        }
    }

    fn rgb_ornekle(&mut self, ctx: &PinContext<'_>) {
        let high = ctx.pin_is_output('B', PB_NEOPIXEL) && ctx.mcu_output_level('B', PB_NEOPIXEL);
        self.son_neo = high;
        self.rgb.izle(ctx.time_ns(), high, self.v5_acik(ctx.gpio()));
    }
}

impl ExternalDevice for KartDevresi {
    fn watched_pins(&self) -> PinWatchMask {
        PinWatchMask::NONE
            .with_pb(PB_DIG_EN_N)
            .with_pb(PB_SR_LATCH)
            .with_pb(PB_SR_SCK)
            .with_pb(PB_CHG_EN)
            .with_pb(PB_NEOPIXEL)
            .with_pb(PB_ANALOG_EN)
            .with_pb(PB_TPS_EN)
            .with_pb(21)
    }

    fn on_pin_change(&mut self, ev: PinChangeEvent, ctx: &mut PinContext<'_>) {
        match ev.idx {
            PB_SR_LATCH | PB_SR_SCK => self.adim_sr(ctx),
            PB_NEOPIXEL | PB_TPS_EN => self.rgb_ornekle(ctx),
            PB_ANALOG_EN | 21 => self.guncelle_analog(ctx),
            PB_DIG_EN_N | PB_CHG_EN => {
                self.guncelle_dijital(ctx);
                self.adim_sr(ctx);
            }
            _ => {}
        }
    }

    fn next_event_ns(&self) -> Option<u64> {
        Some((self.son_analog_ns + 20_000).min(self.son_neo_izle_ns + 50_000))
    }

    fn on_time_reached(&mut self, ctx: &mut PinContext<'_>) {
        let now = ctx.time_ns();
        if now >= self.son_analog_ns + 20_000 {
            self.son_analog_ns = now;
            self.adim_enc(ctx, now);
            self.denetle(ctx);
        }
        if now >= self.son_neo_izle_ns + 50_000 {
            self.son_neo_izle_ns = now;
            self.rgb_ornekle(ctx);
        }
    }
}
