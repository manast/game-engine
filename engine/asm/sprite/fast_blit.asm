; Fast planar masked blitter - 16x16 sprites using interleaved data format
; OPTIMIZED: Unrolled loops, DX kept at GC_DATA
;
; Interleaved format per plane (64 bytes):
;   [mask0, pix0, mask1, pix1] x 16 rows = 64 bytes per plane
;   Total sprite: 256 bytes (4 planes x 64 bytes)
;
; Opaque format per plane (32 bytes):
;   [pix0, pix1] x 16 rows = 32 bytes per plane
;   Total tile: 128 bytes (4 planes x 32 bytes)

CPU 386
BITS 16

SECTION _TEXT CLASS=CODE PUBLIC ALIGN=2

; ============================================================================
; EXPORTS
; ============================================================================
GLOBAL _retro_fast_masked_blit
GLOBAL retro_fast_masked_blit_

GLOBAL _retro_vram_save_16x16
GLOBAL retro_vram_save_16x16_

GLOBAL _retro_vram_restore_16x16
GLOBAL retro_vram_restore_16x16_

GLOBAL _retro_vram_masked_blit_16x16
GLOBAL retro_vram_masked_blit_16x16_

GLOBAL _retro_vram_opaque_blit_16x16
GLOBAL retro_vram_opaque_blit_16x16_

GLOBAL _retro_fast_opaque_blit_16x16
GLOBAL retro_fast_opaque_blit_16x16_

GLOBAL _retro_vram_tile_fill_16x16
GLOBAL retro_vram_tile_fill_16x16_

GLOBAL _retro_vram_tile_copy_16x16
GLOBAL retro_vram_tile_copy_16x16_

GLOBAL _retro_vram_tile_copy_packed
GLOBAL retro_vram_tile_copy_packed_

GLOBAL _retro_vram_tile_copy_row
GLOBAL retro_vram_tile_copy_row_

GLOBAL _retro_vram_tile_copy_column
GLOBAL retro_vram_tile_copy_column_

GLOBAL _retro_vram_masked_blit_batch
GLOBAL retro_vram_masked_blit_batch_

GLOBAL _retro_sprite_batch_update
GLOBAL retro_sprite_batch_update_

; ============================================================================
; VGA CONSTANTS
; ============================================================================
VGA_SEQ_INDEX       equ 0x3C4
VGA_SEQ_DATA        equ 0x3C5
VGA_GC_INDEX        equ 0x3CE
VGA_GC_DATA         equ 0x3CF
VGA_MAP_MASK        equ 0x02
VGA_GC_MODE         equ 0x05
VGA_BIT_MASK        equ 0x08
VGA_ENABLE_SR       equ 0x01    ; Enable Set/Reset register
VGA_READ_MAP        equ 0x04    ; Read Map Select register

SCREEN_STRIDE       equ 40

; ============================================================================
; MACRO: Blit one row (2 bytes)
; DX must be VGA_GC_DATA, DS:SI = interleaved data, ES:DI = dest
; ============================================================================
%macro BLIT_ROW 0
    lodsb                   ; AL = mask[0]
    out dx, al              ; set bit mask
    mov al, [es:di]         ; latch dest
    lodsb                   ; AL = pixel[0]
    stosb                   ; write, DI++
    
    lodsb                   ; AL = mask[1]
    out dx, al
    mov al, [es:di]         ; latch
    lodsb                   ; AL = pixel[1]
    mov [es:di], al
    
    add di, SCREEN_STRIDE - 1
%endmacro

; ============================================================================
; MACRO: Blit all 16 rows for one plane (unrolled)
; ============================================================================
%macro BLIT_PLANE 0
%rep 16
    BLIT_ROW
%endrep
%endmacro

; ============================================================================
; FAST MASKED BLIT - Interleaved Format (FULLY OPTIMIZED)
; ============================================================================
; void retro_fast_masked_blit(uint16_t dest_offset, 
;                             const uint8_t __far *sprite_data);
;
; Stack frame (large model):
;   [bp+6]  = dest_offset
;   [bp+8]  = sprite_data offset
;   [bp+10] = sprite_data segment
; ============================================================================

retro_fast_masked_blit_:
_retro_fast_masked_blit:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    
    ; Get dest_offset into BX
    mov bx, [bp+6]
    
    ; ES = VGA segment
    mov ax, 0xA000
    mov es, ax
    
    ; Load sprite data far pointer
    mov si, [bp+8]
    mov ax, [bp+10]
    mov ds, ax
    
    ; Setup GC: BIT_MASK index (word write: index in AL, dummy in AH)
    mov dx, VGA_GC_INDEX
    mov al, VGA_BIT_MASK
    out dx, al
    
    ; Setup Sequencer: MAP_MASK index stays set
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    
    ; Blit all 4 planes (masked)
%assign plane_mask 1
%rep 4
    mov dx, VGA_SEQ_DATA
    mov al, plane_mask
    out dx, al
    mov dx, VGA_GC_DATA
    mov di, bx
    BLIT_PLANE
