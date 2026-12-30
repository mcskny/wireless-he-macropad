CC     ?= cc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Werror -DHOST_TEST
INCS   := -I../common -I../klavye -I../hall_core -I../protocol

BINS := test_hid_nkro test_pwr_rails test_pwr_rails_r22 test_adc_math test_key_pipeline \
        test_usb_hid_desc test_usb_vendor_proto test_usb_hid_queue \
        test_rgb_sk6812 test_batt_flash test_batt_flash_r22 \
        test_dongle_hid test_sr165_enc test_sr165_enc_r22 \
        test_power_mgr test_studio_bridge test_rf_link test_transport_mgr \
        test_studio_ctrl test_iap_proto test_ble_studio test_wireless_ux

.PHONY: all test clean

all: $(BINS)

test: $(BINS)
	./test_hid_nkro
	./test_pwr_rails
	./test_pwr_rails_r22
	./test_adc_math
	./test_key_pipeline
	./test_usb_hid_desc
	./test_usb_vendor_proto
	./test_usb_hid_queue
	./test_rgb_sk6812
	./test_batt_flash
	./test_batt_flash_r22
	./test_dongle_hid
	./test_sr165_enc
	./test_sr165_enc_r22
	./test_power_mgr
	./test_studio_bridge
	./test_rf_link
	./test_transport_mgr
	./test_studio_ctrl
	./test_iap_proto
	./test_ble_studio
	./test_wireless_ux

test_hid_nkro: test_hid_nkro.c ../common/hid_nkro.c ../common/hid_nkro.h \
               ../hall_core/hall_core.h ../protocol/hid_descriptors.h
	$(CC) $(CFLAGS) $(INCS) test_hid_nkro.c ../common/hid_nkro.c -o $@

test_pwr_rails: test_pwr_rails.c ../klavye/pwr_rails.c ../klavye/pwr_rails.h
	$(CC) $(CFLAGS) $(INCS) test_pwr_rails.c ../klavye/pwr_rails.c -o $@

test_pwr_rails_r22: test_pwr_rails.c ../klavye/pwr_rails.c ../klavye/pwr_rails.h
	$(CC) $(CFLAGS) -DBOARD_REV=22 $(INCS) test_pwr_rails.c ../klavye/pwr_rails.c -o $@

test_adc_math: test_adc_math.c ../klavye/adc_scan.c ../klavye/adc_scan.h \
               ../klavye/board_pins.h ../hall_core/hall_core.h
	$(CC) $(CFLAGS) $(INCS) test_adc_math.c ../klavye/adc_scan.c -o $@

test_key_pipeline: test_key_pipeline.c ../klavye/key_pipeline.c ../klavye/key_pipeline.h \
                   ../klavye/adc_scan.c ../klavye/adc_scan.h ../common/hid_nkro.c \
                   ../common/hid_nkro.h ../hall_core/hall_core.c ../hall_core/hall_core.h \
                   ../protocol/hid_descriptors.h ../klavye/board_pins.h
	$(CC) $(CFLAGS) $(INCS) test_key_pipeline.c ../klavye/key_pipeline.c \
	      ../klavye/adc_scan.c ../common/hid_nkro.c ../hall_core/hall_core.c -o $@

test_usb_hid_desc: test_usb_hid_desc.c ../common/usb_hid_desc.c ../common/usb_hid_desc.h \
                   ../protocol/hid_descriptors.h
	$(CC) $(CFLAGS) $(INCS) test_usb_hid_desc.c ../common/usb_hid_desc.c -o $@

