#include <stdio.h>
#include <string.h>
#include "esp_system.h"
#include "hal/gpio_types.h"
#include "esp_log.h"
#include "soc/efuse_reg.h"
#include "soc/soc.h"
#include "soc/system_reg.h"
#include "advanced_usb_control.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/gpio_struct.h"
#include "soc/gpio_reg.h"
#include "soc/io_mux_reg.h"
#include "soc/dport_access.h"
#include "soc/gpio_sig_map.h"
#include "soc/rtc.h"
#include "freertos/portmacro.h"

#include "driver/gpio.h"
#include "pindefs.h"

#define DisableISR()            do { XTOS_SET_INTLEVEL(XCHAL_EXCM_LEVEL); portbenchmarkINTERRUPT_DISABLE(); } while (0)
#define EnableISR()             do { portbenchmarkINTERRUPT_RESTORE(0); XTOS_SET_INTLEVEL(0); } while (0)

uint32_t pinmaskpower;
uint8_t retbuff[264];
int retisready = 0;

#include "funprog_config.h"
#include "funprog_port.h"
#include "../ch32fun/minichlink/funprog/funprog_rvswdio.h"
#include "bitbang_rvswdio_esp32s3.h"

#if CH5xx_SUPPORT
#include "../ch32fun/minichlink/funprog/funprog_ch5xx.h"
#endif

#if UPDI_SUPPORT
#include "../ch32fun/minichlink/funprog/funprog_updi.h"
#include "bitbang_updi_esp32s2.h"
#endif

static void VendorCommand(const char *buffer, unsigned short len) { (void)buffer; (void)len; }
#include "../ch32fun/minichlink/funprog/funprog_logic.h"

void sandbox_main()
{
    gpio_config_t io = { .pin_bit_mask = (1ULL << SWIO_PIN) | (1ULL << SWCLK_PIN),
        .mode = GPIO_MODE_INPUT_OUTPUT, .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE };
    gpio_config(&io);
    memset(&state, 0, sizeof(state));
    state.pinmaskD = 1U << SWIO_PIN;
    state.pinmaskC = 1U << SWCLK_PIN;
    state.t1coeff = 10; // Same 240 MHz starting coefficient as S2; validate on hardware.
    GPIO.out_w1ts = state.pinmaskD | state.pinmaskC;

}

void teardown()
{
	GPIO.enable_w1tc = state.pinmaskD | state.pinmaskC;
}

void sandbox_tick()
{
	//esp_rom_delay_us(100);
}

int16_t funprog_usb_feature_report( uint8_t * buffer, uint16_t reqlen, uint8_t is_get )
{
	if( is_get )
	{
		if( !retisready ) { buffer[0] = 0xff; return reqlen; }
		retisready = 0;
		int len = retbuff[0];
		FUN_PRINTF_DEBUG( "IRQORET: %d\n", len );
		if( len > reqlen-1 ) len = reqlen-1;
		memcpy( buffer, retbuff, len+1 );
		return reqlen;
	}
	
	// Is send.
	// buffer[0] is the request ID.
	HandleCommandBuffer( buffer, reqlen, retbuff, sizeof(retbuff) - 1 );
	retisready = 1;
	return 0;
}

struct SandboxStruct sandbox_mode =
{
	.fnIdle = sandbox_tick,
	.fnDecom = teardown,
	.fnAdvancedUSB = funprog_usb_feature_report,
};
