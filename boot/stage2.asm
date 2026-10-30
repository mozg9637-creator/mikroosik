; stage2.asm - MiniOS Stage 2 (без GRUB).
;
; Загружается Stage 1 по фиксированному адресу 0x0000:0x8000, и должна
; полностью подготовить окружение под запуск kernel_main() ровно так же,
; как это делает GRUB для multiboot2-ядра:
;
;   1. (реальный режим) Найти и включить настоящий VBE/VESA-видеорежим
;      1024x768x32 с линейным framebuffer'ом, с fallback на 800x600x32,
;      перебором реально доступных режимов через BIOS - без угадывания
;      "магических" номеров режимов.
;   2. (реальный режим) Получить карту памяти через BIOS int15h EAX=E820h.
;   3. Включить линию A20 (быстрый метод через порт 0x92).
;   4. Загрузить GDT и переключиться в 32-битный protected mode.
;   5. (protected mode) Разобрать ELF32-заголовок kernel.bin, читая его
;      напрямую с диска через ATA PIO (primary master, тот же метод, что
;      и kernel/ata.c), и скопировать каждый PT_LOAD-сегмент по его
;      настоящему физическому адресу (p_paddr), с зануленным "хвостом"
;      .bss (p_memsz - p_filesz).
;   6. Собрать в памяти настоящую multiboot2-структуру (framebuffer-tag +
;      memory-map-tag + end-tag) и передать управление в точку входа ELF
;      (e_entry) с eax=0x36D76289 и ebx=указатель на эту структуру - это
;      ТОЧНО тот же контракт, который ожидает boot.asm/_start, так что
;      kernel_main() не отличает нас от GRUB.
;
; Везде, где возможно, прогресс дублируется в COM1 (0x3F8) - это видно
; в headless-эмуляторах (qemu -serial stdio) и помогает при реальной
; отладке на живом железе, где нет under debugger'а.

%ifndef KERNEL_LBA
%define KERNEL_LBA 65
%endif

VBE_TARGET_W   equ 1024
VBE_TARGET_H   equ 768
VBE_TARGET_BPP equ 32
FALLBACK_W     equ 800
FALLBACK_H     equ 600

MB2_MAGIC equ 0x36D76289

[BITS 16]
[ORG 0x8000]

stage2_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    mov si, msg_stage2
    call serial_print16
    call print_string16

    call detect_memory_e820

    mov cx, VBE_TARGET_W
    mov dx, VBE_TARGET_H
    mov bl, VBE_TARGET_BPP
    call vbe_set_mode
    jnc .vbe_ok

    mov si, msg_vbe_fallback
    call serial_print16
    call print_string16
    mov cx, FALLBACK_W
    mov dx, FALLBACK_H
    mov bl, VBE_TARGET_BPP
    call vbe_set_mode
    jc vbe_fatal
.vbe_ok:
    mov si, msg_vbe_ok
    call serial_print16

    call enable_a20

    cli
    lgdt [gdt_descriptor]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp CODE_SEL:pm_start

vbe_fatal:
    mov si, msg_vbe_err
    call serial_print16
    call print_string16
.hang:
    hlt
    jmp .hang

; =======================================================================
; Реальный режим: вспомогательные процедуры
; =======================================================================

print_string16:
    push ax
    push si
    mov ah, 0x0E
.loop:
    lodsb
    test al, al
    jz .done
    int 0x10
    jmp .loop
.done:
    pop si
    pop ax
    ret

serial_print16:
    push ax
    push si
.loop:
    lodsb
    test al, al
    jz .done
    call serial_putc16
    jmp .loop
.done:
    pop si
    pop ax
    ret

serial_putc16:
    push ax
    push dx
.wait:
    mov dx, 0x3FD
    in al, dx
    test al, 0x20
    jz .wait
    pop dx
    pop ax
    push dx
    mov dx, 0x3F8
    out dx, al
    pop dx
    ret

; --- A20 (быстрый метод через порт 0x92; для древнего железа этого может
; не хватить, но на QEMU и подавляющем большинстве реальных машин с 1995+
; работает) ---
enable_a20:
    in al, 0x92
    or al, 2
    out 0x92, al
    ret

; --- Карта памяти BIOS int15h EAX=E820h. Заполняет mmap_entries/mmap_count.
; Формат каждой 24-байтной записи (base:8,length:8,type:4,ext_attrs:4)
; совпадает байт-в-байт с mb2_mmap_entry_t из kernel/multiboot2.h - copy
; as-is, без переформатирования. ---
detect_memory_e820:
    pusha
    push es
    xor ax, ax
    mov es, ax
    mov dword [mmap_count], 0
    xor ebx, ebx
    mov di, mmap_entries
