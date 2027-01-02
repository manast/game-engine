; Skipstone: one column of the lake

CPU 386
SECTION .text
USE16

; void mirror_pixels(const uint8_t __far * __far *rows,  [bp+6]   52 sky rows
;                    uint16_t column,                    [bp+10]
;                    const uint8_t __far *tables,        [bp+12]
;                    uint16_t x,                         [bp+16]
;                    uint8_t __far *out,                 [bp+18]
;                    uint16_t twice)                     [bp+22]
;
; make_pack.py maps each ripple to a 256-byte shade page. Its high byte
; and the source pixel index form the complete lookup address in GS.
ROWS        equ 52
LAKE_PITCH  equ 128 + 85

%macro MIRROR_COLUMN 1
%assign row 0
%rep ROWS
    les bx, [fs:si + row*4]
    add bx, dx
    mov bl, [es:bx]
    mov bh, [gs:bp + row*128]
    mov al, [gs:bx]
    mov [di + row*4*LAKE_PITCH], al
%if %1
    mov [di + row*4*LAKE_PITCH + 128], al
%endif
%assign row row+1
%endrep
%endmacro

GLOBAL _mirror_pixels
GLOBAL mirror_pixels_
mirror_pixels_:
_mirror_pixels:
    push bp
    mov bp, sp
    push ds
    push fs
    push gs
    push si
    push di
    mov cx, [bp+22]
    mov dx, [bp+10]
    lds di, [bp+18]
    lfs si, [bp+6]
    mov gs, [bp+14]                ; load_block returns a paragraph at offset 0
    mov bp, [bp+16]
    and bp, 127
    test cx, cx
    jz .once
    MIRROR_COLUMN 1
    jmp .done
.once:
    MIRROR_COLUMN 0
.done:
    pop di
    pop si
    pop gs
    pop fs
    pop ds
    pop bp
    retf

; void still_lines(retro_line_t __far *lines,       [bp+6]
;                  uint32_t __far *cells,           [bp+10]
;                  const uint32_t __far *stale,     [bp+14]
;                  const int8_t __far *waves,       [bp+18]
;                  uint16_t start, uint16_t rows)   [bp+22], [bp+24]
GLOBAL still_lines_
still_lines_:
    push bp
    mov bp, sp
    push ds
    push fs
    push gs
    push si
    push di
    mov cx, [bp+24]
    shr cx, 2
    mov dx, [bp+22]
    lds bx, [bp+6]
    les di, [bp+10]
    lfs si, [bp+14]
    lgs bp, [bp+18]
.band:
    mov eax, [fs:si]
    add si, 4
%assign row 0
%rep 4
    stosd
%assign row row+1
%endrep
%assign row 0
%rep 4
    movsx ax, byte [gs:bp+row]
    add ax, dx
    and ax, 511                 ; LAKE_WIDTH - 1
    mov [bx+row*8+6], ax
%assign row row+1
%endrep
    add bp, 4
    add bx, 32
    dec cx
    jnz .band
    pop di
    pop si
    pop gs
    pop fs
    pop ds
    pop bp
    retf

; void move_floor(retro_line_t __far *lines,        [bp+6]
;                 const uint16_t __far *periods,     [bp+10]
;                 uint16_t phase, uint16_t lead,     [bp+14], [bp+16]
;                 uint16_t rows)                     [bp+18]
; A full turn of phase is 128 pixels of camera travel. DX gets the
; integer part of period * phase / 65536. Anchor at screen centre,
; allowing for the VGA lead. Every texture period exceeds 160 + lead.
GLOBAL move_floor_
move_floor_:
    push bp
    mov bp, sp
    push ds
    push si
    push di
    mov si, [bp+14]
    mov cx, [bp+18]
    lds bx, [bp+6]
    les di, [bp+10]
    mov bp, [bp+16]
    add bp, 160
.row:
    mov ax, [es:di]
    mul si
    sub dx, bp
    jns .placed
    add dx, [es:di]
.placed:
    mov [bx+6], dx
    add di, 2
    add bx, 8
    dec cx
    jnz .row
    pop di
    pop si
    pop ds
    pop bp
    retf
