; ============================================================================
; Mode X Batch Sprite Blitter - Process All Sprites Per-Plane
; ============================================================================
;
; OVERVIEW
; --------
; These routines process batches of sprites with minimal VGA register switches.
; Instead of processing each sprite fully (4 plane switches), we process
; ALL sprites for plane 0, then ALL for plane 1, etc.
;
; Traditional approach (10 sprites):
;   For each sprite: 4 Map Mask switches
;   Total: 40 Map Mask switches
;
; Batch approach (10 sprites):
;   For each plane: 1 Map Mask switch, process all sprites
;   Total: 4 Map Mask switches (10x fewer!)
;
; SPRITE LIST FORMAT
; ------------------
; The batch receives a pointer to an array of sprite descriptors:
;
;   struct sprite_desc {
;       uint16_t dest_vram;     // Screen destination offset
;       uint16_t src_vram;      // Sprite cache offset
;   };
;
; Plus stride values which are constant for all sprites.
;
; ============================================================================

SECTION .text
USE16

; VGA register constants
VGA_SEQ_INDEX   equ 0x3C4
VGA_SEQ_DATA    equ 0x3C5
VGA_GC_INDEX    equ 0x3CE
VGA_GC_DATA     equ 0x3CF

; Export symbols
GLOBAL _modex_batch_draw_plane
GLOBAL modex_batch_draw_plane_

GLOBAL _modex_batch_save_bg
GLOBAL modex_batch_save_bg_

GLOBAL _modex_batch_restore_bg
GLOBAL modex_batch_restore_bg_

GLOBAL _modex_batch_restore_save_bg
GLOBAL modex_batch_restore_save_bg_

GLOBAL _modex_batch_draw_all_planes
GLOBAL modex_batch_draw_all_planes_


; ============================================================================
; void modex_batch_draw_plane(uint8_t plane, uint16_t __far *descriptors, 
;                             uint16_t count, uint16_t dest_stride,
;                             uint16_t src_stride)
;
; Draw ALL sprites for a SINGLE plane.
; Call this 4 times (once per plane) for a full batch draw.
;
; Sprite format: 20 bytes per row (mask, p0, p1, p2, p3 × 4 columns)
; Stored at src_stride spacing between rows.
;
; Parameters:
;   [bp+6]  = plane (0-3)
;   [bp+8]  = far pointer to descriptor array (seg:off)
;   [bp+12] = count (number of sprites)
;   [bp+14] = dest_stride (screen)
;   [bp+16] = src_stride (sprite cache)
;
; Descriptor structure (4 bytes each):
;   word: dest_vram
;   word: src_vram
;
; Stack frame (fixed offsets from BP):
;   [bp-2]  = pixel_offset (plane + 1)
;   [bp-4]  = mask_bit (1 << plane)
;   [bp-6]  = dest_stride
;   [bp-8]  = src_stride
; ============================================================================
modex_batch_draw_plane_:
_modex_batch_draw_plane:
    push bp
    mov bp, sp
    sub sp, 8                   ; Reserve stack space for locals
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; Set ES = VGA segment for screen writes
    mov ax, 0xA000
    mov es, ax
    
    ; Set GC Read Map to plane 0 ONCE (sprite cache is plane 0 only)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004              ; Index 4 (Read Map), data 0x00 (plane 0)
    out dx, ax
    
    ; Set Map Mask for this plane (write to ONE plane)
    mov cl, [bp+6]              ; CL = plane number (0-3)
    mov al, 1
    shl al, cl                  ; AL = (1 << plane)
    mov dx, VGA_SEQ_INDEX
    mov ah, al                  ; Save plane mask in AH
    mov al, 0x02                ; Map Mask index
    out dx, al
    inc dx
    mov al, ah
    out dx, al                  ; Set Map Mask = (1 << plane)
    
    ; Store mask bit in stack frame
    mov ah, 0
    mov [bp-4], ax              ; mask_bit = (1 << plane)
    
    ; Calculate and store pixel offset for this plane
    mov al, [bp+6]
    inc al                      ; Pixel offset = plane + 1 (p0 at 1, p1 at 2, etc.)
    mov ah, 0
    mov [bp-2], ax              ; pixel_offset = plane + 1
    
    ; Store strides in stack frame
    mov ax, [bp+14]
    mov [bp-6], ax              ; dest_stride
    mov ax, [bp+16]
    mov [bp-8], ax              ; src_stride
    
    ; Load descriptor pointer
    lds bx, [bp+8]              ; DS:BX = far pointer to descriptors
    
    ; Load count
    mov cx, [bp+12]             ; CX = sprite count
    test cx, cx
    jz .done