.loop:
    mov eax, 0xE820
    mov edx, 0x534D4150
    mov ecx, 24
    int 0x15
    jc .done
    cmp eax, 0x534D4150
    jne .done
    inc dword [mmap_count]
    add di, 24
    cmp dword [mmap_count], 32
    jae .done
    test ebx, ebx
    jnz .loop
.done:
    pop es
    popa
    ret

; --- Найти и включить VBE-режим cx=ширина, dx=высота, bl=bpp.
; CF=0 и заполнены fb_* при успехе, CF=1 при неудаче. ---
vbe_set_mode:
    pusha
    mov [target_w], cx
    mov [target_h], dx
    mov [target_bpp], bl

    push es
    xor ax, ax
    mov es, ax
    mov di, vbe_info_block
    mov dword [es:di], 0x32454256   ; 'VBE2' - просим расширенный блок VBE2.0
    mov ax, 0x4F00
    int 0x10
    cmp ax, 0x004F
    jne .fail_pop_es

    mov ax, [es:vbe_info_block+0x0E]   ; смещение VideoModePtr
    mov [mode_list_off], ax
    mov ax, [es:vbe_info_block+0x10]   ; сегмент VideoModePtr
    mov [mode_list_seg], ax
    pop es

.scan_modes:
    mov bx, [mode_list_seg]
    mov es, bx
    mov si, [mode_list_off]
    mov cx, [es:si]
    add word [mode_list_off], 2
    cmp cx, 0xFFFF
    je .not_found

    push cx
    xor ax, ax
    mov es, ax
    mov di, mode_info_block
    mov ax, 0x4F01
    int 0x10
    pop cx
    cmp ax, 0x004F
    jne .scan_modes

    mov ax, [mode_info_block+0x12]     ; XResolution
    cmp ax, [target_w]
    jne .scan_modes
    mov ax, [mode_info_block+0x14]     ; YResolution
    cmp ax, [target_h]
    jne .scan_modes
    mov al, [mode_info_block+0x19]     ; BitsPerPixel
    cmp al, [target_bpp]
    jne .scan_modes
    mov ax, [mode_info_block+0x00]     ; ModeAttributes
    test ax, 0x0001                    ; поддерживается железом
    jz .scan_modes
    test ax, 0x0080                    ; доступен линейный framebuffer
    jz .scan_modes

    mov bx, cx
    or bx, 0x4000                      ; бит 14 = использовать LFB
    mov ax, 0x4F02
    int 0x10
    cmp ax, 0x004F
    jne .not_found

    mov eax, [mode_info_block+0x28]    ; PhysBasePtr
    mov [fb_addr_lo], eax
    movzx eax, word [mode_info_block+0x10]  ; BytesPerScanLine
    mov [fb_pitch], eax
    movzx eax, word [mode_info_block+0x12]
    mov [fb_width], eax
    movzx eax, word [mode_info_block+0x14]
    mov [fb_height], eax
    mov al, [mode_info_block+0x19]
    mov [fb_bpp], al

    clc
    jmp .done

.fail_pop_es:
    pop es
.not_found:
    stc
.done:
    popa
    ret

; =======================================================================
; GDT - плоская модель (base=0, limit=4GB) для кода и данных
; =======================================================================
align 8
gdt_start:
    dq 0
gdt_code:
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 10011010b
    db 11001111b
    db 0x00
gdt_data:
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 10010010b
    db 11001111b
    db 0x00
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start

CODE_SEL equ gdt_code - gdt_start
DATA_SEL equ gdt_data - gdt_start

; =======================================================================
; Protected mode (32-бит)
; =======================================================================
[BITS 32]
pm_start:
    mov ax, DATA_SEL
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x9F000
    cld

    mov si, msg_pm32
    call serial_print32

    call build_mb2_info
    call load_kernel_elf

    mov si, msg_jump
    call serial_print32

    mov ebx, mb2_info_start
    mov eax, MB2_MAGIC
    jmp dword [kernel_entry]

; --- serial_print32: esi = указатель на ASCIIZ-строку ---
serial_print32:
    pushad
.loop:
    lodsb
    test al, al
    jz .done
    push edx
