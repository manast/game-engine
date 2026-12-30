; ============================================================================
; cpu_detect.asm - 386 detection, safe to run on any x86
; ============================================================================

CPU 8086
SECTION _TEXT CLASS=CODE PUBLIC ALIGN=2
USE16

GLOBAL _retro_cpu_is_386
GLOBAL retro_cpu_is_386_

; Returns nonzero on a 386 or newer CPU without executing a 386 instruction.
; In real mode, FLAGS bits 12-15 are fixed high on 8086/186, fixed low on 286,
; and at least one can be set and cleared on 386+.
retro_cpu_is_386_:
_retro_cpu_is_386:
    pushf
    pop ax
    mov cx, ax
    and ax, 0x0FFF
    push ax
    popf
    pushf
    pop ax
    and ax, 0xF000
    cmp ax, 0xF000
    je .cpu_before_386

    mov ax, cx
    or ax, 0xF000
    push ax
    popf
    pushf
    pop ax
    and ax, 0xF000
    jz .cpu_before_386
    mov ax, 1
    jmp .cpu_probe_done

.cpu_before_386:
    xor ax, ax
.cpu_probe_done:
    push cx
    popf
    retf
