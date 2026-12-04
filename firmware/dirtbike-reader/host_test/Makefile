# Host test suite for the portable core (report section 9, M0).
#   make test               build and run everything
#   make test BUILD=/tmp/x  put objects elsewhere
# mbedTLS is compiled from the copy ESP-IDF ships, so the host runs the same version as the
# firmware (3.6.x). Point IDF_PATH at your ESP-IDF, or it defaults to PlatformIO's.
IDF_PATH ?= $(HOME)/.platformio/packages/framework-espidf
MBEDTLS ?= $(IDF_PATH)/components/mbedtls/mbedtls
BUILD ?= build
CORE := ../components/core
CC ?= cc
CFLAGS += -std=c11 -O2 -g -Wall -Wextra -Werror -I$(CORE)/include -I$(MBEDTLS)/include \
          -DMBEDTLS_CONFIG_FILE='"$(CURDIR)/mbedtls_host_config.h"' -fsanitize=address,undefined
MBED_SRC := $(wildcard $(MBEDTLS)/library/*.c)
MBED_OBJ := $(patsubst $(MBEDTLS)/library/%.c,$(BUILD)/mbedtls/%.o,$(MBED_SRC))
CORE_SRC := $(wildcard $(CORE)/*.c)

.PHONY: test clean
test: $(BUILD)/test_core
	@mkdir -p $(BUILD)/screens
	# No allocation stacks: with them, ASan's stack depot makes each handshake slower than the last
	# (2,000 would take days); bounds, use-after-free and leak checks stay on.
	ASAN_OPTIONS=malloc_context_size=0 $(BUILD)/test_core $(BUILD)/screens
	python3 -I tools/crosscheck.py $(BUILD)/test_core

$(BUILD)/mbedtls/%.o: $(MBEDTLS)/library/%.c mbedtls_host_config.h
	@mkdir -p $(dir $@)
	$(CC) $(filter-out -Wextra -Werror,$(CFLAGS)) -w -c $< -o $@

$(BUILD)/libmbed.a: $(MBED_OBJ)
	ar rcs $@ $^

$(BUILD)/test_core: test_core.c fake_pump.c fake_pump.h pumpx2_data.h $(CORE_SRC) $(wildcard $(CORE)/include/*.h) $(BUILD)/libmbed.a
	$(CC) $(CFLAGS) test_core.c fake_pump.c $(CORE_SRC) $(BUILD)/libmbed.a -lm -o $@

clean:
	rm -rf $(BUILD)