.sprite_loop:
    push cx                     ; Save outer counter
    
    ; Load sprite descriptor (DS:BX)
    mov di, [bx]                ; DI = dest_vram
    mov si, [bx+2]              ; SI = src_vram
    add bx, 4                   ; Next descriptor
    push bx                     ; Save descriptor pointer
    push ds                     ; Save descriptor segment
    
    ; Point DS to VGA for sprite read
    mov ax, 0xA000
    mov ds, ax
    
    ; Add pixel offset to source (point to this plane's pixel data)
    add si, [bp-2]              ; SI = src + pixel_offset
    
    ; Load strides into registers for inner loop
    mov bx, [bp-8]              ; BX = src_stride
    mov dx, [bp-6]              ; DX = dest_stride
    
    ; Process 16 rows for this sprite
    mov cx, 16                  ; Row counter
    
.row_loop:
    push cx                     ; Save row counter
    
    ; Get mask bit for testing
    mov ch, [bp-4]              ; CH = mask bit to test
    
    ; Test mask for column 0 (mask is at -1 from pixel position)
    mov al, [si-1]              ; Get mask byte for column 0
    test al, ch                 ; Test our plane's bit
    jz .skip_c0
    mov al, [si]                ; Get pixel
    mov [es:di], al
.skip_c0:

    ; Test mask for column 1 (5 bytes offset: mask+4pixels = 5, mask at +4)
    mov al, [si+4]              ; mask at offset 4
    test al, ch
    jz .skip_c1
    mov al, [si+5]              ; pixel at offset 5
    mov [es:di+1], al
.skip_c1:

    ; Test mask for column 2 (10 bytes offset)
    mov al, [si+9]              ; mask at offset 9
    test al, ch
    jz .skip_c2
    mov al, [si+10]             ; pixel at offset 10
    mov [es:di+2], al
.skip_c2:

    ; Test mask for column 3 (15 bytes offset)
    mov al, [si+14]             ; mask at offset 14
    test al, ch
    jz .skip_c3
    mov al, [si+15]             ; pixel at offset 15
    mov [es:di+3], al
.skip_c3:

    ; Advance to next row
    add si, bx                  ; src += src_stride
    add di, dx                  ; dest += dest_stride
    
    pop cx                      ; Restore row counter
    dec cx
    jnz .row_loop
    
    pop ds                      ; Restore descriptor segment
    pop bx                      ; Restore descriptor pointer
    
    pop cx                      ; Restore sprite counter
    dec cx
    jnz .sprite_loop

.done:
    ; Restore all planes for writes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp                  ; Restore stack pointer (cleans up locals)
    pop bp
    retf


; ============================================================================
; void modex_batch_save_bg(uint16_t __far *descriptors, uint16_t count,
;                          uint16_t screen_stride, uint16_t scratch_stride)
;
; Save backgrounds for ALL sprites in batch.
; Uses Write Mode 1 for fast latch copy (all planes at once).
;
; Descriptor structure for save/restore:
;   word: screen_vram   (source for save, dest for restore)
;   word: scratch_vram  (dest for save, source for restore)
; ============================================================================
modex_batch_save_bg_:
_modex_batch_save_bg:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; ES = VGA segment for destination writes
    mov ax, 0xA000
    mov es, ax
    
    ; Set Write Mode 1 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105              ; Index 5 (GC Mode), data 0x41 (WM1 + bit 6)
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    
    ; Load descriptor pointer
    lds bx, [bp+6]              ; DS:BX = far pointer to descriptors
    
    ; Load count
    mov cx, [bp+10]
    test cx, cx
    jz .save_done

.save_loop:
    push cx                     ; Save count
    
    ; Load descriptor (DS:BX points to descriptor array)
    mov si, [bx]                ; SI = screen_vram (source)
    mov di, [bx+2]              ; DI = scratch_vram (dest)
    add bx, 4                   ; Advance to next descriptor
    push bx                     ; Save descriptor pointer
    push ds                     ; Save descriptor segment
    
    ; Load strides into registers BEFORE changing DS
    mov cx, [bp+14]             ; CX = scratch_stride (destination)
    mov bx, [bp+12]             ; BX = screen_stride (source)
    
    ; Point DS to VGA for source reads
    mov ax, 0xA000
    mov ds, ax
    
    ; Copy 16 rows × 4 bytes using Write Mode 1 latch copy
    ; Source (screen) at DS:SI, Destination (scratch) at ES:DI
%rep 16
    movsb
    movsb
    movsb
    movsb
    add si, bx
    sub si, 4                   ; SI += screen_stride - 4
    add di, cx
    sub di, 4                   ; DI += scratch_stride - 4
%endrep
    
    pop ds                      ; Restore descriptor segment
    pop bx                      ; Restore descriptor pointer
    pop cx                      ; Restore count
    dec cx
    jnz .save_loop

.save_done:
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005              ; Index 5, data 0x40 (WM0 + bit 6)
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
; void modex_batch_restore_bg(uint16_t __far *descriptors, uint16_t count,
;                             uint16_t screen_stride, uint16_t scratch_stride)
;
; Restore backgrounds for ALL sprites in batch.
; Uses Write Mode 1 for fast latch copy (all planes at once).
;
; Descriptor structure:
;   word: screen_vram   (destination for restore)
;   word: scratch_vram  (source for restore)
; ============================================================================
modex_batch_restore_bg_:
_modex_batch_restore_bg:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; ES = VGA segment for destination writes
    mov ax, 0xA000
    mov es, ax
    
    ; Set Write Mode 1
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    
    ; Load descriptor pointer
    lds bx, [bp+6]
    
    ; Load count
    mov cx, [bp+10]
    test cx, cx
    jz .restore_done

.restore_loop:
    push cx                     ; Save count
    
    ; Load descriptor (DS:BX points to descriptor array)
    ; For restore: scratch is SOURCE, screen is DEST
    mov si, [bx+2]              ; SI = scratch_vram (source)
    mov di, [bx]                ; DI = screen_vram (destination)
    add bx, 4                   ; Advance to next descriptor
    push bx                     ; Save descriptor pointer
    push ds                     ; Save descriptor segment
    
    ; Load strides into registers BEFORE changing DS
    mov cx, [bp+14]             ; CX = scratch_stride (source)
    mov bx, [bp+12]             ; BX = screen_stride (destination)
    
    ; Point DS to VGA for source reads
    mov ax, 0xA000
    mov ds, ax
    
    ; Copy 16 rows × 4 bytes - from scratch to screen
    ; Source (scratch) at DS:SI, Destination (screen) at ES:DI
%rep 16
    movsb
    movsb
    movsb
    movsb
    add si, cx
    sub si, 4                   ; SI += scratch_stride - 4
    add di, bx
    sub di, 4                   ; DI += screen_stride - 4
%endrep
    
    pop ds                      ; Restore descriptor segment
    pop bx                      ; Restore descriptor pointer
    pop cx                      ; Restore count
    dec cx
    jnz .restore_loop

.restore_done:
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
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
; void modex_batch_restore_save_bg(
;     uint16_t __far *restore_descs, uint16_t restore_count,
;     uint16_t __far *save_descs, uint16_t save_count,
;     uint16_t screen_stride, uint16_t scratch_stride)
;
; Combined restore + save with SINGLE Write Mode 1 setup.
; This eliminates redundant VGA mode switching.
;
; Parameters:
;   [bp+6]  = far pointer to restore descriptors
;   [bp+10] = restore_count
;   [bp+12] = far pointer to save descriptors
;   [bp+16] = save_count
;   [bp+18] = screen_stride
;   [bp+20] = scratch_stride
; ============================================================================
modex_batch_restore_save_bg_:
_modex_batch_restore_save_bg:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; ES = VGA segment for all writes
    mov ax, 0xA000
    mov es, ax
    
    ; Set Write Mode 1 ONCE for both phases
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

    ;------------------------------------------------------------------------
    ; PHASE 1: RESTORE (scratch → screen)
    ;------------------------------------------------------------------------
    lds bx, [bp+6]              ; DS:BX = restore descriptors
    mov cx, [bp+10]             ; CX = restore count
    test cx, cx
    jz .rs_restore_done

.rs_restore_loop:
    push cx
    
    mov si, [bx+2]              ; SI = scratch_vram (source)
    mov di, [bx]                ; DI = screen_vram (dest)
    add bx, 4
    push bx
    push ds
    
    mov cx, [bp+20]             ; CX = scratch_stride (source)
    mov bx, [bp+18]             ; BX = screen_stride (dest)
    
    mov ax, 0xA000
    mov ds, ax
    
%rep 16
    movsb
    movsb
    movsb
    movsb
    add si, cx
    sub si, 4
    add di, bx
    sub di, 4
%endrep
    
    pop ds
    pop bx
    pop cx
    dec cx
    jnz .rs_restore_loop

.rs_restore_done:
    ;------------------------------------------------------------------------
    ; PHASE 2: SAVE (screen → scratch)
    ;------------------------------------------------------------------------
    lds bx, [bp+12]             ; DS:BX = save descriptors
    mov cx, [bp+16]             ; CX = save count
    test cx, cx
    jz .rs_save_done

.rs_save_loop:
    push cx
    
    mov si, [bx]                ; SI = screen_vram (source)
    mov di, [bx+2]              ; DI = scratch_vram (dest)
    add bx, 4
    push bx
    push ds
    
    mov cx, [bp+20]             ; CX = scratch_stride (dest)
    mov bx, [bp+18]             ; BX = screen_stride (source)
    
    mov ax, 0xA000
    mov ds, ax
    
%rep 16
    movsb
    movsb
    movsb
    movsb
    add si, bx
    sub si, 4
    add di, cx
    sub di, 4
%endrep
    
    pop ds
    pop bx
    pop cx
    dec cx
    jnz .rs_save_loop

.rs_save_done:
    ; Restore Write Mode 0 ONCE after both phases
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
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
; void modex_batch_draw_all_planes(uint16_t __far *descriptors, 
;                                  uint16_t count, uint16_t dest_stride,
;                                  uint16_t src_stride)
;
; Draw ALL sprites for ALL 4 planes with minimal Map Mask switches.
; Only 5 Map Mask writes total: one per plane + one restore at end.
;
; Parameters:
;   [bp+6]  = far pointer to descriptor array (seg:off)
;   [bp+10] = count (number of sprites)
;   [bp+12] = dest_stride (screen)
;   [bp+14] = src_stride (sprite cache)
;
; Descriptor structure (4 bytes each):
;   word: dest_vram
;   word: src_vram
;
; Stack frame:
;   [bp-2] = current pixel offset (1-4)
;   [bp-4] = current mask bit (1,2,4,8)
;   [bp-6] = dest_stride (cached for inner loop)
; ============================================================================
modex_batch_draw_all_planes_:
_modex_batch_draw_all_planes:
    push bp
    mov bp, sp
    sub sp, 6                   ; Reserve space for locals
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; Check count first - skip everything if zero
    mov cx, [bp+10]
    test cx, cx
    jz .all_done

    ; Cache dest_stride in stack frame for inner loop
    mov ax, [bp+12]
    mov [bp-6], ax

    ; Set ES = VGA segment for screen writes
    mov ax, 0xA000
    mov es, ax
    
    ; Set GC Read Map to plane 0 ONCE (sprite cache is plane 0 only)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004              ; Index 4 (Read Map), data 0x00 (plane 0)
    out dx, ax

    ;------------------------------------------------------------------------
    ; PLANE 0: pixel_offset=1, mask_bit=1
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0102              ; Map Mask = 0x01 (plane 0)
    out dx, ax
    mov word [bp-2], 1          ; pixel_offset = 1
    mov word [bp-4], 1          ; mask_bit = 1
    call .draw_all_sprites
    
    ;------------------------------------------------------------------------
    ; PLANE 1: pixel_offset=2, mask_bit=2
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0202              ; Map Mask = 0x02 (plane 1)
    out dx, ax
    mov word [bp-2], 2          ; pixel_offset = 2
    mov word [bp-4], 2          ; mask_bit = 2
    call .draw_all_sprites
    
    ;------------------------------------------------------------------------
    ; PLANE 2: pixel_offset=3, mask_bit=4
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0402              ; Map Mask = 0x04 (plane 2)
    out dx, ax
    mov word [bp-2], 3          ; pixel_offset = 3
    mov word [bp-4], 4          ; mask_bit = 4
    call .draw_all_sprites
    
    ;------------------------------------------------------------------------
    ; PLANE 3: pixel_offset=4, mask_bit=8
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0802              ; Map Mask = 0x08 (plane 3)
    out dx, ax
    mov word [bp-2], 4          ; pixel_offset = 4
    mov word [bp-4], 8          ; mask_bit = 8
    call .draw_all_sprites
    
    ;------------------------------------------------------------------------
    ; Restore all planes ONCE at the end
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

.all_done:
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
; Internal subroutine: Draw all sprites for current plane
; Uses parent's stack frame - accesses [bp-2], [bp-4], [bp+6..14]
; Input:
;   [bp-2] = pixel_offset (1-4 for planes 0-3)
;   [bp-4] = mask_bit  
;   [bp+6] = far descriptor pointer
;   [bp+10] = count
;   [bp+12] = dest_stride
;   [bp+14] = src_stride
; Clobbers: AX, BX, CX, DX, SI, DI, DS (ES preserved)
;
; Sprite row format (20 bytes):
;   Col 0: [mask][p0][p1][p2][p3]  offsets 0-4
;   Col 1: [mask][p0][p1][p2][p3]  offsets 5-9
;   Col 2: [mask][p0][p1][p2][p3]  offsets 10-14
;   Col 3: [mask][p0][p1][p2][p3]  offsets 15-19
;
; For plane N: mask at col*5, pixel at col*5 + N + 1
; ============================================================================
.draw_all_sprites:
    lds bx, [bp+6]              ; DS:BX = descriptor pointer
    mov cx, [bp+10]             ; CX = sprite count

.das_sprite_loop:
    push cx                     ; Save sprite counter
    
    ; Load descriptor
    mov di, [bx]                ; DI = dest_vram
    mov si, [bx+2]              ; SI = src_vram (points to row start)
    add bx, 4
    push bx                     ; Save descriptor pointer
    push ds                     ; Save descriptor segment
    
    ; Point DS to VGA for sprite reads
    mov ax, 0xA000
    mov ds, ax
    
    ; Load constants into registers for entire sprite
    mov bx, [bp-2]              ; BX = pixel_offset (constant for all rows)
    mov ch, [bp-4]              ; CH = mask bit (constant for all rows)
    mov dx, [bp+14]             ; DX = src_stride
    
    ; Unrolled 16 rows - no loop overhead!
    ; Macro to process one row
%macro DRAW_ROW 0
    ; Column 0
    mov al, [si]
    test al, ch
    jz %%skip_c0
    mov al, [si+bx]
    mov [es:di], al
%%skip_c0:
    ; Column 1
    mov al, [si+5]
    test al, ch
    jz %%skip_c1
    mov al, [si+bx+5]
    mov [es:di+1], al
%%skip_c1:
    ; Column 2
    mov al, [si+10]
    test al, ch
    jz %%skip_c2
    mov al, [si+bx+10]
    mov [es:di+2], al
%%skip_c2:
    ; Column 3
    mov al, [si+15]
    test al, ch
    jz %%skip_c3
    mov al, [si+bx+15]
    mov [es:di+3], al
%%skip_c3:
    add si, dx                  ; src += src_stride
    add di, [bp-6]              ; dest += dest_stride
%endmacro

    ; Process all 16 rows (unrolled)
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    DRAW_ROW
    
    pop ds                      ; Restore descriptor segment
    pop bx                      ; Restore descriptor pointer
    pop cx                      ; Restore sprite counter
    dec cx
    jnz .das_sprite_loop
    
    ret