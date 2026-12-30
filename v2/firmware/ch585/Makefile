# CH585M derleme (WCH GCC12, MRS_Toolchain_MAC_V240; IDE gerekmez)
#
#   make                       -> varsayilan proje (PROJE=ble_klavye)
#   make PROJE=klavye          -> macropad v2 klavye firmware (Rev 2.1 + KTM1301TA)
#   make PROJE=usb_hid         -> USB HS HID ornegi
#   make test                  -> host birim testleri (hall_core + protocol + firmware)
#   make flash                 -> WCH-LinkE ile yaz (wlink)
#   make isp                   -> USB ISP ile yaz (wchisp; BOOT basili tak)
#   make clean
#
# Projeler (PROJE=...):
#   klavye     : Macropad v2 klavye firmware (CH585M, Rev 2.1)
#   ble_klavye : SDK BLE/HID_Keyboard ornegi (BLE kutuphanesi baglamayi dogrular)
#   usb_hid    : SDK USB/USBHS/DEVICE/CompatibilityHID ornegi
#   <klasor>   : kendi projen: v2/firmware/ch585/<klasor>/ altindaki .c/.S dosyalari, BLE=1 ile BLE kutuphanesi

PROJE ?= ble_klavye
SDK   := sdk/EVT/EXAM
EX    := $(SDK)
PROJ_DEFS := -DDEBUG=0

ifeq ($(PROJE),klavye)
  PDIRS     := klavye common hall_core protocol
  ifeq ($(BOARD_BLE_ENABLE),1)
    BLE := 1
  else ifeq ($(BOARD_RF_ENABLE),1)
    BLE := 1
  endif
  BLE       ?= 0
  PROJ_DEFS := -DCLK_OSC32K=0 -DSR165_NO_GPIOB_IRQ_HANDLER
  ifdef BOARD_REV
    PROJ_DEFS += -DBOARD_REV=$(BOARD_REV)
  endif
  ifdef BOARD_RF_ENABLE
    PROJ_DEFS += -DBOARD_RF_ENABLE=$(BOARD_RF_ENABLE)
  endif
  ifdef BOARD_BLE_ENABLE
    PROJ_DEFS += -DBOARD_BLE_ENABLE=$(BOARD_BLE_ENABLE)
  endif
else ifeq ($(PROJE),dongle)
  PDIRS         := dongle common protocol
  EXTRA_INCDIRS := hall_core
  ifeq ($(DONGLE_RF_ENABLE),1)
    BLE := 1
  endif
  BLE           ?= 0
  PROJ_DEFS     := -DCLK_OSC32K=1 -DBOARD_IS_DONGLE=1
  ifdef DONGLE_RF_ENABLE
    PROJ_DEFS += -DDONGLE_RF_ENABLE=$(DONGLE_RF_ENABLE)
  endif
  ifdef DONGLE_STUDIO_BRIDGE_ENABLE
    PROJ_DEFS += -DDONGLE_STUDIO_BRIDGE_ENABLE=$(DONGLE_STUDIO_BRIDGE_ENABLE)
  endif
else ifeq ($(PROJE),ble_klavye)
  PDIRS := $(EX)/BLE/HID_Keyboard/APP $(EX)/BLE/HID_Keyboard/Profile
  BLE   := 1
else ifeq ($(PROJE),usb_hid)
  PDIRS := $(EX)/USB/USBHS/DEVICE/CompatibilityHID/User
  BLE   := 0
else ifeq ($(PROJE),bootloader)
  PDIRS     := bootloader
  BLE       := 0
  LD_SCRIPT := bootloader/Link_boot.ld
  PROJ_DEFS := -DDEBUG=0
  ifdef BOARD_IS_DONGLE
    PROJ_DEFS += -DBOARD_IS_DONGLE=$(BOARD_IS_DONGLE)
  endif
else
  PDIRS := $(shell find $(PROJE) -type d -not -path '*/build*' -not -path '*/tests*')
  BLE   ?= 0
endif

ifeq ($(APP_IAP),1)
  LD_SCRIPT ?= bootloader/Link_app.ld
else
  LD_SCRIPT ?= $(SDK)/SRC/Ld/Link.ld
endif

# --- arac zinciri: MRS_Toolchain_MAC_V240 icindeki GCC12 (bosluksuz kisayol; baska yer icin TOOLCHAIN=/yol/bin)
TOOLCHAIN ?= $(HOME)/.local/wch-toolchain/gcc12/bin
PREFIX    ?= riscv-wch-elf-
CC      := $(TOOLCHAIN)/$(PREFIX)gcc
OBJCOPY := $(TOOLCHAIN)/$(PREFIX)objcopy
SIZE    := $(TOOLCHAIN)/$(PREFIX)size

