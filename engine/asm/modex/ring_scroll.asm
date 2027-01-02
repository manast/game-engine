; ============================================================================
; Ring-buffer hardware scroll (see retro/ring_scroll.h)
; ============================================================================
;
; Latch copies move one byte at a time on purpose: a wider read would leave
; only its last byte in the VGA latches. MOV pairs beat MOVSB on 386 and 486.
; ============================================================================

CPU 386
SECTION .text
USE16

%include "draw_list.inc"

%include "ring_layout.inc"

EXTERN modex_draw_clipped
GLOBAL _modex_ring_copy_cells
GLOBAL modex_ring_copy_cells_
GLOBAL _modex_ring_copy_columns
GLOBAL modex_ring_copy_columns_
GLOBAL _modex_ring_upload_column
GLOBAL modex_ring_upload_column_
GLOBAL _modex_ring_start
GLOBAL modex_ring_start_
GLOBAL _modex_ring_pan
GLOBAL modex_ring_pan_

; One row of a cell: four bytes, sixteen pixels.
%macro CELL_ROW 0
    mov al, [si]
    mov [di], al
    mov al, [si+1]
    mov [di+1], al
    mov al, [si+2]
    mov [di+2], al
    mov al, [si+3]
    mov [di+3], al
%endmacro

; void modex_ring_copy_cells(const uint32_t __far *dirty,  [bp+6]
;                            uint16_t bands,               [bp+10]
;                            uint16_t dest,                [bp+12]
;                            uint16_t src,                 [bp+14]
;                            uint16_t stride)              [bp+16]
modex_ring_copy_cells_:
_modex_ring_copy_cells:
    push bp
    mov bp, sp
    push ds
    push fs
    push si
    push di
    cmp word [bp+10], 0
    je near .done
    lfs bx, [bp+6]
    mov ax, 0xA000
    mov ds, ax
    mov dx, [bp+16]             ; DX = stride
.band:
    mov ecx, [fs:bx]
    test ecx, ecx
    jz near .next_band
    push bx
    mov di, [bp+12]
    mov si, [bp+14]
    mov bx, dx
    shl bx, 2
    sub bx, 4                   ; BX = back to the next cell
.cell:
    shr ecx, 1
    jnc .skip
    CELL_ROW
    add si, dx
    add di, dx
    CELL_ROW
    add si, dx
    add di, dx
    CELL_ROW
    add si, dx
    add di, dx
    CELL_ROW
    add si, dx
    add di, dx
    sub si, bx
    sub di, bx
    test ecx, ecx
    jnz .cell
    jmp .band_done
.skip:
    add si, 4
    add di, 4
    jmp .cell
.band_done:
    pop bx
.next_band:
    add bx, 4
    mov ax, dx
    shl ax, 2
    add [bp+12], ax
    add [bp+14], ax
    dec word [bp+10]
    jnz near .band
.done:
    pop di
    pop si
    pop fs
    pop ds
    pop bp
    retf

; Mark or clear cells for the bands of a shape.
; void modex_ring_mark(uint32_t __far *bands,           [bp+6]
;                      const uint16_t __far *masks,     [bp+10]
;                      uint16_t count,                  [bp+14]
;                      uint16_t shift)                  [bp+16]
%macro SHAPE_LOOP 1
    push bp
    mov bp, sp
    push ds
    push si
    push di
    les di, [bp+6]
    lds si, [bp+10]
    mov dx, [bp+14]
    mov cx, [bp+16]
%%band:
    movzx eax, word [si]
    add si, 4
    shl eax, cl
%if %1
    and eax, (1 << (RING_STRIDE / 4)) - 1
    or [es:di], eax
%else
    not eax
    and [es:di], eax
%endif
    add di, 4
    dec dx
    jnz %%band
    pop di
    pop si
    pop ds
    pop bp
    retf
%endmacro

GLOBAL modex_ring_mark_
GLOBAL modex_ring_unmark_
modex_ring_mark_:
    SHAPE_LOOP 1
modex_ring_unmark_:
    SHAPE_LOOP 0