.wait:
    mov dx, 0x3FD
    in al, dx
    test al, 0x20
    jz .wait
    pop edx
    mov al, [esi-1]
    mov dx, 0x3F8
    out dx, al
    jmp .loop
.done:
    popad
    ret

; --- fatal_fill_red: заливает весь экран красным и виснет. Единственный
; доступный способ сообщить о фатальной ошибке после включения LFB - текст
; в этот момент уже некуда выводить (BIOS-телетайп больше не работает вне
; текстового режима), а COM1-лог не увидит человек у живого экрана. ---
fatal_fill_red:
    mov si, msg_fatal
    call serial_print32
    xor esi, esi
.row_loop:
    cmp esi, [fb_height]
    jge .hang
    mov eax, esi
    mov ebx, [fb_pitch]
    mul ebx
    add eax, [fb_addr_lo]
    mov edi, eax
    mov ecx, [fb_width]
    mov eax, 0x00FF0000
    rep stosd
    inc esi
    jmp .row_loop
.hang:
    hlt
    jmp .hang

; --- ata_pio_read_sectors: читает ecx секторов начиная с LBA eax в буфер
; по физическому адресу edi (primary master, тот же метод, что и
; kernel/ata.c::ata_read_sector - PIO polling, без DMA). ---
ata_pio_read_sectors:
    pushad
    mov ebx, eax
.next_sector:
    test ecx, ecx
    jz .done

    mov dx, 0x1F7
.wait_bsy:
    in al, dx
    test al, 0x80
    jnz .wait_bsy

    mov dx, 0x1F6
    mov eax, ebx
    shr eax, 24
    and al, 0x0F
    or al, 0xE0
    out dx, al

    mov dx, 0x1F2
    mov al, 1
    out dx, al

    mov dx, 0x1F3
    mov al, bl
    out dx, al

    mov dx, 0x1F4
    mov eax, ebx
    shr eax, 8
    out dx, al

    mov dx, 0x1F5
    mov eax, ebx
    shr eax, 16
    out dx, al

    mov dx, 0x1F7
    mov al, 0x20            ; READ SECTORS
    out dx, al

.wait_drq:
    in al, dx
    test al, 0x01
    jnz .ata_error
    test al, 0x80
    jnz .wait_drq
    test al, 0x08
    jz .wait_drq

    mov dx, 0x1F0
    push ecx
    mov ecx, 256
    rep insw
    pop ecx

    inc ebx
    dec ecx
    jmp .next_sector

.ata_error:
    popad
    stc
    ret
.done:
    popad
    clc
    ret

; --- load_kernel_elf: читает и разбирает ELF32 kernel.bin с LBA
; KERNEL_LBA, копирует все PT_LOAD-сегменты по их p_paddr, зануляет
; .bss-хвост, сохраняет e_entry в [kernel_entry]. ---
load_kernel_elf:
    pushad

    mov eax, KERNEL_LBA
    mov ecx, 1
    mov edi, kernel_ehdr_buf
    call ata_pio_read_sectors
    jc .fatal

    cmp dword [kernel_ehdr_buf], 0x464C457F   ; 0x7F 'E' 'L' 'F'
    jne .fatal

    mov eax, [kernel_ehdr_buf+24]             ; e_entry
    mov [kernel_entry], eax
    mov eax, [kernel_ehdr_buf+28]             ; e_phoff
    mov [phoff], eax
    movzx eax, word [kernel_ehdr_buf+42]      ; e_phentsize
    mov [phentsize], eax
    movzx eax, word [kernel_ehdr_buf+44]      ; e_phnum
    mov [phnum], eax

    mov si, msg_elf_ok
    call serial_print32

    xor ebp, ebp                              ; ebp = индекс сегмента i
.phdr_loop:
    cmp ebp, [phnum]
    jge .ok

    mov eax, ebp
    mov ebx, [phentsize]
    mul ebx
    add eax, [phoff]
    add eax, kernel_ehdr_buf
    mov esi, eax                              ; esi = указатель на Phdr[i]

    cmp dword [esi+0], 1                      ; p_type == PT_LOAD ?
    jne .next

    mov eax, [esi+4]                          ; p_offset (кратно 4096 по
    xor edx, edx                              ; linker.ld -> и 512 тоже)
    mov ecx, 512
    div ecx
    add eax, KERNEL_LBA                       ; eax = исходный LBA сегмента

    mov edi, [esi+12]                         ; p_paddr
    mov [cur_dest], edi
    mov ecx, [esi+16]                         ; p_filesz
    mov [cur_filesz], ecx
    add ecx, 511
    shr ecx, 9                                ; секторов = ceil(filesz/512)

    push esi
    call ata_pio_read_sectors
    pop esi
    jc .fatal

    mov edi, [cur_dest]
    add edi, [cur_filesz]
    mov eax, [esi+20]                         ; p_memsz
    sub eax, [cur_filesz]
    mov ecx, eax
    xor eax, eax
    rep stosb                                 ; зануляем .bss-хвост

