//! CH585M 8 KB USBHS IAP Bootloader uçtan uca emülasyon testi (`bootloader.elf`).

use ch585_core::soc::Ch585Machine;

const IAP_BOOT_SIZE: usize = 0x2000;
const IAP_APP_BASE: u32 = 0x0000_2000;
const IAP_APP_END: u32 = 0x0007_0000;
const IAP_FLASH_SECTOR_SIZE: u32 = 4096;
const IAP_FLASH_PAGE_SIZE: u32 = 256;

const IAP_DF_SLOT_A_PHYS: usize = 0x76000;
const IAP_DF_SLOT_B_PHYS: usize = 0x76200;

const IAP_STATE_MAGIC: u32 = 0x4941_5032; // "IAP2"
const IAP_IMG_MAGIC: u32 = 0x474D_4950; // "PIMG"
const IAP_DF_STATE_VALID: u32 = 0xA5A5_A5A5;
const IAP_DF_STATE_UPDATING: u32 = 0x5A5A_5A5A;

const IAP_BOARD_KEYBOARD: u32 = 1;
const IAP_BOARD_DONGLE: u32 = 2;

const IAP_HID_MAGIC: u8 = 0x57; // 'W'
const IAP_HID_VERSION: u8 = 0x01;
const IAP_HID_CMD_REQ: u8 = 0x16;
const IAP_HID_CMD_RSP: u8 = 0x96;

const IAP_SUBCMD_INFO: u8 = 0x01;
const IAP_SUBCMD_ERASE: u8 = 0x02;
const IAP_SUBCMD_WRITE: u8 = 0x03;
const IAP_SUBCMD_VERIFY: u8 = 0x04;
const IAP_SUBCMD_COMMIT: u8 = 0x05;

const IAP_OK: u8 = 0x00;
const IAP_ERR_BAD_ARG: u8 = 0x03;
const IAP_ERR_BOUNDS: u8 = 0x05;
const IAP_ERR_ALIGN: u8 = 0x06;
const IAP_ERR_STATE: u8 = 0x07;
const IAP_ERR_BOARD_ID: u8 = 0x08;
const IAP_ERR_CRC: u8 = 0x09;

