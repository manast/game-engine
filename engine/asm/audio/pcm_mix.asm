; ============================================================================
; Sample mixing for retro/pcm_stream.h
; ============================================================================

CPU 386
SECTION .text
USE16

PCM_CENTERS equ 0x2A2A2A2A          ; RETRO_PCM_CENTER in every byte

; void retro_pcm_fill(uint8_t __far *dest,  [bp+6]
;                     uint8_t value,        [bp+10]
;                     uint16_t bytes)       [bp+12]
GLOBAL _retro_pcm_fill
GLOBAL retro_pcm_fill_
retro_pcm_fill_:
_retro_pcm_fill:
    push bp
    mov bp, sp
    push di
    les di, [bp+6]
    mov al, [bp+10]
    mov ah, al
    mov cx, ax
    shl eax, 16
    mov ax, cx
    mov cx, [bp+12]
    shr cx, 2
    cld
    rep stosd
    pop di
    pop bp
    retf

; void retro_pcm_add(uint8_t __far *dest,           [bp+6]
;                    const uint8_t __far *samples,  [bp+10]
;                    uint16_t bytes)                [bp+14]
;
; The sums of all bytes stay within 0 to 255, so no carry leaves a byte.
GLOBAL _retro_pcm_add
GLOBAL retro_pcm_add_
retro_pcm_add_:
_retro_pcm_add:
    push bp
    mov bp, sp
    push ds
    push si
    push di
    mov cx, [bp+14]
    shr cx, 2
    jz .done
    les di, [bp+6]
    lds si, [bp+10]
.next:
    mov eax, [si]
    add si, 4
    sub eax, PCM_CENTERS
    add [es:di], eax
    add di, 4
    dec cx
    jnz .next
.done:
    pop di
    pop si
    pop ds
    pop bp
    retf
