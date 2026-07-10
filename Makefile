.RECIPEPREFIX := >
SHELL := /usr/bin/env bash

BUILD_DIR   := build
KERNEL      := $(BUILD_DIR)/kernel.elf
BP_KERNEL   := $(BUILD_DIR)/kernel.breakpoint.elf
PANIC_KERNEL := $(BUILD_DIR)/kernel.panic.elf
MAP         := $(BUILD_DIR)/kernel.map
BP_MAP      := $(BUILD_DIR)/kernel.breakpoint.map
PANIC_MAP   := $(BUILD_DIR)/kernel.panic.map
DISASM      := $(BUILD_DIR)/kernel.disasm.txt
SYMS        := $(BUILD_DIR)/kernel.syms.txt

CC      := clang
LD      := ld.lld
OBJDUMP := objdump
READELF := readelf
NM      := nm

COMMON_CFLAGS := \
  --target=x86_64-unknown-none-elf -std=c17 \
  -ffreestanding -fno-builtin -fno-stack-protector -fno-stack-check \
  -fno-pic -fno-pie -fno-lto \
  -m64 -march=x86-64 -mabi=sysv -mno-red-zone \
  -mno-mmx -mno-sse -mno-sse2 -mcmodel=kernel \
  -Wall -Wextra -Werror \
  -Ikernel/arch/x86_64/include -Ikernel/include -Iinclude

COMMON_ASFLAGS := \
  --target=x86_64-unknown-none-elf \
  -ffreestanding -fno-pic -fno-pie \
  -m64 -mno-red-zone \
  -Wall -Wextra -Werror \
  -Ikernel/arch/x86_64/include -Ikernel/include -Iinclude

CFLAGS      := $(COMMON_CFLAGS)
ASFLAGS     := $(COMMON_ASFLAGS)
BP_CFLAGS   := $(COMMON_CFLAGS) -DMCSOS_M4_TRIGGER_BREAKPOINT=1
PANIC_CFLAGS := $(COMMON_CFLAGS) -DMCSOS_M4_TRIGGER_PANIC=1

LDFLAGS := -nostdlib -static -z max-page-size=0x1000 -T linker.ld

SRC_C := $(shell find kernel -name '*.c' | LC_ALL=C sort)
SRC_S := $(shell find kernel -name '*.S' | LC_ALL=C sort)

OBJ       := $(patsubst %.c,$(BUILD_DIR)/normal/%.o,$(SRC_C)) \
             $(patsubst %.S,$(BUILD_DIR)/normal/%.o,$(SRC_S))
BP_OBJ    := $(patsubst %.c,$(BUILD_DIR)/breakpoint/%.o,$(SRC_C)) \
             $(patsubst %.S,$(BUILD_DIR)/breakpoint/%.o,$(SRC_S))
PANIC_OBJ := $(patsubst %.c,$(BUILD_DIR)/panic/%.o,$(SRC_C)) \
             $(patsubst %.S,$(BUILD_DIR)/panic/%.o,$(SRC_S))

.PHONY: all build breakpoint panic inspect audit clean distclean

all: build inspect

build: $(KERNEL)
breakpoint: $(BP_KERNEL)
panic: $(PANIC_KERNEL)

$(BUILD_DIR)/normal/%.o: %.c
>mkdir -p $(dir $@)
>$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/normal/%.o: %.S
>mkdir -p $(dir $@)
>$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/breakpoint/%.o: %.c
>mkdir -p $(dir $@)
>$(CC) $(BP_CFLAGS) -c $< -o $@

$(BUILD_DIR)/breakpoint/%.o: %.S
>mkdir -p $(dir $@)
>$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/panic/%.o: %.c
>mkdir -p $(dir $@)
>$(CC) $(PANIC_CFLAGS) -c $< -o $@

$(BUILD_DIR)/panic/%.o: %.S
>mkdir -p $(dir $@)
>$(CC) $(ASFLAGS) -c $< -o $@

$(KERNEL): $(OBJ) linker.ld
>mkdir -p $(BUILD_DIR)
>$(LD) $(LDFLAGS) -Map=$(MAP) -o $@ $(OBJ)

