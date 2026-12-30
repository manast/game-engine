; ============================================================================
; Mode X Tile Blitter - Simple 16x16 aligned tile copy
; ============================================================================
; Uses Write Mode 1 for VRAM-to-VRAM copy via latches
; Source: packed tiles in VRAM cache (4 bytes/row, 64 bytes total)
; Dest: screen buffer with configurable stride
; ============================================================================

CPU 386
SECTION .text
USE16

; VGA register constants
VGA_SEQ_INDEX   equ 0x3C4
VGA_SEQ_DATA    equ 0x3C5
VGA_GC_INDEX    equ 0x3CE
VGA_GC_DATA     equ 0x3CF
VGA_MAP_MASK    equ 0x02
VGA_GC_MODE     equ 0x05
MODEX_VISIBLE_BYTES equ 80

; ============================================================================
; MACROS for tile copying - reduces code repetition
; ============================================================================

; Copy one tile row (4 bytes via movsb) and advance DI by stride
; MUST use movsb - movsw breaks Write Mode 1 latch behavior (verified by testing)
%macro COPY_TILE_ROW 1          ; %1 = register containing (stride - 4)
    movsb
    movsb
    movsb
    movsb
    add di, %1
%endmacro

; Copy last tile row (4 bytes) without stride adjustment
%macro COPY_TILE_ROW_LAST 0
    movsb
    movsb
    movsb
    movsb
%endmacro

; Copy all 16 rows of a tile (15 with stride + 1 final)
%macro COPY_TILE_16_ROWS 1      ; %1 = register containing (stride - 4)
%rep 15
    COPY_TILE_ROW %1
%endrep
    COPY_TILE_ROW_LAST
%endmacro

; Copy an interleaved tile where both source and destination use the stride.
%macro COPY_INTERLEAVED_TILE_ROW 1
    movsb
    movsb
    movsb
    movsb
    add si, %1
    add di, %1
%endmacro

%macro COPY_INTERLEAVED_TILE_16_ROWS 1
%rep 15
    COPY_INTERLEAVED_TILE_ROW %1
%endrep
    movsb
    movsb
    movsb
    movsb
%endmacro

GLOBAL _modex_blit_tile
GLOBAL modex_blit_tile_
GLOBAL _modex_blit_row
GLOBAL modex_blit_row_
GLOBAL _modex_blit_column
GLOBAL modex_blit_column_
GLOBAL _modex_blit_row_interleaved
GLOBAL modex_blit_row_interleaved_
GLOBAL _modex_blit_column_interleaved
GLOBAL modex_blit_column_interleaved_
GLOBAL _modex_blit_tile_interleaved_no_mode
GLOBAL modex_blit_tile_interleaved_no_mode_
GLOBAL _modex_blit_row_interleaved_no_mode
GLOBAL modex_blit_row_interleaved_no_mode_
GLOBAL _modex_blit_column_interleaved_no_mode
GLOBAL modex_blit_column_interleaved_no_mode_
GLOBAL _modex_batch_copy_tiles_packed_no_mode
GLOBAL modex_batch_copy_tiles_packed_no_mode_
GLOBAL _modex_batch_copy_tiles_interleaved_no_mode
GLOBAL modex_batch_copy_tiles_interleaved_no_mode_
GLOBAL _modex_band_shift_batch
GLOBAL modex_band_shift_batch_
GLOBAL _modex_band_stream_edges_batch
GLOBAL modex_band_stream_edges_batch_

; ============================================================================
; void modex_band_shift_batch(descs far*, count, screen_stride)
;
; Descriptor (6 bytes): base_offset, rows, signed amount.
; Positive amounts move pixels left; negative amounts move pixels right.
; All descriptors execute in one Write Mode 1 session.
; ============================================================================
modex_band_shift_batch_:
_modex_band_shift_batch:
    push bp
    mov bp, sp
    sub sp, 12                  ; remaining, desc seg/off, rows, delta, bytes
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov ax, [bp+10]
    mov [bp-2], ax
    test ax, ax
    jz near .band_shift_done

    lds bx, [bp+6]
    mov [bp-4], ds
    mov [bp-6], bx

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax

    mov ax, 0xA000
    mov es, ax

