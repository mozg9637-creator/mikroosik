.DEFAULT_GOAL := all

CC = gcc
AS = nasm
LD = gcc

CFLAGS = -std=gnu99 -ffreestanding -O2 -Wall -Wextra -m32 -fno-stack-protector -fno-pic -fno-pie
LDFLAGS = -ffreestanding -O2 -nostdlib -m32 -no-pie -Wl,--build-id=none
ASFLAGS = -f elf32

KERNEL_BIN = build/kernel.bin
ISO = build/miniOS.iso

# Собственный загрузчик без GRUB: MBR (LBA0) + stage2 (LBA1..STAGE2_SECTORS)
# + сырые байты kernel.bin начиная с LBA(1+STAGE2_SECTORS). STAGE2_SECTORS
# здесь ДОЛЖЕН совпадать с SELFINSTALL_STAGE2_SECTORS в
# kernel/selfinstall.h - именно этот layout self-install воспроизводит
# на реальном диске из работающего Live-сеанса.
STAGE2_SECTORS = 64
KERNEL_LBA = $(shell echo $$((1 + $(STAGE2_SECTORS))))
MBR_BIN = build/mbr.bin
STAGE2_BIN = build/stage2.bin
DISK_IMG = build/miniOS-disk.img

BIN2C = build/bin2c
BOOT_IMAGES_H = kernel/boot_images_generated.h

OBJS = \
    boot/boot.o \
    kernel/gdt_flush.o \
    kernel/idt_asm.o \
    kernel/kernel.o \
    kernel/gdt.o \
    kernel/idt.o \
    kernel/panic.o \
    kernel/console.o \
    kernel/console_cmd.o \
    kernel/console_ext.o \
    kernel/pmm.o \
    kernel/heap.o \
    kernel/fat32.o \
    kernel/sound.o \
    kernel/synth.o \
    kernel/wav.o \
    kernel/pci.o \
    kernel/ac97.o \
    kernel/bootscreen.o \
    kernel/bootcheck.o \
    kernel/vfs.o \
    kernel/pit.o \
    kernel/rtc.o \
    kernel/power.o \
    kernel/pe.o \
    kernel/ata.o \
    kernel/fs.o \
    kernel/selfinstall.o \
    kernel/bbbd.o \
    kernel/bbbd_builtin.o \
    kernel/manjo/mjlibc.o \
    kernel/manjo/mj_platform.o \
    kernel/manjo/lexer.o \
    kernel/manjo/parser.o \
    kernel/manjo/env.o \
    kernel/manjo/interp.o \
    drivers/gfx.o \
    drivers/keyboard.o \
    drivers/mouse.o \
    gui/wm.o \
    gui/desktop.o \
    gui/taskbar.o \
    gui/installer.o \
    gui/settings.o \
    gui/game.o \
    gui/cmd.o \
    gui/calc.o