%assign plane_mask plane_mask << 1
%endrep
    
    ; Reset bit mask to 0xFF (word write: index 8, data FF)
    mov dx, VGA_GC_INDEX
    mov ax, 0xFF00 | VGA_BIT_MASK
    out dx, ax
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; VRAM SAVE 16x16 - Write Mode 1 (FULLY OPTIMIZED)
; ============================================================================

retro_vram_save_16x16_:
_retro_vram_save_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    
    ; Both segments = VGA
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; Map Mask = all planes (word write)
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    
    ; Write Mode 1 (word write)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0100 | VGA_GC_MODE
    out dx, ax
    
    mov si, [bp+6]          ; screen offset
    mov di, [bp+8]          ; scratch offset
    
    ; Unrolled 16 rows
%rep 16
    movsb
    movsb
    add si, SCREEN_STRIDE - 2
%endrep
    
    ; Write Mode 0 (word write)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | VGA_GC_MODE
    out dx, ax
    
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; VRAM RESTORE 16x16 - Write Mode 1 (FULLY OPTIMIZED)
; ============================================================================

retro_vram_restore_16x16_:
_retro_vram_restore_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    
    ; Both segments = VGA
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; Map Mask = all planes (word write)
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    
    ; Write Mode 1 (word write)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0100 | VGA_GC_MODE
    out dx, ax
    
    mov si, [bp+6]          ; scratch offset
    mov di, [bp+8]          ; screen offset
    
    ; Unrolled 16 rows
%rep 16
    movsb
    movsb
    add di, SCREEN_STRIDE - 2
%endrep
    
    ; Write Mode 0 (word write)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | VGA_GC_MODE
    out dx, ax
    
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; MACRO: VRAM blit one row (2 bytes) - DS=ES=A000h
; DX must be VGA_GC_DATA, DS:SI = interleaved data in VRAM cache
; ============================================================================
%macro VRAM_BLIT_ROW 0
    lodsb                   ; AL = mask[0]
    out dx, al              ; set bit mask
    mov al, [di]            ; latch dest (same segment!)
    lodsb                   ; AL = pixel[0]
    stosb                   ; write, DI++
    
    lodsb                   ; AL = mask[1]
    out dx, al
    mov al, [di]            ; latch (no ES: prefix needed, DS=ES)
    lodsb                   ; AL = pixel[1]
    mov [di], al
    
    add di, SCREEN_STRIDE - 1
%endmacro

; ============================================================================
; MACRO: VRAM blit all 16 rows for one plane (unrolled)
; ============================================================================
%macro VRAM_BLIT_PLANE 0
%rep 16
    VRAM_BLIT_ROW
%endrep
%endmacro

; ============================================================================
; MACRO: Opaque blit all 16 rows for one plane (unrolled)
; ============================================================================
%macro OPAQUE_BLIT_PLANE 0
%rep 16
    movsb
    movsb
    add di, SCREEN_STRIDE - 2
%endrep
%endmacro

; ============================================================================
; VRAM MASKED BLIT 16x16 - Source in VRAM cache, no far pointer overhead
; ============================================================================
; void retro_vram_masked_blit_16x16(uint16_t dest_offset, uint16_t src_offset);
;
; Stack frame:
;   [bp+6] = dest_offset (screen)
;   [bp+8] = src_offset (VRAM cache, interleaved format)
; ============================================================================

retro_vram_masked_blit_16x16_:
_retro_vram_masked_blit_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    
    ; Get offsets
    mov bx, [bp+6]          ; dest_offset
    mov si, [bp+8]          ; src_offset
    
    ; DS = ES = VGA segment (no far pointer overhead!)
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; Setup GC: BIT_MASK index
    mov dx, VGA_GC_INDEX
    mov al, VGA_BIT_MASK
    out dx, al
    
    ; Setup Sequencer: MAP_MASK index stays set
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    
    ; Blit all 4 planes (masked, VRAM source)
%assign plane_mask 1
%rep 4
    mov dx, VGA_SEQ_DATA
    mov al, plane_mask
    out dx, al
    mov dx, VGA_GC_DATA
    mov di, bx
    VRAM_BLIT_PLANE
%assign plane_mask plane_mask << 1
%endrep
    
    ; Reset bit mask to 0xFF
    mov dx, VGA_GC_INDEX
    mov ax, 0xFF00 | VGA_BIT_MASK
    out dx, ax
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; VRAM MASKED BLIT BATCH - Render multiple sprites with only 4 plane switches
; ============================================================================
; void retro_vram_masked_blit_batch(
;     const uint16_t __far *dest_offsets,   ; Array of screen offsets
;     const uint16_t __far *src_offsets,    ; Array of VRAM cache offsets  
;     uint16_t count,                        ; Number of sprites
;     uint16_t stride                        ; Screen stride (e.g., 40, 42, 84)
; );
;
; Stack frame (large model):
;   [bp+6]  = dest_offsets offset
;   [bp+8]  = dest_offsets segment
;   [bp+10] = src_offsets offset
;   [bp+12] = src_offsets segment
;   [bp+14] = count
;   [bp+16] = stride
;
; OPTIMIZATION: Only 4 plane switches total, regardless of sprite count!
; Key: stride-2 is kept in BP-relative local, accessed via SS override.
; ============================================================================