test_usb_vendor_proto: test_usb_vendor_proto.c ../common/usb_vendor_proto.c \
                       ../common/usb_vendor_proto.h ../protocol/packet.c \
                       ../protocol/packet.h ../protocol/hid_descriptors.h \
                       ../klavye/key_pipeline.c ../klavye/key_pipeline.h \
                       ../klavye/adc_scan.c ../klavye/adc_scan.h \
                       ../common/hid_nkro.c ../common/hid_nkro.h \
                       ../hall_core/hall_core.c ../hall_core/hall_core.h \
                       ../klavye/board_pins.h
	$(CC) $(CFLAGS) $(INCS) test_usb_vendor_proto.c ../common/usb_vendor_proto.c \
	      ../protocol/packet.c ../klavye/key_pipeline.c ../klavye/adc_scan.c \
	      ../common/hid_nkro.c ../hall_core/hall_core.c -o $@

test_usb_hid_queue: test_usb_hid_queue.c ../common/usb_hid_queue.c ../common/usb_hid_queue.h \
                    ../common/usb_hid_desc.h ../protocol/hid_descriptors.h
	$(CC) $(CFLAGS) $(INCS) test_usb_hid_queue.c ../common/usb_hid_queue.c -o $@

test_rgb_sk6812: test_rgb_sk6812.c ../klavye/rgb_sk6812.c ../klavye/rgb_sk6812.h \
                 ../klavye/pwr_rails.c ../klavye/pwr_rails.h ../klavye/board_config.h \
                 ../klavye/board_pins.h
	$(CC) $(CFLAGS) $(INCS) test_rgb_sk6812.c ../klavye/rgb_sk6812.c ../klavye/pwr_rails.c -o $@

test_batt_flash: test_batt_flash.c ../klavye/batt_policy.c ../klavye/batt_policy.h \
                 ../common/flash_cfg.c ../common/flash_cfg.h \
                 ../klavye/board_config.h ../klavye/board_pins.h ../hall_core/hall_core.h
	$(CC) $(CFLAGS) $(INCS) test_batt_flash.c ../klavye/batt_policy.c ../common/flash_cfg.c -o $@

test_batt_flash_r22: test_batt_flash.c ../klavye/batt_policy.c ../klavye/batt_policy.h \
                     ../common/flash_cfg.c ../common/flash_cfg.h \
                     ../klavye/board_config.h ../klavye/board_pins.h ../hall_core/hall_core.h
	$(CC) $(CFLAGS) -DBOARD_REV=22 $(INCS) test_batt_flash.c ../klavye/batt_policy.c ../common/flash_cfg.c -o $@

test_dongle_hid: test_dongle_hid.c ../common/usb_hid_desc.c ../common/usb_hid_desc.h \
                 ../dongle/dongle_boot.c ../dongle/dongle_boot.h \
                 ../dongle/dongle_config.h ../dongle/dongle_pins.h ../protocol/hid_descriptors.h
	$(CC) $(CFLAGS) -DBOARD_IS_DONGLE=1 $(INCS) -I../dongle test_dongle_hid.c \
	      ../common/usb_hid_desc.c ../dongle/dongle_boot.c -o $@

test_sr165_enc: test_sr165_enc.c ../klavye/sr165.c ../klavye/sr165.h \
                ../klavye/encoder.c ../klavye/encoder.h \
                ../klavye/layer_leds.c ../klavye/layer_leds.h ../klavye/board_pins.h
	$(CC) $(CFLAGS) $(INCS) test_sr165_enc.c ../klavye/sr165.c \
	      ../klavye/encoder.c ../klavye/layer_leds.c -o $@

test_sr165_enc_r22: test_sr165_enc.c ../klavye/sr165.c ../klavye/sr165.h \
                    ../klavye/encoder.c ../klavye/encoder.h \
                    ../klavye/layer_leds.c ../klavye/layer_leds.h ../klavye/board_pins.h
	$(CC) $(CFLAGS) -DBOARD_REV=22 $(INCS) test_sr165_enc.c ../klavye/sr165.c \
	      ../klavye/encoder.c ../klavye/layer_leds.c -o $@

test_power_mgr: test_power_mgr.c ../klavye/power_mgr.c ../klavye/power_mgr.h
	$(CC) $(CFLAGS) $(INCS) test_power_mgr.c ../klavye/power_mgr.c -o $@

