//! Studio -> klavye PROTO_CTRL (USB EP4 0x14/0x94) uçtan uca kalıcılık ve profil aktarım simülasyonu.

use macropad_sim::*;

const USB_VMSG_CMD_PROTO_CTRL: u8 = 0x14;
const USB_VMSG_RSP_PROTO_CTRL: u8 = 0x94;
const USB_VMSG_CMD_READ_PROFILE: u8 = 0x15;
const USB_VMSG_RSP_READ_PROFILE: u8 = 0x95;
const USB_VMSG_RSP_ERROR: u8 = 0xFF;

fn klavye_elf_yolu() -> String {
    std::env::var("KLAVYE_ELF").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../build/klavye/klavye.elf").to_string()
    })
}

fn crc32_ieee(data: &[u8]) -> u32 {
    let mut crc = 0xFFFF_FFFFu32;
    for &b in data {
        crc ^= u32::from(b);
        for _ in 0..8 {
            let mask = (crc & 1).wrapping_neg();
            crc = (crc >> 1) ^ (0xEDB8_8320u32 & mask);
        }
    }
    !crc
}

fn gonder_proto_ctrl(k: &mut Kart, tag: u8, ctrl_type: u8, tx_id: u16, data: &[u8]) -> Vec<u8> {
    assert!(data.len() <= 54, "EP4 tek paket sınırı aşıldı: {}", data.len());
    let mut pkt = [0u8; 64];
    let flen = 5 + data.len();
    pkt[0] = 0x57; // 'W'
    pkt[1] = 0x01;
    pkt[2] = USB_VMSG_CMD_PROTO_CTRL;
    pkt[3] = tag;
    pkt[4] = flen as u8;
    pkt[5] = 0x01; // PROTO_VERSION
    pkt[6] = ctrl_type;
    pkt[7] = (tx_id & 0xFF) as u8;
    pkt[8] = (tx_id >> 8) as u8;
    pkt[9] = data.len() as u8;
    pkt[10..10 + data.len()].copy_from_slice(data);

    let prev = k.m.bus.usbhs.in_packets.len();
    k.m.bus.usbhs.queue_out_packet(4, pkt.to_vec());
    for _ in 0..60 {
        k.calis_us(1_000);
        if let Some(p) = k.m.bus.usbhs.in_packets[prev..]
            .iter()
            .find(|p| p.ep == 4 && p.is_in && p.data.len() >= 5 && p.data[2] == USB_VMSG_RSP_PROTO_CTRL && p.data[3] == tag)
        {
            return p.data.clone();
        }
    }
    panic!("EP4 PROTO_CTRL yanıtı gelmedi (tag={tag}, ctrl_type={ctrl_type}, tx_id={tx_id})");
}

fn gonder_read_profile(k: &mut Kart, tag: u8, offset: u16, req_len: u8) -> Vec<u8> {
    let mut pkt = [0u8; 64];
    pkt[0] = 0x57; // 'W'
    pkt[1] = 0x01;
    pkt[2] = USB_VMSG_CMD_READ_PROFILE;
    pkt[3] = tag;
    pkt[4..6].copy_from_slice(&offset.to_le_bytes());
    pkt[6] = req_len;

    let prev = k.m.bus.usbhs.in_packets.len();
    k.m.bus.usbhs.queue_out_packet(4, pkt.to_vec());
    for _ in 0..60 {
        k.calis_us(1_000);
        if let Some(p) = k.m.bus.usbhs.in_packets[prev..].iter().find(|p| {
            p.ep == 4
                && p.is_in
                && p.data.len() >= 6
                && (p.data[2] == USB_VMSG_RSP_READ_PROFILE || p.data[2] == USB_VMSG_RSP_ERROR)
                && p.data[3] == tag
        }) {
            return p.data.clone();
        }
    }
    panic!("EP4 READ_PROFILE yanıtı gelmedi (tag={tag}, offset={offset}, req_len={req_len})");
}

