#include "sr165.h"

void sr165_decode(uint16_t raw16, sr165_state_t *out)
{
    uint16_t mask = 0u;
    uint16_t i;

    if (!out) {
        return;
    }

    /* DIG_KEY_0..7  : U29.A..H = raw bit 8..15 (aktif-dusuk) */
    for (i = 0u; i < 8u; i++) {
        if (((raw16 >> (8u + i)) & 1u) == 0u) {
            mask |= (uint16_t)(1u << i);
        }
    }
    /* DIG_KEY_8..11 : U30.A..D = raw bit 0..3 (aktif-dusuk) */
    for (i = 0u; i < 4u; i++) {
        if (((raw16 >> i) & 1u) == 0u) {
            mask |= (uint16_t)(1u << (8u + i));
        }
    }

    out->raw16         = raw16;
    out->dig_keys_mask = (uint16_t)(mask & SR165_MASK_DIG_KEYS);
    out->enc_btn       = ((raw16 >> 4) & 1u) == 0u;  /* U30.E */
    out->layer_btn     = ((raw16 >> 5) & 1u) == 0u;  /* U30.F */
}

static void hal_delay(const sr165_hal_t *hal, uint32_t us)
{
    if (hal->delay_us) {
        hal->delay_us(us);
    }
}

uint16_t sr165_read_raw16(const sr165_hal_t *hal)
{
    uint16_t raw = 0u;
    unsigned i;

    if (!hal || !hal->write_latch || !hal->write_clk || !hal->read_data) {
        return 0xFFFFu;
    }

    /* Paralel yukleme: SH/~LD LOW darbesi, sonra HIGH (kaydirma modu) */
    hal->write_clk(false);
    hal->write_latch(false);
    hal_delay(hal, SR165_LATCH_US);
    hal->write_latch(true);
    hal_delay(hal, SR165_LATCH_US);

    /* QH, yukleme sonrasi ilk saat kenarindan ONCE U29.H'yi verir -> once oku, sonra saatle */
    for (i = 0u; i < SR165_BIT_COUNT; i++) {
        uint16_t bit = hal->read_data() ? 1u : 0u;
        raw = (uint16_t)((raw << 1) | bit);
        hal->write_clk(true);
        hal_delay(hal, SR165_CLK_HALF_US);
        hal->write_clk(false);
        hal_delay(hal, SR165_CLK_HALF_US);
    }
    return raw;
}

/* ------------------------------------------------------------------------- */
/* WAKEUP bayragi (ISR <-> ana dongu)                                          */
/* ------------------------------------------------------------------------- */

static volatile uint8_t s_wakeup_flag = 0u;

#ifndef HOST_TEST
#include "CH58x_common.h"
__HIGH_CODE
#endif
void sr165_wakeup_notify(void)
{
    s_wakeup_flag = 1u;
}

#ifndef HOST_TEST

#include "board_pins.h"
#include "CH58x_common.h"

bool sr165_wakeup_consume(void)
{
    uint32_t irq_state = 0u;
    uint8_t was;

    /* RV32IMC (A uzantisi yok): atomik oku+temizle icin kesmeleri kisa sure kapat */
    SYS_DisableAllIrq(&irq_state);
    was = s_wakeup_flag;
    s_wakeup_flag = 0u;
    SYS_RecoverIrq(irq_state);
    return was != 0u;
}

static void hw_write_latch(bool high)
{
    if (high) {
        GPIOB_SetBits(PIN_PB_SR_LATCH);
    } else {
        GPIOB_ResetBits(PIN_PB_SR_LATCH);
    }
}

static void hw_write_clk(bool high)
{
    if (high) {
        GPIOB_SetBits(PIN_PB_SR_SCK);
    } else {
        GPIOB_ResetBits(PIN_PB_SR_SCK);
    }
}

static bool hw_read_data(void)
{
    return GPIOB_ReadPortPin(PIN_PB_SR_DATA) != 0u;
}

static void hw_delay_us(uint32_t us)
{
    mDelayuS((uint16_t)us);
}

void sr165_gpio_init(void)
{
    /* Once seviyeleri hazirla (cikis moduna gecmeden), sonra yon ver */
    GPIOB_SetBits(PIN_PB_SR_LATCH);     /* SH/~LD bosta HIGH */
    GPIOB_ResetBits(PIN_PB_SR_SCK);     /* CLK bosta LOW */
    GPIOB_ModeCfg(PIN_PB_SR_LATCH | PIN_PB_SR_SCK, GPIO_ModeOut_PP_5mA);
    GPIOB_ModeCfg(PIN_PB_SR_DATA, GPIO_ModeIN_Floating);
    /* PB4 (DIG_EN_N) kasitli olarak YOK: pwr_rails sahibi, DIG_VCC surekli LOW/acik. */
}

uint16_t sr165_read_raw16_hw(void)
{
    static const sr165_hal_t k_hal = {
        hw_write_latch,
        hw_write_clk,
        hw_read_data,
        hw_delay_us,
    };
    return sr165_read_raw16(&k_hal);
}

void sr165_wakeup_init(void)
{
    /* R38 = 100k PU harici var; WAKEUP yuzen giris (diyot-VEYA hatti, dahili PU gerekmez). */
    GPIOB_ModeCfg(PIN_PB_WAKEUP, GPIO_ModeIN_Floating);
    GPIOB_ITModeCfg(PIN_PB_WAKEUP, GPIO_ITMode_FallEdge);
    GPIOB_ClearITFlagBit(PIN_PB_WAKEUP);
    s_wakeup_flag = 0u;
    PFIC_EnableIRQ(GPIO_B_IRQn);
}

__HIGH_CODE
void sr165_gpiob_irq_service(void)
{
    if (GPIOB_ReadITFlagBit(PIN_PB_WAKEUP)) {
        s_wakeup_flag = 1u;
        GPIOB_ClearITFlagBit(PIN_PB_WAKEUP);
    }
}

#ifndef SR165_NO_GPIOB_IRQ_HANDLER
__INTERRUPT
__HIGH_CODE
void GPIOB_IRQHandler(void)
{
    sr165_gpiob_irq_service();
}
#endif

#else /* HOST_TEST */

bool sr165_wakeup_consume(void)
{
    uint8_t was = s_wakeup_flag;
    s_wakeup_flag = 0u;
    return was != 0u;
}

#endif /* HOST_TEST */