retro_vram_masked_blit_batch_:
_retro_vram_masked_blit_batch:
    push bp
    mov bp, sp
    sub sp, 8               ; Local space: [bp-2]=stride-2, [bp-4]=count, 
                            ;              [bp-6]=plane_offset, [bp-8]=plane_mask
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; Cache constants
    mov ax, [bp+16]         ; stride
    sub ax, 2
    mov [bp-2], ax          ; stride-2
    
    mov ax, [bp+14]         ; count
    mov [bp-4], ax
    
    ; ES = VGA segment
    mov ax, 0xA000
    mov es, ax
    
    ; Setup GC: BIT_MASK index
    mov dx, VGA_GC_INDEX
    mov al, VGA_BIT_MASK
    out dx, al
    
    ; Setup Sequencer: MAP_MASK index
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    
    ; Initialize plane tracking
    mov word [bp-6], 0      ; plane_offset = 0
    mov word [bp-8], 1      ; plane_mask = 1
    
.plane_loop:
    ; Select plane
    mov dx, VGA_SEQ_DATA
    mov ax, [bp-8]
    out dx, al
    
    ; Reset array index for this plane
    xor bx, bx              ; BX = sprite index * 2
    
.sprite_loop:
    ; Load dest_offset
    mov ds, [bp+8]          ; dest_offsets segment
    mov si, [bp+6]          ; dest_offsets offset
    add si, bx
    mov di, [si]            ; DI = dest_offset
    
    ; Load src_offset + plane_offset
    mov ds, [bp+12]         ; src_offsets segment
    mov si, [bp+10]         ; src_offsets offset
    add si, bx
    mov si, [si]            ; SI = src_offset
    add si, [bp-6]          ; + plane_offset
    
    ; DS = VGA for sprite data
    mov ax, 0xA000
    mov ds, ax
    
    ; CX = stride-2 (keep in register for inner loop!)
    mov cx, [bp-2]
    
    ; Blit 16 rows
    mov dx, VGA_GC_DATA
    
%rep 16
    lodsb
    out dx, al
    mov al, [es:di]
    lodsb
    stosb
    
    lodsb
    out dx, al
    mov al, [es:di]
    lodsb
    mov [es:di], al
    
    add di, cx              ; CX = stride-2 (REGISTER, not memory!)
%endrep
    
    ; Next sprite
    add bx, 2               ; Next array index
    cmp bx, [bp-4]          ; Compare with count*2... wait, need count*2
    ; Fix: we stored count, need count*2
    mov ax, [bp-4]
    shl ax, 1
    cmp bx, ax
    jb .sprite_loop
    
    ; Next plane
    mov ax, [bp-8]
    shl ax, 1
    mov [bp-8], ax          ; plane_mask <<= 1
    
    add word [bp-6], 64     ; plane_offset += 64
    
    cmp ax, 16              ; Done after plane 3 (mask would be 16)
    jb .plane_loop
    
    ; Reset bit mask
    mov dx, VGA_GC_INDEX
    mov ax, 0xFF00 | VGA_BIT_MASK
    out dx, ax
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    add sp, 8
    pop bp
    retf


; ============================================================================
; SPRITE BATCH UPDATE - Full render cycle with minimal plane switches
; ============================================================================
; void retro_sprite_batch_update(
;     const retro_sprite_batch_entry_t __far *sprites,  ; Array of sprite entries
;     uint16_t count,                                    ; Number of sprites
;     uint16_t stride                                    ; Screen stride
; );
;
; Stack frame (large model):
;   [bp+6]  = sprites offset
;   [bp+8]  = sprites segment  
;   [bp+10] = count
;   [bp+12] = stride
;
; retro_sprite_batch_entry_t (10 bytes each):
;   +0: uint16_t old_screen_offset   ; Previous position (for restore)
;   +2: uint16_t new_screen_offset   ; New position (for save + render)
;   +4: uint16_t sprite_offset       ; VRAM cache offset (interleaved data)
;   +6: uint16_t scratch_offset      ; Background save buffer
;   +8: uint16_t flags               ; Reserved (for skip, etc.)
;
; OPTIMIZATION: Only 4 plane switches total!
;   Phase 1: Restore ALL backgrounds (Write Mode 1 - all planes at once)
;   Phase 2: Save ALL new backgrounds (Write Mode 1 - all planes at once)
;   Phase 3: Render ALL sprites (Write Mode 0 - 4 plane passes, batched)
;
; PIXEL-PERFECT: Supports sub-byte positioning via shift field.
;   When shift != 0, sprite spans 3 bytes and requires shifting.
; ============================================================================

; Entry structure (12 bytes):
%define ENTRY_SIZE          12
%define ENTRY_OLD_SCREEN    0
%define ENTRY_NEW_SCREEN    2
%define ENTRY_SPRITE        4
%define ENTRY_SCRATCH       6
%define ENTRY_SHIFT         8   ; uint8_t: horizontal shift 0-7
%define ENTRY_FLAGS         9   ; uint8_t: flags

%define FLAG_SKIP_RESTORE   0x01

