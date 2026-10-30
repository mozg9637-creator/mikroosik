bits 32
global idt_flush
global irq0, irq1, irq2, irq3, irq4, irq5, irq6, irq7
global irq8, irq9, irq10, irq11, irq12, irq13, irq14, irq15
global isr0, isr1, isr2, isr3, isr4, isr5, isr6, isr7
global isr8, isr9, isr10, isr11, isr12, isr13, isr14, isr15
global isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23
global isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
extern irq_handler_dispatch
extern isr_handler_dispatch

idt_flush:
    mov eax, [esp+4]
    lidt [eax]
    ret

%macro IRQ_STUB 2
irq%1:
    pusha
    push dword %2
    call irq_handler_dispatch
    add esp, 4
    popa
    iret
%endmacro

IRQ_STUB 0, 0
IRQ_STUB 1, 1
IRQ_STUB 2, 2
IRQ_STUB 3, 3
IRQ_STUB 4, 4
IRQ_STUB 5, 5
IRQ_STUB 6, 6
IRQ_STUB 7, 7
IRQ_STUB 8, 8
IRQ_STUB 9, 9
IRQ_STUB 10, 10
IRQ_STUB 11, 11
IRQ_STUB 12, 12
IRQ_STUB 13, 13
IRQ_STUB 14, 14
IRQ_STUB 15, 15

; --- Обработчики исключений процессора (векторы 0-31) ---
; Для BSOD/панели восстановления: на этих векторах CPU сам вызывает
; прерывание при делении на ноль, обращении по плохому адресу и т.п.
; Часть векторов (8,10,11,12,13,14,17) аппаратно кладёт в стек код ошибки -
; для остальных мы кладём фиктивный 0, чтобы кадр стека был одинаковым.

%macro ISR_NOERR 1
isr%1:
    push dword 0
    push dword %1
    jmp isr_common_stub
%endmacro

%macro ISR_ERR 1
isr%1:
    push dword %1
    jmp isr_common_stub
%endmacro

isr_common_stub:
    pusha
    mov eax, [esp+32]      ; номер вектора (положен последним перед pusha)
    mov ebx, [esp+36]      ; код ошибки (свой или фиктивный)
    push ebx
    push eax
    call isr_handler_dispatch
    add esp, 8
    popa
    add esp, 8
    iret

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR   8
ISR_NOERR 9
ISR_ERR   10
ISR_ERR   11
ISR_ERR   12
ISR_ERR   13
ISR_ERR   14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR   17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_NOERR 21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_NOERR 29
ISR_NOERR 30
ISR_NOERR 31