; void modex_ring_copy_columns(uint16_t dest,     [bp+6]
;                              uint16_t src,      [bp+8]
;                              uint16_t columns,  [bp+10]
;                              uint16_t rows,     [bp+12]
;                              uint16_t stride)   [bp+14]
modex_ring_copy_columns_:
_modex_ring_copy_columns:
    push bp
    mov bp, sp
    push ds
    push si
    push di
    mov ax, 0xA000
    mov ds, ax
    mov dx, [bp+14]
.column:
    mov si, [bp+8]
    mov di, [bp+6]
    mov cx, [bp+12]
.row:
    mov al, [si]
    mov [di], al
    add si, dx
    add di, dx
    dec cx
    jnz .row
    inc word [bp+6]
    inc word [bp+8]
    dec word [bp+10]
    jnz .column
    pop di
    pop si
    pop ds
    pop bp
    retf

; void modex_ring_upload_column(
;     const uint8_t __far * __far *row_table,  [bp+6]
;     uint16_t rows,                           [bp+10]
;     uint16_t source_column,                  [bp+12]
;     uint16_t plane_pitch,                    [bp+14]
;     uint16_t dest,                           [bp+16]
;     uint16_t stride,                         [bp+18]
;     uint16_t plane,                          [bp+20]
;     uint16_t planes)                         [bp+22]
modex_ring_upload_column_:
_modex_ring_upload_column:
    push bp
    mov bp, sp
    push ds
    push fs
    push si
    push di
    mov ax, 0xA000
    mov ds, ax
    mov cx, [bp+20]
    mov ax, [bp+14]
    mul cx
    add [bp+12], ax             ; the first plane to upload
    mov bx, 0x0102              ; BX = Map Mask word
    shl bh, cl
.plane:
    mov ax, bx
    mov dx, 0x3C4
    out dx, ax
    push bx
    mov bx, [bp+10]             ; height
    mov si, [bp+12]             ; source offset within each row
    mov di, [bp+16]
    mov dx, [bp+18]
    push bp
    lfs bp, [bp+6]              ; FS:BP = row table, DS:DI = VRAM
    cmp dx, RING_STRIDE
    jne .variable
    cmp bx, RG_MAX_ROWS
    ja .variable
    shl bx, 1
    jmp word [cs:bx+.height]

    ; A different stride needs one destination add per row. Keep the
    ; row table offsets constant within each group, then handle the tail.
.variable:
    mov cx, bx
    cmp cx, 8
    jb .tail
.group:
%assign r 0
%rep 8
    les bx, [fs:bp + r*4]
    mov al, [es:bx + si]
    mov [di], al
    add di, dx
%assign r r+1
%endrep
    add bp, 8*4
    sub cx, 8
    cmp cx, 8
    jae .group
.tail:
    test cx, cx
    jz .rows0
.row:
    les bx, [fs:bp]
    mov al, [es:bx + si]
    mov [di], al
    add di, dx
    add bp, 4
    dec cx
    jnz .row
    jmp .rows0

    ; The master column is off screen. Writing it bottom-up lets every
    ; height enter the same unrolled code at its last row and fall through
    ; to row zero. Use labels because displacement encodings vary in size.
.height:
%assign r 0
%rep RG_MAX_ROWS+1
    dw .rows%+r
%assign r r+1
%endrep
%assign r RG_MAX_ROWS
%rep RG_MAX_ROWS
.rows%+r:
%assign r r-1
    les bx, [fs:bp + r*4]
    mov al, [es:bx + si]
    mov [di + r*RING_STRIDE], al
%endrep
%undef r
.rows0:
    pop bp
    mov ax, [bp+14]
    add [bp+12], ax             ; same column, next plane
    pop bx
    shl bh, 1
    dec word [bp+22]
    jnz .plane
    mov dx, 0x3C4
    mov ax, 0x0F02
    out dx, ax
    pop di
    pop si
    pop fs
    pop ds
    pop bp
    retf

; void modex_ring_latch_mode(uint16_t on)
GLOBAL _modex_ring_latch_mode
GLOBAL modex_ring_latch_mode_
modex_ring_latch_mode_:
_modex_ring_latch_mode:
    push bp
    mov bp, sp
    mov dx, 0x3CE
    mov ax, 0x4005              ; 256-color shift, Write Mode 0
    or ah, [bp+6]
    out dx, ax
    mov dx, 0x3C4
    mov ax, 0x0F02
    out dx, ax
    pop bp
    retf