retro_sprite_batch_update_:
_retro_sprite_batch_update:
    push bp
    mov bp, sp
    sub sp, 8               ; Locals: [bp-2]=stride-2, [bp-4]=count, [bp-6]=plane_offset, [bp-8]=stride-3
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; Cache parameters
    mov ax, [bp+12]         ; stride
    sub ax, 2
    mov [bp-2], ax          ; stride-2
    
    mov ax, [bp+12]         ; stride
    sub ax, 3
    mov [bp-8], ax          ; stride-3 (for 3-byte wide shifted sprites)
    
    mov ax, [bp+10]         ; count
    mov [bp-4], ax
    
    ; ES = VGA segment (kept throughout)
    mov ax, 0xA000
    mov es, ax
    
    ; ========================================
    ; PHASE 1: RESTORE ALL BACKGROUNDS
    ; Write Mode 1 - all 4 planes at once
    ; Now restores 3 bytes per row for shifted sprites
    ; ========================================
    
    ; Map Mask = all planes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    
    ; Write Mode 1
    mov dx, VGA_GC_INDEX
    mov ax, 0x0100 | VGA_GC_MODE
    out dx, ax
    
    ; Loop through all sprites
    mov cx, [bp-4]          ; count
    mov ds, [bp+8]          ; sprites segment
    mov bx, [bp+6]          ; sprites offset
    
.restore_loop:
    ; Check skip flag (now at byte offset 9)
    mov al, [bx + ENTRY_FLAGS]
    test al, FLAG_SKIP_RESTORE
    jnz .restore_skip         ; Skip if flag set (first frame, no valid background)
    
    ; Get scratch_offset (source) and old_screen_offset (dest)
    mov si, [bx + ENTRY_SCRATCH]      ; SI = scratch
    mov di, [bx + ENTRY_OLD_SCREEN]   ; DI = old screen pos
    
    ; Push registers we need to preserve
    push cx
    push bx
    push ds
    
    ; DS = ES = VGA
    push es
    pop ds
    
    ; Restore 16 rows (3 bytes each for shifted sprites)
    mov cx, [bp-8]          ; stride-3
%rep 16
    movsb
    movsb
    movsb
    add di, cx
%endrep
    
    pop ds
    pop bx
    pop cx
    
.restore_skip:
    ; Next sprite entry
    add bx, ENTRY_SIZE
    dec cx
    jnz .restore_loop
    
    ; ========================================
    ; PHASE 2: SAVE ALL NEW BACKGROUNDS
    ; Write Mode 1 - all 4 planes at once
    ; Now saves 3 bytes per row for shifted sprites
    ; ========================================
    
    ; (Still in Write Mode 1, Map Mask = 0x0F)
    
    ; Loop through all sprites
    mov cx, [bp-4]          ; count
    mov ds, [bp+8]          ; sprites segment
    mov bx, [bp+6]          ; sprites offset
    
.save_loop:
    ; Get new_screen_offset (source) and scratch_offset (dest)
    mov si, [bx + ENTRY_NEW_SCREEN]   ; SI = new screen pos
    mov di, [bx + ENTRY_SCRATCH]      ; DI = scratch
    
    push cx
    push bx
    push ds
    
    ; DS = ES = VGA
    push es
    pop ds
    
    ; Save 16 rows (screen → scratch), 3 bytes per row for shifted sprites
    mov cx, [bp+12]         ; stride
    sub cx, 3               ; stride-3 for 3-byte wide sprites
%rep 16
    movsb
    movsb
    movsb
    add si, cx              ; Advance screen pointer (source)
%endrep
    
    pop ds
    pop bx
    pop cx
    
    ; Next sprite entry
    add bx, ENTRY_SIZE
    dec cx
    jnz .save_loop
    
    ; ========================================
    ; PHASE 3: RENDER ALL SPRITES
    ; Write Mode 0 - 4 plane passes, batched
    ; ========================================
    
    ; Write Mode 0
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | VGA_GC_MODE
    out dx, ax
    
    ; CRITICAL: Disable Enable Set/Reset (may be left on by tile fill)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | VGA_ENABLE_SR
    out dx, ax
    
    ; CRITICAL: Set Read Map Select to plane 0 (sprite cache is in plane 0)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | VGA_READ_MAP
    out dx, ax
    
    ; Setup GC: BIT_MASK index (will stay set for render loop)
    mov dx, VGA_GC_INDEX
    mov al, VGA_BIT_MASK
    out dx, al
    
    ; Setup Sequencer: MAP_MASK index
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    
    ; Initialize plane tracking
    mov word [bp-6], 0      ; plane_offset = 0
    mov ax, 1               ; plane_mask = 1
    
.plane_loop:
    ; Select plane
    mov dx, VGA_SEQ_DATA
    out dx, al
    push ax                 ; Save plane_mask
    
    ; Loop through all sprites for this plane
    mov cx, [bp-4]          ; count
    mov ds, [bp+8]          ; sprites segment
    mov bx, [bp+6]          ; sprites offset
    
