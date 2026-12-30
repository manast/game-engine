; ============================================================================
; Compiled sprite drawing (see retro/compiled_sprite.h)
; ============================================================================
;
; Generated code expects DS = A000h and DI = destination, and changes only DI.
;
; For a sprite at X offset o, destination plane p shows source plane
; (p - o) & 3, one byte further right when p < o.
; ============================================================================

CPU 386
SECTION .text
USE16

VGA_SEQ_INDEX   equ 0x3C4

; retro_compiled_sprite_t
CS_PIXELS       equ 8
CS_STRIDE       equ 12
CS_ROW_BYTES    equ 16

; retro_draw_item_t, whose first eight bytes match
; retro_batch_draw_ram_precise_desc_t
DI_DEST         equ 0
DI_XOFF         equ 2
DI_CLIPPED      equ 3
DI_SPRITE       equ 4
DI_SKIP_COLS    equ 8
DI_COLS         equ 9
DI_SKIP_ROWS    equ 10
DI_ROWS         equ 11
DI_SIZE         equ 12

GLOBAL _modex_draw_list
GLOBAL modex_draw_list_
GLOBAL _modex_batch_draw_compiled_one_plane
GLOBAL modex_batch_draw_compiled_one_plane_

; Run the plane routine of the sprite item at FS:SI.
; In: DX = destination plane, DS = A000h. Clobbers AX, BX, DI, ES.
%macro CALL_COMPILED 0
    mov di, [fs:si+DI_DEST]
    les bx, [fs:si+DI_SPRITE]
    mov ax, dx
    sub al, [fs:si+DI_XOFF]
    adc di, 0                   ; borrow: one byte further right
    and ax, 3
    add bx, ax
    add bx, ax
    mov ax, [es:bx]
    mov [bp-4], ax
    mov [bp-2], es
    call far [bp-4]
%endmacro

; ============================================================================
; void modex_batch_draw_compiled_one_plane(
;     const retro_batch_draw_ram_precise_desc_t __far *descriptors, [bp+6]
;     uint16_t count,                                               [bp+10]
;     uint16_t plane)                                               [bp+12]
;
; src_ram of each descriptor points to a compiled sprite. The caller has
; selected the plane.
; ============================================================================
modex_batch_draw_compiled_one_plane_:
_modex_batch_draw_compiled_one_plane:
    push bp
    mov bp, sp
    sub sp, 4
    push ds
    push fs
    push si
    push di
    cld

    mov cx, [bp+10]
    jcxz .done
    lfs si, [bp+6]
    mov dx, [bp+12]
    mov ax, 0xA000
    mov ds, ax
.next:
    CALL_COMPILED
    add si, 8
    dec cx
    jnz .next
.done:
    pop di
    pop si
    pop fs
    pop ds
    mov sp, bp
    pop bp
    retf

; ============================================================================
; void modex_draw_list(const retro_draw_item_t __far *items, [bp+6]
;                      uint16_t count)                       [bp+10]
; ============================================================================
modex_draw_list_:
_modex_draw_list:
    push bp
    mov bp, sp
    sub sp, 6                   ; [bp-4] far entry, [bp-6] row skip in source
    push ds
    push fs
    push gs
    push si
    push di
    cld

    cmp word [bp+10], 0
    je near .done
    xor dx, dx                  ; DX = destination plane
.plane:
    push dx
    mov cx, dx
    mov ax, 0x0102
    shl ah, cl
    mov dx, VGA_SEQ_INDEX
    out dx, ax
    pop dx

    lfs si, [bp+6]
    mov cx, [bp+10]
    mov ax, 0xA000
    mov ds, ax
.item:
    cmp byte [fs:si+DI_CLIPPED], 0
    jne .clipped
    CALL_COMPILED
.item_done:
    add si, DI_SIZE
    dec cx
    jnz .item
    inc dx
    cmp dx, 4
    jb .plane

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
.done:
    pop di
    pop si
    pop gs
    pop fs
    pop ds
    mov sp, bp
    pop bp
    retf

; Part of a sprite, from its pixels: single byte writes, so it is also the
; safe path where a wide write would straddle offset FFFFh.
.clipped:
    push cx
    push dx
    mov di, [fs:si+DI_DEST]
    les bx, [fs:si+DI_SPRITE]
    mov al, dl
    sub al, [fs:si+DI_XOFF]
    adc di, 0
    and al, 3                   ; AL = source plane
    mov cl, [es:bx+CS_ROW_BYTES]
    mul cl
    mov dx, ax                  ; start of that plane in a row
    mov al, cl
    xor ah, ah
    shl ax, 2                   ; source row pitch
    push word [es:bx+CS_STRIDE]
    movzx cx, byte [fs:si+DI_SKIP_ROWS]
    push ax
    push dx
    mul cx
    pop dx
    add dx, ax
    pop ax
    movzx cx, byte [fs:si+DI_SKIP_COLS]
    add dx, cx
    movzx cx, byte [fs:si+DI_COLS]
    sub ax, cx
    mov [bp-6], ax              ; source: next row
    lgs bx, [es:bx+CS_PIXELS]
    add bx, dx                  ; GS:BX = first pixel
    pop dx
    sub dx, cx                  ; destination: next row
    mov ch, [fs:si+DI_ROWS]
.clip_row:
    push cx
.clip_col:
    mov al, [gs:bx]
    inc bx
    test al, al
    jz .clip_skip
    mov [di], al
.clip_skip:
    inc di
    dec cl
    jnz .clip_col
    pop cx
    add bx, [bp-6]
    add di, dx
    dec ch
    jnz .clip_row
    pop dx
    pop cx
    jmp .item_done