$(BP_KERNEL): $(BP_OBJ) linker.ld
>mkdir -p $(BUILD_DIR)
>$(LD) $(LDFLAGS) -Map=$(BP_MAP) -o $@ $(BP_OBJ)

$(PANIC_KERNEL): $(PANIC_OBJ) linker.ld
>mkdir -p $(BUILD_DIR)
>$(LD) $(LDFLAGS) -Map=$(PANIC_MAP) -o $@ $(PANIC_OBJ)

inspect: $(KERNEL)
>$(READELF) -h $(KERNEL) > $(BUILD_DIR)/kernel.readelf.header.txt
>$(READELF) -l $(KERNEL) > $(BUILD_DIR)/kernel.readelf.programs.txt
>$(NM) -n $(KERNEL) > $(SYMS)
>$(OBJDUMP) -d -Mintel $(KERNEL) > $(DISASM)
>grep -q 'ELF64' $(BUILD_DIR)/kernel.readelf.header.txt
>grep -q 'Machine:[[:space:]]*Advanced Micro Devices X86-64' $(BUILD_DIR)/kernel.readelf.header.txt
>grep -q 'kmain' $(SYMS)
>grep -q 'x86_64_idt_init' $(SYMS)
>grep -q 'x86_64_trap_dispatch' $(SYMS)
>grep -q 'iretq' $(DISASM)
>grep -q 'lidt' $(DISASM)

audit: inspect breakpoint panic
>! $(NM) -u $(KERNEL) | grep .
>! $(NM) -u $(BP_KERNEL) | grep .
>! $(NM) -u $(PANIC_KERNEL) | grep .
>grep -q 'isr_stub_14' $(SYMS)
>grep -q 'isr_stub_128' $(SYMS)
>grep -q 'x86_64_exception_stubs' $(SYMS)
>$(READELF) -S $(KERNEL) | grep -q '.text'
>$(READELF) -S $(KERNEL) | grep -q '.rodata'

clean:
>rm -rf $(BUILD_DIR)

distclean: clean
>rm -rf iso_root limine evidence

ISO_ROOT := iso_root
ISO      := $(BUILD_DIR)/mcsos.iso
LIMINE   := third_party/limine

.PHONY: iso
iso: $(KERNEL)
>cp $(KERNEL) $(ISO_ROOT)/boot/kernel.elf
>xorriso -as mkisofs \
>  -b boot/limine/limine-bios-cd.bin \
>  -no-emul-boot -boot-load-size 4 -boot-info-table \
>  --efi-boot boot/limine/limine-uefi-cd.bin \
>  -efi-boot-part --efi-boot-image \
>  --protective-msdos-label \
>  $(ISO_ROOT) -o $(ISO)
>$(LIMINE)/limine bios-install $(ISO)
>@echo "ISO ready: $(ISO)"

# ------------------------------------------------------------------ #
# QEMU targets M6                                                     #
# ------------------------------------------------------------------ #
QEMU := qemu-system-x86_64
QEMU_FLAGS := \
  -machine q35 -cpu qemu64 -m 128M \
  -kernel $(KERNEL) \
  -serial stdio -display none \
  -no-reboot -no-shutdown

.PHONY: run-qemu-smoke qemu-gdb

run-qemu-smoke: build
> $(QEMU) $(QEMU_FLAGS) 2>&1 | tee build/m6_qemu.log; true

qemu-gdb: build
> $(QEMU) $(QEMU_FLAGS) -s -S &
> sleep 1
> gdb -x tools/gdb_m4.gdb $(KERNEL)

# ------------------------------------------------------------------ #
# M7 VMM host unit test and object audit                              #
# ------------------------------------------------------------------ #
HOSTCC := cc

VMM_HOST_BIN := $(BUILD_DIR)/host/test_vmm_host

.PHONY: check-vmm-host m7-check