fn build_test_profile_with_key0_z() -> Vec<u8> {
    let mut profile = vec![0u8; 768];
    let released = 2633u16;
    let pressed = 3533u16;
    for layer in 0..4usize {
        for key in 0..12usize {
            let off = (layer * 12 + key) * 16;
            let rec = &mut profile[off..off + 16];
            rec[0..2].copy_from_slice(&released.to_le_bytes());
            rec[2..4].copy_from_slice(&pressed.to_le_bytes());
            // Katman 0 tuş 0'ı 'z' (0x1D) yap, diğer tuşlar 'a'+key
            rec[4] = if layer == 0 && key == 0 {
                0x1D
            } else {
                0x04 + key as u8
            };
            rec[5] = 0;  // modifiers
            rec[6] = 50; // actuation %
            rec[7] = 5;  // hysteresis %
        }
    }
    let crc = crc32_ieee(&profile);
    profile.extend_from_slice(&crc.to_le_bytes());
    assert_eq!(profile.len(), 772);
    profile
}

fn has_nkro_usage(k: &Kart, start_idx: usize, usage: u8) -> bool {
    let byte = 1 + (usage as usize >> 3);
    let bit = 1u8 << (usage & 7);
    k.m.bus.usbhs.in_packets[start_idx..]
        .iter()
        .any(|p| p.ep == 1 && p.is_in && p.data.len() >= 16 && (p.data[byte] & bit) != 0)
}