; void modex_ring_start(uint16_t start)
;
; Queues the start address outside the retrace. The next retrace latches it.
modex_ring_start_:
_modex_ring_start:
    push bp
    mov bp, sp
    mov dx, 0x3DA
.leave_retrace:
    in al, dx
    test al, 8
    jnz .leave_retrace

    pushf
    cli
    mov bx, [bp+6]
    mov dx, 0x3D4
    mov al, 0x0C
    mov ah, bh
    out dx, ax
    mov al, 0x0D
    mov ah, bl
    out dx, ax
    popf
    pop bp
    retf

; void modex_ring_pan(uint16_t pan)
;
; Sets the fine scroll. Call it when the retrace has started.
modex_ring_pan_:
_modex_ring_pan:
    push bp
    mov bp, sp
    pushf
    cli
    mov dx, 0x3DA
    in al, dx                   ; reset the attribute flip-flop
    mov dx, 0x3C0
    mov al, 0x33                ; pel panning, palette access on
    out dx, al
    mov al, [bp+6]
    add al, al                  ; 256-color modes pan in half pixels
    out dx, al
    popf
    pop bp
    retf

; ============================================================================
; int retro_ring_add(retro_ring_t *ring,                              [bp+6]
;                    const retro_compiled_sprite_t __far *sprite,     [bp+10]
;                    int16_t x,                                       [bp+14]
;                    int16_t y)                                       [bp+16]
;
; Clips a sprite, links it into the draw list and marks the cells it covers.
; ============================================================================

; retro_ring_t
RG_PAGE         equ 10
RG_LIST         equ 30
RG_LEFT         equ 42
RG_DIRTY_AT     equ 44
RG_CLIP_TOP     equ 46
RG_CLIP_BOTTOM  equ 48

GLOBAL _retro_ring_add
GLOBAL retro_ring_add_
; Cells from a first byte column to the right edge, and up to a last column.
FIRST_CELLS:
%assign n 0
%rep RING_STRIDE
    dd 0x1FFFFF & (0xFFFFFFFF << (n >> 2))
%assign n n+1
%endrep
LAST_CELLS:
%assign n 0
%rep RING_STRIDE
    dd (2 << (n >> 2)) - 1
%assign n n+1
%endrep

; A shaped sprite or part already has a dirty mask. Compile a second
; entry that skips the rectangle walk entirely, sharing the same clipping
; and 64 KiB seam checks. The rare clipped path may mark extra cells.
%macro RING_ADD 1
    push bp
    mov bp, sp
    push ds
    push fs
    push si
    push di
    lds si, [bp+6]
    lfs bx, [bp+10]

    ; Completely visible sprites take the short way.
    mov dx, [bp+16]             ; DX = y
    cmp dx, [si+RG_CLIP_TOP]
    jl near add_clipped
    movzx cx, byte [fs:bx+CS_HEIGHT]
    add cx, dx
    cmp cx, [si+RG_CLIP_BOTTOM]
    jg near add_clipped
    xor eax, eax
    mov ax, [bp+14]
    add ax, [si+RG_LEFT]        ; from the left margin of the page
    js near add_clipped
    mov di, ax
    and di, 3                   ; DI = x offset
    shr ax, 2                   ; EAX = first column
    movzx ecx, byte [fs:bx+CS_ROW_BYTES]
    add cx, ax
    cmp di, 1                   ; an x offset spills into one more
    sbb cx, 0                   ; ECX = last column
    cmp cx, RING_STRIDE
    jae near add_clipped
    cmp word [si+RG_PAGE], 0xFFFF - RG_MAX_ROWS * RING_STRIDE
    ja near .near_end
.safe:
    mov bp, [si+RG_LIST+DL_COUNT]
    cmp bp, [si+RG_LIST+DL_CAPACITY]
    jae near .full
    inc bp
    mov [si+RG_LIST+DL_COUNT], bp

%if %1
    mov ecx, [cs:LAST_CELLS+ecx*4]
    and ecx, [cs:FIRST_CELLS+eax*4]
    push bx
    movzx bp, byte [fs:bx+CS_HEIGHT]
    add bp, dx
    dec bp
    shr bp, 2
    mov bx, dx
    shr bx, 2
    sub bp, bx                  ; BP = bands - 1
    shl bx, 2
    add bx, [si+RG_DIRTY_AT]