.band_shift_desc:
    mov ds, [bp-4]
    mov bx, [bp-6]
    mov di, [bx]
    mov cx, [bx+2]
    mov [bp-8], cx
    mov ax, [bx+4]
    add word [bp-6], 6

    test ax, ax
    jz near .band_shift_next
    js .band_shift_right

    mov si, di
    add si, ax
    mov cx, MODEX_VISIBLE_BYTES
    sub cx, ax
    mov [bp-12], cx
    mov bx, [bp+12]
    sub bx, cx
    mov [bp-10], bx
    mov ax, 0xA000
    mov ds, ax
    cld

.band_shift_left_row:
    mov cx, [bp-12]
    rep movsb
    add si, [bp-10]
    add di, [bp-10]
    dec word [bp-8]
    jnz .band_shift_left_row
    jmp short .band_shift_next

.band_shift_right:
    neg ax
    mov cx, MODEX_VISIBLE_BYTES
    sub cx, ax
    mov [bp-12], cx
    add di, MODEX_VISIBLE_BYTES - 1
    mov si, di
    sub si, ax
    mov bx, [bp+12]
    add bx, cx
    mov [bp-10], bx
    mov ax, 0xA000
    mov ds, ax
    std

.band_shift_right_row:
    mov cx, [bp-12]
    rep movsb
    add si, [bp-10]
    add di, [bp-10]
    dec word [bp-8]
    jnz .band_shift_right_row
    cld

.band_shift_next:
    dec word [bp-2]
    jnz near .band_shift_desc

    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
    out dx, ax

.band_shift_done:
    cld
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf

; ============================================================================
; void modex_band_stream_edges_batch(descs far*, count, screen_stride)
;
; Descriptor (6 bytes): destination, packed-tile source column, rows.
; All descriptors execute in one Write Mode 1 session.
; ============================================================================
modex_band_stream_edges_batch_:
_modex_band_stream_edges_batch:
    push bp
    mov bp, sp
    sub sp, 8                   ; remaining, desc seg/off, dest row advance
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov ax, [bp+10]
    mov [bp-2], ax
    test ax, ax
    jz near .band_stream_done

    lds bx, [bp+6]
    mov [bp-4], ds
    mov [bp-6], bx
    mov ax, [bp+12]
    dec ax
    mov [bp-8], ax

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax

    mov ax, 0xA000
    mov es, ax
    cld

.band_stream_desc:
    mov ds, [bp-4]
    mov bx, [bp-6]
    mov di, [bx]
    mov si, [bx+2]
    mov cx, [bx+4]
    add word [bp-6], 6
    mov ax, 0xA000
    mov ds, ax

.band_stream_row:
    movsb
    add si, 3
    add di, [bp-8]
    loop .band_stream_row

    dec word [bp-2]
    jnz .band_stream_desc

    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
    out dx, ax

.band_stream_done:
    cld
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf

