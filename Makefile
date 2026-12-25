# PocketReceiver. See BUILD.md. Targets: test app ipa install run probe
TC      ?= $(HOME)/Developer/pocketreceiver-toolchain
SDK     ?= $(TC)/iPhoneOS10.3.sdk
MIN     ?= 10.0
BUNDLE   = io.github.hritsh.pocketreceiver
CFLAGS   = -target armv7-apple-ios$(MIN) -isysroot $(SDK) -marm -O2 -Wall -Wno-deprecated-declarations
STUBS    = toolchain/stubs/libSystemExtras.tbd toolchain/stubs/libobjcExtras.tbd
# The 10.3 .tbd re-export tree makes modern ld print one harmless warning per sub-library.
LDFLAGS  = -target armv7-apple-ios$(MIN) -isysroot $(SDK) $(STUBS) -Wl,-w -Wl,-dead_strip
CC       = xcrun clang
B        = build
APP      = $(B)/Payload/PocketReceiver.app
CORE     = src/core/pr_engine.c src/core/pr_pcm_server.c src/core/pr_output.m
AF       = third_party/airfloat/libairfloat/libairfloat
# log.c is replaced by pr_airplay.m; the OpenSSL and non-Apple files compile to nothing.
AF_SRC   = $(filter-out $(AF)/log.c,$(wildcard $(AF)/*.c $(AF)/*.m)) src/core/pr_airplay.m
AF_OBJ   = $(patsubst %,$(B)/af/%.o,$(notdir $(AF_SRC)))
VPATH    = $(AF):src/core

.PHONY: all test app ipa install run clean
all: test ipa

test: $(B)/test_engine
	$(B)/test_engine
$(B)/test_engine: tests/test_engine.c src/core/pr_engine.c src/core/pr_engine.h
	@mkdir -p $(B)
	clang -O2 -Wall -Wextra $(filter %.c,$^) -o $@

app: $(APP)/PocketReceiver
$(APP)/PocketReceiver: src/app/main.m src/app/Info.plist src/app/app.entitlements $(CORE) $(AF_OBJ) $(wildcard src/core/*.h) Makefile
	@mkdir -p $(APP)
	$(CC) $(CFLAGS) -DPR_AIRPLAY -fobjc-arc src/app/main.m $(CORE) $(AF_OBJ) $(LDFLAGS) \
	  -framework UIKit -framework Foundation -framework AVFoundation -framework AudioToolbox -framework Security -framework CFNetwork -framework CoreGraphics -o $@
	@test "$$(lipo -archs $@)" = armv7
	python3 scripts/check_macho.py $@
	cp src/app/Info.plist $(APP)/
	python3 scripts/mkpng.py $(APP)/Default-568h@2x.png 640 1136 BFCCAB
	ldid -Ssrc/app/app.entitlements $@

$(B)/af/%.o: % Makefile
	@mkdir -p $(B)/af
	@$(CC) $(CFLAGS) -w -I$(AF) -include stddef.h -include assert.h -DALLOW_LOCALHOST -c $< -o $@

ipa: app
	cd $(B) && rm -f PocketReceiver.ipa && zip -qr PocketReceiver.ipa Payload

install: ipa
	scripts/device.sh install $(B)/PocketReceiver.ipa
run:
	scripts/device.sh run $(BUNDLE)
clean:
	rm -rf $(B)
