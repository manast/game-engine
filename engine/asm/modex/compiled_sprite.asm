; ============================================================================
; Compiled sprite drawing (see retro/compiled_sprite.h)
; ============================================================================
;
; Generated code expects DS = A000h and DI = destination, changes only DI, and
; ends with POP DI and RETF.
; ============================================================================

CPU 386
SECTION .text
USE16

%include "draw_list.inc"

VGA_SEQ_INDEX   equ 0x3C4

GLOBAL _retro_draw_list_add
GLOBAL retro_draw_list_add_
GLOBAL _modex_draw_list
GLOBAL modex_draw_list_
GLOBAL _modex_batch_draw_compiled_one_plane
GLOBAL modex_batch_draw_compiled_one_plane_
GLOBAL modex_draw_clipped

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
    push ds
    push fs
    push si
    push di

    mov cx, [bp+10]
    jcxz .done
    lfs si, [bp+6]
    mov dx, [bp+12]
    mov ax, 0xA000
    mov ds, ax
.next:
    push cs                     ; the sprite pops DI and returns to .drawn
    push word .drawn
    push di
    mov di, [fs:si]
    les bx, [fs:si+4]
    mov ax, dx
    sub al, [fs:si+2]
    adc di, 0                   ; borrow: one byte further right
    and ax, 3
    add bx, ax
    add bx, ax
    push es
    push word [es:bx+CS_ENTRY]
    retf
.drawn:
    add si, 8
    dec cx
    jnz .next
.done:
    pop di
    pop si
    pop fs
    pop ds
    pop bp
    retf

; ============================================================================
; int retro_draw_list_add(retro_draw_list_t *list,                  [bp+6]
;                         const retro_compiled_sprite_t __far *,    [bp+10]
;                         uint16_t dest_vram,                       [bp+14]
;                         uint16_t x_offset)                        [bp+16]
; ============================================================================
retro_draw_list_add_:
_retro_draw_list_add:
    push bp
    mov bp, sp
    push ds
    push fs
    push si
    push di
    lds bx, [bp+6]
    mov di, [bx+DL_COUNT]
    xor ax, ax
    cmp di, [bx+DL_CAPACITY]
    jae near .full
    inc word [bx+DL_COUNT]
    mov di, [bx+DL_NEXT]
    add word [bx+DL_NEXT], LK_SIZE
    mov cx, [bx+DL_PITCH]
    mov es, [bx+DL_SEGMENT]
    lfs bx, [bp+10]
    mov dx, [bp+14]
    mov si, [bp+16]
    LINK_SPRITE
    mov ax, 1
.full:
    pop di
    pop si
    pop fs
    pop ds
    pop bp
    retf

; ============================================================================
; void modex_draw_list(const retro_draw_list_t *list)               [bp+6]
;
; Runs the four chains with SS:SP as the link pointer. Compiled sprites leave
; everything but DI alone, so the state lives in registers:
;   AX = Map Mask word, BX = chain pitch, CX and GS = the real stack,
;   DX = sequencer port, SI = chain, FS = list segment, BP = plane
; ============================================================================
modex_draw_list_:
_modex_draw_list:
    push bp
    mov bp, sp
    push ds
    push fs
    push gs
    push si
    push di
    cld

    lds bx, [bp+6]
    mov cx, [bx+DL_COUNT]
    jcxz .empty
    mov di, [bx+DL_NEXT]
    mov si, [bx+DL_FIRST]
    mov ax, [bx+DL_SEGMENT]
    mov bx, [bx+DL_PITCH]
    mov fs, ax
%rep 4                          ; end every chain with .plane_done
    mov word [fs:di+LK_CODE], .plane_done
    mov [fs:di+LK_SEGMENT], cs
    add di, bx
%endrep

    mov ax, 0xA000
    mov ds, ax
    mov ax, ss
    mov gs, ax
    mov cx, sp
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0102
    xor bp, bp
.plane:
    out dx, ax
    push fs
    pop ss                      ; no interrupt until SP is loaded too
    mov sp, si
    pop di
    retf
.plane_done:
    add si, bx
    add ah, ah
    inc bp
    cmp bp, 4
    jb .plane

    push gs
    pop ss
    mov sp, cx
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
.empty:
    pop di
    pop si
    pop gs
    pop fs
    pop ds
    pop bp
    retf

; ----------------------------------------------------------------------------
; Part of a sprite, from its pixels: single byte writes, so it is also the
; safe path where a wide write would straddle offset FFFFh.
; In: SS:DI = clip record, BP = destination plane, DS = A000h.
; Links to the next sprite like compiled code and keeps all but DI.
; ----------------------------------------------------------------------------
%macro COPY_PIXEL 1
    mov al, [gs:bx+%1]
    test al, al
    jz %%clear
    mov [di+%1], al
%%clear:
%endmacro

modex_draw_clipped:
    pusha
    push es
    push gs
    mov si, di                  ; SS:SI = record
    mov di, [ss:si+CR_DEST]
    les bx, [ss:si+CR_SPRITE]
    mov ax, bp
    sub al, [ss:si+CR_XOFF]
    adc di, 0
    and al, 3                   ; AL = source plane
    mov cl, [es:bx+CS_ROW_BYTES]
    mul cl
    mov dx, ax                  ; start of that plane in a row
    mov bp, [es:bx+CS_STRIDE]
    xor ch, ch
    shl cx, 2                   ; source row pitch
    movzx ax, byte [ss:si+CR_SKIP_ROWS]
    imul ax, cx
    add dx, ax
    movzx ax, byte [ss:si+CR_SKIP_COLS]
    add dx, ax
    movzx ax, byte [ss:si+CR_COLS]
    sub bp, ax                  ; BP = destination: next row
    sub cx, ax                  ; CX = source: next row
    mov ah, [ss:si+CR_ROWS]     ; AH = rows, AL = columns
    lgs bx, [es:bx+CS_PIXELS]
    add bx, dx                  ; GS:BX = first pixel
    mov dh, al
    cmp al, 2                   ; letters at the edge are narrow: no inner loop
    jb .narrow1
    je .narrow2
    cmp al, 3
    je .narrow3
.row:
    mov dl, dh
    sub dl, 4
    jb .last
.four:
%assign n 0
%rep 4
    COPY_PIXEL n
%assign n n+1
%endrep
    add bx, 4
    add di, 4
    sub dl, 4
    jae .four
.last:
    add dl, 4
    jz .row_done
.column:
    COPY_PIXEL 0
    inc bx
    inc di
    dec dl
    jnz .column
.row_done:
    add bx, cx
    add di, bp
    dec ah
    jnz .row
.done:
    pop gs
    pop es
    popa
    pop di
    retf

; One to three columns. CX and BP become whole rows.
%macro NARROW_ROWS 1
    add cx, %1
    add bp, %1
%%row:
%assign n 0
%rep %1
    COPY_PIXEL n
%assign n n+1
%endrep
    add bx, cx
    add di, bp
    dec ah
    jnz %%row
    jmp .done
%endmacro

.narrow1:
    NARROW_ROWS 1
.narrow2:
    NARROW_ROWS 2
.narrow3:
    NARROW_ROWS 3