check-vmm-host:
>mkdir -p $(BUILD_DIR)/host
>$(HOSTCC) -std=c17 -Wall -Wextra -Werror -Ikernel/include -Ikernel/arch/x86_64/include \
>  kernel/core/vmm.c tests/vmm_host_stub.c tests/test_vmm_host.c \
>  -o $(VMM_HOST_BIN)
>$(VMM_HOST_BIN)

m7-check: audit check-vmm-host
>grep -q 'invlpg' $(DISASM)
>grep -q 'cr3' $(DISASM)
>@echo "[PASS] M7 check: host test lulus, kernel freestanding, invlpg/cr3 terverifikasi di disassembly"

# ------------------------------------------------------------------ #
# M8 kernel heap allocator: host unit test and object audit           #
# ------------------------------------------------------------------ #
KMEM_HOST_BIN := $(BUILD_DIR)/host/test_kmem
KMEM_OBJ      := $(BUILD_DIR)/m8/kmem.freestanding.o

.PHONY: m8-clean m8-kmem-host-test m8-kmem-freestanding m8-audit m8-all

m8-clean:
>rm -rf $(BUILD_DIR)/m8 $(KMEM_HOST_BIN)

m8-kmem-host-test:
>mkdir -p $(BUILD_DIR)/host $(BUILD_DIR)/m8
>$(HOSTCC) -std=c17 -Wall -Wextra -Werror -Ikernel/include \
>  tests/test_kmem.c kernel/mm/kmem.c \
>  -o $(KMEM_HOST_BIN)
>$(KMEM_HOST_BIN) | tee $(BUILD_DIR)/m8/test_kmem.log

m8-kmem-freestanding:
>mkdir -p $(BUILD_DIR)/m8
>$(CC) $(COMMON_CFLAGS) -c kernel/mm/kmem.c -o $(KMEM_OBJ)

m8-audit: m8-kmem-freestanding
>$(NM) -u $(KMEM_OBJ) | tee $(BUILD_DIR)/m8/nm_u.txt
>test ! -s $(BUILD_DIR)/m8/nm_u.txt
>$(READELF) -h $(KMEM_OBJ) > $(BUILD_DIR)/m8/readelf_h.txt
>$(OBJDUMP) -dr $(KMEM_OBJ) > $(BUILD_DIR)/m8/kmem.objdump.txt

m8-all: m8-kmem-host-test m8-audit

# ------------------------------------------------------------------ #
# M9 kernel thread scheduler: host unit test and object audit         #
# ------------------------------------------------------------------ #
M9_BUILD := $(BUILD_DIR)/m9
M9_HOST_BIN := $(M9_BUILD)/m9_host_test
M9_COMBINED := $(M9_BUILD)/m9_scheduler_combined.o

.PHONY: m9-clean m9-host-test m9-freestanding m9-audit m9-all

m9-clean:
>rm -rf $(M9_BUILD)

m9-host-test:
>mkdir -p $(M9_BUILD)
>$(HOSTCC) -std=c17 -Wall -Wextra -Werror -DMCSOS_HOST_TEST -Ikernel/include \
>  tests/test_scheduler.c kernel/core/sched.c \
>  -o $(M9_HOST_BIN)
>$(M9_HOST_BIN) | tee $(M9_BUILD)/test_scheduler.log

m9-freestanding:
>mkdir -p $(M9_BUILD)
>$(CC) $(COMMON_CFLAGS) -c kernel/core/sched.c -o $(M9_BUILD)/sched.freestanding.o
>$(CC) $(COMMON_ASFLAGS) -c kernel/arch/x86_64/context_switch.S -o $(M9_BUILD)/context_switch.o
>$(LD) -r $(M9_BUILD)/sched.freestanding.o $(M9_BUILD)/context_switch.o -o $(M9_COMBINED)

m9-audit: m9-freestanding
>$(NM) -u $(M9_COMBINED) | tee $(M9_BUILD)/nm_undefined.log
>test ! -s $(M9_BUILD)/nm_undefined.log
>$(READELF) -h $(M9_COMBINED) | tee $(M9_BUILD)/readelf_header.log
>$(OBJDUMP) -d $(M9_COMBINED) | grep -E 'mcsos_context_switch|mcsos_thread_trampoline|jmp|ret|hlt' | tee $(M9_BUILD)/objdump_key.log
>sha256sum $(M9_HOST_BIN) $(M9_COMBINED) | tee $(M9_BUILD)/sha256.log