; ============================================================================
; void modex_blit_tile(uint16_t dest, uint16_t src, uint16_t stride)
;
; Copies a 16x16 tile from VRAM cache to screen using Write Mode 1.
; Source tiles are packed (stride=4), destination uses screen stride.
;
; Parameters (Watcom large model):
;   [bp+6]  = dest offset in VRAM
;   [bp+8]  = src offset in VRAM (tile cache)
;   [bp+10] = destination stride (bytes per scanline)
; ============================================================================
modex_blit_tile_:
_modex_blit_tile:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    
    ; DS = ES = A000h (VGA segment)
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; Load parameters
    mov di, [bp+6]          ; DI = destination
    mov si, [bp+8]          ; SI = source (packed tile)
    mov bx, [bp+10]         ; BX = dest stride
    sub bx, 4               ; BX = stride adjustment (stride - 4 bytes copied)
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    mov dx, VGA_SEQ_DATA
    mov al, 0x0F
    out dx, al
    
    ; Set Write Mode 1 (bit 6 must be 1 for 256-color mode)
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x41            ; Write Mode 1 + bit 6
    out dx, al
    
    ; Copy 16 rows, 4 bytes each (Write Mode 1: movsb fills latches and copies)
    COPY_TILE_16_ROWS bx
    
    ; Restore Write Mode 0 (keep bit 6)
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x40            ; Write Mode 0 + bit 6
    out dx, al
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_blit_row(uint16_t dest, uint16_t __far *tile_offsets,
;                     uint16_t num_tiles, uint16_t stride)
;
; Blits a horizontal row of tiles. Each tile is 4 bytes wide (16 pixels).
;
; Parameters (Watcom large model, stack-based):
;   [bp+6]  = dest offset in VRAM
;   [bp+8]  = tile_offsets array offset
;   [bp+10] = tile_offsets array segment
;   [bp+12] = num_tiles
;   [bp+14] = destination stride
; ============================================================================
modex_blit_row_:
_modex_blit_row:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; Store stride adjustment (stride - 4) for tile copy
    mov ax, [bp+14]
    sub ax, 4
    push ax                 ; [bp-14] = stride - 4
    
    ; Compute delta to reset DI after each tile: -(15*stride)
    ; After macro: DI = original + 15*stride + 4
    ; We want: DI = original + 4 (next tile)
    ; So delta = -15*stride
    mov ax, [bp+14]         ; stride
    mov bx, ax
    shl ax, 4               ; stride * 16
    sub ax, bx              ; stride * 15
    neg ax                  ; -15 * stride
    push ax                 ; [bp-16] = delta_di
    
    ; Store array segment
    mov ax, [bp+10]
    push ax                 ; [bp-18] = array segment
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    mov dx, VGA_SEQ_DATA
    mov al, 0x0F
    out dx, al
    
    ; Set Write Mode 1
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x41
    out dx, al
    
    ; DS = ES = VGA segment (keep it this way throughout)
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; CX = num_tiles (loop counter)
    mov cx, [bp+12]
    ; DI = dest (advances by 4 per tile)
    mov di, [bp+6]
    ; AX = array offset (advances by 2 per tile)
    mov ax, [bp+8]
    ; DX = stride - 4 (keep in register for entire loop)
    mov dx, [bp-14]
    
.row_loop:
    ; Load tile offset from array using ES override
    ; (array is in a different segment, temporarily use ES)
    push es
    mov es, [bp-18]         ; ES = array segment
    mov bx, ax              ; BX = array index
    mov si, [es:bx]         ; SI = tile_offsets[i]
    pop es                  ; ES = VGA again
    add ax, 2               ; Advance array pointer
    
    ; Copy 16 rows × 4 bytes (DX = stride - 4)
    COPY_TILE_16_ROWS dx
    
    ; Advance to next tile: DI += delta_di (resets DI and moves right by 4)
    add di, [bp-16]
    
    dec cx
    jnz near .row_loop
    
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x40
    out dx, al
    
    add sp, 6               ; Clean up locals ([bp-14], [bp-16], [bp-18])
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_blit_column(uint16_t dest, uint16_t __far *tile_offsets,
;                        uint16_t num_tiles, uint16_t stride)
;
; Blits a vertical column of tiles. Each tile is 16 rows tall.
;
; Parameters (Watcom large model, stack-based):
;   [bp+6]  = dest offset in VRAM
;   [bp+8]  = tile_offsets array offset
;   [bp+10] = tile_offsets array segment
;   [bp+12] = num_tiles
;   [bp+14] = destination stride
; ============================================================================
modex_blit_column_:
_modex_blit_column:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; Calculate stride × 16 for advancing to next tile row
    mov ax, [bp+14]
    mov bx, ax
    shl ax, 4               ; stride × 16
    push ax                 ; [bp-14] = stride × 16
    
    ; stride - 4 for row adjustment
    sub bx, 4
    push bx                 ; [bp-16] = stride - 4
    
    ; Store array segment
    mov ax, [bp+10]
    push ax                 ; [bp-18] = array segment
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    mov dx, VGA_SEQ_DATA
    mov al, 0x0F
    out dx, al
    
    ; Set Write Mode 1
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x41
    out dx, al
    
    ; DS = ES = VGA segment (keep it this way throughout)
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; CX = num_tiles
    mov cx, [bp+12]
    ; DI = dest (starting position)
    mov di, [bp+6]
    ; AX = array offset (advances by 2 per tile)
    mov ax, [bp+8]
    ; DX = stride - 4 (keep in register for entire loop)
    mov dx, [bp-16]
    