.mark:
    or [bx], ecx
    add bx, 4
    dec bp
    jns .mark
    pop bx
%endif

    imul dx, dx, RING_STRIDE
    add dx, ax
    add dx, [si+RG_PAGE]        ; DX = destination
    mov cx, [si+RG_LIST+DL_PITCH]
    mov es, [si+RG_LIST+DL_SEGMENT]
    mov ax, di
    mov di, [si+RG_LIST+DL_NEXT]
    add word [si+RG_LIST+DL_NEXT], LK_SIZE
    mov si, ax
    LINK_SPRITE
    mov ax, 1
.return:
    pop di
    pop si
    pop fs
    pop ds
    pop bp
    retf
.full:
    xor ax, ax
    jmp .return

; Vertical drift often places FFFFh in the middle of a page. An entire
; sprite above or below the seam is safe. For a sprite spanning the seam
; only the row containing address zero can have a straddling store. AX..CX
; include the possible one-byte spill of an unaligned plane.
.near_end:
    push cx
    imul cx, dx, RING_STRIDE
    add cx, [si+RG_PAGE]
    jc .same_side
    neg cx                       ; bytes until address zero
    push ax
    movzx ax, byte [fs:bx+CS_HEIGHT]
    imul ax, ax, RING_STRIDE
    cmp ax, cx
    pop ax
    jbe .same_side
    push ax
    push dx
    mov ax, cx
    xor dx, dx
    mov cx, RING_STRIDE
    div cx                       ; DX = first wrapped byte within the row
    mov cx, dx
    pop dx
    pop ax
    cmp cx, ax
    jbe .same_side
    pop si                       ; saved last column
    cmp cx, si
    mov cx, si
    mov si, [bp+6]               ; DS still addresses the ring
    jbe add_clipped
    jmp .safe
.same_side:
    pop cx
    jmp .safe

%endmacro

retro_ring_add_:
_retro_ring_add:
    RING_ADD 1

GLOBAL _retro_ring_add_part
GLOBAL retro_ring_add_part_
retro_ring_add_part_:
_retro_ring_add_part:
    RING_ADD 0

; The general way: clips, and draws byte by byte from the pixels when some of
; the sprite is hidden or a wide write could straddle FFFFh.
; In: the stack frame of retro_ring_add, DS:SI = ring, FS:BX = sprite.
add_clipped:
    sub sp, 6
%define SKIP_ROWS byte [bp-10]
%define SKIP_COLS byte [bp-9]
%define COLUMN    word [bp-12]
%define COLS      word [bp-14]
    movzx di, byte [fs:bx+CS_ROW_BYTES] ; DI = columns to draw
    movzx cx, byte [fs:bx+CS_HEIGHT]    ; CX = rows to draw
    xor bx, bx                  ; BL = clipped, BH = x offset
    mov [bp-10], bx
    mov dx, [bp+16]             ; DX = y

    mov ax, [si+RG_CLIP_TOP]
    sub ax, dx
    jle .top_ok
    mov SKIP_ROWS, al
    sub cx, ax
    add dx, ax
    inc bx
.top_ok:
    mov ax, [si+RG_CLIP_BOTTOM]
    sub ax, dx
    cmp cx, ax
    jle .bottom_ok
    mov cx, ax
    mov bl, 1
.bottom_ok:
    test cx, cx
    jle near .invisible

    ; x counts from the left margin of the page from here on.
    mov ax, [bp+14]
    add ax, [si+RG_LEFT]
    mov bh, al
    and bh, 3
    sar ax, 2
    jns .left_ok
    add di, ax
    neg al
    mov SKIP_COLS, al
    xor ax, ax
    mov bl, 1
.left_ok:
    mov COLUMN, ax
    neg ax                      ; room to the right of it, less one byte
    add ax, RING_STRIDE - 1     ; when an x offset spills into the next
    cmp bh, 1
    adc ax, 0
    cmp di, ax
    jle .right_ok
    mov di, ax
    mov bl, 1