.next:
    inc ebp
    jmp .phdr_loop

.ok:
    mov si, msg_segs_ok
    call serial_print32
    popad
    ret

.fatal:
    call fatal_fill_red

; --- build_mb2_info: собирает multiboot2 info в mb2_info_start ---
build_mb2_info:
    pushad
    mov edi, mb2_info_start
    mov ebp, edi
    add edi, 8                                ; header (total_size,reserved) - патчим позже

    ; framebuffer tag (type 8, size 32)
    mov dword [edi+0], 8
    mov dword [edi+4], 32
    mov eax, [fb_addr_lo]
    mov [edi+8], eax
    mov dword [edi+12], 0
    mov eax, [fb_pitch]
    mov [edi+16], eax
    mov eax, [fb_width]
    mov [edi+20], eax
    mov eax, [fb_height]
    mov [edi+24], eax
    movzx eax, byte [fb_bpp]
    mov [edi+28], al
    mov byte [edi+29], 1                      ; framebuffer_type = 1 (RGB)
    mov word [edi+30], 0
    add edi, 32

    ; memory map tag (type 6)
    mov esi, edi                              ; esi = начало mmap-тега (патчим size)
    mov dword [edi+0], 6
    mov dword [edi+8], 24                     ; entry_size
    mov dword [edi+12], 0                     ; entry_version
    add edi, 16

    mov ecx, [mmap_count]
    imul ecx, ecx, 24
    xor edx, edx
    mov ebx, mmap_entries
.copy_loop:
    cmp edx, ecx
    jge .copy_done
    mov al, [ebx+edx]
    mov [edi+edx], al
    inc edx
    jmp .copy_loop
.copy_done:
    add edi, ecx
    lea eax, [ecx+16]
    mov [esi+4], eax                          ; патчим size mmap-тега

    ; end tag (type 0, size 8)
    mov dword [edi+0], 0
    mov dword [edi+4], 8
    add edi, 8

    mov eax, edi
    sub eax, ebp
    mov [ebp], eax                            ; патчим total_size

    popad
    ret

; =======================================================================
; Данные (реальный и защищённый режим используют одни и те же линейные
; адреса, т.к. страничная адресация выключена, а сегмент кода/данных в
; GDT покрывает 0..4GB, поэтому метки корректны в обоих режимах)
; =======================================================================

msg_stage2:       db 'MiniOS stage2: real mode init', 13, 10, 0
msg_vbe_ok:       db 'MiniOS stage2: VBE mode set OK', 13, 10, 0
msg_vbe_fallback: db 'MiniOS stage2: 1024x768x32 unavailable, trying 800x600x32', 13, 10, 0
msg_vbe_err:      db 'MiniOS stage2: FATAL no usable VBE mode found', 13, 10, 0
msg_pm32:         db 'MiniOS stage2: entered 32-bit protected mode', 10, 0
msg_elf_ok:       db 'MiniOS stage2: kernel ELF header OK', 10, 0
msg_segs_ok:      db 'MiniOS stage2: all PT_LOAD segments copied', 10, 0
msg_jump:         db 'MiniOS stage2: jumping to kernel_main via multiboot2', 10, 0
msg_fatal:        db 'MiniOS stage2: FATAL disk/ELF error loading kernel', 10, 0

target_w:    dw 0
target_h:    dw 0
target_bpp:  db 0
mode_list_off: dw 0
mode_list_seg: dw 0

fb_addr_lo: dd 0
fb_pitch:   dd 0
fb_width:   dd 0
fb_height:  dd 0
fb_bpp:     db 0

mmap_count: dd 0

kernel_entry: dd 0
phoff:        dd 0
phentsize:    dd 0
phnum:        dd 0
cur_dest:     dd 0
cur_filesz:   dd 0

align 16
vbe_info_block:  times 512 db 0
mode_info_block: times 256 db 0
kernel_ehdr_buf: times 512 db 0
mmap_entries:    times 768 db 0
mb2_info_start:  times 1024 db 0
