# lib5cdac. See BUILD.md. Targets: test bt app deb install clean
TC      ?= $(HOME)/Developer/lib5cdac-toolchain
SDK     ?= $(TC)/iPhoneOS10.3.sdk
MIN     ?= 10.0
BUNDLE   = io.github.hritsh.lib5cdac
CFLAGS   = -target armv7-apple-ios$(MIN) -isysroot $(SDK) -marm -O2 -Wall -Wno-deprecated-declarations
STUBS    = toolchain/stubs/libSystemExtras.tbd toolchain/stubs/libobjcExtras.tbd
# The 10.3 .tbd re-export tree makes modern ld print one harmless warning per sub-library.
LDFLAGS  = -target armv7-apple-ios$(MIN) -isysroot $(SDK) $(STUBS) -Wl,-w -Wl,-dead_strip
CC       = xcrun clang
B        = build
APP      = $(B)/Payload/lib5cdac.app
VERSION  = 0.2.2
DEB      = $(B)/5cdacd_$(VERSION)_iphoneos-arm.deb
IPA      = $(B)/lib5cdac.ipa
ICONS    = 40 58 60 80 87 120 180

.PHONY: all test app bt deb install clean
all: test deb

test: $(B)/test_engine
	$(B)/test_engine
$(B)/test_engine: tests/test_engine.c src/core/pr_engine.c src/core/pr_eq.c src/core/pr_engine.h src/core/pr_eq.h
	@mkdir -p $(B)
	clang -O2 -Wall -Wextra $(filter %.c,$^) -o $@

app: $(APP)/lib5cdac
$(APP)/lib5cdac: $(wildcard src/app/*) src/core/pr_eq.c src/core/pr_eq.h $(B)/preview Makefile
	@mkdir -p $(APP)
	@$(CC) $(CFLAGS) -fobjc-arc $(wildcard src/app/*.m) src/app/art.c src/core/pr_eq.c $(LDFLAGS) \
	  -framework UIKit -framework Foundation -framework QuartzCore -framework CoreGraphics -lgcc_s.1 -o $@
	@test "$$(lipo -archs $@)" = armv7
	python3 scripts/check_macho.py $@
	sed 's/@VERSION@/$(VERSION)/' src/app/Info.plist > $(APP)/Info.plist
	@for s in $(ICONS); do $(B)/preview icon $$s $(APP)/icon-$$s.png; done
	@$(B)/preview launch $(APP)/Default-568h@2x.png
	ldid -Ssrc/app/app.entitlements $@
# Draws the icons on the Mac with the app's own drawing code.
$(B)/preview: scripts/preview.m src/app/art.c src/app/art.h
	@mkdir -p $(B)
	clang -w -fobjc-arc -framework Foundation -framework CoreGraphics -framework ImageIO $(filter-out %.h,$^) -o $@

deb: $(DEB)
$(DEB): $(B)/5cdacd $(wildcard package/*) scripts/mkdeb.py
	python3 scripts/mkdeb.py $(VERSION) $@
# The app is a normal user app, so it lives in /var. iOS does not register one linked from /Applications.
$(IPA): $(APP)/lib5cdac
	cd $(B) && zip -qr -FS lib5cdac.ipa Payload
install: $(DEB) $(IPA)
	scripts/phone.sh --put $(DEB) /var/root/5cdacd.deb
	scripts/phone.sh 'dpkg -i /var/root/5cdacd.deb && rm /var/root/5cdacd.deb'
	scripts/device.sh install $(IPA)

# Bluetooth daemon. BTstack is free for non-commercial use only.
BS       = third_party/btstack
BT_CLASSIC = a2dp a2dp_sink avdtp avdtp_acceptor avdtp_initiator avdtp_sink avdtp_util avrcp avrcp_controller avrcp_target avrcp_cover_art_client goep_client rfcomm obex_iterator obex_message_builder obex_parser obex_srm_client \
           btstack_link_key_db_tlv btstack_sbc_bluedroid btstack_sbc_decoder_bluedroid btstack_sbc_plc sdp_client sdp_server sdp_util
BT_CORE  = btstack_linked_list btstack_memory btstack_memory_pool btstack_run_loop btstack_run_loop_base btstack_tlv btstack_util \
           ad_parser btstack_crypto hci hci_cmd hci_dump hci_event hci_event_builder hci_transport_h4 l2cap l2cap_signaling
BT_POSIX = btstack_run_loop_posix btstack_tlv_posix hci_dump_posix_fs
BT_INC   = -Isrc/bt -I$(BS)/src -I$(BS)/src/classic -I$(BS)/platform/posix -I$(BS)/3rd-party/bluedroid/decoder/include \
           -I$(BS)/3rd-party/bluedroid/encoder/include -I$(BS)/3rd-party/rijndael -I$(BS)/3rd-party/micro-ecc -I$(BS)/3rd-party/yxml
BT_LIB   = $(BT_CORE:%=$(BS)/src/%.c) $(BT_CLASSIC:%=$(BS)/src/classic/%.c) $(BT_POSIX:%=$(BS)/platform/posix/%.c) \
           $(wildcard $(BS)/3rd-party/bluedroid/decoder/srce/*.c) $(BS)/3rd-party/rijndael/rijndael.c
BT_OBJ   = $(patsubst %.c,$(B)/bt/%.o,$(BT_LIB))

bt: $(B)/5cdacd
$(B)/5cdacd: $(wildcard src/bt/*) $(wildcard src/core/pr_e* src/core/pr_output.*) $(BT_OBJ) Makefile
	@$(CC) $(CFLAGS) -Wextra $(BT_INC) -fobjc-arc $(wildcard src/bt/*.c src/bt/*.m) -ffast-math src/core/pr_engine.c src/core/pr_eq.c src/core/pr_output.m $(BT_OBJ) $(LDFLAGS) \
	  -F$(SDK)/System/Library/PrivateFrameworks -framework MediaRemote -framework CoreFoundation -framework Foundation -framework AVFoundation -framework AudioToolbox -o $@
	@test "$$(lipo -archs $@)" = armv7
	python3 scripts/check_macho.py $@
	ldid -S $@
$(B)/bt/%.o: %.c src/bt/btstack_config.h Makefile
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -w $(BT_INC) -c $< -o $@

clean:
	rm -rf $(B)