.col_loop:
    ; Load tile offset from array using ES override
    push es
    mov es, [bp-18]         ; ES = array segment
    mov bx, ax              ; BX = array index
    mov si, [es:bx]         ; SI = tile_offsets[i]
    pop es                  ; ES = VGA again
    add ax, 2               ; Advance array pointer
    
    ; Copy 16 rows × 4 bytes (DX = stride - 4)
    COPY_TILE_16_ROWS dx
    
    ; Advance to next tile: DI += (stride - 4)
    ; After macro: DI = original + 15*stride + 4
    ; Adding (stride - 4) gives: original + 16*stride = next tile vertically
    add di, [bp-16]
    
    dec cx
    jnz near .col_loop
    
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x40
    out dx, al
    
    add sp, 6               ; Clean up locals
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf

; ============================================================================
; INTERLEAVED TILE BLITTER - Source tiles use screen stride, not packed 4-byte
; ============================================================================

GLOBAL _modex_blit_tile_interleaved
GLOBAL modex_blit_tile_interleaved_

; ============================================================================
; void modex_blit_tile_interleaved(uint16_t dest, uint16_t src, uint16_t stride)
;
; Copies a 16x16 tile from VRAM cache to screen using Write Mode 1.
; Both source AND destination use the same stride (interleaved cache).
;
; Parameters (Watcom large model):
;   [bp+6]  = dest offset in VRAM
;   [bp+8]  = src offset in VRAM (interleaved tile cache)
;   [bp+10] = stride (bytes per scanline, same for src and dest)
; ============================================================================
modex_blit_tile_interleaved_:
_modex_blit_tile_interleaved:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; DS = ES = A000h (VGA segment)
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; Load parameters
    mov di, [bp+6]          ; DI = destination
    mov si, [bp+8]          ; SI = source (interleaved tile)
    mov bx, [bp+10]         ; BX = stride
    sub bx, 4               ; BX = stride adjustment
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    mov dx, VGA_SEQ_DATA
    mov al, 0x0F
    out dx, al
    
    ; Set Write Mode 1 (bit 6 must be 1 for 256-color mode)
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x41            ; Write Mode 1 + bit 6
    out dx, al
    
    ; Copy 16 rows - both SI and DI advance by stride
    COPY_INTERLEAVED_TILE_16_ROWS bx
    
    ; Restore Write Mode 0 (keep bit 6)
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x40            ; Write Mode 0 + bit 6
    out dx, al
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; No-mode sibling: caller owns Write Mode 1 setup/teardown.
modex_blit_tile_interleaved_no_mode_:
_modex_blit_tile_interleaved_no_mode:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx

    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    mov di, [bp+6]
    mov si, [bp+8]
    mov bx, [bp+10]
    sub bx, 4

    COPY_INTERLEAVED_TILE_16_ROWS bx

    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_batch_copy_tiles_packed_no_mode(
;     const modex_tile_copy_desc_t __far *descriptors,
;     uint16_t count,
;     uint16_t dest_stride)
;
; Descriptor: [dest_vram:2][src_vram:2]
; PRE-CONDITION: Write Mode 1 active, all planes enabled.
; Packed source rows are contiguous; destination rows use dest_stride.
; ============================================================================
modex_batch_copy_tiles_packed_no_mode_:
_modex_batch_copy_tiles_packed_no_mode:
    push bp
    mov bp, sp
    sub sp, 2                   ; [bp-2] = descriptor segment
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov cx, [bp+10]
    test cx, cx
    jz .packed_scatter_done

    lds bx, [bp+6]              ; DS:BX = descriptor cursor
    mov [bp-2], ds
    mov dx, [bp+12]
    sub dx, 4                   ; DX = destination stride adjustment

    mov ax, 0xA000
    mov es, ax

