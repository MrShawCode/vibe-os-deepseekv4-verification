#
# MyVibeOS Makefile
# Target: QEMU riscv64 virt (OpenSBI + S-mode kernel)
#

# --- Toolchain ---
CROSS    = riscv64-linux-gnu-
CC       = $(CROSS)gcc
LD       = $(CROSS)ld
OBJCOPY  = $(CROSS)objcopy
OBJDUMP  = $(CROSS)objdump

# --- Kernel Flags ---
ARCH_FLAGS  = -march=rv64gc -mabi=lp64d -mcmodel=medany
STD_FLAGS   = -nostdinc -nostdlib -fno-builtin -ffreestanding
WARN_FLAGS  = -Wall -Wextra
DBG_FLAGS   = -O2 -g
INC_FLAGS   = -I. -Ikernel -Ikernel/hal -Ikernel/trap -Ikernel/mm -Ikernel/proc

CFLAGS   = $(ARCH_FLAGS) $(STD_FLAGS) $(WARN_FLAGS) $(DBG_FLAGS) $(INC_FLAGS)
LDFLAGS  = -T kernel/linker.ld

# --- User Program Flags ---
USER_CFLAGS  = $(ARCH_FLAGS) $(STD_FLAGS) $(WARN_FLAGS) $(DBG_FLAGS) -Ilibs
USER_LDFLAGS = -T user/user.ld
CHILD_LDFLAGS = -T user/child.ld

# --- QEMU ---
QEMU     = qemu-system-riscv64
QFLAGS   = -machine virt -nographic -bios default \
           -netdev user,id=net0 -device virtio-net-device,netdev=net0

# --- Kernel Source Files ---
C_SRCS   = $(wildcard kernel/*.c) \
           $(wildcard kernel/boot/*.c) \
           $(wildcard kernel/hal/*.c) \
           $(wildcard kernel/trap/*.c) \
           $(wildcard kernel/mm/*.c) \
           $(wildcard kernel/proc/*.c) \
           $(wildcard kernel/fs/*.c) \
           $(wildcard kernel/dev/*.c) \
           $(wildcard kernel/net/*.c)

ASM_SRCS = $(wildcard kernel/boot/*.S) \
           $(wildcard kernel/trap/*.S) \
           $(wildcard kernel/proc/*.S)

C_OBJS   = $(patsubst %.c, build/%.o, $(C_SRCS))
ASM_OBJS = $(patsubst %.S, build/%.o, $(ASM_SRCS))

# --- User Program ---
USER_ELF    = build/user.elf
USER_EMBED  = build/user_embed.o

USER_C_SRCS = user/ush.c libs/userlib.c
USER_ASM_SRCS = user/start.S
USER_C_OBJS   = $(patsubst %.c, build/%.o, $(USER_C_SRCS))
USER_ASM_OBJS = $(patsubst %.S, build/%.o, $(USER_ASM_SRCS))

KERNEL_ELF = build/kernel.elf

# --- Build Rules ---

.PHONY: all run cscope clean

all: $(KERNEL_ELF)

# Kernel link (includes embedded user ELF)
EXTRA_EMBEDS = build/hello_embed.o build/yielddemo_embed.o build/sleepdemo_embed.o build/pingdemo_embed.o

$(KERNEL_ELF): $(C_OBJS) $(ASM_OBJS) $(USER_EMBED) $(DISK_EMBED) $(EXTRA_EMBEDS)
	@mkdir -p $(dir $@)
	@test -f $(DISK_EMBED) || $(MAKE) $(DISK_EMBED)
	$(LD) $(LDFLAGS) -o $@ $(C_OBJS) $(ASM_OBJS) $(USER_EMBED) $(DISK_EMBED) $(EXTRA_EMBEDS)
	$(OBJDUMP) -S $@ > build/kernel.asm

# Kernel C objects
build/kernel/%.o: kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/%.o: kernel/boot/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/%.o: kernel/hal/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/%.o: kernel/trap/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/%.o: kernel/mm/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/%.o: kernel/proc/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/%.o: kernel/fs/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/%.o: kernel/dev/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/%.o: kernel/net/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

# Kernel assembly objects
build/kernel/boot/%.o: kernel/boot/%.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/trap/%.o: kernel/trap/%.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/kernel/proc/%.o: kernel/proc/%.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

# --- User Program Build ---

# User C objects
build/user/%.o: user/%.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c -o $@ $<

build/libs/%.o: libs/%.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c -o $@ $<

# User assembly objects
build/user/%.o: user/%.S
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c -o $@ $<

# Link user ELF
$(USER_ELF): $(USER_C_OBJS) $(USER_ASM_OBJS)
	@mkdir -p $(dir $@)
	$(LD) $(USER_LDFLAGS) -o $@ $^

# Embed user ELF as binary data in kernel
$(USER_EMBED): $(USER_ELF)
	$(OBJCOPY) -I binary -O elf64-littleriscv $< $@

# --- Additional programs for /BIN ---
# hello
build/hello.elf: build/user/hello.o build/libs/userlib.o build/user/start.o
	@mkdir -p $(dir $@)
	$(LD) $(CHILD_LDFLAGS) -o $@ $^
build/hello_embed.o: build/hello.elf
	$(OBJCOPY) -I binary -O elf64-littleriscv $< $@

# yielddemo
build/yielddemo.elf: build/user/yielddemo.o build/libs/userlib.o build/user/start.o
	@mkdir -p $(dir $@)
	$(LD) $(CHILD_LDFLAGS) -o $@ $^
build/yielddemo_embed.o: build/yielddemo.elf
	$(OBJCOPY) -I binary -O elf64-littleriscv $< $@

# sleepdemo
build/sleepdemo.elf: build/user/sleepdemo.o build/libs/userlib.o build/user/start.o
	@mkdir -p $(dir $@)
	$(LD) $(CHILD_LDFLAGS) -o $@ $^
build/sleepdemo_embed.o: build/sleepdemo.elf
	$(OBJCOPY) -I binary -O elf64-littleriscv $< $@

build/user/hello.o: user/hello.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c -o $@ $<

build/user/yielddemo.o: user/yielddemo.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c -o $@ $<

build/user/sleepdemo.o: user/sleepdemo.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c -o $@ $<

# pingdemo
build/pingdemo.elf: build/user/pingdemo.o build/libs/userlib.o build/user/start.o
	@mkdir -p $(dir $@)
	$(LD) $(CHILD_LDFLAGS) -o $@ $^
build/pingdemo_embed.o: build/pingdemo.elf
	$(OBJCOPY) -I binary -O elf64-littleriscv $< $@

build/user/pingdemo.o: user/pingdemo.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c -o $@ $<

# Embed disk image (blank 1 MiB FAT32, populated at boot by kernel)
build/disk.img:
	@mkdir -p $(dir $@)
	dd if=/dev/zero of=$@ bs=1M count=1 2>/dev/null
	mkfs.fat -F 32 -s 8 $@ 2>/dev/null

DISK_EMBED = build/disk_embed.o
$(DISK_EMBED): build/disk.img
	$(OBJCOPY) -I binary -O elf64-littleriscv $< $@

# --- QEMU ---

run: all
	$(QEMU) $(QFLAGS) -kernel $(KERNEL_ELF)

cscope:
	find . -name "*.c" -o -name "*.h" -o -name "*.S" | sort > cscope.files
	cscope -b -q -k -icscope.files
	ctags -L cscope.files

clean:
	rm -rf build/
	rm -f cscope.files cscope.out cscope.in.out cscope.po.out
	rm -f tags
