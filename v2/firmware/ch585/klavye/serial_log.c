#include "serial_log.h"
#include "board_config.h"
#include "board_pins.h"
#include "CH58x_common.h"

static uint8_t s_uart_active = 0u;

void serial_log_init(uint32_t baudrate)
{
    s_uart_active = 0u;
#if (BOARD_UART_PORT == 2)
    /* Harici RST# (CFG_RESET_EN=1) aciksa PB23 UART2 TX olarak kullanilamaz */
    if (SYS_GetInfoSta(INFO_RESET_EN)) {
        return;
    }
    /* UART2 remap: PB23 = TXD2_ (J4 pin 5 RST, CFG_RESET_EN=0 iken guvenli cikis).
     * PB22 (BOOT/SW1) yalniz giris kalir, dokunulmaz. */
    GPIOB_SetBits(PIN_PB_RST_UART2_TX);
    GPIOPinRemap(ENABLE, RB_PIN_UART2);
    GPIOB_ModeCfg(PIN_PB_RST_UART2_TX, GPIO_ModeOut_PP_5mA);
    UART2_DefInit();
    if (baudrate != 115200u && baudrate > 0u) {
        UART2_BaudRateCfg(baudrate);
    }
    s_uart_active = 1u;
#elif (BOARD_UART_PORT == 1)
    /* UART1 varsayilan: PA9 = TXD1 (C56/U26 DNP erken bring-up; A13 VBAT_SENSE devre disi) */
    GPIOA_SetBits(PIN_PA_VBAT_SENSE);
    GPIOADigitalCfg(ENABLE, (uint16_t)PIN_PA_VBAT_SENSE);
    GPIOA_ModeCfg(PIN_PA_VBAT_SENSE, GPIO_ModeOut_PP_5mA);
    UART1_DefInit();
    if (baudrate != 115200u && baudrate > 0u) {
        UART1_BaudRateCfg(baudrate);
    }
    s_uart_active = 1u;
#else
    (void)baudrate;
#endif
}

void serial_log_write(const char *data, size_t len)
{
    if (!s_uart_active || !data || len == 0u) {
        return;
    }
#if (BOARD_UART_PORT == 2)
    while (len > 0u) {
        uint16_t chunk = (len > 65535u) ? 65535u : (uint16_t)len;
        UART2_SendString((uint8_t *)data, chunk);
        data += chunk;
        len  -= chunk;
    }
#elif (BOARD_UART_PORT == 1)
    while (len > 0u) {
        uint16_t chunk = (len > 65535u) ? 65535u : (uint16_t)len;
        UART1_SendString((uint8_t *)data, chunk);
        data += chunk;
        len  -= chunk;
    }
#else
    (void)data;
    (void)len;
#endif
}

void serial_log_puts(const char *str)
{
    size_t n = 0u;
    if (!str) {
        return;
    }
    while (str[n] != '\0') {
        n++;
    }
    serial_log_write(str, n);
}

void serial_log_put_u32(uint32_t val)
{
    char buf[10];
    size_t n = 0u;

    if (val == 0u) {
        serial_log_write("0", 1u);
        return;
    }
    while (val > 0u && n < sizeof(buf)) {
        buf[n++] = (char)('0' + (val % 10u));
        val /= 10u;
    }
    while (n > 0u) {
        serial_log_write(&buf[--n], 1u);
    }
}

void serial_log_put_i32(int32_t val)
{
    if (val < 0) {
        serial_log_write("-", 1u);
        serial_log_put_u32((uint32_t)(-(val + 1)) + 1u);
    } else {
        serial_log_put_u32((uint32_t)val);
    }
}

void serial_log_put_hex8(uint8_t val)
{
    static const char hex[] = "0123456789ABCDEF";
    char buf[2];
    buf[0] = hex[(val >> 4) & 0x0Fu];
    buf[1] = hex[val & 0x0Fu];
    serial_log_write(buf, 2u);
}
