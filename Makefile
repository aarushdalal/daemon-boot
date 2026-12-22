CC      := clang
LD      := lld-link
BUILD   := build

EFI_CFLAGS := -target x86_64-unknown-windows \
              -ffreestanding -fno-stack-protector -fno-stack-check \
              -mno-stack-arg-probe -fshort-wchar -mno-red-zone \
              -Wall -Wextra -Werror -O2 -std=c11

EFI_LDFLAGS := /subsystem:efi_application /entry:efi_main /nodefaultlib

SRCS := src/main.c src/render.c src/chainload.c
OBJS := $(patsubst src/%.c,$(BUILD)/%.obj,$(SRCS))

.PHONY: all clean test preview uninstall

all: $(BUILD)/daemon-bootx64.efi

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.obj: src/%.c src/efi.h src/render.h | $(BUILD)
	$(CC) $(EFI_CFLAGS) -c $< -o $@

$(BUILD)/daemon-bootx64.efi: $(OBJS)
	$(LD) $(EFI_LDFLAGS) /out:$@ $^

$(BUILD)/render_preview: tests/render_preview.c src/render.c src/render.h | $(BUILD)
	$(CC) -O2 -Wall -Wextra -Werror -std=c11 tests/render_preview.c src/render.c -o $@

preview: $(BUILD)/render_preview

test: all $(BUILD)/render_preview
	python3 tests/test_daemon_boot.py

uninstall:
	./uninstall.sh --dry-run

clean:
	rm -rf $(BUILD)