.packed_scatter_loop:
    mov di, [bx]
    mov si, [bx+2]
    add bx, 4

    mov ds, ax
    COPY_TILE_16_ROWS dx
    mov ds, [bp-2]

    dec cx
    jnz near .packed_scatter_loop

.packed_scatter_done:
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf


; ============================================================================
; void modex_batch_copy_tiles_interleaved_no_mode(
;     const modex_tile_copy_desc_t __far *descriptors,
;     uint16_t count,
;     uint16_t stride)
;
; Descriptor: [dest_vram:2][src_vram:2]
; PRE-CONDITION: Write Mode 1 active, all planes enabled.
; This routine performs no VGA register writes.
; ============================================================================
modex_batch_copy_tiles_interleaved_no_mode_:
_modex_batch_copy_tiles_interleaved_no_mode:
    push bp
    mov bp, sp
    sub sp, 2                   ; [bp-2] = descriptor segment
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov cx, [bp+10]
    test cx, cx
    jz .scatter_done

    lds bx, [bp+6]              ; DS:BX = descriptor cursor
    mov [bp-2], ds
    mov dx, [bp+12]
    sub dx, 4                   ; DX = stride adjustment

    mov ax, 0xA000
    mov es, ax

.scatter_loop:
    mov di, [bx]
    mov si, [bx+2]
    add bx, 4

    mov ds, ax
    COPY_INTERLEAVED_TILE_16_ROWS dx
    mov ds, [bp-2]

    dec cx
    jnz near .scatter_loop

.scatter_done:
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf


; ============================================================================
; INTERLEAVED ROW BLITTER - For batch horizontal tile rows
; ============================================================================

; ============================================================================
; void modex_blit_row_interleaved(uint16_t dest, uint16_t __far *tile_offsets,
;                                  uint16_t num_tiles, uint16_t stride)
;
; Blits a horizontal row of tiles from INTERLEAVED cache (stride spacing).
; Source tiles use screen stride between rows (not packed 4-byte).
;
; Parameters (Watcom large model, stack-based):
;   [bp+6]  = dest offset in VRAM
;   [bp+8]  = tile_offsets array offset
;   [bp+10] = tile_offsets array segment
;   [bp+12] = num_tiles
;   [bp+14] = stride (used for both source and destination)
; ============================================================================
modex_blit_row_interleaved_:
_modex_blit_row_interleaved:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; Store stride - 4 for tile copy
    mov ax, [bp+14]
    sub ax, 4
    push ax                 ; [bp-14] = stride - 4
    
    ; Store array segment
    mov ax, [bp+10]
    push ax                 ; [bp-16] = array segment
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    mov dx, VGA_SEQ_DATA
    mov al, 0x0F
    out dx, al
    
    ; Set Write Mode 1
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x41
    out dx, al
    
    ; DS = ES = VGA segment
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; CX = num_tiles
    mov cx, [bp+12]
    ; DI = initial dest
    mov di, [bp+6]
    ; AX = array offset (advances by 2 per tile)
    mov ax, [bp+8]
    
