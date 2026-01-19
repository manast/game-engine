; ============================================================================
; Mode X Tile Blitter - Simple 16x16 aligned tile copy
; ============================================================================
; Uses Write Mode 1 for VRAM-to-VRAM copy via latches
; Source: packed tiles in VRAM cache (4 bytes/row, 64 bytes total)
; Dest: screen buffer with configurable stride
; ============================================================================

SECTION .text
USE16

; VGA register constants
VGA_SEQ_INDEX   equ 0x3C4
VGA_SEQ_DATA    equ 0x3C5
VGA_GC_INDEX    equ 0x3CE
VGA_GC_DATA     equ 0x3CF
VGA_MAP_MASK    equ 0x02
VGA_GC_MODE     equ 0x05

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

GLOBAL _modex_blit_tile
GLOBAL modex_blit_tile_
GLOBAL _modex_blit_row
GLOBAL modex_blit_row_
GLOBAL _modex_blit_column
GLOBAL modex_blit_column_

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
    mov cx, 16
.interleaved_row:
    movsb
    movsb
    movsb
    movsb
    add di, bx              ; Dest += (stride - 4)
    add si, bx              ; Src += (stride - 4)
    dec cx
    jnz .interleaved_row
    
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