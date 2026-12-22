
BITS 32

section .multiboot
align 4
    dd 0x1BADB002
    dd 0x00000003
    dd -(0x1BADB002 + 0x00000003)

section .text.boot

extern kernel_main
extern __bss_start
extern __bss_end

global start

start:
    cli
    cld

    ; Preserve Multiboot arguments
    mov esi, eax
    mov edx, ebx

    ; Clear BSS
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb

    ; Initialize stack
    mov esp, stack_top

    ; kernel_main(magic, addr)
    push edx
    push esi
    call kernel_main

.halt:
    cli
    hlt
    jmp .halt

section .bss
align 16
stack_bottom:
    resb 16384
stack_top:
