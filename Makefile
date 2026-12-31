CC ?= gcc
HOST_CC ?= cc
ARM_CC ?= arm-linux-gnueabihf-gcc
QEMU_ARM ?= qemu-arm
ARM_SYSROOT ?= /usr/arm-linux-gnueabihf
CLANG_FORMAT ?= clang-format
SHELLCHECK ?= shellcheck
HOST_TEST_CFLAGS ?= -O0 -g
HOST_TEST_LDFLAGS ?=
BUILD_DIR ?= build
LOADER_TARGET ?= $(BUILD_DIR)/codboz.armhf
EXTRACT_TARGET ?= $(BUILD_DIR)/codboz_apk_extract
PACKAGE_DIR ?= $(BUILD_DIR)/package
RELEASE_DIR ?= $(BUILD_DIR)/release
PORT_PACKAGE_DIR := $(PACKAGE_DIR)/ports/codboz
PORT_SOURCE_DIR := packaging/ports/codboz
PORT_PAYLOAD_DIR := $(PORT_PACKAGE_DIR)/codboz
RELEASE_ARCHIVE ?= $(abspath $(BUILD_DIR)/codboz.zip)
ARCHIVE_TIMESTAMP ?= 200001010000
HOST_TESTS := \
  $(BUILD_DIR)/tests/s3e_socket_test \
  $(BUILD_DIR)/tests/s3e_config_test \
  $(BUILD_DIR)/tests/mdns_wire_test \
  $(BUILD_DIR)/tests/s3e_zeroconf_test \
  $(BUILD_DIR)/tests/s3e_timer_test \
  $(BUILD_DIR)/tests/s3e_memory_test \
  $(BUILD_DIR)/tests/device_id_test \
  $(BUILD_DIR)/tests/s3e_audio_test \
  $(BUILD_DIR)/tests/s3e_audio_unit_test \
  $(BUILD_DIR)/tests/s3e_input_test \
  $(BUILD_DIR)/tests/codboz_game_patches_test
ARM_TESTS := \
  $(BUILD_DIR)/tests/codboz_crossplay_test \
  $(BUILD_DIR)/tests/codboz_frame_interpolation_test \
  $(BUILD_DIR)/tests/codboz_rank_popup_test
CFLAGS ?= -O2 -g
SPO_DIR ?= third_party/sbc-port-overlay
PORT_RELEASE := 0.1.8
PORT_COMMIT ?= $(shell git describe --always --dirty --exclude '*' 2>/dev/null)
PORT_VERSION := $(PORT_RELEASE) ($(or $(PORT_COMMIT),unknown commit))
VERSION_SRC := $(BUILD_DIR)/codboz_version.c
PROJECT_CPPFLAGS := -D_GNU_SOURCE -Iinclude -Ithird_party/lzma -I$(SPO_DIR)/include
PROJECT_CFLAGS := -std=c11 -Wall -Wextra -Werror
TARGET_CFLAGS ?=
LDFLAGS ?=
LOADER_LDLIBS += -ldl -pthread -lm
FORMAT_FILES := $(shell find include src tests tools -type f \( -name '*.c' -o -name '*.h' \) | sort)
SHELL_FILES := $(shell find scripts packaging tests -type f -name '*.sh' | sort) \
  packaging/ports/codboz/codboz/codboz_setup

LOADER_SRC := \
  src/codboz_assets.c \
  src/codboz_crossplay.c \
  src/codboz_frame_interpolation.c \
  src/codboz_game_patches.c \
  src/codboz_overlay.c \
  src/codboz_rank_popup.c \
  src/main.c \
  src/s3e_config.c \
  src/s3e_audio.c \
  src/s3e_audio_unit.c \
  src/s3e_egl.c \
  src/s3e_file.c \
  src/s3e_gl.c \
  src/s3e_host.c \
  src/s3e_image.c \
  src/s3e_input.c \
  src/s3e_memory.c \
  src/device_id.c \
  src/s3e_runtime.c \
  src/s3e_timer.c \
  src/s3e_socket.c \
  src/mdns_wire.c \
  src/zeroconf_platform_posix.c \
  src/s3e_zeroconf.c
LOADER_OBJ := $(LOADER_SRC:%.c=$(BUILD_DIR)/%.o) $(VERSION_SRC:.c=.o)

SPO_SRC := $(addprefix $(SPO_DIR)/src/,core.c pad.c input.c menu.c config.c metrics.c mali.c \
  sampler.c layout.c font.c gles.c gles1.c)
SPO_OBJ := $(SPO_SRC:$(SPO_DIR)/src/%.c=$(BUILD_DIR)/spo/%.o)
SPO_CFLAGS := -std=c11 -D_POSIX_C_SOURCE=200809L -I$(SPO_DIR)/include

EXTRACT_SRC := \
  tools/apk_extract/codboz_apk_extract.c \
  third_party/lzma/LzmaDec.c
EXTRACT_OBJ := $(EXTRACT_SRC:%.c=$(BUILD_DIR)/%.o)

all: $(LOADER_TARGET) $(EXTRACT_TARGET)

