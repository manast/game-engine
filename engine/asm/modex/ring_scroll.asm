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

GLOBAL _modex_ring_copy_cells
GLOBAL modex_ring_copy_cells_
GLOBAL _modex_ring_copy_columns
GLOBAL modex_ring_copy_columns_
GLOBAL _modex_ring_upload_column
GLOBAL modex_ring_upload_column_
GLOBAL _modex_ring_show
GLOBAL modex_ring_show_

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
;     uint16_t stride)                         [bp+18]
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
    mov bx, 0x0102              ; BX = Map Mask word
.plane:
    mov ax, bx
    mov dx, 0x3C4
    out dx, ax
    push bx
    lfs si, [bp+6]
    mov di, [bp+16]
    mov cx, [bp+10]
    mov dx, [bp+12]
.row:
    les bx, [fs:si]
    add bx, dx
    mov al, [es:bx]
    mov [di], al
    add di, [bp+18]
    add si, 4
    dec cx
    jnz .row
    mov ax, [bp+14]
    add [bp+12], ax             ; same column, next plane
    pop bx
    shl bh, 1
    cmp bh, 16
    jb .plane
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

; void modex_ring_show(uint16_t start, uint16_t pan)
;
; Queues the start address outside the retrace, waits for the retrace that
; latches it, then sets the fine scroll for the same frame.
modex_ring_show_:
_modex_ring_show:
    push bp
    mov bp, sp
    mov dx, 0x3DA
.leave_retrace:
    in al, dx
    test al, 8
    jnz .leave_retrace

    cli
    mov bx, [bp+6]
    mov dx, 0x3D4
    mov al, 0x0C
    mov ah, bh
    out dx, ax
    mov al, 0x0D
    mov ah, bl
    out dx, ax
    sti

    mov dx, 0x3DA
.wait_retrace:
    in al, dx
    test al, 8
    jz .wait_retrace

    ; Reading 3DAh has reset the attribute flip-flop.
    cli
    in al, dx
    mov dx, 0x3C0
    mov al, 0x33                ; pel panning, palette access on
    out dx, al
    mov al, [bp+8]
    add al, al                  ; 256-color modes pan in half pixels
    out dx, al
    sti
    pop bp
    retf

; ============================================================================
; int retro_ring_add(retro_ring_t *ring,                              [bp+6]
;                    const retro_compiled_sprite_t __far *sprite,     [bp+10]
;                    int16_t x,                                       [bp+14]
;                    int16_t y)                                       [bp+16]
;
; Clips a sprite, appends it to the draw list and marks the cells it covers.
; ============================================================================

; retro_ring_t
RG_BACKED       equ 6
RG_HIDDEN       equ 8
RG_PAN          equ 9
RG_PAGE         equ 10
RG_ITEMS        equ 30
RG_CAPACITY     equ 34
RG_COUNT        equ 36
RG_CLIP_TOP     equ 38
RG_CLIP_BOTTOM  equ 40
RG_DIRTY        equ 42
RG_DIRTY_SIZE   equ 200         ; per page
RING_STRIDE     equ 84

GLOBAL _retro_ring_add
GLOBAL retro_ring_add_
retro_ring_add_:
_retro_ring_add:
    push bp
    mov bp, sp
    sub sp, 6
%define SKIP_ROWS byte [bp-2]
%define SKIP_COLS byte [bp-1]
%define COLUMN    word [bp-4]
%define COLS      word [bp-6]
    push ds
    push si
    push di

    lds si, [bp+6]
    les bx, [bp+10]
    movzx di, byte [es:bx+16]   ; DI = columns to draw
    movzx cx, byte [es:bx+17]   ; CX = rows to draw
    xor bx, bx                  ; BL = clipped, BH = x offset
    mov [bp-2], bx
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
    movzx ax, byte [si+RG_PAN]
    add ax, [bp+14]
    add ax, 4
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

    mov ax, [si+RG_COUNT]
    cmp ax, [si+RG_CAPACITY]
    jae near .invisible
    inc word [si+RG_COUNT]
    imul ax, ax, 12
    les di, [si+RG_ITEMS]
    add di, ax                  ; ES:DI = new list item

    imul ax, dx, RING_STRIDE
    add ax, [si+RG_PAGE]
    add ax, COLUMN
    mov [es:di], ax
    push dx                     ; past FFFFh wide writes are not safe
    imul dx, cx, RING_STRIDE
    add dx, ax
    pop dx
    jnc .no_wrap
    mov bl, 1
.no_wrap:
    mov [es:di+2], bh
    mov [es:di+3], bl
    mov eax, [bp+10]
    mov [es:di+4], eax
    test bl, bl
    jz .item_done
    mov ax, [bp-2]
    mov [es:di+8], ah           ; skip_cols
    mov [es:di+10], al          ; skip_rows
    mov al, byte COLS
    mov [es:di+9], al
    mov [es:di+11], cl
.item_done:

    movzx ax, byte [si+RG_BACKED]
    cmp dx, ax
    jge .visible
    add cx, dx
    cmp cx, ax
    jle .end_ok
    mov cx, ax
.end_ok:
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
    add si, dx
    mov bx, [bp+6]
    cmp byte [bx+RG_HIDDEN], 0
    je .page_found
    add si, RG_DIRTY_SIZE
.page_found:
.mark:
    or [si+RG_DIRTY], eax
    add si, 4
    dec di
    jns .mark

.visible:
    mov ax, 1
.return:
    pop di
    pop si
    pop ds
    mov sp, bp
    pop bp
    retf
.invisible:
    xor ax, ax
    jmp .return