.right_ok:
    test di, di
    jle near .invisible
    mov COLS, di

    mov ax, [si+RG_LIST+DL_COUNT]
    cmp ax, [si+RG_LIST+DL_CAPACITY]
    jae near .invisible
    inc word [si+RG_LIST+DL_COUNT]
    mov es, [si+RG_LIST+DL_SEGMENT]

    ; One record keeps the details and all four chains link to it.
    push si
    push dx
    push cx
    push ax
    imul ax, dx, RING_STRIDE
    add ax, [si+RG_PAGE]
    add ax, COLUMN              ; AX = destination
    mov di, [si+RG_LIST+DL_NEXT]
    add word [si+RG_LIST+DL_NEXT], LK_SIZE
    mov cx, [si+RG_LIST+DL_PITCH]
    pop dx
    imul dx, dx, CR_SIZE
    add dx, [si+RG_LIST+DL_FIRST]
    mov si, cx
    shl si, 2
    add dx, si                  ; DX = record
%rep 4
    mov [es:di+LK_DEST], dx
    mov word [es:di+LK_CODE], modex_draw_clipped
    mov word [es:di+LK_SEGMENT], seg modex_draw_clipped
    add di, cx
%endrep
    mov di, dx
    mov [es:di+CR_DEST], ax
    mov eax, [bp+10]
    mov [es:di+CR_SPRITE], eax
    mov [es:di+CR_XOFF], bh
    mov ax, [bp-10]
    mov [es:di+CR_SKIP_COLS], ah
    mov [es:di+CR_SKIP_ROWS], al
    mov al, byte COLS
    mov [es:di+CR_COLS], al
    pop cx
    pop dx
    pop si
    mov [es:di+CR_ROWS], cl


    add cx, dx
    dec cx
    shr cx, 2
    shr dx, 2
    sub cx, dx
    mov di, cx                  ; DI = bands - 1

    ; EAX = one bit per 16-pixel cell from the first to the last column
    mov cx, COLUMN
    mov ax, cx
    add ax, COLS
    cmp bh, 1
    cmc
    adc ax, -1
    shr ax, 2
    xchg ax, cx                 ; CL = last cell, AX = first column
    mov ebx, -2
    shl ebx, cl
    mov cx, ax
    shr cx, 2
    mov eax, -1
    shl eax, cl
    not ebx
    and eax, ebx

    shl dx, 2
    mov si, [si+RG_DIRTY_AT]
    add si, dx
.mark:
    or [si], eax
    add si, 4
    dec di
    jns .mark

    mov ax, 1
.return:
    add sp, 6
    pop di
    pop si
    pop fs
    pop ds
    pop bp
    retf
.invisible:
    xor ax, ax
    jmp .return

; Whole page handoff. Keep the 16-bit indices and one read per write
; even where the source crosses FFFFh. The caller selects Write Mode 1.
GLOBAL modex_ring_copy_span_
modex_ring_copy_span_:
    push bp
    mov bp, sp
    push ds
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    mov di, [bp+6]
    mov si, [bp+8]
    mov cx, [bp+10]
    cld
    rep movsb
    pop ds
    pop bp
    retf

; Vertical drift. SI and DI wrap at 64K, always on a four-byte boundary.
; VGA latches require a separate read before each destination byte.
GLOBAL modex_ring_copy_row_
modex_ring_copy_row_:
    push bp
    mov bp, sp
    push ds
    mov ax, 0xA000
    mov ds, ax
    mov si, [bp+8]
    mov di, [bp+6]
%rep RING_STRIDE / 4
    CELL_ROW
    add si, 4
    add di, 4
%endrep
    pop ds
    pop bp
    retf

; One row from pre-planar 8x8 tiles, four register changes total.
; Word stores are even at the wrap. Tile offsets fit in the source segment.
GLOBAL modex_ring_upload_tiles8_
modex_ring_upload_tiles8_:
    push bp
    mov bp, sp
    push fs
    push ds
    lfs bx, [bp+6]
    lds si, [bp+10]
    mov ax, 0xA000
    mov es, ax
    mov dx, 0x3C4
    mov ax, 0102h
    mov cx, si
.plane:
    out dx, ax
    mov di, [bp+14]
%assign at 0
%rep RING_STRIDE / 2
    mov si, [fs:bx+at]
    add si, cx
    movsw
%assign at at+2
%endrep
    add cx, 2
    shl ah, 1
    cmp ah, 16
    jne .plane
    mov ah, 0Fh
    out dx, ax
    pop ds
    pop fs
    pop bp
    retf