.render_loop:
    ; Get sprite_offset and new_screen_offset
    mov si, [bx + ENTRY_SPRITE]       ; SI = sprite data
    add si, [bp-6]                    ; + plane_offset
    mov di, [bx + ENTRY_NEW_SCREEN]   ; DI = screen dest
    
    ; Get shift amount (0-7) for this sprite
    xor ah, ah
    mov al, [bx + ENTRY_SHIFT]        ; AL = shift (0-7)
    
    push cx                            ; Save outer sprite count
    push bx                            ; Save entry pointer
    push ds
    
    ; DS = VGA for sprite data read
    push es
    pop ds
    
    ; Check if shift is 0 (byte-aligned, fast path)
    or al, al
    jnz .render_shifted
    
    ; ======== ALIGNED PATH (2 bytes per row) ========
    mov bx, [bp-2]          ; stride-2 in BX
    mov dx, VGA_GC_DATA
    
%rep 16
    lodsb                   ; mask[0]
    out dx, al
    mov al, [es:di]         ; latch
    lodsb                   ; pixel[0]
    stosb
    
    lodsb                   ; mask[1]
    out dx, al
    mov al, [es:di]
    lodsb                   ; pixel[1]
    stosb
    
    add di, bx              ; stride-2
%endrep
    jmp .render_sprite_done
    
.render_shifted:
    ; ======== SHIFTED PATH (3 bytes per row) ========
    ; AL = shift amount (1-7)
    ;
    ; Allocate 6 bytes of stack for temporary storage:
    ;   [bp-14] = shift amount (byte)
    ;   [bp-15] = row counter (byte)
    ;   [bp-16] = m0 (shifted mask byte 0)
    ;   [bp-17] = m1 (shifted mask byte 1)
    ;   [bp-18] = m2 (shifted mask byte 2)
    ;   [bp-19] = p2 (shifted pixel byte 2)
    sub sp, 6
    
    mov [bp-14], al         ; Save shift amount
    mov byte [bp-15], 16    ; 16 rows
    
.shifted_row:
    ; --- Shift mask bytes (mask0 @ [si], mask1 @ [si+2]) ---
    mov al, [si]            ; mask0
    mov ah, [si+2]          ; mask1  
    xor bx, bx              ; BL = overflow byte (m2)
    mov cl, [bp-14]         ; CL = shift amount
    
.shm:   ; Shift loop for mask
    shr ah, 1               ; mask1 >> 1
    rcr al, 1               ; mask0 >> 1 with carry
    rcr bl, 1               ; overflow captures bits
    dec cl
    jnz .shm
    
    ; Save shifted masks: AL=m0, AH=m1, BL=m2
    mov [bp-16], al
    mov [bp-17], ah
    mov [bp-18], bl
    
    ; --- Shift pixel bytes (pix0 @ [si+1], pix1 @ [si+3]) ---
    mov al, [si+1]          ; pix0
    mov ah, [si+3]          ; pix1
    xor bx, bx              ; BL = overflow (p2)
    mov cl, [bp-14]         ; CL = shift amount
    
.shp:   ; Shift loop for pixels
    shr ah, 1
    rcr al, 1
    rcr bl, 1
    dec cl
    jnz .shp
    
    ; AL=p0, AH=p1, BL=p2
    mov [bp-19], bl         ; Save p2
    ; Keep AL=p0, AH=p1 in registers
    
    ; --- Write 3 bytes to screen ---
    mov dx, VGA_GC_DATA
    
    ; Byte 0: mask=m0, pixel=p0
    push ax                 ; Save p0:p1
    mov al, [bp-16]         ; m0
    out dx, al              ; Set bit mask
    mov al, [es:di]         ; Latch background
    pop ax                  ; Restore p0:p1
    mov [es:di], al         ; Write p0
    inc di
    
    ; Byte 1: mask=m1, pixel=p1
    push ax
    mov al, [bp-17]         ; m1
    out dx, al
    mov al, [es:di]         ; Latch
    pop ax
    mov [es:di], ah         ; Write p1
    inc di
    
    ; Byte 2: mask=m2, pixel=p2
    mov al, [bp-18]         ; m2
    out dx, al
    mov al, [es:di]         ; Latch
    mov al, [bp-19]         ; p2
    stosb                   ; Write and advance DI
    
    ; Advance source pointer (4 bytes per row: mask0,pix0,mask1,pix1)
    add si, 4
    
    ; Advance dest to next row (already at +3, need stride-3 more)
    add di, [bp-8]          ; stride-3
    
    ; Next row
    dec byte [bp-15]
    jnz .shifted_row
    
    add sp, 6               ; Deallocate temps
    jmp .render_sprite_done
    
.render_sprite_done:
    pop ds
    pop bx                  ; Restore entry pointer
    pop cx                  ; Restore sprite count
    
    ; Next sprite entry
    add bx, ENTRY_SIZE
    dec cx
    jnz .render_loop
    
    ; Next plane
    pop ax                  ; Restore plane_mask
    add word [bp-6], 64     ; plane_offset += 64
    shl ax, 1               ; plane_mask <<= 1
    cmp ax, 16
    jb .plane_loop
    
    ; Reset bit mask to 0xFF
    mov dx, VGA_GC_INDEX
    mov ax, 0xFF00 | VGA_BIT_MASK
    out dx, ax
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    add sp, 6
    pop bp
    retf