# Язык Manjo (kernel/manjo/) собирается свободностоящим (-ffreestanding,
# без libc, как и всё ядро), но при этом lexer.c/parser.c/env.c/interp.c
# написаны как обычный переносимый код на C99 (см. manjo-lang) и включают
# <string.h>/<stdlib.h>/<stdio.h>/<math.h>/<ctype.h>. Вместо того чтобы
# трогать исходники языка, отдаём ему приоритетный путь поиска заголовков
# kernel/manjo/shim/ с минимальными объявлениями этих функций; реализации -
# в kernel/manjo/mjlibc.c. Остального ядра это не касается.
# Программы .bbbd из programs/ вшиваются в ядро при сборке.
EMBED_BBBD = build/embed_bbbd
BBBD_FILES = $(wildcard programs/*.bbbd)

$(EMBED_BBBD): tools/embed_bbbd.c
	mkdir -p build
	gcc -O2 -o $(EMBED_BBBD) tools/embed_bbbd.c

kernel/bbbd_builtin.c: $(BBBD_FILES) $(EMBED_BBBD)
	$(EMBED_BBBD) $@ $(BBBD_FILES)

MANJO_CFLAGS = $(CFLAGS) -Ikernel/manjo -Ikernel/manjo/shim

all: $(ISO)

%.o: %.asm
	$(AS) $(ASFLAGS) $< -o $@

kernel/manjo/mjlibc.o: kernel/manjo/mjlibc.c
	$(CC) $(MANJO_CFLAGS) -c $< -o $@

kernel/manjo/mj_platform.o: kernel/manjo/mj_platform.c
	$(CC) $(MANJO_CFLAGS) -c $< -o $@

kernel/manjo/lexer.o: kernel/manjo/lexer.c
	$(CC) $(MANJO_CFLAGS) -c $< -o $@

kernel/manjo/parser.o: kernel/manjo/parser.c
	$(CC) $(MANJO_CFLAGS) -c $< -o $@

kernel/manjo/env.o: kernel/manjo/env.c
	$(CC) $(MANJO_CFLAGS) -c $< -o $@

kernel/manjo/interp.o: kernel/manjo/interp.c
	$(CC) $(MANJO_CFLAGS) -c $< -o $@

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

$(MBR_BIN): boot/mbr.asm
	mkdir -p build
	$(AS) -f bin boot/mbr.asm -o $(MBR_BIN) -DSTAGE2_SECTORS=$(STAGE2_SECTORS)

$(STAGE2_BIN): boot/stage2.asm
	mkdir -p build
	$(AS) -f bin boot/stage2.asm -o $(STAGE2_BIN) -DKERNEL_LBA=$(KERNEL_LBA)

$(BIN2C): tools/bin2c.c
	mkdir -p build
	gcc -O2 -o $(BIN2C) tools/bin2c.c

# Вшиваем скомпилированные mbr.bin/stage2.bin прямо в исходники ядра -
# это и есть та часть, что делает self-install возможным изнутри Live:
# работающему ядру не нужна внешняя файловая система, чтобы знать
# содержимое собственного загрузчика.
$(BOOT_IMAGES_H): $(MBR_BIN) $(STAGE2_BIN) $(BIN2C)
	mkdir -p build
	$(BIN2C) $(MBR_BIN) selfinstall_mbr_bin build/mbr_gen.h.frag
	$(BIN2C) $(STAGE2_BIN) selfinstall_stage2_bin build/stage2_gen.h.frag
	{ \
		echo '// Автоматически сгенерировано Makefile из boot/mbr.asm и boot/stage2.asm.'; \
		echo '// Не редактировать руками - правьте .asm и пересоберите.'; \
		echo '#ifndef BOOT_IMAGES_GENERATED_H'; \
		echo '#define BOOT_IMAGES_GENERATED_H'; \
		echo '#include <stdint.h>'; \
		cat build/mbr_gen.h.frag; \
		cat build/stage2_gen.h.frag; \
		echo '#endif'; \
	} > $(BOOT_IMAGES_H)
	rm -f build/mbr_gen.h.frag build/stage2_gen.h.frag

kernel/selfinstall.o: kernel/selfinstall.c kernel/selfinstall.h $(BOOT_IMAGES_H)
	$(CC) $(CFLAGS) -c kernel/selfinstall.c -o kernel/selfinstall.o

$(KERNEL_BIN): $(OBJS)
	mkdir -p build
	$(LD) -T boot/linker.ld -o $(KERNEL_BIN) $(LDFLAGS) $(OBJS)

$(ISO): $(KERNEL_BIN)
	mkdir -p build/isodir/boot/grub
	cp $(KERNEL_BIN) build/isodir/boot/kernel.bin
	cp build/grub.cfg build/isodir/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) build/isodir

run: $(ISO)
	qemu-system-i386 -device AC97 -cdrom $(ISO)

# Реальный загрузочный диск: LBA0=MBR, LBA1..STAGE2_SECTORS=stage2
# (дополненный нулями до фиксированного размера), дальше подряд - сырые
# байты kernel.bin. Это альтернативный путь сборки диска НА МАШИНЕ СБОРКИ
# (для тестирования в QEMU через -hda); self-install из живого Live-сеанса
# (кнопка Install в GUI) делает то же самое, но изнутри уже запущенной ОС.
$(DISK_IMG): $(MBR_BIN) $(STAGE2_BIN) $(KERNEL_BIN)
	mkdir -p build
	sz=$$(stat -c%s $(STAGE2_BIN)); \
	max=$$(( $(STAGE2_SECTORS) * 512 )); \
	if [ $$sz -gt $$max ]; then \
		echo "ERROR: stage2.bin ($$sz bytes) does not fit in STAGE2_SECTORS budget ($$max bytes) - increase STAGE2_SECTORS in Makefile"; \
		exit 1; \
	fi
	cp $(STAGE2_BIN) build/stage2_padded.bin
	truncate -s $$(( $(STAGE2_SECTORS) * 512 )) build/stage2_padded.bin
	dd if=/dev/zero of=$(DISK_IMG) bs=512 count=$(KERNEL_LBA) status=none
	dd if=$(MBR_BIN) of=$(DISK_IMG) bs=512 count=1 conv=notrunc status=none
	dd if=build/stage2_padded.bin of=$(DISK_IMG) bs=512 seek=1 conv=notrunc status=none
	cat $(KERNEL_BIN) >> $(DISK_IMG)

disk: $(DISK_IMG)

run-disk: $(DISK_IMG)
	qemu-system-i386 -hda $(DISK_IMG) -serial stdio

# Тестовый диск с разделом FAT32 (нужны dosfstools, mtools, python3) и запуск в QEMU.
# Звук PC-speaker в QEMU: добавьте -audiodev <backend>,id=snd0 -machine pcspk-audiodev=snd0
fatdisk:
	sh tools/mkfatdisk.sh build/fat.img

run-fat: $(ISO) fatdisk
	qemu-system-i386 -device AC97 -cdrom $(ISO) -hda build/fat.img

clean:
	rm -f $(OBJS) $(KERNEL_BIN) $(ISO) $(MBR_BIN) $(STAGE2_BIN) $(DISK_IMG) build/stage2_padded.bin
	rm -f $(BIN2C) $(BOOT_IMAGES_H) build/mbr_gen.h.frag build/stage2_gen.h.frag
	rm -f $(EMBED_BBBD) kernel/bbbd_builtin.c
	rm -rf build/isodir

.PHONY: all run disk run-disk fatdisk run-fat clean
