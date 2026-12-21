section .text
align 4
    dd 0x1BADB002          ; magic
    dd 0x00000003          ; flags: align + meminfo (no VBE)
    dd -(0x1BADB002 + 0x03) ; checksum

    extern kernel_main
    global start
start:
    mov esp, stack_top
    push ebx               ; multiboot info pointer (unused)
    call kernel_main
    cli
    hlt

section .bss
    resb 16384
stack_top: