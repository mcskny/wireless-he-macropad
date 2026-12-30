//! PB10 üzerinde SK6812MINI, GRB ve önce en yüksek bit. Zaman tabanı ns.
use crate::TUS;

#[derive(Default)]
pub struct Ws2812 {
    /// DIN zinciri sırasıyla NEO1..NEO12, her biri [R, G, B].
    pub renkler: [[u8; 3]; TUS],
    pub kare: u64,
    pub pencere_disi: u64,
    guc: bool,
    high: bool,
    kenar_ns: u64,
    bit_sayisi: usize,
    grb: [[u8; 3]; TUS],
    gecersiz: bool,
    son_bit: bool,
}

impl Ws2812 {
    fn kilitle(&mut self) {
        if self.bit_sayisi == 0 {
            return;
        }
        if !self.gecersiz && self.bit_sayisi % 24 == 0 {
            for i in 0..(self.bit_sayisi / 24).min(TUS) {
                let [g, r, b] = self.grb[i];
                self.renkler[i] = [r, g, b];
            }
            self.kare += 1;
        }
        self.bit_sayisi = 0;
        self.gecersiz = false;
    }

    pub fn izle(&mut self, ns: u64, high: bool, guc: bool) {
        if !guc {
            if self.guc {
                self.renkler = [[0; 3]; TUS];
                self.bit_sayisi = 0;
                self.gecersiz = false;
            }
            self.guc = false;
            return;
        }
        if !self.guc {
            self.guc = true;
            self.high = high;
            self.kenar_ns = ns;
            return;
        }
        let sure = ns - self.kenar_ns;
        if !self.high && sure >= 80_000 {
            self.kilitle();
        }
        if self.high == high {
            return;
        }
        if self.high {
            self.son_bit = sure >= 450;
            // 0,30 ± 0,15 veya 0,60 ± 0,15 µs.
            if !(150..=750).contains(&sure) {
                self.pencere_disi += 1;
                self.gecersiz = true;
            }
            let i = self.bit_sayisi;
            if i < 24 * TUS {
                let byte = &mut self.grb[i / 24][i % 24 / 8];
                *byte = (*byte << 1) | u8::from(self.son_bit);
            }
            self.bit_sayisi += 1;
        } else if self.bit_sayisi > 0 {
            // Tipik 1,25 µs hücre; iki aile ve emülatör adımı için tolerans.
            let pencere = if self.son_bit { 350..=900 } else { 650..=1200 };
            if !pencere.contains(&sure) {
                self.pencere_disi += 1;
                self.gecersiz = true;
            }
        }
        self.high = high;
        self.kenar_ns = ns;
    }
}
