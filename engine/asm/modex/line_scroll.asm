; ============================================================================
; Per-line scrolling from RAM (see retro/line_scroll.h)
; ============================================================================
;
; Plane p of a line that starts at source pixel x shows source plane
; (x + p) & 3 from byte (x + p) >> 2. The destination is brought to a dword
; boundary with byte writes, so the 32-bit writes are always aligned.
; ============================================================================

CPU 386
SECTION .text
USE16

LN_ROW          equ 0
LN_PITCH        equ 4
LN_X            equ 6
LN_SIZE         equ 8

GLOBAL _modex_draw_lines
GLOBAL modex_draw_lines_

; void modex_draw_lines(const retro_line_t __far *lines,  [bp+6]
;                       uint16_t rows,                    [bp+10]
;                       uint16_t dest_vram,               [bp+12]
;                       uint16_t stride,                  [bp+14]
;                       uint16_t columns)                 [bp+16]
modex_draw_lines_:
_modex_draw_lines:
    push bp
    mov bp, sp
    sub sp, 10
%define HEAD   word [bp-2]
%define DWORDS word [bp-4]
%define TAIL   word [bp-6]
%define PLANE  word [bp-8]
%define ROWS   word [bp-10]
    push ds
    push fs
    push si
    push di
    cld

    cmp word [bp+10], 0
    je near .done

    mov ax, [bp+12]
    neg ax
    and ax, 3
    mov cx, [bp+16]
    cmp ax, cx
    jbe .head_ok
    mov ax, cx
.head_ok:
    mov HEAD, ax
    sub cx, ax
    mov ax, cx
    and ax, 3
    mov TAIL, ax
    shr cx, 2
    mov DWORDS, cx

    mov ax, 0xA000
    mov es, ax
    mov PLANE, 0
.plane:
    mov cx, PLANE
    mov ax, 0x0102
    shl ah, cl
    mov dx, 0x3C4
    out dx, ax

    lfs bx, [bp+6]
    mov di, [bp+12]
    mov ax, [bp+10]
    mov ROWS, ax
.row:
    mov ax, [fs:bx+LN_X]
    add ax, PLANE
    mov dx, ax
    shr ax, 2
    lds si, [fs:bx+LN_ROW]
    add si, ax
    and dx, 3
    jz .plane_found
    mov ax, [fs:bx+LN_PITCH]
.add_pitch:
    add si, ax
    dec dx
    jnz .add_pitch
.plane_found:
    mov dx, di
    mov cx, HEAD
    rep movsb
    mov cx, DWORDS
    rep movsd
    mov cx, TAIL
    rep movsb
    mov di, dx
    add di, [bp+14]
    add bx, LN_SIZE
    dec ROWS
    jnz .row

    inc PLANE
    cmp PLANE, 4
    jb .plane

    mov dx, 0x3C4
    mov ax, 0x0F02
    out dx, ax
.done:
    pop di
    pop si
    pop fs
    pop ds
    mov sp, bp
    pop bp
    retf