# SDK .cproject ile ayni: rv32 I+M+C+B + WCH XW, ilp32, -Os
ARCH  ?= -march=rv32imc_zba_zbb_zbc_zbs_xw -mabi=ilp32
FLAGS := $(ARCH) -Os -msmall-data-limit=8 -msave-restore -fmessage-length=0 -fsigned-char \
         -ffunction-sections -fdata-sections -fno-common -g
CFLAGS = $(FLAGS) -std=gnu99 $(PROJ_DEFS) $(INCS) -MMD -MP -Wall

ifeq ($(PROJE),bootloader)
  SRCDIRS := $(PDIRS)
else
  SRCDIRS := $(SDK)/SRC/StdPeriphDriver $(PDIRS)
endif
INCDIRS := $(SDK)/SRC/StdPeriphDriver/inc $(SDK)/SRC/RVMSIS $(PDIRS) \
           $(EXTRA_INCDIRS) $(foreach d,$(PDIRS),$(wildcard $(d)/include))
ASRCS   := $(SDK)/SRC/Startup/startup_CH585.S
LIBS    := -L$(SDK)/SRC/StdPeriphDriver -lISP585
ifeq ($(BLE),1)
  SRCDIRS   += $(SDK)/BLE/HAL
  INCDIRS   += $(SDK)/BLE/HAL/include $(SDK)/BLE/LIB
  ASRCS     += $(SDK)/BLE/LIB/ble_task_scheduler.S
  LIBS      += -L$(SDK)/BLE/LIB -lCH58xBLE
  PROJ_DEFS += -DBOARD_HAS_BLE_HAL_RTC -DTEM_SAMPLE=FALSE -DHAL_SLEEP=FALSE \
               -DDCDC_ENABLE=TRUE -DHAL_KEY=FALSE -DHAL_LED=FALSE \
               -DCENTRAL_MAX_CONNECTION=0 -DBLE_TX_NUM_EVENT=2 -DBLE_BUFF_NUM=6
  ifeq ($(BOARD_RF_ENABLE),1)
    PROJ_DEFS += -DRF_8K=1
  else ifeq ($(DONGLE_RF_ENABLE),1)
    PROJ_DEFS += -DRF_8K=1
  endif
endif
INCS  := $(addprefix -I,$(INCDIRS))
CSRCS := $(foreach d,$(SRCDIRS),$(wildcard $(d)/*.c))

OUT  ?= build/$(PROJE)
OBJS := $(addprefix $(OUT)/,$(CSRCS:.c=.o) $(ASRCS:.S=.o))
ELF  := $(OUT)/$(PROJE).elf

# Kendi kodumuz icin ek uyari bayraklari (SDK dosyalari haric)
$(OUT)/klavye/%.o $(OUT)/dongle/%.o $(OUT)/common/%.o $(OUT)/bootloader/%.o: CFLAGS += -Wextra -Wshadow -Wstrict-prototypes

all: kontrol $(OUT)/$(PROJE).hex $(OUT)/$(PROJE).bin
	@$(SIZE) $(ELF)

test:
	$(MAKE) -C hall_core/tests test
	$(MAKE) -C protocol/tests test
	$(MAKE) -C tests test

kontrol:
	@test -x "$(CC)" || { echo "HATA: WCH GCC bulunamadi. ~/.local/wch-toolchain/gcc12 yok; TOOLCHAIN=/.../bin ver."; exit 1; }

$(OUT)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "CC  $<"
	@$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/%.o: %.S
	@mkdir -p $(dir $@)
	@echo "AS  $<"
	@$(CC) $(FLAGS) -x assembler-with-cpp $(INCS) -c $< -o $@

$(ELF): $(OBJS)
	@echo "LD  $@"
	@$(CC) $(FLAGS) -T $(LD_SCRIPT) -nostartfiles -Xlinker --gc-sections \
	  -Wl,-Map,$(OUT)/$(PROJE).map --specs=nano.specs --specs=nosys.specs \
	  -Wl,--print-memory-usage $(OBJS) $(LIBS) -o $@

$(OUT)/%.hex: $(ELF)
	@$(OBJCOPY) -O ihex $< $@
$(OUT)/%.bin: $(ELF)
	@$(OBJCOPY) -O binary $< $@

flash: all
	wlink flash $(OUT)/$(PROJE).hex

isp: all
	wchisp flash $(OUT)/$(PROJE).bin

clean:
	rm -rf build

-include $(OBJS:.o=.d)
.PHONY: all kontrol test flash isp clean