.row_il_tile_loop:
    push cx                 ; Save tile counter
    push di                 ; Save tile start position
    
    ; Load tile offset from array
    push es
    mov es, [bp-16]         ; ES = array segment
    mov bx, ax              ; BX = array index
    mov si, [es:bx]         ; SI = tile_offsets[i]
    pop es                  ; ES = VGA again
    add ax, 2               ; Advance array pointer
    
    ; Copy 16 rows - BOTH SI and DI advance by stride (interleaved!)
    mov bx, [bp-14]         ; BX = stride - 4
    COPY_INTERLEAVED_TILE_16_ROWS bx
    
    pop di                  ; Restore tile start
    add di, 4               ; Move to next tile position
    pop cx                  ; Restore tile counter
    dec cx
    jnz .row_il_tile_loop
    
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x40
    out dx, al
    
    add sp, 4               ; Clean up locals
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; No-mode row sibling. AX=descriptor cursor, CX=count, DX=stride adjustment.
modex_blit_row_interleaved_no_mode_:
_modex_blit_row_interleaved_no_mode:
    push bp
    mov bp, sp
    sub sp, 2                   ; [bp-2] = descriptor segment
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov cx, [bp+12]
    test cx, cx
    jz .row_il_no_mode_done

    mov ax, [bp+10]
    mov [bp-2], ax
    mov dx, [bp+14]
    sub dx, 4
    mov ax, [bp+8]
    mov di, [bp+6]

    mov bx, 0xA000
    mov ds, bx
    mov es, bx

.row_il_no_mode_loop:
    push di
    push es
    mov es, [bp-2]
    mov bx, ax
    mov si, [es:bx]
    pop es
    add ax, 2

    COPY_INTERLEAVED_TILE_16_ROWS dx

    pop di
    add di, 4
    dec cx
    jnz near .row_il_no_mode_loop

.row_il_no_mode_done:
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf


; ============================================================================
; INTERLEAVED COLUMN BLITTER - For batch vertical tile columns
; ============================================================================

; ============================================================================
; void modex_blit_column_interleaved(uint16_t dest, uint16_t __far *tile_offsets,
;                                     uint16_t num_tiles, uint16_t stride)
;
; Blits a vertical column of tiles from INTERLEAVED cache (stride spacing).
; Source tiles use screen stride between rows (not packed 4-byte).
;
; Parameters (Watcom large model, stack-based):
;   [bp+6]  = dest offset in VRAM
;   [bp+8]  = tile_offsets array offset
;   [bp+10] = tile_offsets array segment
;   [bp+12] = num_tiles
;   [bp+14] = stride (used for both source and destination)
; ============================================================================
modex_blit_column_interleaved_:
_modex_blit_column_interleaved:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; Store stride - 4 for tile copy
    mov ax, [bp+14]
    sub ax, 4
    push ax                 ; [bp-14] = stride - 4
    
    ; Store array segment
    mov ax, [bp+10]
    push ax                 ; [bp-16] = array segment
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    mov dx, VGA_SEQ_DATA
    mov al, 0x0F
    out dx, al
    
    ; Set Write Mode 1
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x41
    out dx, al
    
    ; DS = ES = VGA segment
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; CX = num_tiles
    mov cx, [bp+12]
    ; DI = initial dest
    mov di, [bp+6]
    ; AX = array offset (advances by 2 per tile)
    mov ax, [bp+8]
    