; ============================================================================
; VRAM OPAQUE BLIT 16x16 - No masking, fastest possible tile blit
; ============================================================================
; void retro_vram_opaque_blit_16x16(uint16_t dest_offset, uint16_t src_offset);
;
; Stack frame:
;   [bp+6] = dest_offset (screen)
;   [bp+8] = src_offset (VRAM cache, opaque format - 128 bytes)
;
; Opaque format: [pix0, pix1] x 16 rows x 4 planes = 128 bytes total
; ============================================================================

retro_vram_opaque_blit_16x16_:
_retro_vram_opaque_blit_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    
    ; Get offsets
    mov bx, [bp+6]          ; dest_offset
    mov si, [bp+8]          ; src_offset
    
    ; DS = ES = VGA segment
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; Setup Sequencer: MAP_MASK index stays set
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    
    ; Blit all 4 planes
%assign plane_mask 1
%rep 4
    mov dx, VGA_SEQ_DATA
    mov al, plane_mask
    out dx, al
    mov di, bx
    OPAQUE_BLIT_PLANE
%assign plane_mask plane_mask << 1
%endrep
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; RAM OPAQUE BLIT 16x16 - From system RAM to VRAM (for benchmark comparison)
; ============================================================================
; void retro_fast_opaque_blit_16x16(uint16_t dest_offset, 
;                                   const uint8_t __far *tile_data);
;
; Stack frame (large model):
;   [bp+6]  = dest_offset (screen)
;   [bp+8]  = tile_data offset
;   [bp+10] = tile_data segment
;
; Opaque format (same as VRAM): [pix0, pix1] x 16 rows x 4 planes = 128 bytes
; ============================================================================

retro_fast_opaque_blit_16x16_:
_retro_fast_opaque_blit_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    
    ; Get dest_offset
    mov bx, [bp+6]
    
    ; ES = VGA segment
    mov ax, 0xA000
    mov es, ax
    
    ; Load tile data far pointer
    mov si, [bp+8]
    mov ax, [bp+10]
    mov ds, ax
    
    ; Setup Sequencer: MAP_MASK index stays set
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    
    ; Blit all 4 planes (same inner loop as VRAM version)
%assign plane_mask 1
%rep 4
    mov dx, VGA_SEQ_DATA
    mov al, plane_mask
    out dx, al
    mov di, bx              ; Reset dest to start of tile
    ; Unrolled 16 rows
%rep 16
    lodsw                   ; Load 2 bytes from RAM (DS:SI)
    stosw                   ; Write 2 bytes to VRAM (ES:DI)
    add di, SCREEN_STRIDE - 2
%endrep
%assign plane_mask plane_mask << 1
%endrep
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; VRAM TILE FILL 16x16 - Fastest possible solid tile fill
; ============================================================================
; void retro_vram_tile_fill_16x16(uint16_t dest_offset, uint8_t color, uint16_t stride);
;
; Stack frame:
;   [bp+6]  = dest_offset (screen)
;   [bp+8]  = color (4-bit, 0x00-0x0F)
;   [bp+10] = stride (bytes per row, e.g., 40 or 42)
;
; Uses VGA Set/Reset to fill all planes simultaneously.
; This is the fastest way to draw solid background tiles during scrolling.
; ============================================================================