fn bootloader_elf_yolu() -> String {
    std::env::var("BOOTLOADER_ELF").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../build/bootloader/bootloader.elf").to_string()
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

fn send_iap_pkt(m: &mut Ch585Machine, seq: u8, subcmd: u8, fill: impl FnOnce(&mut [u8; 64])) -> Vec<u8> {
    let mut req = [0u8; 64];
    req[0] = IAP_HID_MAGIC;
    req[1] = IAP_HID_VERSION;
    req[2] = IAP_HID_CMD_REQ;
    req[3] = seq;
    req[4] = subcmd;
    fill(&mut req);

    let prev = m.bus.usbhs.in_packets.len();
    m.bus.usbhs.queue_out_packet(2, req.to_vec());
    for _ in 0..80 {
        m.run_us(1_000);
        if let Some(p) = m.bus.usbhs.in_packets[prev..].iter().find(|p| {
            p.ep == 2
                && p.is_in
                && p.data.len() == 64
                && p.data[0] == IAP_HID_MAGIC
                && p.data[1] == IAP_HID_VERSION
                && p.data[2] == IAP_HID_CMD_RSP
                && p.data[3] == seq
        }) {
            return p.data.clone();
        }
    }
    panic!("EP2 IAP yanıtı gelmedi (seq={seq}, subcmd=0x{subcmd:02X})");
}

fn build_test_app_image(payload_len: usize, board_id: u32, fw_ver: u32) -> (Vec<u8>, u32) {
    let mut img = vec![0xFFu8; 64 + payload_len];
    for (i, b) in img[64..].iter_mut().enumerate() {
        *b = ((i * 29 + 0x37) & 0xFF) as u8;
    }
    // 0x2040 giriş noktası: RISC-V `j .` (0x0000006F) — 0x00000000 veya 0xFFFFFFFF değil
    img[64..68].copy_from_slice(&0x0000_006Fu32.to_le_bytes());

    let image_crc = crc32_ieee(&img[64..]);
    let image_size = (64 + payload_len) as u32;

    img[0..4].copy_from_slice(&IAP_IMG_MAGIC.to_le_bytes());
    img[4..8].copy_from_slice(&board_id.to_le_bytes());
    img[8..12].copy_from_slice(&fw_ver.to_le_bytes());
    img[12..16].copy_from_slice(&image_size.to_le_bytes());
    img[16..20].copy_from_slice(&image_crc.to_le_bytes());
    img[20..24].copy_from_slice(&64u32.to_le_bytes()); // entry_offset = 64
    let hdr_crc = crc32_ieee(&img[0..60]);
    img[60..64].copy_from_slice(&hdr_crc.to_le_bytes());

    (img, image_crc)
}

fn verify_df_state_slot(slice: &[u8], expected_state: u32, expected_board: u32) -> (u32, u32, u32, u32) {
    let magic = u32::from_le_bytes(slice[0..4].try_into().unwrap());
    let seq = u32::from_le_bytes(slice[4..8].try_into().unwrap());
    let board_id = u32::from_le_bytes(slice[8..12].try_into().unwrap());
    let fw_ver = u32::from_le_bytes(slice[12..16].try_into().unwrap());
    let image_size = u32::from_le_bytes(slice[16..20].try_into().unwrap());
    let image_crc = u32::from_le_bytes(slice[20..24].try_into().unwrap());
    let state = u32::from_le_bytes(slice[28..32].try_into().unwrap());
    let stored_crc = u32::from_le_bytes(slice[32..36].try_into().unwrap());
    let calc_crc = crc32_ieee(&slice[0..32]);

    assert_eq!(magic, IAP_STATE_MAGIC, "iap_state_t magic IAP2 (0x49415032) olmalı");
    assert_eq!(state, expected_state, "iap_state_t state beklenenden farklı");
    assert_eq!(board_id, expected_board, "iap_state_t board_id eşleşmeli");
    assert_eq!(stored_crc, calc_crc, "iap_state_t CRC-32 geçerli olmalı");
    (seq, fw_ver, image_size, image_crc)
}

#[test]
fn b1_bootloader_usbhs_iap_uctan_uca() {
    let elf = std::fs::read(bootloader_elf_yolu())
        .expect("bootloader.elf yok; önce make PROJE=bootloader OUT=build/bootloader");

    let mut m = Ch585Machine::new();
    // Boş DataFlash (0x76000..0x76FFF) ile başlat
    assert!(
        m.bus.flash[0x76000..0x77000].iter().all(|&b| b == 0xFF),
        "başlangıçta DataFlash 0x76000..0x76FFF boş (0xFF) olmalı"
    );
    m.load_elf(&elf).expect("bootloader ELF yüklenemedi");
    let boot_crc_before = crc32_ieee(&m.bus.flash[0..IAP_BOOT_SIZE]);

    m.bus.usbhs.attach();
    m.run_us(150_000);

    // 1. Fail-closed IAP modunda kalmalı ve USBHS VID=0x1A86, PID=0xFE12 numaralanmalı
    assert!(m.bus.usbhs.enumerated, "bootloader USBHS numaralanmalı");
    let desc = &m.bus.usbhs.device_desc;
    assert!(desc.len() >= 12, "device descriptor alınmalı");
    let vid = u16::from_le_bytes([desc[8], desc[9]]);
    let pid = u16::from_le_bytes([desc[10], desc[11]]);
    assert_eq!((vid, pid), (0x1A86, 0xFE12), "klavye bootloader VID/PID 1A86:FE12 olmalı");
    assert_eq!(m.bus.usbhs.hid_report_descs.len(), 1, "tek Vendor HID arayüzü olmalı");

    // 2. IAP_SUBCMD_INFO (0x01)
    let mut seq = 1u8;
    let info = send_iap_pkt(&mut m, seq, IAP_SUBCMD_INFO, |_| {});
    seq += 1;
    assert_eq!(info[4], IAP_SUBCMD_INFO);
    assert_eq!(info[5], IAP_OK);
    assert_eq!(info[6], IAP_HID_VERSION);
    assert_eq!(info[7], IAP_BOARD_KEYBOARD as u8);
    assert_eq!(u32::from_le_bytes(info[8..12].try_into().unwrap()), IAP_APP_BASE);
    assert_eq!(u32::from_le_bytes(info[12..16].try_into().unwrap()), IAP_APP_END);
    assert_eq!(u32::from_le_bytes(info[16..20].try_into().unwrap()), IAP_FLASH_SECTOR_SIZE);
    assert_eq!(u32::from_le_bytes(info[20..24].try_into().unwrap()), IAP_FLASH_PAGE_SIZE);
    assert_eq!(info[25], 0, "boş flash ile geçerli uygulama olmamalı");

    // 3. Sınır dışı adres / boyut / hizalama / board_id reddi
    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_ERASE, |p| {
        p[5..9].copy_from_slice(&0x0000_0000u32.to_le_bytes());
        p[9..13].copy_from_slice(&4096u32.to_le_bytes());
        p[13..17].copy_from_slice(&IAP_BOARD_KEYBOARD.to_le_bytes());
    });
    seq += 1;
    assert_eq!(r[5], IAP_ERR_BOUNDS, "bootloader bölgesine (0x0000) ERASE reddedilmeli");

    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_ERASE, |p| {
        p[5..9].copy_from_slice(&0x0000_1000u32.to_le_bytes());
        p[9..13].copy_from_slice(&4096u32.to_le_bytes());
        p[13..17].copy_from_slice(&IAP_BOARD_KEYBOARD.to_le_bytes());
    });
    seq += 1;
    assert_eq!(r[5], IAP_ERR_BOUNDS, "bootloader sonuna (0x1000) ERASE reddedilmeli");

    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_ERASE, |p| {
        p[5..9].copy_from_slice(&0x0006_F000u32.to_le_bytes());
        p[9..13].copy_from_slice(&8192u32.to_le_bytes());
        p[13..17].copy_from_slice(&IAP_BOARD_KEYBOARD.to_le_bytes());
    });
    seq += 1;
    assert_eq!(r[5], IAP_ERR_BOUNDS, "APP sonunu taşan ERASE reddedilmeli");

    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_ERASE, |p| {
        p[5..9].copy_from_slice(&0x0000_2100u32.to_le_bytes());
        p[9..13].copy_from_slice(&4096u32.to_le_bytes());
        p[13..17].copy_from_slice(&IAP_BOARD_KEYBOARD.to_le_bytes());
    });
    seq += 1;
    assert_eq!(r[5], IAP_ERR_ALIGN, "4 KB hizasız ERASE reddedilmeli");

    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_ERASE, |p| {
        p[5..9].copy_from_slice(&IAP_APP_BASE.to_le_bytes());
        p[9..13].copy_from_slice(&4096u32.to_le_bytes());
        p[13..17].copy_from_slice(&IAP_BOARD_DONGLE.to_le_bytes());
    });
    seq += 1;
    assert_eq!(r[5], IAP_ERR_BOARD_ID, "yanlış board_id ile ERASE reddedilmeli");

    // 4. Geçerli imaj hazırla ve önce kötü CRC senaryosunu test et
    let fw_ver = 0x0002_0304u32;
    let (img, img_crc) = build_test_app_image(512, IAP_BOARD_KEYBOARD, fw_ver);

    // BEGIN (ERASE)
    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_ERASE, |p| {
        p[5..9].copy_from_slice(&IAP_APP_BASE.to_le_bytes());
        p[9..13].copy_from_slice(&4096u32.to_le_bytes());
        p[13..17].copy_from_slice(&IAP_BOARD_KEYBOARD.to_le_bytes());
    });
    seq += 1;
    assert_eq!(r[5], IAP_OK, "geçerli ERASE başarılı olmalı");

    // WRITE sınır dışı kontrolleri
    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_WRITE, |p| {
        p[5..9].copy_from_slice(&0x0000_1000u32.to_le_bytes());
        p[9] = 16;
    });
    seq += 1;
    assert_eq!(r[5], IAP_ERR_BOUNDS, "0x1000 WRITE reddedilmeli");

    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_WRITE, |p| {
        p[5..9].copy_from_slice(&0x0006_FFF0u32.to_le_bytes());
        p[9] = 32;
    });
    seq += 1;
    assert_eq!(r[5], IAP_ERR_BOUNDS, "APP sonu taşan WRITE reddedilmeli");

    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_WRITE, |p| {
        p[5..9].copy_from_slice(&IAP_APP_BASE.to_le_bytes());
        p[9] = 53;
    });
    seq += 1;
    assert_eq!(r[5], IAP_ERR_BAD_ARG, "52 B üstü WRITE boyutu reddedilmeli");

    // İmajı yaz (DATA)
    for (idx, chunk) in img.chunks(52).enumerate() {
        let addr = IAP_APP_BASE + (idx * 52) as u32;
        let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_WRITE, |p| {
            p[5..9].copy_from_slice(&addr.to_le_bytes());
            p[9] = chunk.len() as u8;
            p[12..12 + chunk.len()].copy_from_slice(chunk);
        });
        seq = seq.wrapping_add(1);
        assert_eq!(r[5], IAP_OK, "WRITE addr=0x{addr:08X} başarısız");
    }

    // Kötü CRC ile END (VERIFY) reddi ve ardından COMMIT reddi
    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_VERIFY, |p| {
        p[5..9].copy_from_slice(&(img.len() as u32).to_le_bytes());
        p[9..13].copy_from_slice(&(img_crc ^ 0x0000_0001).to_le_bytes());
    });
    seq = seq.wrapping_add(1);
    assert_eq!(r[5], IAP_ERR_CRC, "kötü CRC ile VERIFY IAP_ERR_CRC dönmeli");

    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_COMMIT, |_| {});
    seq = seq.wrapping_add(1);
    assert_eq!(r[5], IAP_ERR_STATE, "başarısız VERIFY sonrası COMMIT reddedilmeli");

    // 5. Geçerli CRC ile END (VERIFY + COMMIT)
    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_VERIFY, |p| {
        p[5..9].copy_from_slice(&(img.len() as u32).to_le_bytes());
        p[9..13].copy_from_slice(&img_crc.to_le_bytes());
    });
    seq = seq.wrapping_add(1);
    assert_eq!(r[5], IAP_OK, "geçerli VERIFY başarısız");
    assert_eq!(u32::from_le_bytes(r[6..10].try_into().unwrap()), img_crc);
    assert_eq!(u32::from_le_bytes(r[10..14].try_into().unwrap()), img.len() as u32);
    assert_eq!(u32::from_le_bytes(r[14..18].try_into().unwrap()), fw_ver);

    let r = send_iap_pkt(&mut m, seq, IAP_SUBCMD_COMMIT, |_| {});
    seq = seq.wrapping_add(1);
    assert_eq!(r[5], IAP_OK, "COMMIT başarısız");

    let info_after = send_iap_pkt(&mut m, seq, IAP_SUBCMD_INFO, |_| {});
    assert_eq!(info_after[5], IAP_OK);
    assert_eq!(info_after[25], 1, "COMMIT sonrası INFO valid_img=1 raporlamalı");
    assert_eq!(u32::from_le_bytes(info_after[26..30].try_into().unwrap()), fw_ver);
    assert_eq!(u32::from_le_bytes(info_after[30..34].try_into().unwrap()), img.len() as u32);

    // 6. Code Flash 0x2000+ ve DataFlash 0x76000 (Slot A + Slot B) içerik doğrulaması
    assert_eq!(
        &m.bus.flash[IAP_APP_BASE as usize..IAP_APP_BASE as usize + img.len()],
        img.as_slice(),
        "Code Flash 0x2000+ yazılan imaj ile birebir eşleşmeli"
    );
    assert_eq!(
        crc32_ieee(&m.bus.flash[0..IAP_BOOT_SIZE]),
        boot_crc_before,
        "Bootloader bölgesi (0x0000..0x1FFF) korunmuş olmalı"
    );

    verify_df_state_slot(&m.bus.flash[IAP_DF_SLOT_A_PHYS..IAP_DF_SLOT_A_PHYS + 36], IAP_DF_STATE_UPDATING, IAP_BOARD_KEYBOARD);
    let (slot_b_seq, slot_b_ver, slot_b_sz, slot_b_crc) =
        verify_df_state_slot(&m.bus.flash[IAP_DF_SLOT_B_PHYS..IAP_DF_SLOT_B_PHYS + 36], IAP_DF_STATE_VALID, IAP_BOARD_KEYBOARD);
    assert_eq!(slot_b_seq, 2);
    assert_eq!(slot_b_ver, fw_ver);
    assert_eq!(slot_b_sz, img.len() as u32);
    assert_eq!(slot_b_crc, img_crc);

    // 7. Kaydedilen Flash ile yeniden açılışta bootloader imajı doğrulayıp 0x2040'a atlamalı
    let saved_flash = m.bus.flash.clone();
    let mut m2 = Ch585Machine::new();
    m2.bus.flash = saved_flash;
    m2.bus.flash_version = m2.bus.flash_version.wrapping_add(1);
    m2.bus.usbhs.attach();
    m2.run_us(25_000);
    assert!(
        !m2.bus.usbhs.enumerated,
        "geçerli APP varken bootloader IAP modunda kalmamalı"
    );
    assert_eq!(m2.cpu.pc, 0x0000_2040, "bootloader 0x2040 APP giriş noktasına atlamalı");

    assert!(m.bus.unknown_mmio.is_empty(), "m unknown_mmio: {:08X?}", m.bus.unknown_mmio);
    assert!(m2.bus.unknown_mmio.is_empty(), "m2 unknown_mmio: {:08X?}", m2.bus.unknown_mmio);
}