.col_il_tile_loop:
    push cx                 ; Save tile counter
    push di                 ; Save tile start position
    
    ; Load tile offset from array
    push es
    mov es, [bp-16]         ; ES = array segment
    mov bx, ax              ; BX = array index
    mov si, [es:bx]         ; SI = tile_offsets[i]
    pop es                  ; ES = VGA again
    add ax, 2               ; Advance array pointer
    
    ; Copy 16 rows - BOTH SI and DI advance by stride (interleaved!)
    mov bx, [bp-14]         ; BX = stride - 4
    COPY_INTERLEAVED_TILE_16_ROWS bx
    
    pop di                  ; Restore tile start
    ; Move to next tile VERTICALLY: DI += (stride × 16)
    mov bx, [bp+14]         ; BX = stride
    shl bx, 4               ; BX = stride × 16
    add di, bx
    pop cx                  ; Restore tile counter
    dec cx
    jnz .col_il_tile_loop
    
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x40
    out dx, al
    
    add sp, 4               ; Clean up locals
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; No-mode column sibling. AX=descriptor cursor, CX=count, DX=stride adjustment.
modex_blit_column_interleaved_no_mode_:
_modex_blit_column_interleaved_no_mode:
    push bp
    mov bp, sp
    sub sp, 4                   ; [bp-2]=descriptor segment, [bp-4]=tile row step
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov cx, [bp+12]
    test cx, cx
    jz .col_il_no_mode_done

    mov ax, [bp+10]
    mov [bp-2], ax
    mov bx, [bp+14]
    shl bx, 4
    mov [bp-4], bx
    mov dx, [bp+14]
    sub dx, 4
    mov ax, [bp+8]
    mov di, [bp+6]

    mov bx, 0xA000
    mov ds, bx
    mov es, bx

.col_il_no_mode_loop:
    push di
    push es
    mov es, [bp-2]
    mov bx, ax
    mov si, [es:bx]
    pop es
    add ax, 2

    COPY_INTERLEAVED_TILE_16_ROWS dx

    pop di
    add di, [bp-4]
    dec cx
    jnz near .col_il_no_mode_loop

.col_il_no_mode_done:
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf


; ============================================================================
; BATCH TILE REDRAW FOR SPRITE ERASURE (NO VRAM READS!)
; ============================================================================
;
; This replaces save/restore background with tile redraw. Instead of:
;   save_bg (VRAM read + write) → restore_bg (VRAM read + write)
; We do:
;   redraw_tiles (VRAM write only!) 
;
; ~4x faster because VGA VRAM reads are 4-10x slower than writes!
;
; Descriptor format (8 bytes per sprite):
;   word: screen_dest     ; Where to draw on screen (tile-aligned)
;   word: tile_src        ; Tile cache address (packed format)
;   word: screen_dest2    ; Second tile dest (or 0xFFFF if not needed)
;   word: tile_src2       ; Second tile source (or ignored if dest2=0xFFFF)
;
; For a 16x16 sprite that's tile-aligned, you need 1 tile.
; For a sprite spanning 2 tiles horizontally, you need 2 tiles.
; For a sprite spanning 4 tiles (both axes), call twice or use quad version.
;
; ============================================================================

GLOBAL _modex_batch_redraw_tiles
GLOBAL modex_batch_redraw_tiles_

; void modex_batch_redraw_tiles(
;     uint16_t __far *descriptors,  ; [bp+6]  Far pointer to descriptors
;     uint16_t count,               ; [bp+10] Number of sprites to erase
;     uint16_t stride               ; [bp+12] Screen stride
; );
;
; Each descriptor is 8 bytes (2 tiles max per sprite for horizontal span)

