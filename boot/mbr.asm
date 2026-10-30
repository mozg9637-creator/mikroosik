; mbr.asm - MiniOS Stage 1: первый сектор диска (MBR, 512 байт).
;
; Задача Stage 1 предельно узкая и надёжная: BIOS кладёт нас по адресу
; 0x7C00 в реальном режиме и передаёт в DL номер загрузочного диска.
; Мы читаем Stage 2 (STAGE2_SECTORS секторов сразу после MBR, т.е. LBA
; 1..STAGE2_SECTORS) через расширенное чтение BIOS int 13h AH=42h (LBA,
; а не устаревший CHS) в память по адресу 0x0000:0x8000 и прыгаем туда.
;
; Вся настоящая сложность (VBE, A20, protected mode, разбор ELF, ATA PIO)
; сознательно вынесена в Stage 2 - здесь ей не место, т.к. Stage 1 обязан
; влезть в 510 байт кода + сигнатура 0x55AA.

%ifndef STAGE2_SECTORS
%define STAGE2_SECTORS 64
%endif

[BITS 16]
[ORG 0x7C00]

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    mov [boot_drive], dl

    call serial_init
    mov si, msg_stage1
    call serial_print
    call print_string

    ; Заполняем Disk Address Packet для int13h AH=42h и читаем Stage 2.
    mov word  [dap_count], STAGE2_SECTORS
    mov word  [dap_offset], 0x8000
    mov word  [dap_segment], 0x0000
    mov dword [dap_lba_lo], 1
    mov dword [dap_lba_hi], 0

    mov si, dap_packet
    mov dl, [boot_drive]
    mov ah, 0x42
    int 0x13
    jc disk_error

    mov si, msg_ok
    call serial_print
    call print_string

    jmp 0x0000:0x8000

disk_error:
    mov si, msg_err
    call serial_print
    call print_string
.hang:
    hlt
    jmp .hang

; ---------------------------------------------------------------------
; BIOS-телетайп на экран (виден только пока мы в текстовом режиме, т.е.
; до включения VBE в Stage 2) - для человека у живого экрана.
print_string:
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

; ---------------------------------------------------------------------
; Простой вывод в COM1 (0x3F8) напрямую через порты - работает всегда,
; не зависит от видеорежима. Нужен для реальной диагностики в headless-
; окружениях (QEMU -serial stdio) и для отладки на реальном железе.
serial_init:
    push ax
    push dx
    mov dx, 0x3F9
    xor al, al
    out dx, al
    mov dx, 0x3FB
    mov al, 0x80
    out dx, al
    mov dx, 0x3F8
    mov al, 0x03
    out dx, al
    mov dx, 0x3F9
    xor al, al
    out dx, al
    mov dx, 0x3FB
    mov al, 0x03
    out dx, al
    mov dx, 0x3FA
    mov al, 0xC7
    out dx, al
    mov dx, 0x3FC
    mov al, 0x0B
    out dx, al
    pop dx
    pop ax
    ret

serial_print:
    push ax
    push si
.loop:
    lodsb
    test al, al
    jz .done
    call serial_putc
    jmp .loop
.done:
    pop si
    pop ax
    ret

serial_putc:            ; al = символ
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

boot_drive: db 0

msg_stage1: db 'MiniOS MBR: loading stage2...', 13, 10, 0
msg_ok:     db 'MiniOS MBR: stage2 loaded, jumping', 13, 10, 0
msg_err:    db 'MiniOS MBR: DISK READ ERROR (stage2)', 13, 10, 0

; Disk Address Packet (int13h AH=42h), 16 байт.
align 4
dap_packet:
dap_size:    db 0x10
             db 0
dap_count:   dw 0
dap_offset:  dw 0
dap_segment: dw 0
dap_lba_lo:  dd 0
dap_lba_hi:  dd 0

times 510-($-$$) db 0
dw 0xAA55