check: format-check shellcheck test-host

format:
	$(CLANG_FORMAT) -i $(FORMAT_FILES)

format-check:
	$(CLANG_FORMAT) --dry-run --Werror $(FORMAT_FILES)

shellcheck:
	$(SHELLCHECK) $(filter-out packaging/%,$(SHELL_FILES))
	$(SHELLCHECK) -S error $(filter packaging/%,$(SHELL_FILES))

$(LOADER_TARGET): $(LOADER_OBJ) $(SPO_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LOADER_LDLIBS)

$(EXTRACT_TARGET): $(EXTRACT_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(CC) $(PROJECT_CPPFLAGS) $(CFLAGS) $(PROJECT_CFLAGS) $(TARGET_CFLAGS) -MMD -MP -c -o $@ $<

$(VERSION_SRC): FORCE | $(BUILD_DIR)
	@printf 'const char codboz_version[] = "%s";\n' '$(PORT_VERSION)' > $@.tmp
	@if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi

$(VERSION_SRC:.c=.o): $(VERSION_SRC)
	$(CC) $(CFLAGS) $(TARGET_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/spo/%.o: $(SPO_DIR)/src/%.c | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(TARGET_CFLAGS) $(SPO_CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -rf $(BUILD_DIR)

package: all
	rm -rf $(PACKAGE_DIR)
	mkdir -p $(PORT_PACKAGE_DIR)
	cp -R $(PORT_SOURCE_DIR)/. $(PORT_PACKAGE_DIR)/
	cp $(LOADER_TARGET) $(PORT_PAYLOAD_DIR)/
	cp $(EXTRACT_TARGET) $(PORT_PAYLOAD_DIR)/
	printf '%s\n' '$(PORT_VERSION)' > $(PORT_PAYLOAD_DIR)/VERSION
	chmod 755 $(PORT_PACKAGE_DIR)/CODBOZ.sh
	chmod 755 $(PORT_PAYLOAD_DIR)/codboz_setup
	chmod 755 $(PORT_PAYLOAD_DIR)/codboz.armhf
	chmod 755 $(PORT_PAYLOAD_DIR)/codboz_apk_extract
	find $(PACKAGE_DIR) -name .DS_Store -delete

zip: package
	rm -rf $(RELEASE_DIR)
	rm -f $(RELEASE_ARCHIVE)
	mkdir -p $(RELEASE_DIR)/codboz
	cp $(PORT_PACKAGE_DIR)/CODBOZ.sh $(RELEASE_DIR)/
	cp -R $(PORT_PAYLOAD_DIR)/. $(RELEASE_DIR)/codboz/
	cp $(PORT_PACKAGE_DIR)/port.json $(RELEASE_DIR)/codboz/
	cp $(PORT_PACKAGE_DIR)/gameinfo.xml $(RELEASE_DIR)/codboz/
	cp $(PORT_PACKAGE_DIR)/README.md $(RELEASE_DIR)/codboz/codboz.md
	cp $(PORT_PACKAGE_DIR)/cover.jpg $(RELEASE_DIR)/codboz/
	cp $(PORT_PACKAGE_DIR)/screenshot.jpg $(RELEASE_DIR)/codboz/
	find $(RELEASE_DIR) -name .DS_Store -delete
	find $(RELEASE_DIR) -exec touch -t $(ARCHIVE_TIMESTAMP) {} +
	cd $(RELEASE_DIR) && LC_ALL=C find . -mindepth 1 -print | LC_ALL=C sort | \
	  zip -Xq "$(RELEASE_ARCHIVE)" -@

$(BUILD_DIR)/tests/s3e_socket_test: tests/s3e_socket_test.c src/s3e_socket.c src/s3e_config.c \
                     include/s3e_host_internal.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) $(HOST_TEST_CFLAGS) \
	  $(PROJECT_CFLAGS) -pthread \
	  -o $@ tests/s3e_socket_test.c src/s3e_socket.c src/s3e_config.c \
	  $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/s3e_config_test: tests/s3e_config_test.c src/s3e_config.c src/codboz_assets.c \
                     include/s3e_host_internal.h include/s3e_image.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) $(HOST_TEST_CFLAGS) $(PROJECT_CFLAGS) \
	  -o $@ tests/s3e_config_test.c src/s3e_config.c src/codboz_assets.c \
	  $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/mdns_wire_test: tests/mdns_wire_test.c src/mdns_wire.c \
                                   include/mdns_wire.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) $(HOST_TEST_CFLAGS) $(PROJECT_CFLAGS) -o $@ \
	  tests/mdns_wire_test.c src/mdns_wire.c $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/s3e_zeroconf_test: tests/s3e_zeroconf_test.c \
                                       tests/zeroconf_platform_fake.c \
                                       src/s3e_zeroconf.c src/mdns_wire.c \
                                       include/s3e_host_internal.h include/mdns_wire.h \
                                       include/zeroconf_platform.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) -Itests $(HOST_TEST_CFLAGS) \
	  $(PROJECT_CFLAGS) -o $@ tests/s3e_zeroconf_test.c \
	  tests/zeroconf_platform_fake.c src/s3e_zeroconf.c src/mdns_wire.c \
	  $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/s3e_timer_test: tests/s3e_timer_test.c src/s3e_timer.c \
                                    include/s3e_host_internal.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) $(HOST_TEST_CFLAGS) $(PROJECT_CFLAGS) -pthread \
	  -o $@ tests/s3e_timer_test.c src/s3e_timer.c $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/s3e_memory_test: tests/s3e_memory_test.c src/s3e_memory.c \
                                     include/s3e_host_internal.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) $(HOST_TEST_CFLAGS) $(PROJECT_CFLAGS) -pthread \
	  -o $@ tests/s3e_memory_test.c src/s3e_memory.c $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/device_id_test: tests/device_id_test.c src/device_id.c \
                                  include/s3e_host_internal.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) $(HOST_TEST_CFLAGS) $(PROJECT_CFLAGS) -pthread \
	  -o $@ tests/device_id_test.c src/device_id.c $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/s3e_audio_test: tests/s3e_audio_test.c src/s3e_audio.c \
                                    include/s3e_host_internal.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) -Ddlsym=s3e_audio_test_dlsym \
	  -Ddlclose=s3e_audio_test_dlclose $(HOST_TEST_CFLAGS) $(PROJECT_CFLAGS) \
	  -o $@ tests/s3e_audio_test.c src/s3e_audio.c $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/s3e_audio_unit_test: tests/s3e_audio_unit_test.c src/s3e_audio_unit.c \
                                         include/s3e_host_internal.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) $(HOST_TEST_CFLAGS) $(PROJECT_CFLAGS) \
	  -o $@ tests/s3e_audio_unit_test.c src/s3e_audio_unit.c $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/s3e_input_test: tests/s3e_input_test.c src/s3e_input.c include/codboz_overlay.h \
                                      include/s3e_host_internal.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) -Ddlsym=s3e_input_test_dlsym \
	  -Ddlclose=s3e_input_test_dlclose $(HOST_TEST_CFLAGS) $(PROJECT_CFLAGS) \
	  -o $@ tests/s3e_input_test.c src/s3e_input.c $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/codboz_game_patches_test: tests/codboz_game_patches_test.c \
                                              src/codboz_game_patches.c \
                                              include/codboz_game_patches.h \
                                              include/s3e_image.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(HOST_CC) $(PROJECT_CPPFLAGS) $(HOST_TEST_CFLAGS) $(PROJECT_CFLAGS) \
	  -o $@ tests/codboz_game_patches_test.c src/codboz_game_patches.c $(HOST_TEST_LDFLAGS)