test_studio_bridge: test_studio_bridge.c ../dongle/studio_bridge.c ../dongle/studio_bridge.h \
                    ../dongle/dongle_config.h ../dongle/dongle_boot.h \
                    ../common/usb_vendor_proto.c ../common/usb_vendor_proto.h \
                    ../protocol/packet.c ../protocol/packet.h ../hall_core/hall_core.h
	$(CC) $(CFLAGS) $(INCS) -I../dongle test_studio_bridge.c ../dongle/studio_bridge.c \
	      ../common/usb_vendor_proto.c ../protocol/packet.c -o $@

test_rf_link: test_rf_link.c ../common/rf_link.c ../common/rf_link.h \
              ../common/rf_pairing.c ../common/rf_pairing.h \
              ../protocol/packet.c ../protocol/packet.h \
              ../common/hid_nkro.c ../common/hid_nkro.h ../hall_core/hall_core.h
	$(CC) $(CFLAGS) $(INCS) -I../dongle test_rf_link.c ../common/rf_link.c \
	      ../common/rf_pairing.c ../protocol/packet.c ../common/hid_nkro.c -o $@

test_transport_mgr: test_transport_mgr.c ../klavye/transport_mgr.c ../klavye/transport_mgr.h \
                    ../klavye/ble_hid.c ../klavye/ble_hid.h
	$(CC) $(CFLAGS) -DTEST_WITH_BLE_HID $(INCS) test_transport_mgr.c \
	      ../klavye/transport_mgr.c ../klavye/ble_hid.c -o $@

test_studio_ctrl: test_studio_ctrl.c ../klavye/studio_ctrl.c ../klavye/studio_ctrl.h \
                  ../klavye/key_pipeline.c ../klavye/key_pipeline.h \
                  ../klavye/adc_scan.c ../klavye/adc_scan.h \
                  ../klavye/rgb_sk6812.c ../klavye/rgb_sk6812.h \
                  ../klavye/pwr_rails.c ../klavye/pwr_rails.h \
                  ../klavye/transport_mgr.c ../klavye/transport_mgr.h \
                  ../common/flash_cfg.c ../common/flash_cfg.h \
                  ../common/hid_nkro.c ../common/hid_nkro.h \
                  ../hall_core/hall_core.c ../hall_core/hall_core.h \
                  ../common/rf_link.h ../common/usb_vendor_proto.h
	$(CC) $(CFLAGS) -Wshadow -Wstrict-prototypes $(INCS) test_studio_ctrl.c \
	      ../klavye/studio_ctrl.c ../klavye/key_pipeline.c ../klavye/adc_scan.c \
	      ../klavye/rgb_sk6812.c ../klavye/pwr_rails.c ../klavye/transport_mgr.c \
	      ../common/flash_cfg.c ../common/hid_nkro.c ../hall_core/hall_core.c -o $@

test_iap_proto: test_iap_proto.c ../bootloader/iap_proto.c ../bootloader/iap_proto.h
	$(CC) $(CFLAGS) -Wshadow -Wstrict-prototypes -I../bootloader \
	      test_iap_proto.c ../bootloader/iap_proto.c -o $@

test_ble_studio: test_ble_studio.c ../klavye/ble_hid.c ../klavye/ble_hid.h \
                 ../klavye/board_config.h ../protocol/hid_descriptors.h
	$(CC) $(CFLAGS) -Wshadow -Wstrict-prototypes $(INCS) test_ble_studio.c \
	      ../klavye/ble_hid.c -o $@

test_wireless_ux: test_wireless_ux.c ../klavye/wireless_ux.c ../klavye/wireless_ux.h \
                  ../klavye/rgb_sk6812.h ../klavye/transport_mgr.h
	$(CC) $(CFLAGS) -Wshadow -Wstrict-prototypes $(INCS) test_wireless_ux.c \
	      ../klavye/wireless_ux.c -o $@

clean:
	rm -f $(BINS)
