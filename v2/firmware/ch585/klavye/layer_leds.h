#ifndef KLAVYE_LAYER_LEDS_H
#define KLAVYE_LAYER_LEDS_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Katman LED'leri (D8..D11), 4 adet, mask4 bit 0..3 = LED 0..3.
 *
 *  BOARD_REV < 22 (Rev 2.1): dogrudan 4 pin, PB18..PB21, aktif YUKSEK.
 *  BOARD_REV >= 22 (Rev 2.2): 3 pinli charlieplex, PB18/PB19/PB20.
 *      PB21 = MUX_SEL (CC / VANA_SENSE analog anahtar) => bu modul PB21'e ASLA dokunmaz.
 *
 * Charlieplex pin maskeleri (mask3): bit 0 = PB18, bit 1 = PB19, bit 2 = PB20.
 *   dir = 1 -> cikis, dir = 0 -> Hi-Z giris (yuzen).   val = 1 -> HIGH (yalniz dir=1 iken anlamli).
 *
 * Charlieplex LED tablosu (PCB Rev 2.2 netlist'i kesinlesene kadar doğrulanmadı — varsayim):
 *   LED0: PB18=H, PB19=L, PB20=Z      LED1: PB19=H, PB18=L, PB20=Z
 *   LED2: PB19=H, PB20=L, PB18=Z      LED3: PB20=H, PB19=L, PB18=Z
 */

#define LAYER_LEDS_COUNT 4u

/* Saf tablo: led_idx 0..3 icin dir/val maskesi; gecersiz idx -> false (cikislar 0). Her iki BOARD_REV'de derlenir. */
bool layer_leds_cpx_pin_state(uint8_t led_idx, uint8_t *out_dir_mask3, uint8_t *out_val_mask3);

/*
 * Saf: mask4'te idx'ten SONRA gelen (dairesel) ilk yanik LED'i secer.
 * Yanik LED yoksa false. *io_idx secilen LED'e ayarlanir (baslangic: 0..3 disi/herhangi).
 */
bool layer_leds_cpx_next(uint8_t mask4, uint8_t *io_idx);

/* Pinleri hazirla (hepsi sonuk). Rev 2.2'de PB21'e dokunmaz. */
void layer_leds_init(void);

/* mask4 bit0..3 = LED0..3 (1 = yanik). Rev 2.1'de aninda surulur; Rev 2.2'de tick ile coklanir. */
void layer_leds_set_mask(uint8_t mask4);

/* layer 0..3 -> tek LED yanar; layer >= 4 -> hepsi sonuk. */
void layer_leds_set_active_layer(uint8_t layer);

/* Charlieplex coklama adimi (ana donguden ~1 kHz). Rev 2.1'de bos islem. */
void layer_leds_tick(void);

/* Gecerli maskeyi dondurur. */
uint8_t layer_leds_get_mask(void);

/* Son tick/set ile uygulanan charlieplex pin durumu (teshis/host testi). Rev 2.1'de dir=val=0. */
void layer_leds_get_cpx_output(uint8_t *out_dir_mask3, uint8_t *out_val_mask3);

#endif /* KLAVYE_LAYER_LEDS_H */