$(BUILD_DIR)/tests/codboz_crossplay_test: \
    tests/codboz_crossplay_test.c src/codboz_crossplay.c \
    include/codboz_crossplay.h include/s3e_host_internal.h include/s3e_image.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(ARM_CC) $(PROJECT_CPPFLAGS) $(CFLAGS) $(PROJECT_CFLAGS) $(TARGET_CFLAGS) \
	  -o $@ tests/codboz_crossplay_test.c src/codboz_crossplay.c

$(BUILD_DIR)/tests/codboz_frame_interpolation_test: \
    tests/codboz_frame_interpolation_test.c src/codboz_frame_interpolation.c \
    include/codboz_frame_interpolation.h include/s3e_host_internal.h include/s3e_image.h | \
    $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(ARM_CC) $(PROJECT_CPPFLAGS) $(CFLAGS) $(PROJECT_CFLAGS) $(TARGET_CFLAGS) \
	  -o $@ tests/codboz_frame_interpolation_test.c src/codboz_frame_interpolation.c -lm

$(BUILD_DIR)/tests/codboz_rank_popup_test: \
    tests/codboz_rank_popup_test.c src/codboz_rank_popup.c \
    include/codboz_rank_popup.h include/s3e_host_internal.h include/s3e_image.h | $(BUILD_DIR)
	mkdir -p $(dir $@)
	$(ARM_CC) $(PROJECT_CPPFLAGS) $(CFLAGS) $(PROJECT_CFLAGS) $(TARGET_CFLAGS) \
	  -o $@ tests/codboz_rank_popup_test.c src/codboz_rank_popup.c

test-host: $(HOST_TESTS)
	@set -e; for test in $(HOST_TESTS); do "$$test"; done
	tests/portmaster_launcher_test.sh

test-arm: $(ARM_TESTS)
	@set -e; for test in $(ARM_TESTS); do $(QEMU_ARM) -L $(ARM_SYSROOT) "$$test"; done

test-host-sanitize:
	$(MAKE) BUILD_DIR=$(BUILD_DIR)/sanitize \
	  HOST_TEST_CFLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined" \
	  HOST_TEST_LDFLAGS="-fsanitize=address,undefined" test-host

-include $(LOADER_OBJ:.o=.d)
-include $(EXTRACT_OBJ:.o=.d)
-include $(SPO_OBJ:.o=.d)
.PHONY: FORCE all check clean format format-check package shellcheck test-arm test-host test-host-sanitize zip
