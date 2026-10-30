; boot.asm — Multiboot2 заголовок. Запрашиваем framebuffer через тег.
; Целимся в широко поддерживаемый режим 1024x768x32; GRUB подбирает
; ближайший доступный на видеокарте автоматически, если точного нет.
bits 32

MB2_MAGIC         equ 0xE85250D6
MB2_ARCH          equ 0
MB2_HEADER_LENGTH equ (header_end - header_start)
MB2_CHECKSUM      equ -(MB2_MAGIC + MB2_ARCH + MB2_HEADER_LENGTH)

section .multiboot
align 8
header_start:
    dd MB2_MAGIC
    dd MB2_ARCH
    dd MB2_HEADER_LENGTH
    dd MB2_CHECKSUM

    align 8
    dw 5
    dw 0
    dd 20
    dd 1024
    dd 768
    dd 32
    dd 0

    align 8
    dw 0
    dw 0
    dd 8
header_end:

section .bss
align 16
stack_bottom:
    resb 65536
stack_top:

section .text
global _start
extern kernel_main

_start:
    mov esp, stack_top
    push 0
    popf
    push ebx
    push eax
    call kernel_main
    cli
.hang:
    hlt
    jmp .hang
