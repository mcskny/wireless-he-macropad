//! Virtual central writes to the firmware's registered Studio GATT characteristic.
use ch585_core::{ble_stub::BleCentralState, cpu::PendingCallback, soc::Ch585Machine};
use macropad_sim::Kart;
use std::sync::atomic::{AtomicU16, Ordering};

static NEXT_TX: AtomicU16 = AtomicU16::new(0x8000);

const CTRL: [u8; 16] = [
    0x32, 0x56, 0x44, 0x41, 0x50, 0x4f, 0x52, 0x43, 0x41, 0x4d, 0x32, 0x56, 0x01, 0x45, 0x48, 0x57,
];
const STATUS: [u8; 16] = [
    0x32, 0x56, 0x44, 0x41, 0x50, 0x4f, 0x52, 0x43, 0x41, 0x4d, 0x32, 0x56, 0x02, 0x45, 0x48, 0x57,
];
const TAG: u32 = 0xfb57_0001;

fn bytes(m: &Ch585Machine, addr: u32, len: usize) -> Option<&[u8]> {
    let (buf, off) = if addr >= 0x2000_0000 {
        (&m.bus.sram, addr.checked_sub(0x2000_0000)? as usize)
    } else {
        (&m.bus.flash, addr as usize)
    };
    buf.get(off..off.checked_add(len)?)
}
fn word(m: &Ch585Machine, addr: u32) -> Option<u32> {
    Some(u32::from_le_bytes(bytes(m, addr, 4)?.try_into().ok()?))
}
fn attribute(m: &Ch585Machine, uuid: &[u8; 16]) -> Option<(u32, u32, u32)> {
    for svc in &m.bus.ble.gatt_services {
        for i in 0..svc.num_attrs {
            let a = svc.attrs_ptr.checked_add(u32::from(i) * 16)?;
            if bytes(m, a, 1)?[0] == 16 {
                let p = word(m, a + 4)?;
                if bytes(m, p, 16)? == uuid {
                    return Some((a, svc.write_cb, word(m, a + 12)?));
                }
            }
        }
    }
    None
}

/// Apply a USB-shaped Studio command over the actual BLE Studio GATT callback.
/// 0x13 carries a layer in byte 4; 0x14 carries a complete BLE frame at byte 5.
/// The caller is responsible for choosing this transport only while connected.
pub fn uygula(k: &mut Kart, pkt: [u8; 64]) -> &'static str {
    if !matches!(
        k.m.bus.ble.central_state,
        BleCentralState::Connected | BleCentralState::PairedBonded
    ) {
        return "409 Conflict";
    }
    let mut frame = match pkt[2] {
        0x13 if pkt[4] < 4 => vec![1, 2, 0, 0, 1, pkt[4]],
        0x14 if pkt[5] == 1 && pkt[6] == 1 && pkt[9] == 7 => pkt[5..17].to_vec(),
        0x13 | 0x14 => return "400 Bad Request",
        _ => return "501 Not Implemented",
    };
    // Retain the caller's packet sequence in the low byte and advance the high
    // byte for each request. BLE and RF share the firmware's deduplication cache;
    // the separate host counter reduces, but cannot eliminate, cross-link collisions.
    let generation = NEXT_TX.fetch_add(0x100, Ordering::Relaxed) & 0xff00;
    let tx_id = (generation | u16::from(pkt[3])).max(1);
    let tx_bytes = tx_id.to_le_bytes();
    frame[2..4].copy_from_slice(&tx_bytes);
    let Some((attr, cb, _)) = attribute(&k.m, &CTRL) else {
        return "503 Service Unavailable";
    };
    let Some((_, _, ack_addr)) = attribute(&k.m, &STATUS) else {
        return "503 Service Unavailable";
    };
    if cb == 0 || bytes(&k.m, ack_addr, 4).is_none() {
        return "503 Service Unavailable";
    }
    k.m.cpu.last_callback_results.retain(|r| r.tag != TAG);
    let mut args = [0; 8];
    args[0] = k.m.bus.ble.conn_handle as u32;
    args[1] = attr;
    args[3] = frame.len() as u32;
    args[5] = 0x12;
    k.m.bus.ble.pending_callbacks.push_back(PendingCallback {
        entry_pc: cb,
        args,
        stack_blob: frame,
        blob_arg_patches: vec![(2, 0)],
        read_back: None,
        tag: TAG,
        wake_from_wfi: true,
    });
    for _ in 0..64 {
        k.calis_us(1_000);
        if let Some(result) = k.m.cpu.last_callback_results.iter().find(|r| r.tag == TAG) {
            if result.ret_a0 != 0 {
                return "502 Bad Gateway";
            }
            return match bytes(&k.m, ack_addr, 4) {
                Some([1, lo, hi, 0]) if *lo == tx_bytes[0] && *hi == tx_bytes[1] => "200 OK",
                _ => "502 Bad Gateway",
            };
        }
    }
    "504 Gateway Timeout"
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn firmware_gatt_layer_and_lighting() {
        let elf = std::fs::read(concat!(
            env!("CARGO_MANIFEST_DIR"),
            "/../build/klavye_ble/klavye.elf"
        ))
        .expect("build the BLE firmware before running this test");
        let mut k = Kart::yeni(&elf);
        k.usb(false);
        let mut layer = [0; 64];
        layer[2] = 0x13;
        layer[4] = 2;
        assert_eq!(uygula(&mut k, layer), "409 Conflict");
        k.calis_us(250_000);
        assert!(k.m.ble_connect([0xaa, 0xbb, 0xcc, 0xdd, 0xee, 1]));
        k.calis_us(30_000);
        assert_eq!(uygula(&mut k, layer), "200 OK");
        k.calis_us(20_000);
        assert_eq!((k.m.bus.gpio.effective_pb_pin() >> 18) & 0x0f, 4);
        let mut light = [0; 64];
        light[2] = 0x14;
        light[5..17].copy_from_slice(&[1, 1, 1, 0, 7, 1, 200, 20, 30, 40, 0, 0]);
        assert_eq!(uygula(&mut k, light), "200 OK");
        let cfg =
            *k.m.addr_by_sym
                .get("g_cfg_data")
                .expect("firmware config symbol");
        assert_eq!(bytes(&k.m, cfg + 770, 5), Some(&[1, 200, 20, 30, 40][..]));
        light[10] = 255; // rejected by the firmware, not merely by the transport
        assert_eq!(uygula(&mut k, light), "502 Bad Gateway");
        light[2] = 0x17;
        assert_eq!(uygula(&mut k, light), "501 Not Implemented");
    }
}