#[test]
fn s1_studio_ctrl_rgb_ve_profil_flash_kaliciligi() {
    let elf = std::fs::read(klavye_elf_yolu()).expect("klavye.elf yok; önce make PROJE=klavye");
    let mut k = Kart::yeni(&elf);
    k.usb(true);
    k.sarj_bitti = true;
    k.calis_us(180_000);
    assert!(k.m.bus.usbhs.enumerated, "klavye USBHS tanınmalı");

    // 1) RGB statik renk [200, 100, 40], parlaklık 255, flags=1 (Flash'a kaydet)
    let rgb_rsp = gonder_proto_ctrl(&mut k, 1, 1, 100, &[1, 255, 200, 100, 40, 1, 0]);
    assert_eq!(rgb_rsp[4], 0x00, "RGB PROTO_CTRL OK dönmeli");
    k.calis_us(80_000);
    assert_eq!(
        k.rgb.renkler[0], [200, 100, 40],
        "RGB renk komutu SK6812 çıkışına yansımalı: {:?}",
        k.rgb.renkler[0]
    );

    // 2) 772 B Hall profili parçalı aktarımı (key 0 -> 'z' 0x1D)
    let blob = build_test_profile_with_key0_z();
    let mut offset = 0usize;
    let mut tx_id = 200u16;
    let mut tag = 10u8;
    while offset < blob.len() {
        let end = (offset + 48).min(blob.len());
        let mut payload = Vec::with_capacity(5 + (end - offset));
        payload.push(0); // profile_id
        payload.push((blob.len() & 0xFF) as u8);
        payload.push((blob.len() >> 8) as u8);
        payload.push((offset & 0xFF) as u8);
        payload.push((offset >> 8) as u8);
        payload.extend_from_slice(&blob[offset..end]);

        let rsp = gonder_proto_ctrl(&mut k, tag, 4, tx_id, &payload);
        assert_eq!(rsp[4], 0x00, "profil parçası offset={offset} başarısız: {:02X?}", &rsp[..8]);
        offset = end;
        tx_id += 1;
        tag = tag.wrapping_add(1);
    }

    // 3) Tuş 0 basılınca hemen 'z' (0x1D) raporlanmalı ('a' 0x04 değil)
    let pkt0 = k.m.bus.usbhs.in_packets.len();
    k.tus(0, 3.0);
    k.calis_us(20_000);
    assert!(has_nkro_usage(&k, pkt0, 0x1D), "profil yüklendikten sonra tuş 0 'z' (0x1D) üretmeli");
    assert!(!has_nkro_usage(&k, pkt0, 0x04), "profil yüklendikten sonra tuş 0 artık 'a' (0x04) üretmemeli");
    k.tus(0, 0.0);
    k.calis_us(20_000);

    // 3b) EP4 CMD_READ_PROFILE (0x15) ile tüm 772 B profili 48 B parçalarla geri oku
    let mut read_back = Vec::with_capacity(blob.len());
    let mut roff = 0u16;
    let mut rtag = 80u8;
    while (roff as usize) < blob.len() {
        let rsp = gonder_read_profile(&mut k, rtag, roff, 48);
        assert_eq!(rsp[2], USB_VMSG_RSP_READ_PROFILE, "READ_PROFILE yanıtı 0x95 olmalı");
        assert_eq!(rsp[4], 0x00, "READ_PROFILE status OK olmalı (offset={roff})");
        let total_len = u16::from_le_bytes([rsp[5], rsp[6]]);
        let got_off = u16::from_le_bytes([rsp[7], rsp[8]]);
        let chunk_len = rsp[9] as usize;
        assert_eq!(total_len as usize, blob.len());
        assert_eq!(got_off, roff);
        let expected_len = (blob.len() - roff as usize).min(48);
        assert_eq!(chunk_len, expected_len);
        read_back.extend_from_slice(&rsp[10..10 + chunk_len]);
        roff += chunk_len as u16;
        rtag = rtag.wrapping_add(1);
    }
    assert_eq!(read_back, blob, "EP4 ile geri okunan 772 B profil gönderilenle bayt-bayt eşleşmeli");
    let expected_crc = u32::from_le_bytes(read_back[768..772].try_into().unwrap());
    assert_eq!(crc32_ieee(&read_back[..768]), expected_crc, "geri okunan profil IEEE CRC-32 doğru olmalı");

    // Sınır dışı offset reddi
    let bad_read = gonder_read_profile(&mut k, 99, 772, 48);
    assert_eq!(bad_read[2], USB_VMSG_RSP_ERROR);
    assert_eq!(bad_read[5], 0x03, "sınır dışı offset USB_VERR_BAD_ARG (0x03) dönmeli");

    // 4) DataFlash görüntüsünü kaydet ve sıfırdan yeni Kart başlatıp kalıcılığı doğrula
    let saved_df = k.m.bus.flash[0x70000..0x78000].to_vec();
    let mut k2 = Kart::yeni(&elf);
    k2.m.bus.flash[0x70000..0x78000].copy_from_slice(&saved_df);
    k2.usb(true);
    k2.sarj_bitti = true;
    k2.calis_us(200_000);

    assert_eq!(
        k2.rgb.renkler[0], [200, 100, 40],
        "yeniden başlatma sonrası DataFlash RGB ayarı korunmalı: {:?}",
        k2.rgb.renkler[0]
    );

    let pkt1 = k2.m.bus.usbhs.in_packets.len();
    k2.tus(0, 3.0);
    k2.calis_us(20_000);
    assert!(has_nkro_usage(&k2, pkt1, 0x1D), "yeniden başlatma sonrası tuş 0 DataFlash profilinden 'z' (0x1D) üretmeli");
    assert!(!has_nkro_usage(&k2, pkt1, 0x04), "yeniden başlatma sonrası tuş 0 'a' üretmemeli");
    k2.tus(0, 0.0);
    k2.calis_us(10_000);

    assert!(k.m.bus.unknown_mmio.is_empty(), "k unknown_mmio: {:08X?}", k.m.bus.unknown_mmio);
    assert!(k2.m.bus.unknown_mmio.is_empty(), "k2 unknown_mmio: {:08X?}", k2.m.bus.unknown_mmio);
}
