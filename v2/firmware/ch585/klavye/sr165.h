#ifndef KLAVYE_SR165_H
#define KLAVYE_SR165_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Adim 8: U29/U30 74HC165 (16 bit, kaskat) bit-bang okuma + PB0 WAKEUP kesmesi.
 *
 * Donanim (macropad.kicad_pcb dogrulamali):
 *   PB5 = SR_LATCH  (SH/~LD; bosta HIGH, yukleme icin LOW darbesi)
 *   PB6 = SR_SCK    (CLK; bosta LOW; yukselen kenarda kaydirir)
 *   PB3 = SR_DATA   (U29.9 QH -> MCU, giris)
 *   PB4 = DIG_EN_N  (BU MODULDE ASLA DOKUNULMAZ; DIG_VCC surekli acik, pwr_rails sahibi)
 *   PB0 = WAKEUP    (D1-D6 ortak anot, R38=100k PU; dusen kenar = bir dijital tus basildi)
 *
 * Zincir: MCU <- U29.QH ; U29.SER <- U30.QH ; U30.SER = GND.
 * Okunan ilk bit U29.H (raw bit 15), son bit U30.A (raw bit 0).
 *
 * raw16 bit haritasi (hepsi aktif-DUSUK; 0 = basili):
 *   bit 15..8 : U29.H..U29.A = DIG_KEY_7..DIG_KEY_0  (DIG_KEY_i -> bit 8+i)
 *   bit 7..6  : U30.H/G      = GND (her zaman 0)
 *   bit 5     : U30.F        = LAYER_BTN
 *   bit 4     : U30.E        = ENC_BTN
 *   bit 3..0  : U30.D..U30.A = DIG_KEY_11..DIG_KEY_8 (DIG_KEY_i -> bit i-8)
 * DIG_KEY_i (i=0..11) fiziksel tus i ile birebir eslesir (DIG_KEY_0 = MX3 sol-ust,
 * DIG_KEY_1 = MX2 orta-ust, ... board_pins.h).
 */

#define SR165_BIT_COUNT       16u
#define SR165_MASK_DIG_KEYS   0x0FFFu

typedef struct {
    uint16_t raw16;          /* Ham 16 bit (aktif-dusuk, olduğu gibi) */
    uint16_t dig_keys_mask;  /* bit 0..11 = DIG_KEY_0..11 ; 1 = BASILI */
    bool     enc_btn;        /* true = enkoder butonu basili */
    bool     layer_btn;      /* true = katman butonu basili */
} sr165_state_t;

/* Saf C99 cozucu: ham 16 biti duruma cevirir (out NULL ise hicbir sey yapmaz). */
void sr165_decode(uint16_t raw16, sr165_state_t *out);

/*
 * Donanim soyutlamasi (okuma dizisini hem CH585'te hem host testinde ayni kodla kosturur).
 * delay_us NULL olabilir (bekleme yapilmaz).
 */
typedef struct {
    void (*write_latch)(bool high);  /* PB5 */
    void (*write_clk)(bool high);    /* PB6 */
    bool (*read_data)(void);         /* PB3 (QH) */
    void (*delay_us)(uint32_t us);   /* kisa bekleme (>= 1 us hedef) */
} sr165_hal_t;

/*
 * 16 bit okuma dizisi:
 *   PB5=LOW, bekle, PB5=HIGH, bekle;
 *   16 kez: bit = PB3 oku; raw = (raw << 1) | bit; PB6=HIGH, bekle, PB6=LOW, bekle.
 * Ilk okunan bit (U29.H) raw bit 15'te biter. Sonda PB5=HIGH, PB6=LOW birakilir.
 * hal NULL / eksik geri cagri varsa 0xFFFF (hicbir tus basili degil) doner.
 */
uint16_t sr165_read_raw16(const sr165_hal_t *hal);

/* Emulator (board.rs ShiftReg165) ve SN74HC165PWR zamanlamasina uygun saat acisi (us). */
#define SR165_LATCH_US        1u
#define SR165_CLK_HALF_US     1u

#ifndef HOST_TEST
/* PB5=HIGH, PB6=LOW cikis; PB3 yuzen giris. PB4'e DOKUNMAZ. */
void sr165_gpio_init(void);

/* Gercek CH585 GPIO ile 16 bit okur (sr165_gpio_init sonrasi). */
uint16_t sr165_read_raw16_hw(void);

/* PB0 WAKEUP: giris + dusen kenar kesmesi + GPIO_B_IRQn acar. */
void sr165_wakeup_init(void);

/* GPIOB kesme servisi govdesi (yalniz PB0 bayragini isler/temizler).
 * Baska bir modul GPIOB_IRQHandler'a ihtiyac duyarsa SR165_NO_GPIOB_IRQ_HANDLER tanimlayip
 * kendi handler'indan bunu cagirabilir. */
void sr165_gpiob_irq_service(void);
#endif

/* Son consume'dan beri PB0 dusen kenar goruldu mu? Atomik oku + temizle. */
bool sr165_wakeup_consume(void);

/* Kesme govdesinin ayni islemi (bayrak kurma); host testinde de kullanilabilir. */
void sr165_wakeup_notify(void);

#endif /* KLAVYE_SR165_H */