modex_batch_redraw_tiles_:
_modex_batch_redraw_tiles:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; Check count
    mov cx, [bp+10]
    test cx, cx
    jz .redraw_done
    
    ; DS = ES = A000h (VGA segment for VRAM-to-VRAM)
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02              ; Map Mask = 0x0F (all planes)
    out dx, ax
    
    ; Set Write Mode 1 (bit 6 for 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105              ; GC Mode = 0x41 (WM1 + bit 6)
    out dx, ax
    
    ; Load descriptor pointer - use segment override for far data
    push ds                     ; Save VGA segment
    lds bx, [bp+6]              ; DS:BX = far pointer to descriptors
    
    ; Pre-calculate stride adjustment
    mov ax, [bp+12]
    sub ax, 4
    push ax                     ; Save (stride - 4) on stack

.redraw_sprite_loop:
    push cx                     ; Save sprite count
    
    ; Load first tile descriptor
    mov di, [bx]                ; DI = screen_dest (tile 1)
    mov si, [bx+2]              ; SI = tile_src (tile 1)
    
    ; Check if second tile needed
    mov ax, [bx+4]              ; AX = screen_dest2
    push ax                     ; Save for later
    push word [bx+6]            ; Save tile_src2
    
    add bx, 8                   ; Advance to next descriptor
    push bx                     ; Save descriptor pointer
    push ds                     ; Save descriptor segment
    
    ; Switch DS to VGA segment for tile copy
    mov ax, 0xA000
    mov ds, ax
    
    ; Copy first tile (16 rows × 4 bytes)
    mov bx, [bp-4]              ; BX = (stride - 4) from stack at [bp-4]
%rep 15
    movsb
    movsb
    movsb
    movsb
    add di, bx
%endrep
    movsb
    movsb
    movsb
    movsb
    
    ; Check if second tile needed (saved on stack)
    pop ds                      ; Restore descriptor segment
    pop bx                      ; Restore descriptor pointer
    pop si                      ; SI = tile_src2
    pop di                      ; DI = screen_dest2
    
    cmp di, 0xFFFF              ; 0xFFFF = no second tile
    je .redraw_next_sprite
    
    ; Copy second tile
    push bx
    push ds
    mov ax, 0xA000
    mov ds, ax
    mov bx, [bp-4]              ; BX = (stride - 4)
%rep 15
    movsb
    movsb
    movsb
    movsb
    add di, bx
%endrep
    movsb
    movsb
    movsb
    movsb
    pop ds
    pop bx
    
.redraw_next_sprite:
    pop cx                      ; Restore sprite count
    dec cx
    jnz .redraw_sprite_loop
    
    add sp, 2                   ; Clean up (stride - 4) from stack
    pop ds                      ; Restore original DS
    
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
    out dx, ax

.redraw_done:
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; QUAD TILE REDRAW - For sprites spanning 2x2 tiles
; ============================================================================
;
; Descriptor format (16 bytes per sprite):
;   word[4]: screen_dest[4]   ; 4 tile destinations (row-major order)
;   word[4]: tile_src[4]      ; 4 tile sources (use 0xFFFF to skip)
;
; ============================================================================

GLOBAL _modex_batch_redraw_tiles_quad
GLOBAL modex_batch_redraw_tiles_quad_

; void modex_batch_redraw_tiles_quad(
;     uint16_t __far *descriptors,  ; [bp+6]
;     uint16_t count,               ; [bp+10]
;     uint16_t stride               ; [bp+12]
; );

modex_batch_redraw_tiles_quad_:
_modex_batch_redraw_tiles_quad:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    mov cx, [bp+10]
    test cx, cx
    jz .quad_done
    
    ; ES = A000h 
    mov ax, 0xA000
    mov es, ax
    
    ; Set Write Mode 1
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax
    
    ; Load descriptor pointer
    lds bx, [bp+6]
    
    ; Pre-calc stride adjustment
    mov ax, [bp+12]
    sub ax, 4
    mov [bp-2], ax              ; Use local var instead of stack juggling

.quad_sprite_loop:
    push cx
    
    ; Process 4 tiles per sprite
    mov cx, 4
.quad_tile_loop:
    push cx
    
    mov di, [bx]                ; screen_dest
    mov si, [bx+8]              ; tile_src (offset by 8 from dest array)
    add bx, 2
    
    cmp si, 0xFFFF              ; Skip if tile not needed
    je .quad_skip_tile
    
    push bx
    push ds
    mov ax, 0xA000
    mov ds, ax
    mov bx, [bp-2]              ; stride - 4
%rep 15
    movsb
    movsb
    movsb
    movsb
    add di, bx
%endrep
    movsb
    movsb
    movsb
    movsb
    pop ds
    pop bx
    
.quad_skip_tile:
    pop cx
    dec cx
    jnz .quad_tile_loop
    
    add bx, 8                   ; Skip the tile_src array (already consumed)
    
    pop cx
    dec cx
    jnz .quad_sprite_loop
    
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
    out dx, ax

.quad_done:
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf