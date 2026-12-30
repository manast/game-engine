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