m9-all: m9-host-test m9-audit

# ------------------------------------------------------------------ #
# M10 ABI syscall / dispatcher: host unit test and object audit       #
# ------------------------------------------------------------------ #
M10_BUILD    := $(BUILD_DIR)/m10
M10_HOST_BIN := $(M10_BUILD)/m10_host_test
M10_OBJ      := $(M10_BUILD)/syscall.freestanding.o

.PHONY: m10-clean m10-host-test m10-freestanding m10-audit m10-all

m10-clean:
>rm -rf $(M10_BUILD)

m10-host-test:
>mkdir -p $(M10_BUILD)
>$(HOSTCC) -std=c17 -Wall -Wextra -Werror -Ikernel/include \
>  tests/test_syscall.c kernel/core/syscall.c \
>  -o $(M10_HOST_BIN)
>$(M10_HOST_BIN) | tee $(M10_BUILD)/test_syscall.log

m10-freestanding:
>mkdir -p $(M10_BUILD)
>$(CC) $(COMMON_CFLAGS) -c kernel/core/syscall.c -o $(M10_OBJ)

m10-audit: m10-freestanding
>$(NM) -u $(M10_OBJ) | tee $(M10_BUILD)/nm_undefined.log
>test ! -s $(M10_BUILD)/nm_undefined.log
>$(READELF) -h $(M10_OBJ) | tee $(M10_BUILD)/readelf_header.log
>sha256sum $(M10_HOST_BIN) $(M10_OBJ) | tee $(M10_BUILD)/sha256.log

m10-all: m10-host-test m10-audit

# ------------------------------------------------------------------ #
# M15 MCSFS1 filesystem persistent minimal: host test and object audit#
# ------------------------------------------------------------------ #
M15_HOST_BIN := artifacts/m15/test_mcsfs1
M15_OBJ      := artifacts/m15/mcsfs1.o
M15_REL_OBJ  := artifacts/m15/mcsfs1.rel.o

.PHONY: m15-clean m15-host-test m15-freestanding m15-audit m15-all

m15-clean:
>rm -rf artifacts/m15/test_mcsfs1 artifacts/m15/mcsfs1.o artifacts/m15/mcsfs1.rel.o artifacts/m15/host_test.txt artifacts/m15/nm_undefined.txt artifacts/m15/readelf_header.txt artifacts/m15/objdump.txt artifacts/m15/SHA256SUMS.txt

m15-host-test:
>mkdir -p artifacts/m15
>$(HOSTCC) -std=c17 -Wall -Wextra -Werror -O2 -g \
>  tests/m15/test_mcsfs1.c fs/mcsfs1/mcsfs1.c \
>  -o $(M15_HOST_BIN)
>$(M15_HOST_BIN) | tee artifacts/m15/host_test.txt

m15-freestanding:
>mkdir -p artifacts/m15
>$(CC) $(COMMON_CFLAGS) -c fs/mcsfs1/mcsfs1.c -o $(M15_OBJ)
>$(LD) -r $(M15_OBJ) -o $(M15_REL_OBJ)

m15-audit: m15-freestanding
>$(NM) -u $(M15_REL_OBJ) | tee artifacts/m15/nm_undefined.txt
>test ! -s artifacts/m15/nm_undefined.txt
>$(READELF) -h $(M15_REL_OBJ) | tee artifacts/m15/readelf_header.txt
>$(OBJDUMP) -dr $(M15_REL_OBJ) | tee artifacts/m15/objdump.txt >/dev/null
>sha256sum $(M15_HOST_BIN) $(M15_OBJ) $(M15_REL_OBJ) artifacts/m15/host_test.txt artifacts/m15/nm_undefined.txt artifacts/m15/readelf_header.txt artifacts/m15/objdump.txt | tee artifacts/m15/SHA256SUMS.txt

m15-all: m15-host-test m15-audit