retro_vram_tile_fill_16x16_:
_retro_vram_tile_fill_16x16:
    push bp
    mov bp, sp
    push es
    push di
    push bx
    
    ; ES = VGA segment
    mov ax, 0xA000
    mov es, ax
    
    mov di, [bp+6]          ; dest_offset
    mov bx, [bp+10]         ; stride
    sub bx, 2               ; Pre-calculate stride - 2
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK  ; Map Mask = 0x0F (all planes)
    out dx, ax
    
    ; Set up Set/Reset with the color
    mov dx, VGA_GC_INDEX
    mov ah, [bp+8]          ; color in AH
    mov al, 0x00            ; Set/Reset register
    out dx, ax              ; Write color to Set/Reset
    
    mov ax, 0x0F01          ; Enable Set/Reset = 0x0F (all planes)
    out dx, ax
    
    mov ax, 0xFF08          ; Bit Mask = 0xFF (all bits)
    out dx, ax
    
    ; AL = 0xFF for stosb (value doesn't matter, Set/Reset overrides)
    mov al, 0xFF
    cld
    
    ; Unrolled 16 rows - two stosb is faster than rep stosb for 2 bytes
%rep 15
    stosb
    stosb
    add di, bx
%endrep
    ; Last row (no stride adjustment needed)
    stosb
    stosb
    
    ; Disable Set/Reset
    mov dx, VGA_GC_INDEX
    mov ax, 0x0001          ; Enable Set/Reset = 0x00 (disabled)
    out dx, ax
    
    pop bx
    pop di
    pop es
    pop bp
    retf


; ============================================================================
; VRAM TILE COPY 16x16 - Write Mode 1 VRAM-to-VRAM copy (all planes at once)
; ============================================================================
; void retro_vram_tile_copy_16x16(uint16_t dest_offset, uint16_t src_offset,
;                                  uint16_t src_stride, uint16_t dst_stride);
;
; Stack frame:
;   [bp+6]  = dest_offset (screen)
;   [bp+8]  = src_offset (VRAM tile cache, packed: 2 bytes per row)
;   [bp+10] = src_stride (bytes per row in source, e.g., 2 for packed tiles)
;   [bp+12] = dst_stride (bytes per row on screen, e.g., 40 or 42)
;
; Uses Write Mode 1: read fills all 4 plane latches, write copies them.
; This is the fastest VRAM-to-VRAM opaque tile blit - all planes at once!
; ============================================================================

retro_vram_tile_copy_16x16_:
_retro_vram_tile_copy_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; DS = ES = VGA segment
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    mov di, [bp+6]          ; dest_offset
    mov si, [bp+8]          ; src_offset
    mov bx, [bp+10]         ; src_stride
    mov cx, [bp+12]         ; dst_stride
    
    ; Pre-calculate stride - 2 for both src and dst
    sub bx, 2               ; src_stride - 2
    sub cx, 2               ; dst_stride - 2
    
    ; Map Mask = all planes (word write)
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    
    ; Write Mode 1 (word write)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0100 | VGA_GC_MODE
    out dx, ax
    
    ; Unrolled 16 rows using %rep
%rep 15
    movsb
    movsb
    add si, bx
    add di, cx
%endrep
    ; Last row (no stride adjustment needed)
    movsb
    movsb
    
    ; Write Mode 0 (word write)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | VGA_GC_MODE
    out dx, ax
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; VRAM TILE COPY PACKED - Optimized for packed source (src_stride=2 hardcoded)
; ============================================================================
; void retro_vram_tile_copy_packed(uint16_t dest_offset, uint16_t src_offset,
;                                   uint16_t dst_stride);
;
; Stack frame:
;   [bp+6]  = dest_offset (screen)
;   [bp+8]  = src_offset (VRAM tile cache, packed: 2 bytes per row)
;   [bp+10] = dst_stride (bytes per row on screen, e.g., 40, 42, 84)
;
; Uses Write Mode 1: read fills all 4 plane latches, write copies them.
; OPTIMIZED: Hardcodes src_stride=2, saves ~20 cycles vs tile_copy_16x16
; ============================================================================

retro_vram_tile_copy_packed_:
_retro_vram_tile_copy_packed:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    
    ; DS = ES = VGA segment
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    mov di, [bp+6]          ; dest_offset
    mov si, [bp+8]          ; src_offset
    mov bx, [bp+10]         ; dst_stride
    sub bx, 2               ; dst_stride - 2
    
    ; Map Mask = all planes (word write)
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    
    ; Write Mode 1 (word write)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0100 | VGA_GC_MODE
    out dx, ax
    
    ; Unrolled 16 rows - src_stride hardcoded to 2 (packed)
%rep 15
    movsb
    movsb
    ; si already advanced by 2 (movsb x2), no adjustment needed!
    add di, bx              ; Only adjust destination
%endrep
    ; Last row (no stride adjustment needed)
    movsb
    movsb
    
    ; Write Mode 0 (word write)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | VGA_GC_MODE
    out dx, ax
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; VRAM TILE COPY ROW - Copy a horizontal row of tiles (minimal per-tile overhead)
; ============================================================================
; void retro_vram_tile_copy_row(uint16_t dest_offset, 
;                                const uint16_t __far *tile_offsets,
;                                uint16_t tile_count,
;                                uint16_t src_stride, 
;                                uint16_t dst_stride);
;
; Stack frame (large model):
;   [bp+6]  = dest_offset (screen position of first tile)
;   [bp+8]  = tile_offsets offset (array of VRAM cache offsets)
;   [bp+10] = tile_offsets segment
;   [bp+12] = tile_count (number of tiles in row, e.g., 21)
;   [bp+14] = src_stride (cache layout stride, e.g., 2 for packed)
;   [bp+16] = dst_stride (screen stride, e.g., 40, 42, or 80)
;
; OPTIMIZED: No push/pop in loop - use stack locals for array pointer
; ============================================================================

GLOBAL _retro_vram_tile_copy_row
GLOBAL retro_vram_tile_copy_row_

retro_vram_tile_copy_row_:
_retro_vram_tile_copy_row:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    
    ; Allocate stack locals for pre-calculated values
    sub sp, 8
    ; [bp-12] = src_stride - 2
    ; [bp-14] = dst_stride - 2
    ; [bp-16] = array segment
    ; [bp-18] = array offset (updated each iteration)
    
    ; Pre-calculate strides ONCE
    mov ax, [bp+14]         ; src_stride
    sub ax, 2
    mov [bp-12], ax
    
    mov ax, [bp+16]         ; dst_stride
    sub ax, 2
    mov [bp-14], ax
    
    ; Store array far pointer in locals (key optimization!)
    mov ax, [bp+10]         ; array segment
    mov [bp-16], ax
    mov ax, [bp+8]          ; array offset
    mov [bp-18], ax
    
    ; ES = VGA segment (stays set throughout)
    mov ax, 0xA000
    mov es, ax
    
    ; BX = dest_offset (advances by 2 per tile)
    mov bx, [bp+6]
    
    ; DX = tile_count (loop counter)
    mov dx, [bp+12]
    
    ; VGA setup - ONCE
    push dx
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    mov dx, VGA_GC_INDEX
    mov ax, 0x0100 | VGA_GC_MODE
    out dx, ax
    pop dx
    
    ; CX = src_stride - 2 (constant for all tiles, load ONCE)
    mov cx, [bp-12]
    
    ; Main loop: DX=counter, BX=dest, CX=src_stride-2
.tile_loop:
    ; Load tile offset from array (DS:SI = array pointer from locals)
    mov ds, [ss:bp-16]      ; array segment
    mov si, [ss:bp-18]      ; array offset
    lodsw                   ; AX = tile_offsets[i], SI += 2
    mov [ss:bp-18], si      ; save updated array offset
    
    ; Switch to VGA segment for VRAM-to-VRAM copy
    mov si, ax              ; SI = source tile offset in VRAM
    mov ax, 0xA000
    mov ds, ax
    mov di, bx              ; DI = dest offset
    
    ; Copy 16 rows
%rep 15
    movsb
    movsb
    add si, cx
    add di, [ss:bp-14]      ; dst_stride - 2
%endrep
    movsb
    movsb
    
    ; Advance dest by 2 bytes (one tile width = 16 pixels)
    add bx, 2
    
    ; Loop counter in DX (no push/pop needed!)
    dec dx
    jnz .tile_loop
    
    ; Write Mode 0 - cleanup
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | VGA_GC_MODE
    out dx, ax
    
    ; Deallocate stack locals
    add sp, 8
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; VRAM TILE COPY COLUMN - Copy a vertical column of tiles (minimal overhead)
; ============================================================================
; void retro_vram_tile_copy_column(uint16_t dest_offset,
;                                   const uint16_t __far *tile_offsets,
;                                   uint16_t tile_count,
;                                   uint16_t src_stride,
;                                   uint16_t dst_stride);
;
; Stack frame (large model):
;   [bp+6]  = dest_offset (screen position of first tile)
;   [bp+8]  = tile_offsets offset (array of VRAM cache offsets)
;   [bp+10] = tile_offsets segment
;   [bp+12] = tile_count (number of tiles in column, e.g., 13)
;   [bp+14] = src_stride (cache layout stride)
;   [bp+16] = dst_stride (screen stride)
;
; After each tile, dest advances by dst_stride * 16 (one tile height)
;
; OPTIMIZED: No push/pop in loop - use stack locals for array pointer
; ============================================================================

GLOBAL _retro_vram_tile_copy_column
GLOBAL retro_vram_tile_copy_column_

retro_vram_tile_copy_column_:
_retro_vram_tile_copy_column:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    
    ; Allocate stack locals for pre-calculated values
    sub sp, 10
    ; [bp-12] = src_stride - 2
    ; [bp-14] = dst_stride - 2
    ; [bp-16] = dst_stride * 16 (tile height offset)
    ; [bp-18] = array segment
    ; [bp-20] = array offset (updated each iteration)
    
    ; Pre-calculate strides ONCE
    mov ax, [bp+14]         ; src_stride
    sub ax, 2
    mov [bp-12], ax
    
    mov ax, [bp+16]         ; dst_stride
    mov bx, ax
    sub bx, 2
    mov [bp-14], bx
    shl ax, 4               ; × 16
    mov [bp-16], ax
    
    ; Store array far pointer in locals (key optimization!)
    mov ax, [bp+10]         ; array segment
    mov [bp-18], ax
    mov ax, [bp+8]          ; array offset
    mov [bp-20], ax
    
    ; ES = VGA segment (stays set throughout)
    mov ax, 0xA000
    mov es, ax
    
    ; BX = dest_offset (preserved across loop)
    mov bx, [bp+6]
    
    ; DX = tile_count (loop counter)
    mov dx, [bp+12]
    
    ; VGA setup - ONCE
    push dx
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    mov dx, VGA_GC_INDEX
    mov ax, 0x0100 | VGA_GC_MODE
    out dx, ax
    pop dx
    
    ; CX = src_stride - 2 (constant for all tiles, load ONCE)
    mov cx, [bp-12]
    
    ; Main loop: DX=counter, BX=dest, CX=src_stride-2
.col_tile_loop:
    ; Load tile offset from array (DS:SI = array pointer from locals)
    mov ds, [ss:bp-18]      ; array segment
    mov si, [ss:bp-20]      ; array offset
    lodsw                   ; AX = tile_offsets[i], SI += 2
    mov [ss:bp-20], si      ; save updated array offset
    
    ; Switch to VGA segment for VRAM-to-VRAM copy
    mov si, ax              ; SI = source tile offset in VRAM
    mov ax, 0xA000
    mov ds, ax
    mov di, bx              ; DI = dest offset
    
    ; Copy 16 rows
%rep 15
    movsb
    movsb
    add si, cx
    add di, [ss:bp-14]      ; dst_stride - 2
%endrep
    movsb
    movsb
    
    ; Advance dest by tile height offset
    add bx, [ss:bp-16]      ; dst_stride * 16
    
    ; Loop counter in DX
    dec dx
    jnz .col_tile_loop
    
    ; Write Mode 0 - cleanup
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | VGA_GC_MODE
    out dx, ax
    
    ; Deallocate stack locals
    add sp, 10
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf

