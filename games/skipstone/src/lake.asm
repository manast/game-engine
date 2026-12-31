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
; `tables` has the brightness of each color, in eighths, then 52 rows of 128
; signed ripples. Sky keeps the first 24 colors of the water ramp and stone the
; last 8.
ROWS        equ 52
LAKE_PITCH  equ 128 + 85
FIRST       equ 73                  ; ART_WATER_FIRST
STONE       equ 24 * 8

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
    mov ch, ROWS
    mov dx, [bp+10]
    lds di, [bp+18]
    lfs si, [bp+6]
    mov ax, [bp+12]                 ; the tables start on a paragraph, but
    shr ax, 4                       ; the linker may put other data before
    add ax, [bp+14]                 ; them in the same segment
    mov gs, ax
    mov bp, [bp+16]
    and bp, 127
    add bp, 256
.row:
    les bx, [fs:si]
    add si, 4
    add bx, dx
    movzx bx, byte [es:bx]
    movzx bx, byte [gs:bx]
    movsx ax, byte [gs:bp]
    add bp, 128
    add ax, bx
    cmp bl, STONE
    jae .stone
    cmp ax, STONE
    jb .shade
    sar ax, 15                      ; below 0 it is black, else too bright
    not ax
    and ax, STONE - 1
    jmp .shade
.stone:
    add ax, bx                      ; half the ripple: the columns and faces
    sar ax, 1                       ; have to stay readable
    cmp ax, STONE
    jae .not_dark
    mov ax, STONE
.not_dark:
    cmp ax, 255
    jbe .shade
    mov ax, 255
.shade:
    shr ax, 3
    add al, FIRST
    mov [di], al
    test cl, cl
    jz .once
    mov [di+128], al
.once:
    add di, 4 * LAKE_PITCH
    dec ch
    jnz .row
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
;                 uint32_t __far *places,           [bp+10]
;                 const uint16_t __far *periods,    [bp+14]
;                 uint16_t lead, uint16_t rows)     [bp+18], [bp+20]
GLOBAL move_floor_
move_floor_:
    push bp
    mov bp, sp
    push ds
    push fs
    push si
    push di
    mov dx, [bp+18]
    mov cx, [bp+20]
    lds bx, [bp+6]
    les di, [bp+10]
    lfs si, [bp+14]
.row:
    movzx ebp, word [fs:si]
    add si, 2
    shl ebp, 9
    mov eax, [es:di]
    add eax, ebp
    shl ebp, 7                  ; the period in 1/65536 pixels
    cmp eax, ebp
    jb .inside
    sub eax, ebp
.inside:
    stosd
    shr eax, 16
    sub ax, dx
    jns .placed
    shr ebp, 16
    add ax, bp
.placed:
    mov [bx+6], ax
    add bx, 8
    dec cx
    jnz .row
    pop di
    pop si
    pop fs
    pop ds
    pop bp
    retf
