//! Rev 2.2 USB-C kaynağı ve katman göstergelerinin kart modeli.
use crate::Kart;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Profil {
    Rev21,
    Rev22,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Kaynak {
    #[default]
    Varsayilan,
    A1_5,
    A3,
}

impl Kaynak {
    /// Aktif CC için nominal model gerilimi (mV), fiziksel olarak doğrulanmadı.
    pub fn cc_mv(self) -> u16 {
        match self {
            Self::Varsayilan => 410,
            Self::A1_5 => 920,
            Self::A3 => 1680,
        }
    }
}

/// L1..L3 için bit0..2. Üç uç da Hi-Z ise sürücü kapalıdır.
pub fn charlieplex(dir: u32, out: u32) -> ([bool; 4], bool) {
    let dir = dir & 7;
    let high = dir & out;
    let low = dir & !out;
    let led = [(1, 2), (2, 1), (2, 4), (4, 2)].map(|(a, k)| high & a != 0 && low & k != 0);
    let hatali = dir != 0 && !(dir.count_ones() == 2 && led.contains(&true));
    (led, hatali)
}

impl Kart {
    pub fn katman_ledleri(&self) -> ([bool; 4], bool) {
        let g = &self.m.bus.gpio;
        if self.profil == Profil::Rev22 {
            charlieplex(g.pb_dir >> 18, g.pb_out >> 18)
        } else {
            let pins = g.effective_pb_pin();
            (std::array::from_fn(|i| pins & (1 << (18 + i)) != 0), false)
        }
    }

    pub fn ichg_ma(&self) -> u16 {
        let a = self.mcu_pb(4) as usize;
        let b = self.mcu_pb(11) as usize;
        [400, 750, 1150, 1500][a + 2 * b]
    }

    pub fn mux_cc(&self) -> bool {
        self.profil == Profil::Rev22 && self.mcu_pb(21)
    }
}
