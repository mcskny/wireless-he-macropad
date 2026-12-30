#ifndef KLAVYE_SERIAL_LOG_H
#define KLAVYE_SERIAL_LOG_H

#include <stddef.h>
#include <stdint.h>

/*
 * 1. Dalga bring-up seri port cikti surucusu.
 *
 * Varsayilan (BOARD_UART_PORT=2): UART2 remap -> PB23 (TXD2_ = J4 pin 5 RST,
 * CFG_RESET_EN=0 iken hicbir ADC/Rev2.1/SWD piniyle cakismaz).
 * UYARI: PB23 ayni zamanda SW3 (Reset) butonuna baglidir; UART2 aktifken
 * SW3'e basmak push-pull cikisi GND'ye kisa devre eder (bring-up sirasinda basmayin).
 * CFG_RESET_EN=1 olan cipte serial_log_init() PB23'e dokunmadan cikar.
 * Alternatif (BOARD_UART_PORT=1): UART1 -> PA9 (TXD1 = C56 pad 1, erken bring-up).
 * Kapali (BOARD_UART_PORT=0): no-op.
 */

void serial_log_init(uint32_t baudrate);
void serial_log_write(const char *data, size_t len);
void serial_log_puts(const char *str);
void serial_log_put_i32(int32_t val);
void serial_log_put_u32(uint32_t val);
void serial_log_put_hex8(uint8_t val);

#endif /* KLAVYE_SERIAL_LOG_H */
