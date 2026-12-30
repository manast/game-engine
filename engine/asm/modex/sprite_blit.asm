; ============================================================================
; Mode X Sprite Blitter - Ultra Fast Masked Sprites
; ============================================================================
;
; OVERVIEW
; --------
; Mode X sprites with transparency require special handling because:
; - 4 planes share the same address space (pixel X writes to plane X%4)
; - No hardware transparency in 256-color mode
; - Must read-modify-write for each transparent pixel
;
; ============================================================================
; PLANE 0 SPRITE CACHE ARCHITECTURE (Critical!)
; ============================================================================
;
; Sprites are stored in VRAM PLANE 0 ONLY, providing 4x cache capacity.
;
; WHY THIS WORKS:
;   The VGA has INDEPENDENT read and write plane controls:
;   - Map Mask (3C4h/02h): Which planes receive CPU WRITES (bitmask)
;   - Read Map (3CEh/04h): Which plane CPU READS from (single: 0-3)
;
;   You can READ from plane 0 while WRITING to plane 2!
;
; SPRITE FORMAT (Interleaved Mask):
;   Each row: [mask][p0][p1][p2][p3] × 4 columns = 20 bytes
;   Total: 16 rows × 20 bytes = 320 bytes per sprite
;
;   The p0-p3 bytes are the color values FOR each destination plane,
;   stored as SEQUENTIAL BYTES in plane 0. They are NOT in separate
;   VGA planes!
;
;   Memory in plane 0:
;     0xB000: mask, p0, p1, p2, p3, mask, p0, p1, p2, p3, ...
;             └── col 0 ────────┘  └── col 1 ────────┘
;
; BLITTER OPERATION:
;   1. Set Read Map = 0 ONCE at start (all reads from plane 0)
;   2. For destination plane N (0-3):
;      a. Set Map Mask = (1 << N)  ; writes go to plane N
;      b. Read pixel at offset N+1 ; (p0=1, p1=2, p2=3, p3=4)
;      c. Write to screen          ; goes to plane N!
;
; PERFORMANCE: Same I/O ops as naive approach, but 4× cache capacity!
;   - Set Read Map: 1 time (vs 4 times with per-plane storage)
;   - Set Map Mask: 4 times (same as before)
;   - Memory access: Identical
;
; See docs/SPRITE_CACHE_ARCHITECTURE.md for full explanation.
;
; ============================================================================
; ALTERNATIVE: Compiled Sprites
; ============================================================================
;
; For sparse sprites (>50% transparent), compiled sprites skip transparent
; pixels entirely by encoding only opaque pixels as drawing commands:
;
;   Header:
;     word: total_bytes (size of compiled data)
;     word: width (pixels)
;     word: height (pixels)
;
;   Commands (repeated):
;     byte: command
;       0x00 = END
;       0x01-0x0F = write pixels to planes (bits = plane mask)
;       0x10+ = skip N-16 bytes offset
;     byte: offset within row (0-3 for 16-wide sprite)
;     bytes: pixel values (count = popcount of plane mask)
;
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

; Export symbols for Watcom C
GLOBAL _modex_blit_sprite_16x16
GLOBAL modex_blit_sprite_16x16_
GLOBAL _modex_blit_sprite_fast
GLOBAL modex_blit_sprite_fast_
GLOBAL _modex_blit_sprite_compiled
GLOBAL modex_blit_sprite_compiled_

; ============================================================================
; MACROS
; ============================================================================

; Write one pixel to a specific plane
; Inputs: DI = dest, AL = pixel, %1 = plane (0-3)
%macro WRITE_PLANE 1
    push dx
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    mov al, (1 << %1)
    out dx, al
    pop dx
%endmacro

; ============================================================================
; void modex_blit_sprite_16x16(uint16_t dest, uint16_t src, 
;                               uint16_t stride, uint16_t x_offset)
;
; FAST 16x16 masked sprite blit for Mode X.
; Uses interleaved mask format: for each row, for each byte:
;   [mask_byte][plane0][plane1][plane2][plane3] = 5 bytes
; Total: 16 rows × 4 columns × 5 bytes = 320 bytes per sprite
;
; Mask byte: bit N = 1 means plane N pixel is opaque
;
; Parameters (Watcom large model):
;   [bp+6]  = dest offset in VRAM (screen position, byte-aligned)
;   [bp+8]  = src offset in VRAM (sprite cache)  
;   [bp+10] = destination stride (bytes per scanline, e.g., 168)
;   [bp+12] = x_offset (0-3, sub-byte pixel position)
;
; The x_offset handles sprites not aligned to 4-pixel boundaries.
; For x_offset=0, pixel 0 goes to plane 0, pixel 1 to plane 1, etc.
; For x_offset=1, pixel 0 goes to plane 1, pixel 1 to plane 2, etc.
; ============================================================================
modex_blit_sprite_16x16_:
_modex_blit_sprite_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; ES = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Set GC Read Map to plane 0 (sprite cache is plane 0 only)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004              ; Index 4 (Read Map), data 0x00 (plane 0)
    out dx, ax
    
    ; Load parameters
    mov di, [bp+6]          ; DI = destination
    mov si, [bp+8]          ; SI = source sprite data
    mov bx, [bp+10]         ; BX = stride
    
    ; Calculate stride adjustment: stride - 4 (sprite is 4 bytes wide)
    sub bx, 4
    
    ; Store x_offset in CL for plane rotation
    mov cl, [bp+12]
    and cl, 3               ; Ensure 0-3
    
    ; Process 16 rows
    mov ch, 16              ; Row counter
    
.row_loop:
    ; Process 4 byte columns per row
    push cx
    mov ch, 4               ; Column counter
    
.col_loop:
    ; Load mask byte
    lodsb                   ; AL = mask byte, SI++
    test al, al
    jz .skip_column         ; All transparent, skip
    
    ; AL = mask byte (bit N = plane N is opaque)
    ; Need to rotate mask by x_offset
    push cx
    mov cl, [bp+12]
    and cl, 3
    rol al, cl              ; Rotate mask left by x_offset
    mov ah, al              ; Save rotated mask in AH
    pop cx
    
    ; Process each plane that has opaque pixel
    ; Plane 0 (bit 0 of mask)
    test ah, 0x01
    jz .skip_p0
    push ax
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    mov al, 0x01
    out dx, al
    lodsb                   ; Get plane 0 pixel
    mov [es:di], al         ; Write to VRAM
    pop ax
    jmp .done_p0
.skip_p0:
    inc si                  ; Skip plane 0 pixel data
.done_p0:

    ; Plane 1 (bit 1 of mask)
    test ah, 0x02
    jz .skip_p1
    push ax
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    mov al, 0x02
    out dx, al
    lodsb
    mov [es:di], al
    pop ax
    jmp .done_p1
.skip_p1:
    inc si
.done_p1:

    ; Plane 2 (bit 2 of mask)
    test ah, 0x04
    jz .skip_p2
    push ax
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    mov al, 0x04
    out dx, al
    lodsb
    mov [es:di], al
    pop ax
    jmp .done_p2
.skip_p2:
    inc si
.done_p2:

    ; Plane 3 (bit 3 of mask)
    test ah, 0x08
    jz .skip_p3
    push ax
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    mov al, 0x08
    out dx, al
    lodsb
    mov [es:di], al
    pop ax
    jmp .done_p3
.skip_p3:
    inc si
.done_p3:

    inc di                  ; Next byte column
    dec ch
    jnz .col_loop
    jmp .next_row

.skip_column:
    add si, 4               ; Skip 4 pixel bytes
    inc di                  ; Next byte column  
    dec ch
    jnz .col_loop

.next_row:
    pop cx
    add di, bx              ; Add stride adjustment (stride - 4)
    dec ch
    jnz .row_loop
    
    ; Restore all planes enabled
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    mov al, 0x0F
    out dx, al
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_blit_sprite_fast(uint16_t dest, uint16_t src, uint16_t stride)
;
; ULTRA-FAST 16x16 sprite blit - ALIGNED VERSION
; Assumes sprite X position is aligned to 4-pixel boundary (x_offset = 0)
; Uses fully unrolled loop with inline plane switching
;
; Sprite format: 320 bytes
;   For each row (0-15):
;     For each column (0-3):
;       [mask][p0][p1][p2][p3] = 5 bytes
;
; This version batches plane writes: processes all plane 0 pixels,
; then all plane 1, etc. This minimizes VGA register writes.
;
; Parameters:
;   [bp+6]  = dest offset
;   [bp+8]  = src offset (sprite in VRAM cache)
;   [bp+10] = stride
; ============================================================================
modex_blit_sprite_fast_:
_modex_blit_sprite_fast:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Store parameters
    mov bx, [bp+10]         ; BX = stride
    
    ; Process plane by plane for fewer register switches
    ; This is the key optimization: batch all writes to one plane
    
    mov cx, 4               ; 4 planes
    mov ah, 0x01            ; Starting plane mask
    
.plane_loop:
    push cx
    push ax
    
    ; Set map mask for this plane
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    pop ax
    push ax
    out dx, al              ; Write plane mask (AH)
    
    ; Reset source and dest for this plane
    mov si, [bp+8]          ; SI = sprite source
    mov di, [bp+6]          ; DI = destination
    
    ; Process 16 rows
    mov cl, 16
    
.plane_row:
    push cx
    
    ; Column 0
    lodsb                   ; AL = mask for column 0
    pop cx
    push cx
    mov ch, al              ; Save mask in CH
    
    ; Check if this plane is opaque for column 0
    pop ax
    push ax
    test ch, ah
    jz .p_skip_c0
    ; Load pixel and write
    mov al, [si]            ; Get pixel for this plane
    mov [es:di], al
.p_skip_c0:
    add si, 4               ; Skip to next column's mask (5 bytes total - 1 already read)
    
    ; Column 1
    lodsb
    mov ch, al
    pop ax
    push ax  
    test ch, ah
    jz .p_skip_c1
    mov al, [si]
    mov [es:di+1], al
.p_skip_c1:
    add si, 4
    
    ; Column 2
    lodsb
    mov ch, al
    pop ax
    push ax
    test ch, ah
    jz .p_skip_c2
    mov al, [si]
    mov [es:di+2], al
.p_skip_c2:
    add si, 4
    
    ; Column 3
    lodsb
    mov ch, al
    pop ax
    push ax
    test ch, ah
    jz .p_skip_c3
    mov al, [si]
    mov [es:di+3], al
.p_skip_c3:
    add si, 4
    
    ; Next row
    add di, bx              ; DI += stride
    pop cx
    dec cl
    jnz .plane_row
    
    ; Next plane
    pop ax
    shl ah, 1               ; Next plane mask (0x01, 0x02, 0x04, 0x08)
    pop cx
    dec cx
    jnz .plane_loop
    
    ; Restore all planes
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    mov al, 0x0F
    out dx, al
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_blit_sprite_compiled(uint16_t dest, const uint8_t far *sprite,
;                                  uint16_t stride)
;
; COMPILED SPRITE blit - maximum flexibility and speed for sparse sprites
;
; Compiled sprite format:
;   word: height (pixels)
;   For each row:
;     byte: command count for this row
;     For each command:
;       byte: high nibble = plane mask (0x10-0xF0), low nibble = column (0-3)
;       bytes: pixel values (1-4, based on popcount of plane mask)
;     byte: 0x00 = end of row marker
;
; The compiler tool generates this format from raw sprite data.
; Transparent pixels are simply not encoded.
;
; Parameters:
;   [bp+6]  = dest offset
;   [bp+8]  = sprite data offset (far pointer)
;   [bp+10] = sprite data segment
;   [bp+12] = stride
; ============================================================================
modex_blit_sprite_compiled_:
_modex_blit_sprite_compiled:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; ES = VGA segment for destination
    mov ax, 0xA000
    mov es, ax
    
    ; DS:SI = sprite data (far pointer)
    lds si, [bp+8]
    
    ; Load height
    lodsw                   ; AX = height
    mov cx, ax              ; CX = row counter
    
    ; DI = destination
    mov di, [bp+6]
    ; BX = stride
    mov bx, [bp+12]
    
.comp_row:
    push cx
    push di                 ; Save row start
    
.comp_cmd:
    lodsb                   ; AL = command byte
    test al, al
    jz .comp_row_done       ; 0x00 = end of row
    
    ; Decode: high nibble = plane mask, low nibble = column offset
    mov ah, al
    and ah, 0xF0            ; AH = plane mask << 4
    shr ah, 4               ; AH = plane mask (0x01-0x0F)
    and al, 0x0F            ; AL = column offset
    
    ; Set plane mask
    push ax
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    mov al, ah
    out dx, al
    pop ax
    
    ; Calculate dest: DI + column offset
    push di
    xor ah, ah
    add di, ax              ; DI += column offset
    
    ; Write pixels (count based on plane mask bits set)
    ; For simplicity, write one pixel per plane that's set
    mov al, [si]            ; Get pixel value
    mov [es:di], al
    inc si
    
    pop di
    jmp .comp_cmd
    
.comp_row_done:
    pop di
    add di, bx              ; Next row: DI += stride
    pop cx
    dec cx
    jnz .comp_row
    
    ; Restore all planes
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    inc dx
    mov al, 0x0F
    out dx, al
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; OPTIMIZED BACKGROUND SAVE/RESTORE FOR SPRITE RENDERING
; These functions minimize VGA register switches by batching plane operations.
;
; SCRATCH BUFFER FORMAT (VRAM planar):
;   - 5 bytes × 16 rows = 80 bytes per plane
;   - Each plane's data stored at SAME addresses but on DIFFERENT VRAM planes
;   - Row stride in scratch = 5 bytes
;   - Plane selection via Map Mask (write) / GC Read Map (read)
; ============================================================================

GLOBAL _modex_save_bg_16x16
GLOBAL modex_save_bg_16x16_
GLOBAL _modex_restore_bg_16x16
GLOBAL modex_restore_bg_16x16_
GLOBAL _modex_sprite_blit_fast
GLOBAL modex_sprite_blit_fast_

SCRATCH_COLS    equ 5       ; Always 5 bytes wide
SCRATCH_STRIDE  equ 5       ; 5 bytes per row in scratch

; ============================================================================
; void modex_save_bg_16x16(uint16_t screen, uint16_t scratch, 
;                          uint16_t stride, uint16_t x_offset)
;
; Save background from screen to scratch buffer using VRAM planar format.
; Processes all data for each plane before switching (only 4 plane switches).
;
; Parameters:
;   [bp+6]  = screen address
;   [bp+8]  = scratch address  
;   [bp+10] = stride
;   [bp+12] = x_offset (unused, always save 5 cols)
; ============================================================================
modex_save_bg_16x16_:
_modex_save_bg_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov bx, [bp+10]         ; BX = screen stride
    sub bx, SCRATCH_COLS    ; Pre-compute stride adjustment
    
    ; Process each plane (only 4 total plane switches!)
    xor cx, cx              ; CL = plane counter (0-3)
    
.save_plane_loop:
    ; Set GC Read Map + SEQ Map Mask in fewer port writes
    ; GC Read Map
    mov dx, VGA_GC_INDEX
    mov ah, cl              ; plane number in AH
    mov al, 0x04            ; index in AL
    out dx, ax              ; Write index+data as word
    
    ; SEQ Map Mask  
    mov dx, VGA_SEQ_INDEX
    mov al, 0x02            ; Map Mask index
    mov ah, 1
    shl ah, cl              ; 1 << plane
    out dx, ax              ; Write index+data as word
    
    ; Save all 16 rows for this plane - UNROLLED
    mov si, [bp+6]          ; SI = screen address
    mov di, [bp+8]          ; DI = scratch address
    push cx                 ; Save plane counter
    
    ; 16 rows, 5 bytes each = 80 bytes total
    ; Unroll to 4 iterations of 4 rows each
    mov ch, 4               ; 4 groups of 4 rows
    
.save_4rows:
    ; Row 1
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx              ; screen += stride - 5
    ; Row 2
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    ; Row 3
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    ; Row 4
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    
    dec ch
    jnz .save_4rows
    
    pop cx                  ; Restore plane counter
    inc cl
    cmp cl, 4
    jb .save_plane_loop
    
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_restore_bg_16x16(uint16_t screen, uint16_t scratch,
;                              uint16_t stride, uint16_t x_offset)
;
; Restore background from scratch to screen using VRAM planar format.
; Processes all data for each plane before switching (only 4 plane switches).
;
; Parameters:
;   [bp+6]  = screen address
;   [bp+8]  = scratch address
;   [bp+10] = stride  
;   [bp+12] = x_offset (unused, always restore 5 cols)
; ============================================================================
modex_restore_bg_16x16_:
_modex_restore_bg_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov bx, [bp+10]         ; BX = screen stride
    sub bx, SCRATCH_COLS    ; Pre-compute stride adjustment
    
    ; Process each plane (only 4 total plane switches!)
    xor cx, cx              ; CL = plane counter (0-3)
    
.restore_plane_loop:
    ; Set GC Read Map + SEQ Map Mask in fewer port writes
    ; GC Read Map
    mov dx, VGA_GC_INDEX
    mov ah, cl              ; plane number in AH
    mov al, 0x04            ; index in AL
    out dx, ax              ; Write index+data as word
    
    ; SEQ Map Mask  
    mov dx, VGA_SEQ_INDEX
    mov al, 0x02            ; Map Mask index
    mov ah, 1
    shl ah, cl              ; 1 << plane
    out dx, ax              ; Write index+data as word
    
    ; Restore all 16 rows for this plane - UNROLLED
    mov si, [bp+8]          ; SI = scratch address
    mov di, [bp+6]          ; DI = screen address
    push cx                 ; Save plane counter
    
    ; 16 rows, 5 bytes each = 80 bytes total
    ; Unroll to 4 iterations of 4 rows each
    mov ch, 4               ; 4 groups of 4 rows
    
.restore_4rows:
    ; Row 1
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, bx              ; screen += stride - 5
    ; Row 2
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, bx
    ; Row 3
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, bx
    ; Row 4
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, bx
    
    dec ch
    jnz .restore_4rows
    
    pop cx                  ; Restore plane counter
    inc cl
    cmp cl, 4
    jb .restore_plane_loop
    
    ; Restore all planes enabled
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; index 2, data 0x0F
    out dx, ax
    
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_sprite_blit_fast(uint16_t dest, uint16_t src,
;                              uint16_t stride, uint16_t x_offset)
;
; Blit 16x16 sprite with transparency mask.
; Sprite format: [mask][p0][p1][p2][p3] × 4 cols × 16 rows = 320 bytes
; Processes all pixels for each plane before switching (only 4 plane switches).
;
; OPTIMIZED: Uses computed jump to handle x_offset variations efficiently.
;
; Parameters:
;   [bp+6]  = dest VRAM offset
;   [bp+8]  = src VRAM offset (sprite in cache)
;   [bp+10] = stride
;   [bp+12] = x_offset (0-3)
;
; Local frame:
;   [bp-2]  = x_offset (cached)
;   [bp-4]  = current plane
;   [bp-6]  = row counter
; ============================================================================

; Pixel-to-plane mapping:
; For x_offset X and pixel P at column C:
;   actual_pixel = C * 4 + P + X
;   plane = actual_pixel & 3
;   byte_offset = actual_pixel >> 2
;
; For a given plane PL, the source pixel is at:
;   pixel_index = (PL - X) & 3
;   source byte = col * 5 + 1 + pixel_index  (the +1 skips the mask byte)

modex_sprite_blit_fast_:
_modex_sprite_blit_fast:
    push bp
    mov bp, sp
    sub sp, 6               ; Locals
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Cache x_offset
    mov ax, [bp+12]
    and al, 3
    mov [bp-2], al
    
    ; Set GC Read Map to plane 0 ONCE (sprite cache is plane 0 only)
    ; This gives 4x more sprite cache capacity!
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004              ; Index 4 (Read Map), data 0x00 (plane 0)
    out dx, ax
    
    ; Process each plane (only 4 plane switches for WRITES!)
    mov byte [bp-4], 0
    
.plane_loop:
    ; Set Map Mask with word write (for WRITES to destination plane)
    mov dx, VGA_SEQ_INDEX
    mov cl, [bp-4]
    mov al, 0x02
    mov ah, 1
    shl ah, cl
    out dx, ax
    
    ; Read Map stays at plane 0 (sprite cache is plane 0 only)
    
    mov si, [bp+8]          ; SI = sprite start (reset per plane)
    mov di, [bp+6]          ; DI = screen start (reset per plane)
    
    ; Calculate pixel_index for this plane: (plane - x_offset) & 3
    mov al, [bp-4]
    sub al, [bp-2]
    and al, 3
    mov bl, al              ; BL = pixel_index for this plane (constant for all columns!)
    
    mov byte [bp-6], 16     ; 16 rows
    
.row_loop:
    ; For this row, scan all 4 columns
    ; Each column: si+0=mask, si+1..4=pixels
    ; We only care about pixel_index BL from each column
    
    push di                 ; Save row start
    push si                 ; Save sprite row start
    
    ; Calculate mask bit for our pixel: 1 << pixel_index
    mov cl, bl
    mov ch, 1
    shl ch, cl              ; CH = mask bit (1 << pixel_index)
    
    ; === COLUMN 0 (pixels 0-3 -> actual 0-3 + x_offset) ===
    ; Byte offset for pixel at col 0: (0 + pixel_index + x_offset) >> 2
    mov al, bl
    add al, [bp-2]          ; AL = pixel_index + x_offset
    mov cl, al              ; Save for later
    shr al, 2               ; AL = byte offset
    
    mov ah, [si]            ; AH = mask
    test ah, ch             ; Check our pixel's mask bit
    jz .skip_c0
    
    ; Read pixel: si[1 + pixel_index]
    push bx
    xor bh, bh
    mov dl, [si + bx + 1]   ; DL = pixel value
    pop bx
    
    ; Write to di + byte_offset (AL has byte offset)
    push di
    xor ah, ah
    add di, ax              ; DI = dest + byte_offset
    mov [di], dl
    pop di
    
.skip_c0:
    add si, 5               ; Next column
    
    ; === COLUMN 1 (pixels 4-7 -> actual 4-7 + x_offset) ===
    ; Byte offset: (4 + pixel_index + x_offset) >> 2
    mov al, bl
    add al, [bp-2]
    add al, 4               ; + column * 4
    mov cl, al
    shr al, 2               ; AL = byte offset
    
    mov ah, [si]            ; mask
    test ah, ch
    jz .skip_c1
    
    push bx
    xor bh, bh
    mov dl, [si + bx + 1]
    pop bx
    push di
    xor ah, ah
    add di, ax
    mov [di], dl
    pop di
    
.skip_c1:
    add si, 5
    
    ; === COLUMN 2 (pixels 8-11 -> actual 8-11 + x_offset) ===
    mov al, bl
    add al, [bp-2]
    add al, 8
    mov cl, al
    shr al, 2
    
    mov ah, [si]
    test ah, ch
    jz .skip_c2
    
    push bx
    xor bh, bh
    mov dl, [si + bx + 1]
    pop bx
    push di
    xor ah, ah
    add di, ax
    mov [di], dl
    pop di
    
.skip_c2:
    add si, 5
    
    ; === COLUMN 3 (pixels 12-15 -> actual 12-15 + x_offset) ===
    mov al, bl
    add al, [bp-2]
    add al, 12
    mov cl, al
    shr al, 2
    
    mov ah, [si]
    test ah, ch
    jz .skip_c3
    
    push bx
    xor bh, bh
    mov dl, [si + bx + 1]
    pop bx
    push di
    xor ah, ah
    add di, ax
    mov [di], dl
    pop di
    
.skip_c3:
    pop si                  ; Restore SI
    pop di                  ; Restore DI
    
    ; Next row
    add si, 20              ; 4 cols × 5 bytes
    add di, [bp+10]         ; + stride
    
    dec byte [bp-6]
    jnz .row_loop
    
    ; Next plane
    inc byte [bp-4]
    cmp byte [bp-4], 4
    jb .plane_loop
    
    ; Restore all planes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    
    pop dx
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
; SINGLE-PLANE VERSIONS - For batching all sprites per plane
; These take 'plane' as a parameter and only process ONE plane.
; Caller sets up plane registers ONCE, then calls for ALL sprites.
; ============================================================================

; ============================================================================
; void modex_set_plane_read_write(uint16_t plane)
; 
; Set both read and write to the specified plane.
; Call this ONCE, then process ALL sprites for this plane.
; ============================================================================
global modex_set_plane_read_write_
global _modex_set_plane_read_write
modex_set_plane_read_write_:
_modex_set_plane_read_write:
    push bp
    mov bp, sp
    push cx
    push dx
    
    mov cl, [bp+6]          ; CL = plane (0-3)
    
    ; GC Read Map
    mov dx, VGA_GC_INDEX
    mov ah, cl
    mov al, 0x04
    out dx, ax
    
    ; SEQ Map Mask
    mov dx, VGA_SEQ_INDEX
    mov al, 0x02
    mov ah, 1
    shl ah, cl
    out dx, ax
    
    pop dx
    pop cx
    pop bp
    retf


; ============================================================================
; void modex_restore_all_planes(void)
;
; Restore Map Mask to all planes (0x0F). Call after processing all planes.
; ============================================================================
global modex_restore_all_planes_
global _modex_restore_all_planes
modex_restore_all_planes_:
_modex_restore_all_planes:
    push dx
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; index 2, data 0x0F
    out dx, ax
    pop dx
    retf


; ============================================================================
; void modex_save_bg_plane(uint16_t screen, uint16_t scratch, uint16_t stride)
;
; LEGACY: Save background for ONE plane (plane must be pre-set)
; DEPRECATED: Use modex_save_bg_latch() instead for 4x speed!
; ============================================================================
global modex_save_bg_plane_
global _modex_save_bg_plane
modex_save_bg_plane_:
_modex_save_bg_plane:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx

    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov si, [bp+6]          ; SI = screen
    mov di, [bp+8]          ; DI = scratch
    mov bx, [bp+10]         ; BX = stride
    sub bx, SCRATCH_COLS    ; Pre-compute stride adjustment
    
    ; 16 rows × 5 bytes, fully unrolled
%rep 16
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
%endrep
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_restore_bg_plane(uint16_t screen, uint16_t scratch, uint16_t stride)
;
; LEGACY: Restore background for ONE plane (plane must be pre-set)
; DEPRECATED: Use modex_restore_bg_latch() instead for 4x speed!
; ============================================================================
global modex_restore_bg_plane_
global _modex_restore_bg_plane
modex_restore_bg_plane_:
_modex_restore_bg_plane:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx

    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov si, [bp+8]          ; SI = scratch (source)
    mov di, [bp+6]          ; DI = screen (dest)
    mov bx, [bp+10]         ; BX = stride
    sub bx, SCRATCH_COLS
    
    ; 16 rows × 5 bytes, fully unrolled
%rep 16
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, bx
%endrep
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_save_bg_plane_strided(uint16_t screen, uint16_t scratch,
;                                  uint16_t screen_stride, uint16_t scratch_stride)
;
; Save background for ONE plane with strided scratch rows.
; REQUIREMENT: Plane must be set via modex_set_plane_read_write() first.
; ============================================================================
global modex_save_bg_plane_strided_
global _modex_save_bg_plane_strided
modex_save_bg_plane_strided_:
_modex_save_bg_plane_strided:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    mov ax, 0xA000
    mov es, ax
    mov ds, ax

    mov si, [bp+6]          ; SI = screen
    mov di, [bp+8]          ; DI = scratch
    mov bx, [bp+10]         ; BX = screen_stride
    sub bx, SCRATCH_COLS    ; BX = screen_stride - 5
    mov cx, [bp+12]         ; CX = scratch_stride
    sub cx, SCRATCH_COLS    ; CX = scratch_stride - 5

    ; 16 rows × 5 bytes, fully unrolled
%rep 16
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, cx
%endrep

    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_restore_bg_plane_strided(uint16_t screen, uint16_t scratch,
;                                     uint16_t screen_stride, uint16_t scratch_stride)
;
; Restore background for ONE plane with strided scratch rows.
; REQUIREMENT: Plane must be set via modex_set_plane_read_write() first.
; ============================================================================
global modex_restore_bg_plane_strided_
global _modex_restore_bg_plane_strided
modex_restore_bg_plane_strided_:
_modex_restore_bg_plane_strided:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    mov ax, 0xA000
    mov es, ax
    mov ds, ax

    mov si, [bp+8]          ; SI = scratch (source)
    mov di, [bp+6]          ; DI = screen (dest)
    mov bx, [bp+10]         ; BX = screen_stride
    sub bx, SCRATCH_COLS    ; BX = screen_stride - 5
    mov cx, [bp+12]         ; CX = scratch_stride
    sub cx, SCRATCH_COLS    ; CX = scratch_stride - 5

    ; 16 rows × 5 bytes, fully unrolled
%rep 16
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, cx
    add di, bx
%endrep

    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_sprite_blit_plane_color0_strided(uint16_t dest, uint16_t src,
;                                             uint16_t dest_stride, uint16_t src_stride,
;                                             uint16_t x_offset, uint16_t plane)
;
; COLOR0 precise blit for STRIDED sprite storage (no mask).
; Reads sprite data from plane 0 cache with row spacing of src_stride.
; REQUIREMENT: Plane must be set via modex_set_plane_read_write() first.
; ============================================================================
global modex_sprite_blit_plane_color0_strided_
global _modex_sprite_blit_plane_color0_strided
modex_sprite_blit_plane_color0_strided_:
_modex_sprite_blit_plane_color0_strided:
    push bp
    mov bp, sp
    sub sp, 4               ; [bp-2]=src_stride, [bp-4]=dest_stride
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov ax, 0xA000
    mov es, ax
    mov ds, ax

    ; Ensure reads come from plane 0 (sprite cache)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004          ; Read Map = plane 0
    out dx, ax

    mov ax, [bp+12]
    mov [bp-4], ax          ; dest_stride
    mov ax, [bp+10]
    mov [bp-2], ax          ; src_stride

    mov si, [bp+8]          ; SI = sprite source (plane 0)
    mov di, [bp+6]          ; DI = dest

    ; pixel_index = (plane - x_offset) & 3
    mov al, [bp+16]         ; plane
    sub al, [bp+14]         ; plane - x_offset
    and al, 3
    mov bl, al
    xor bh, bh

    ; byte_offset = (plane < x_offset) ? 1 : 0
    mov al, [bp+16]
    cmp al, [bp+14]
    jb .c0_byte1

.c0_byte0:
    mov cx, 16
.c0_loop0:
    mov al, [si+bx]
    test al, al
    jz .c0_skip0
    mov [es:di], al
.c0_skip0:
    mov al, [si+4+bx]
    test al, al
    jz .c0_skip1
    mov [es:di+1], al
.c0_skip1:
    mov al, [si+8+bx]
    test al, al
    jz .c0_skip2
    mov [es:di+2], al
.c0_skip2:
    mov al, [si+12+bx]
    test al, al
    jz .c0_skip3
    mov [es:di+3], al
.c0_skip3:
    add si, [bp-2]
    add di, [bp-4]
    dec cx
    jnz .c0_loop0
    jmp .c0_done

.c0_byte1:
    mov cx, 16
.c0_loop1:
    mov al, [si+bx]
    test al, al
    jz .c1_skip0
    mov [es:di+1], al
.c1_skip0:
    mov al, [si+4+bx]
    test al, al
    jz .c1_skip1
    mov [es:di+2], al
.c1_skip1:
    mov al, [si+8+bx]
    test al, al
    jz .c1_skip2
    mov [es:di+3], al
.c1_skip2:
    mov al, [si+12+bx]
    test al, al
    jz .c1_skip3
    mov [es:di+4], al
.c1_skip3:
    add si, [bp-2]
    add di, [bp-4]
    dec cx
    jnz .c0_loop1

.c0_done:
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
; WRITE MODE 1 LATCH COPY - Abrash's technique from the Black Book!
; Copies ALL 4 planes simultaneously with a single read+write.
; This is 4x faster than per-plane copying!
;
; How it works:
;   1. Set Write Mode 1 (GC Mode register = 0x01)
;   2. Set Map Mask to 0x0F (all planes writable)
;   3. Read byte from VRAM → fills ALL 4 latches (32 bits!)
;   4. Write byte to VRAM → copies all 4 latches (CPU data ignored)
;
; Result: 4 pixels copied in 2 memory operations!
; ============================================================================

; ============================================================================
; void modex_save_bg_latch(uint16_t screen, uint16_t scratch, uint16_t stride)
;
; Save 16x16 background using Write Mode 1 latch copy.
; Copies ALL 4 planes at once - no plane switching needed!
;
; Parameters:
;   [bp+6]  = screen VRAM offset (source)
;   [bp+8]  = scratch VRAM offset (destination)
;   [bp+10] = screen stride
; ============================================================================
global modex_save_bg_latch_
global _modex_save_bg_latch
modex_save_bg_latch_:
_modex_save_bg_latch:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push dx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Set Write Mode 1 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105          ; Index 5 (GC Mode), data 0x41 (Write Mode 1 + bit 6)
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; Index 2 (Map Mask), data 0x0F (all planes)
    out dx, ax
    
    mov si, [bp+6]          ; SI = screen (source)
    mov di, [bp+8]          ; DI = scratch (destination)
    mov bx, [bp+10]         ; BX = screen stride
    sub bx, SCRATCH_COLS    ; stride adjustment
    
    ; 16 rows × 5 bytes - movsb triggers latch read+write!
%rep 16
    movsb                   ; Read loads 4 latches, write copies all 4!
    movsb
    movsb
    movsb
    movsb
    add si, bx              ; Next screen row
%endrep
    
    ; Restore Write Mode 0 (preserve bit 6)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005          ; Index 5, data 0x40 (Write Mode 0 + bit 6)
    out dx, ax
    
    pop dx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_restore_bg_latch(uint16_t screen, uint16_t scratch, uint16_t stride)
;
; Restore 16x16 background using Write Mode 1 latch copy.
; Copies ALL 4 planes at once - no plane switching needed!
;
; Parameters:
;   [bp+6]  = screen VRAM offset (destination)
;   [bp+8]  = scratch VRAM offset (source)
;   [bp+10] = screen stride
; ============================================================================
global modex_restore_bg_latch_
global _modex_restore_bg_latch
modex_restore_bg_latch_:
_modex_restore_bg_latch:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push dx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Set Write Mode 1 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105          ; Index 5 (GC Mode), data 0x41 (Write Mode 1 + bit 6)
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; Index 2 (Map Mask), data 0x0F (all planes)
    out dx, ax
    
    mov si, [bp+8]          ; SI = scratch (source)
    mov di, [bp+6]          ; DI = screen (destination)
    mov bx, [bp+10]         ; BX = screen stride
    sub bx, SCRATCH_COLS    ; stride adjustment
    
    ; 16 rows × 5 bytes - movsb triggers latch read+write!
%rep 16
    movsb                   ; Read loads 4 latches, write copies all 4!
    movsb
    movsb
    movsb
    movsb
    add di, bx              ; Next screen row
%endrep
    
    ; Restore Write Mode 0 (preserve bit 6)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005          ; Index 5, data 0x40 (Write Mode 0 + bit 6)
    out dx, ax
    
    pop dx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_sprite_blit_plane(uint16_t dest, uint16_t src, uint16_t stride,
;                               uint16_t x_offset, uint16_t plane)
;
; Blit sprite for ONE plane only.
; OPTIMIZED: Pre-compute constants, use %rep for column unrolling.
;
; NOTE: Sprite cache is stored in PLANE 0 ONLY for 4x capacity.
;       This function sets Read Map to 0 internally while writing to dest plane.
;       The caller's Map Mask setting is preserved.
;
; Parameters:
;   [bp+6]  = dest VRAM offset
;   [bp+8]  = src VRAM offset (sprite in cache)
;   [bp+10] = stride
;   [bp+12] = x_offset (0-3)
;   [bp+14] = plane (0-3)
; ============================================================================
global modex_sprite_blit_plane_
global _modex_sprite_blit_plane
modex_sprite_blit_plane_:
_modex_sprite_blit_plane:
    push bp
    mov bp, sp
    sub sp, 6               ; Locals at [bp-2] through [bp-5]
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Set GC Read Map to plane 0 (sprite cache is plane 0 only)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004              ; Index 4 (Read Map), data 0x00 (plane 0)
    out dx, ax
    
    mov si, [bp+8]          ; SI = sprite start
    mov di, [bp+6]          ; DI = screen start
    
    ; Cache x_offset in BH
    mov bh, [bp+12]
    
    ; Calculate pixel_index = (plane - x_offset) & 3
    mov al, [bp+14]
    sub al, bh
    and al, 3
    mov bl, al              ; BL = pixel_index (constant)
    
    ; Calculate mask_bit = 1 << pixel_index
    mov cl, bl
    mov ch, 1
    shl ch, cl              ; CH = mask_bit (constant)
    
    ; Pre-compute byte offsets for each column on stack
    ; [bp-2]=col0, [bp-3]=col1, [bp-4]=col2, [bp-5]=col3
    mov al, bl
    add al, bh              ; pixel_index + x_offset
    mov cl, al              ; Save base
    
%assign COL 0
%rep 4
    mov al, cl
    add al, COL * 4
    shr al, 2
    mov [bp - 2 - COL], al
%assign COL COL+1
%endrep
    
    mov dh, 16              ; DH = row counter
    
.row_loop_opt:
    ; Column 0
    mov ah, [si]
    test ah, ch
    jz .skip_c0
    mov al, bl
    xor ah, ah
    add ax, si
    inc ax
    push bx
    mov bx, ax
    mov dl, [bx]
    pop bx
    mov al, [bp - 2]
    xor ah, ah
    add ax, di
    push bx
    mov bx, ax
    mov [bx], dl
    pop bx
.skip_c0:

    ; Column 1
    mov ah, [si + 5]
    test ah, ch
    jz .skip_c1
    mov al, bl
    xor ah, ah
    add ax, si
    add ax, 6
    push bx
    mov bx, ax
    mov dl, [bx]
    pop bx
    mov al, [bp - 3]
    xor ah, ah
    add ax, di
    push bx
    mov bx, ax
    mov [bx], dl
    pop bx
.skip_c1:

    ; Column 2
    mov ah, [si + 10]
    test ah, ch
    jz .skip_c2
    mov al, bl
    xor ah, ah
    add ax, si
    add ax, 11
    push bx
    mov bx, ax
    mov dl, [bx]
    pop bx
    mov al, [bp - 4]
    xor ah, ah
    add ax, di
    push bx
    mov bx, ax
    mov [bx], dl
    pop bx
.skip_c2:

    ; Column 3
    mov ah, [si + 15]
    test ah, ch
    jz .skip_c3
    mov al, bl
    xor ah, ah
    add ax, si
    add ax, 16
    push bx
    mov bx, ax
    mov dl, [bx]
    pop bx
    mov al, [bp - 5]
    xor ah, ah
    add ax, di
    push bx
    mov bx, ax
    mov [bx], dl
    pop bx
.skip_c3:

    add si, 20              ; Next sprite row
    add di, [bp+10]         ; + stride
    
    dec dh
    jnz .row_loop_opt
    
    pop dx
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
; BATCH SPRITE OPERATIONS - Process ALL sprites in one call
; ============================================================================
;
; sprite_update_t structure layout (13 bytes):
;   offset 0:  uint16_t old_screen
;   offset 2:  uint16_t new_screen
;   offset 4:  uint16_t scratch
;   offset 6:  uint16_t sprite_src
;   offset 8:  uint8_t  new_x_offset
;   offset 9:  uint8_t  has_old
;   offset 10: uint8_t  needs_restore_only
;   (padded to 12 bytes typically, but let's use 13 to match actual size)
;
SPRITE_UPDATE_SIZE equ 13   ; Watcom packs to 1, but let's be safe

; Offsets within sprite_update_t
SU_OLD_SCREEN       equ 0
SU_NEW_SCREEN       equ 2
SU_SCRATCH          equ 4
SU_SPRITE_SRC       equ 6
SU_NEW_X_OFFSET     equ 8
SU_HAS_OLD          equ 9
SU_NEEDS_RESTORE    equ 10


; ============================================================================
; void modex_batch_restore_plane(const sprite_update_t far *updates,
;                                 uint16_t count, uint16_t stride)
;
; Restore ALL sprite backgrounds for ONE plane (plane must be pre-set).
; Skips entries where has_old == 0.
;
; Parameters:
;   [bp+6]  = updates segment
;   [bp+8]  = updates offset
;   [bp+10] = count
;   [bp+12] = stride
; ============================================================================
global modex_batch_restore_plane_
global _modex_batch_restore_plane
modex_batch_restore_plane_:
_modex_batch_restore_plane:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; ES = VGA segment for writes
    mov ax, 0xA000
    mov es, ax
    
    ; Load updates pointer
    mov ax, [bp+6]          ; Segment
    mov ds, ax              ; DS = updates segment
    mov bx, [bp+8]          ; BX = updates offset (pointer to array)
    
    mov cx, [bp+10]         ; CX = count
    test cx, cx
    jz .restore_batch_done
    
    ; Pre-compute stride adjustment
    mov ax, [bp+12]         ; AX = stride
    sub ax, SCRATCH_COLS    ; stride - 5
    push ax                 ; Save stride adjustment on stack
    
.restore_batch_loop:
    ; Check has_old flag
    mov al, [bx + SU_HAS_OLD]
    test al, al
    jz .restore_batch_next
    
    ; Get scratch and screen addresses
    mov si, [bx + SU_SCRATCH]     ; SI = scratch (source)
    mov di, [bx + SU_OLD_SCREEN]  ; DI = screen (dest)
    
    ; Save BX (array pointer) and CX (count)
    push bx
    push cx
    
    ; ES already = VGA, but we need DS = VGA for reading scratch
    push ds
    mov ax, 0xA000
    mov ds, ax
    
    ; Get stride adjustment from stack (it's at [bp-2] after the push)
    mov bx, [bp-2]          ; BX = stride - 5
    
    ; Copy 16 rows × 5 bytes
    mov ch, 4               ; 4 groups of 4 rows
    
.restore_batch_4rows:
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, bx
    dec ch
    jnz .restore_batch_4rows
    
    pop ds                  ; Restore DS = updates segment
    pop cx
    pop bx
    
.restore_batch_next:
    add bx, SPRITE_UPDATE_SIZE  ; Next entry
    dec cx
    jnz .restore_batch_loop
    
    add sp, 2               ; Pop stride adjustment
    
.restore_batch_done:
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_batch_save_plane(const sprite_update_t far *updates,
;                              uint16_t count, uint16_t stride)
;
; Save ALL sprite backgrounds for ONE plane (plane must be pre-set).
; Skips entries where needs_restore_only == 1.
;
; Parameters:
;   [bp+6]  = updates segment
;   [bp+8]  = updates offset
;   [bp+10] = count
;   [bp+12] = stride
; ============================================================================
global modex_batch_save_plane_
global _modex_batch_save_plane
modex_batch_save_plane_:
_modex_batch_save_plane:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; ES = VGA segment for writes to scratch
    mov ax, 0xA000
    mov es, ax
    
    ; Load updates pointer
    mov ax, [bp+6]
    mov ds, ax
    mov bx, [bp+8]
    
    mov cx, [bp+10]
    test cx, cx
    jz .save_batch_done
    
    ; Pre-compute stride adjustment
    mov ax, [bp+12]
    sub ax, SCRATCH_COLS
    push ax
    
.save_batch_loop:
    ; Check needs_restore_only flag (skip if true)
    mov al, [bx + SU_NEEDS_RESTORE]
    test al, al
    jnz .save_batch_next
    
    ; Get screen (source) and scratch (dest) addresses
    mov si, [bx + SU_NEW_SCREEN]  ; SI = screen (source)
    mov di, [bx + SU_SCRATCH]     ; DI = scratch (dest)
    
    push bx
    push cx
    
    ; DS = VGA for reading screen
    push ds
    mov ax, 0xA000
    mov ds, ax
    
    mov bx, [bp-2]          ; BX = stride - 5
    
    mov ch, 4
    
.save_batch_4rows:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    dec ch
    jnz .save_batch_4rows
    
    pop ds
    pop cx
    pop bx
    
.save_batch_next:
    add bx, SPRITE_UPDATE_SIZE
    dec cx
    jnz .save_batch_loop
    
    add sp, 2
    
.save_batch_done:
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_batch_blit_plane(const sprite_update_t far *updates,
;                              uint16_t count, uint16_t stride, uint16_t plane)
;
; Blit ALL sprites for ONE plane (plane must be pre-set for writes).
; Skips entries where needs_restore_only == 1.
;
; Parameters:
;   [bp+6]  = updates segment
;   [bp+8]  = updates offset
;   [bp+10] = count
;   [bp+12] = stride
;   [bp+14] = plane
; ============================================================================
global modex_batch_blit_plane_
global _modex_batch_blit_plane
modex_batch_blit_plane_:
_modex_batch_blit_plane:
    push bp
    mov bp, sp
    sub sp, 4               ; Locals: [bp-2]=pixel_index, [bp-4]=mask_bit
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    ; ES = VGA
    mov ax, 0xA000
    mov es, ax
    
    ; Load updates pointer
    mov ax, [bp+6]
    mov ds, ax
    mov bx, [bp+8]          ; BX = array pointer
    
    mov cx, [bp+10]         ; CX = count
    test cx, cx
    jz .blit_batch_done
    
.blit_batch_loop:
    push cx                 ; Save sprite counter
    push bx                 ; Save array pointer
    
    ; Check needs_restore_only flag
    mov al, [bx + SU_NEEDS_RESTORE]
    test al, al
    jnz .blit_batch_next_pop
    
    ; Get sprite parameters
    mov di, [bx + SU_NEW_SCREEN]  ; DI = screen dest
    mov si, [bx + SU_SPRITE_SRC]  ; SI = sprite source
    mov al, [bx + SU_NEW_X_OFFSET]
    xor ah, ah
    push ax                 ; Save x_offset for later
    
    ; Switch to VGA segment for both source and dest
    mov ax, 0xA000
    mov ds, ax
    
    ; Calculate pixel_index = (plane - x_offset) & 3
    mov al, [bp+14]         ; plane
    pop cx                  ; CX = x_offset (just pushed)
    push cx                 ; Keep it on stack
    sub al, cl
    and al, 3
    mov [bp-2], al          ; pixel_index
    
    ; Calculate mask_bit = 1 << pixel_index
    mov cl, al
    mov al, 1
    shl al, cl
    mov [bp-4], al          ; mask_bit
    
    ; Process 16 rows
    mov dh, 16
    
.blit_row:
    push di
    push si
    
    mov bl, [bp-2]          ; BL = pixel_index
    mov ch, [bp-4]          ; CH = mask_bit
    pop ax                  ; Get x_offset from stack
    push ax
    mov cl, al              ; CL = x_offset
    
    ; === COLUMN 0 ===
    mov al, bl
    add al, cl              ; + x_offset
    shr al, 2
    mov ah, [si]            ; mask
    test ah, ch
    jz .bc0_skip
    push bx
    xor bh, bh
    mov dl, [si + bx + 1]
    pop bx
    push di
    xor ah, ah
    add di, ax
    mov [di], dl
    pop di
.bc0_skip:
    add si, 5
    
    ; === COLUMN 1 ===
    mov al, bl
    add al, cl
    add al, 4
    shr al, 2
    mov ah, [si]
    test ah, ch
    jz .bc1_skip
    push bx
    xor bh, bh
    mov dl, [si + bx + 1]
    pop bx
    push di
    xor ah, ah
    add di, ax
    mov [di], dl
    pop di
.bc1_skip:
    add si, 5
    
    ; === COLUMN 2 ===
    mov al, bl
    add al, cl
    add al, 8
    shr al, 2
    mov ah, [si]
    test ah, ch
    jz .bc2_skip
    push bx
    xor bh, bh
    mov dl, [si + bx + 1]
    pop bx
    push di
    xor ah, ah
    add di, ax
    mov [di], dl
    pop di
.bc2_skip:
    add si, 5
    
    ; === COLUMN 3 ===
    mov al, bl
    add al, cl
    add al, 12
    shr al, 2
    mov ah, [si]
    test ah, ch
    jz .bc3_skip
    push bx
    xor bh, bh
    mov dl, [si + bx + 1]
    pop bx
    push di
    xor ah, ah
    add di, ax
    mov [di], dl
    pop di
.bc3_skip:
    
    pop si
    pop di
    add si, 20              ; Next sprite row
    add di, [bp+12]         ; + stride
    
    dec dh
    jnz .blit_row
    
    pop ax                  ; Discard x_offset
    
    ; Restore DS to updates segment
    mov ax, [bp+6]
    mov ds, ax
    jmp .blit_batch_next
    
.blit_batch_next_pop:
.blit_batch_next:
    pop bx                  ; Restore array pointer
    pop cx                  ; Restore sprite counter
    add bx, SPRITE_UPDATE_SIZE
    dec cx
    jnz .blit_batch_loop
    
.blit_batch_done:
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    add sp, 4
    pop bp
    retf


; ============================================================================
; 4-PIXEL ALIGNED LATCH COPY - Ultra fast for aligned sprites!
;
; These functions are optimized for sprites at 4-pixel boundaries where
; x_offset = 0. Since both source and dest are aligned, we can use Write
; Mode 1 latch copy which handles ALL 4 planes simultaneously!
;
; Key differences from generic latch copy:
; - Only 4 bytes per row (not 5) - no sub-pixel offset means exact tile fit
; - Scratch buffer stride is 4 (vs 5)
; - 4x faster than per-plane approach!
; ============================================================================

ALIGNED_SCRATCH_COLS    equ 4   ; 4 bytes per row for aligned sprites

; ============================================================================
; void modex_save_bg_aligned(uint16_t screen, uint16_t scratch, uint16_t stride)
;
; Save 16x16 background for 4-pixel aligned sprites using Write Mode 1.
; REQUIREMENT: screen address must be 4-pixel aligned (x % 4 == 0)
;
; Parameters:
;   [bp+6]  = screen VRAM offset (source, must be aligned)
;   [bp+8]  = scratch VRAM offset (destination)
;   [bp+10] = screen stride
; ============================================================================
global modex_save_bg_aligned_
global _modex_save_bg_aligned
modex_save_bg_aligned_:
_modex_save_bg_aligned:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push dx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Set Write Mode 1 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105          ; Index 5 (GC Mode), data 0x41 (Write Mode 1 + bit 6)
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; Index 2 (Map Mask), data 0x0F (all planes)
    out dx, ax
    
    mov si, [bp+6]          ; SI = screen (source)
    mov di, [bp+8]          ; DI = scratch (destination)
    mov bx, [bp+10]         ; BX = screen stride
    sub bx, ALIGNED_SCRATCH_COLS  ; stride adjustment (stride - 4)
    
    ; 16 rows × 4 bytes - movsb triggers latch read+write!
%rep 16
    movsb                   ; Read loads 4 latches, write copies all 4!
    movsb
    movsb
    movsb
    add si, bx              ; Next screen row
%endrep
    
    ; Restore Write Mode 0 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005          ; Index 5, data 0x40 (Write Mode 0 + bit 6)
    out dx, ax
    
    pop dx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_restore_bg_aligned(uint16_t screen, uint16_t scratch, uint16_t stride)
;
; Restore 16x16 background for 4-pixel aligned sprites using Write Mode 1.
; REQUIREMENT: screen address must be 4-pixel aligned (x % 4 == 0)
;
; Parameters:
;   [bp+6]  = screen VRAM offset (destination, must be aligned)
;   [bp+8]  = scratch VRAM offset (source)
;   [bp+10] = screen stride
; ============================================================================
global modex_restore_bg_aligned_
global _modex_restore_bg_aligned
modex_restore_bg_aligned_:
_modex_restore_bg_aligned:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push dx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Set Write Mode 1 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105          ; Index 5 (GC Mode), data 0x41 (Write Mode 1 + bit 6)
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; Index 2 (Map Mask), data 0x0F (all planes)
    out dx, ax
    
    mov si, [bp+8]          ; SI = scratch (source)
    mov di, [bp+6]          ; DI = screen (destination)
    mov bx, [bp+10]         ; BX = screen stride
    sub bx, ALIGNED_SCRATCH_COLS  ; stride adjustment (stride - 4)
    
    ; 16 rows × 4 bytes - movsb triggers latch read+write!
%rep 16
    movsb                   ; Read loads 4 latches, write copies all 4!
    movsb
    movsb
    movsb
    add di, bx              ; Next screen row
%endrep
    
    ; Restore Write Mode 0 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005          ; Index 5, data 0x40 (Write Mode 0 + bit 6)
    out dx, ax
    
    pop dx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; BATCHED WRITE MODE 1 FUNCTIONS
;
; These functions allow setting up Write Mode 1 ONCE, then doing multiple
; latch copy operations, then restoring Write Mode 0 ONCE.
;
; Usage:
;   modex_set_write_mode_1()         ; Setup once
;   modex_latch_copy_4x16(...)       ; Call for each sprite (no setup/teardown!)
;   modex_latch_copy_4x16(...)
;   modex_latch_copy_4x16(...)
;   modex_restore_write_mode_0()     ; Teardown once
;
; This is 4x faster than calling modex_save/restore_bg_aligned for each sprite!
; ============================================================================

; ============================================================================
; void modex_set_write_mode_1(void)
;
; Set VGA to Write Mode 1 and enable all planes.
; Call ONCE before a batch of latch copy operations.
; CRITICAL: Must keep bit 6 set for 256-color Mode X!
; ============================================================================
global modex_set_write_mode_1_
global _modex_set_write_mode_1
modex_set_write_mode_1_:
_modex_set_write_mode_1:
    push dx
    
    ; Set Write Mode 1 + bit 6 (256-color mode)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105          ; Index 5 (GC Mode), data 0x41 (Write Mode 1 + bit 6)
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; Index 2 (Map Mask), data 0x0F (all planes)
    out dx, ax
    
    pop dx
    retf


; ============================================================================
; void modex_restore_write_mode_0(void)
;
; Restore VGA to Write Mode 0 while keeping bit 6 for 256-color Mode X.
; Call ONCE after a batch of latch copy operations.
; CRITICAL: Must keep bit 6 set or display corruption occurs!
; ============================================================================
global modex_restore_write_mode_0_
global _modex_restore_write_mode_0
modex_restore_write_mode_0_:
_modex_restore_write_mode_0:
    push dx
    
    ; Restore Write Mode 0 + bit 6 (256-color mode)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005          ; Index 5, data 0x40 (Write Mode 0 + bit 6)
    out dx, ax
    
    pop dx
    retf


; ============================================================================
; void modex_latch_save_4x16(uint16_t screen, uint16_t scratch, uint16_t stride)
;
; INNER latch copy: screen -> scratch (4 bytes × 16 rows)
; ASSUMES Write Mode 1 is already set! Does NOT setup/teardown VGA mode.
; Use with modex_set_write_mode_1() / modex_restore_write_mode_0()
;
; Parameters:
;   [bp+6]  = screen VRAM offset (source)
;   [bp+8]  = scratch VRAM offset (destination)
;   [bp+10] = screen stride
; ============================================================================
global modex_latch_save_4x16_
global _modex_latch_save_4x16
modex_latch_save_4x16_:
_modex_latch_save_4x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov si, [bp+6]          ; SI = screen (source)
    mov di, [bp+8]          ; DI = scratch (destination)
    mov bx, [bp+10]         ; BX = screen stride
    sub bx, 4               ; stride adjustment (stride - 4)
    
    ; 16 rows × 4 bytes - fully unrolled for speed
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    add si, bx
    movsb
    movsb
    movsb
    movsb
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_latch_restore_4x16(uint16_t screen, uint16_t scratch, uint16_t stride)
;
; INNER latch copy: scratch -> screen (4 bytes × 16 rows)
; ASSUMES Write Mode 1 is already set! Does NOT setup/teardown VGA mode.
; Use with modex_set_write_mode_1() / modex_restore_write_mode_0()
;
; Parameters:
;   [bp+6]  = screen VRAM offset (destination)
;   [bp+8]  = scratch VRAM offset (source)
;   [bp+10] = screen stride
; ============================================================================
global modex_latch_restore_4x16_
global _modex_latch_restore_4x16
modex_latch_restore_4x16_:
_modex_latch_restore_4x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov si, [bp+8]          ; SI = scratch (source)
    mov di, [bp+6]          ; DI = screen (destination)
    mov bx, [bp+10]         ; BX = screen stride
    sub bx, 4               ; stride adjustment (stride - 4)
    
    ; 16 rows × 4 bytes - fully unrolled for speed
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    add di, bx
    movsb
    movsb
    movsb
    movsb
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_sprite_blit_aligned(uint16_t dest, uint16_t src, uint16_t stride)
;
; ULTRA-OPTIMIZED sprite blit for 4-pixel aligned sprites (x_offset = 0).
; Fully unrolled, no loops, minimal register pressure, maximum speed!
;
; Sprite format: [mask][p0][p1][p2][p3] × 4 cols × 16 rows = 320 bytes
;
; For x_offset=0, plane P:
;   - Reads pixel at offset P+1 from each column (1,2,3,4 for planes 0,1,2,3)
;   - Tests mask bit P (0x01, 0x02, 0x04, 0x08)
;   - Writes to byte offsets 0,1,2,3 (one per column)
;
; Parameters:
;   [bp+6]  = dest VRAM offset
;   [bp+8]  = src VRAM offset (sprite in cache)
;   [bp+10] = stride
; ============================================================================

; -----------------------------------------------------------------------------
; BLIT_ROW macro - blits one row for a specific plane
; Parameters:
;   %1 = mask bit (0x01, 0x02, 0x04, 0x08)
;   %2 = pixel offset from mask (1, 2, 3, 4) - SI is pre-offset by this
;
; SI points to pixel data (mask is at SI - %2)
; Mask offsets for columns: col0=-poff, col1=5-poff, col2=10-poff, col3=15-poff
; Pixel offsets for columns: col0=0, col1=5, col2=10, col3=15
; -----------------------------------------------------------------------------
%macro BLIT_ROW 2
    mov al, [si - %2]           ; mask for col 0
    test al, %1
    jz %%skip_c0
    mov al, [si]
    mov [di], al
%%skip_c0:
    test byte [si + 5 - %2], %1 ; mask for col 1
    jz %%skip_c1
    mov al, [si + 5]
    mov [di + 1], al
%%skip_c1:
    test byte [si + 10 - %2], %1 ; mask for col 2
    jz %%skip_c2
    mov al, [si + 10]
    mov [di + 2], al
%%skip_c2:
    test byte [si + 15 - %2], %1 ; mask for col 3
    jz %%skip_c3
    mov al, [si + 15]
    mov [di + 3], al
%%skip_c3:
    add si, 20                  ; next sprite row
    add di, bx                  ; next screen row
%endmacro

; -----------------------------------------------------------------------------
; BLIT_PLANE macro - sets up VGA registers and blits all 16 rows for one plane
; Parameters:
;   %1 = plane number (0-3) - UNUSED now that we read from plane 0 only
;   %2 = map mask value (0x01, 0x02, 0x04, 0x08)
;   %3 = pixel offset (1, 2, 3, 4)
;
; NOTE: Sprite cache is stored in PLANE 0 ONLY for 4x capacity.
;       All planes read from plane 0, write to their respective plane.
; -----------------------------------------------------------------------------
%macro BLIT_PLANE 3
    ; Set Map Mask for writes (destination plane)
    mov dx, VGA_SEQ_INDEX
    mov ax, (%2 << 8) | 0x02    ; Map Mask = %2
    out dx, ax
    ; Read Map stays at plane 0 (sprite cache is plane 0 only)
    ; GC Read Map is set once before the first plane, not per-plane
    
    mov si, [bp+8]              ; SI = sprite source
    mov di, [bp+6]              ; DI = screen dest
    add si, %3                  ; offset to pixel data for this plane
    
    ; 16 rows fully unrolled
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
    BLIT_ROW %2, %3
%endmacro

global modex_sprite_blit_aligned_
global _modex_sprite_blit_aligned
modex_sprite_blit_aligned_:
_modex_sprite_blit_aligned:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov bx, [bp+10]             ; BX = stride (kept throughout)
    
    ; Set GC Read Map to plane 0 ONCE (sprite cache is plane 0 only)
    ; This gives 4x more sprite cache capacity!
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004              ; Index 4 (Read Map), data 0x00 (plane 0)
    out dx, ax
    
    ; Blit all 4 planes - fully unrolled via macros
    BLIT_PLANE 0, 0x01, 1       ; Plane 0: mask bit 0x01, pixel offset 1
    BLIT_PLANE 1, 0x02, 2       ; Plane 1: mask bit 0x02, pixel offset 2
    BLIT_PLANE 2, 0x04, 3       ; Plane 2: mask bit 0x04, pixel offset 3
    BLIT_PLANE 3, 0x08, 4       ; Plane 3: mask bit 0x08, pixel offset 4

    ; Restore all planes for writes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    
    ; Read Map already at plane 0, no need to restore
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; HORIZONTAL MIRROR SPRITE BLIT (4-pixel aligned)
; ============================================================================
;
; For characters that face left/right, we store ONE direction and mirror
; at render time. This saves 50% VRAM for symmetrical character animations.
;
; MIRRORING STRATEGY:
; - Read columns in REVERSE order: col 3, 2, 1, 0 (instead of 0, 1, 2, 3)
; - Write to REVERSED screen positions: dest+3, +2, +1, +0
; - Within each 4-pixel column, pixels are also reversed
;
; For a 16-pixel wide sprite:
;   Normal:  pixels 0-3 -> dest+0, pixels 4-7 -> dest+1, etc.
;   Mirror:  pixels 12-15 -> dest+0 (reversed), pixels 8-11 -> dest+1, etc.
;
; The mask bit mapping also reverses: plane 0 bit tests sprite's plane 3, etc.
; ============================================================================

; -----------------------------------------------------------------------------
; BLIT_ROW_MIRROR macro - blits one row with horizontal mirroring
; Parameters:
;   %1 = source mask bit (0x08, 0x04, 0x02, 0x01) - tests transparency
;   %2 = source pixel offset (4, 3, 2, 1) - SI is pre-offset by this
;
; For mirroring, we read columns in reverse (15, 10, 5, 0) and write reversed
; The key insight: for 4-pixel aligned sprites, mirroring means:
;   - Sprite col 3 (offset 15-19) -> screen dest+0
;   - Sprite col 2 (offset 10-14) -> screen dest+1
;   - Sprite col 1 (offset 5-9)   -> screen dest+2
;   - Sprite col 0 (offset 0-4)   -> screen dest+3
;
; The source mask bit is the plane we're reading FROM (reversed from dest).
; -----------------------------------------------------------------------------
%macro BLIT_ROW_MIRROR 2
    ; Column 3 from sprite (offset 15) -> screen dest+0
    mov al, [si + 15 - %2]      ; mask for sprite col 3
    test al, %1
    jz %%skip_c3m
    mov al, [si + 15]
    mov [di], al                ; write to dest+0
%%skip_c3m:
    ; Column 2 from sprite (offset 10) -> screen dest+1
    test byte [si + 10 - %2], %1
    jz %%skip_c2m
    mov al, [si + 10]
    mov [di + 1], al
%%skip_c2m:
    ; Column 1 from sprite (offset 5) -> screen dest+2
    test byte [si + 5 - %2], %1
    jz %%skip_c1m
    mov al, [si + 5]
    mov [di + 2], al
%%skip_c1m:
    ; Column 0 from sprite (offset 0) -> screen dest+3
    test byte [si - %2], %1
    jz %%skip_c0m
    mov al, [si]
    mov [di + 3], al
%%skip_c0m:
    add si, 20                  ; next sprite row
    add di, bx                  ; next screen row
%endmacro

; -----------------------------------------------------------------------------
; BLIT_PLANE_MIRROR macro - blits all 16 rows for one plane, mirrored
; Parameters:
;   %1 = destination plane (0-3) - for documentation only
;   %2 = destination map mask value (0x01, 0x02, 0x04, 0x08)  
;   %3 = source pixel offset (4, 3, 2, 1) - reversed for mirror
;   %4 = source mask bit (0x08, 0x04, 0x02, 0x01) - reversed for mirror
;
; For horizontal mirroring, destination plane P needs source plane (3-P):
;   Dest plane 0 <- source plane 3 (offset 4, mask 0x08)
;   Dest plane 1 <- source plane 2 (offset 3, mask 0x04)
;   Dest plane 2 <- source plane 1 (offset 2, mask 0x02)
;   Dest plane 3 <- source plane 0 (offset 1, mask 0x01)
; -----------------------------------------------------------------------------
%macro BLIT_PLANE_MIRROR 4
    ; Set Map Mask for writes (destination plane)
    mov dx, VGA_SEQ_INDEX
    mov ax, (%2 << 8) | 0x02    ; Map Mask = %2
    out dx, ax
    
    mov si, [bp+8]              ; SI = sprite source
    mov di, [bp+6]              ; DI = screen dest
    add si, %3                  ; offset to source pixel data (reversed)
    
    ; 16 rows fully unrolled - use source mask bit (%4) for testing
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
    BLIT_ROW_MIRROR %4, %3
%endmacro

; ============================================================================
; void modex_sprite_blit_aligned_mirror(uint16_t dest, uint16_t src, uint16_t stride)
;
; HORIZONTALLY MIRRORED sprite blit for 4-pixel aligned sprites.
; Same parameters and performance as modex_sprite_blit_aligned, but the
; sprite is drawn horizontally flipped (for left-facing characters).
;
; Use this to render left-facing versions of right-facing sprites,
; eliminating the need to store both directions in VRAM.
;
; Parameters:
;   [bp+6]  = dest VRAM offset (4-pixel aligned)
;   [bp+8]  = src VRAM offset (sprite in cache)
;   [bp+10] = stride
; ============================================================================
global modex_sprite_blit_aligned_mirror_
global _modex_sprite_blit_aligned_mirror
modex_sprite_blit_aligned_mirror_:
_modex_sprite_blit_aligned_mirror:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov bx, [bp+10]             ; BX = stride (kept throughout)
    
    ; Set GC Read Map to plane 0 ONCE (sprite cache is plane 0 only)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004              ; Index 4 (Read Map), data 0x00 (plane 0)
    out dx, ax
    
    ; For horizontal mirror, destination plane P needs source plane (3-P)
    ; Dest plane 0 (mask 0x01) <- source pixel at offset 4 (p3), tests mask bit 0x08
    ; Dest plane 1 (mask 0x02) <- source pixel at offset 3 (p2), tests mask bit 0x04
    ; Dest plane 2 (mask 0x04) <- source pixel at offset 2 (p1), tests mask bit 0x02
    ; Dest plane 3 (mask 0x08) <- source pixel at offset 1 (p0), tests mask bit 0x01
    
    BLIT_PLANE_MIRROR 0, 0x01, 4, 0x08    ; Dest plane 0: write mask 0x01, read src p3, test src mask 0x08
    BLIT_PLANE_MIRROR 1, 0x02, 3, 0x04    ; Dest plane 1: write mask 0x02, read src p2, test src mask 0x04  
    BLIT_PLANE_MIRROR 2, 0x04, 2, 0x02    ; Dest plane 2: write mask 0x04, read src p1, test src mask 0x02
    BLIT_PLANE_MIRROR 3, 0x08, 1, 0x01    ; Dest plane 3: write mask 0x08, read src p0, test src mask 0x01

    ; Restore all planes for writes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; STRIDED SPRITE FUNCTIONS FOR VERTICAL SCROLL MODE
; ============================================================================
;
; For vertical scrollers with wide stride (e.g., 256), sprite and scratch data
; must be stored with each row at stride intervals to stay within the cache
; region of each scanline.
;
; Linear storage (used by non-strided functions):
;   Row 0: offset 0, Row 1: offset 20, Row 2: offset 40, ...
;   → 320 bytes contiguous, may bleed into visible area of next rows!
;
; Strided storage (these functions):
;   Row 0: offset 0, Row 1: offset stride, Row 2: offset 2*stride, ...
;   → Each row stays in cache region (bytes 96-255) of its scanline!
; ============================================================================


; ============================================================================
; void modex_sprite_blit_aligned_strided(uint16_t dest, uint16_t src, 
;                                        uint16_t dest_stride, uint16_t src_stride)
;
; Sprite blit for STRIDED sprite storage (vertical scroll mode).
; Source sprite rows are at src_stride intervals, not contiguous.
;
; Parameters:
;   [bp+6]  = dest VRAM offset (screen)
;   [bp+8]  = src VRAM offset (sprite cache, strided)
;   [bp+10] = dest_stride (screen stride, e.g., 256)
;   [bp+12] = src_stride (sprite row spacing, same as dest_stride for interleaved)
; ============================================================================

; BLIT_ROW_STRIDED macro - same as BLIT_ROW but uses cx for src stride advance
%macro BLIT_ROW_STRIDED 2
    mov al, [si - %2]           ; mask for col 0
    test al, %1
    jz %%skip_c0
    mov al, [si]
    mov [di], al
%%skip_c0:
    test byte [si + 5 - %2], %1 ; mask for col 1
    jz %%skip_c1
    mov al, [si + 5]
    mov [di + 1], al
%%skip_c1:
    test byte [si + 10 - %2], %1 ; mask for col 2
    jz %%skip_c2
    mov al, [si + 10]
    mov [di + 2], al
%%skip_c2:
    test byte [si + 15 - %2], %1 ; mask for col 3
    jz %%skip_c3
    mov al, [si + 15]
    mov [di + 3], al
%%skip_c3:
    add si, cx                  ; next sprite row (src_stride, not 20!)
    add di, bx                  ; next screen row (dest_stride)
%endmacro

; BLIT_PLANE_STRIDED macro
%macro BLIT_PLANE_STRIDED 3
    ; Set Map Mask for writes (destination plane)
    mov dx, VGA_SEQ_INDEX
    mov ax, (%2 << 8) | 0x02    ; Map Mask = %2
    out dx, ax
    
    mov si, [bp+8]              ; SI = sprite source
    mov di, [bp+6]              ; DI = screen dest
    add si, %3                  ; offset to pixel data for this plane
    
    ; 16 rows fully unrolled
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
    BLIT_ROW_STRIDED %2, %3
%endmacro

global modex_sprite_blit_aligned_strided_
global _modex_sprite_blit_aligned_strided
modex_sprite_blit_aligned_strided_:
_modex_sprite_blit_aligned_strided:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov bx, [bp+10]             ; BX = dest_stride (screen)
    mov cx, [bp+12]             ; CX = src_stride (sprite rows)
    
    ; Set GC Read Map to plane 0 ONCE (sprite cache is plane 0 only)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004              ; Index 4 (Read Map), data 0x00 (plane 0)
    out dx, ax
    
    ; Blit all 4 planes - fully unrolled via macros
    BLIT_PLANE_STRIDED 0, 0x01, 1       ; Plane 0: mask bit 0x01, pixel offset 1
    BLIT_PLANE_STRIDED 1, 0x02, 2       ; Plane 1: mask bit 0x02, pixel offset 2
    BLIT_PLANE_STRIDED 2, 0x04, 3       ; Plane 2: mask bit 0x04, pixel offset 3
    BLIT_PLANE_STRIDED 3, 0x08, 4       ; Plane 3: mask bit 0x08, pixel offset 4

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
    pop bp
    retf


; ============================================================================
; void modex_save_bg_aligned_strided(uint16_t screen, uint16_t scratch, 
;                                    uint16_t screen_stride, uint16_t scratch_stride)
;
; Save 16x16 background with STRIDED scratch storage (vertical scroll mode).
; Scratch rows are stored at scratch_stride intervals.
;
; Parameters:
;   [bp+6]  = screen VRAM offset (source)
;   [bp+8]  = scratch VRAM offset (destination, strided)
;   [bp+10] = screen_stride
;   [bp+12] = scratch_stride (same as screen_stride for interleaved)
; ============================================================================
global modex_save_bg_aligned_strided_
global _modex_save_bg_aligned_strided
modex_save_bg_aligned_strided_:
_modex_save_bg_aligned_strided:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Set Write Mode 1 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105          ; Index 5 (GC Mode), data 0x41 (Write Mode 1 + bit 6)
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; Index 2 (Map Mask), data 0x0F (all planes)
    out dx, ax
    
    mov si, [bp+6]          ; SI = screen (source)
    mov di, [bp+8]          ; DI = scratch (destination)
    mov bx, [bp+10]         ; BX = screen_stride
    mov cx, [bp+12]         ; CX = scratch_stride
    
    ; 16 rows - copy 4 bytes per row, advance by respective strides
%rep 16
    movsb                   ; Read loads 4 latches, write copies all 4!
    movsb
    movsb
    movsb
    add si, bx
    sub si, 4               ; SI += screen_stride - 4
    add di, cx
    sub di, 4               ; DI += scratch_stride - 4
%endrep
    
    ; Restore Write Mode 0 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005          ; Index 5, data 0x40 (Write Mode 0 + bit 6)
    out dx, ax
    
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; void modex_restore_bg_aligned_strided(uint16_t screen, uint16_t scratch,
;                                       uint16_t screen_stride, uint16_t scratch_stride)
;
; Restore 16x16 background from STRIDED scratch storage (vertical scroll mode).
;
; Parameters:
;   [bp+6]  = screen VRAM offset (destination)
;   [bp+8]  = scratch VRAM offset (source, strided)
;   [bp+10] = screen_stride
;   [bp+12] = scratch_stride
; ============================================================================
global modex_restore_bg_aligned_strided_
global _modex_restore_bg_aligned_strided
modex_restore_bg_aligned_strided_:
_modex_restore_bg_aligned_strided:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Set Write Mode 1 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105          ; Index 5 (GC Mode), data 0x41 (Write Mode 1 + bit 6)
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; Index 2 (Map Mask), data 0x0F (all planes)
    out dx, ax
    
    mov si, [bp+8]          ; SI = scratch (source)
    mov di, [bp+6]          ; DI = screen (destination)
    mov bx, [bp+10]         ; BX = screen_stride
    mov cx, [bp+12]         ; CX = scratch_stride
    
    ; 16 rows - copy 4 bytes per row, advance by respective strides
%rep 16
    movsb                   ; Read loads 4 latches, write copies all 4!
    movsb
    movsb
    movsb
    add di, bx
    sub di, 4               ; DI += screen_stride - 4
    add si, cx
    sub si, 4               ; SI += scratch_stride - 4
%endrep
    
    ; Restore Write Mode 0 (preserve bit 6 for Mode X 256-color)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005          ; Index 5, data 0x40 (Write Mode 0 + bit 6)
    out dx, ax
    
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; STRIDED MIRRORED SPRITE BLIT (for vertical scroll mode with left-facing)
;
; Combines strided source reading with horizontal mirroring for characters
; that face left but are stored facing right in strided VRAM cache.
;
; void modex_sprite_blit_aligned_mirror_strided(uint16_t dest, uint16_t src, 
;                                                uint16_t dest_stride, uint16_t src_stride)
;
; Parameters:
;   [bp+6]  = dest VRAM offset (screen, 4-pixel aligned)
;   [bp+8]  = src VRAM offset (sprite cache, strided)
;   [bp+10] = dest_stride (screen stride, e.g., 256)
;   [bp+12] = src_stride (sprite row spacing, same as dest_stride for interleaved)
; ============================================================================

; BLIT_ROW_MIRROR_STRIDED macro - mirrored row with CX-based source stride
; Parameters:
;   %1 = source mask bit (0x08, 0x04, 0x02, 0x01) - tests transparency
;   %2 = source pixel offset (4, 3, 2, 1) - SI is pre-offset by this
%macro BLIT_ROW_MIRROR_STRIDED 2
    ; Column 3 from sprite (offset 15) -> screen dest+0
    mov al, [si + 15 - %2]      ; mask for sprite col 3
    test al, %1
    jz %%skip_c3m
    mov al, [si + 15]
    mov [di], al                ; write to dest+0
%%skip_c3m:
    ; Column 2 from sprite (offset 10) -> screen dest+1
    test byte [si + 10 - %2], %1
    jz %%skip_c2m
    mov al, [si + 10]
    mov [di + 1], al
%%skip_c2m:
    ; Column 1 from sprite (offset 5) -> screen dest+2
    test byte [si + 5 - %2], %1
    jz %%skip_c1m
    mov al, [si + 5]
    mov [di + 2], al
%%skip_c1m:
    ; Column 0 from sprite (offset 0) -> screen dest+3
    test byte [si - %2], %1
    jz %%skip_c0m
    mov al, [si]
    mov [di + 3], al
%%skip_c0m:
    add si, cx                  ; next sprite row (src_stride, not 20!)
    add di, bx                  ; next screen row (dest_stride)
%endmacro

; BLIT_PLANE_MIRROR_STRIDED macro
%macro BLIT_PLANE_MIRROR_STRIDED 4
    ; Set Map Mask for writes (destination plane)
    mov dx, VGA_SEQ_INDEX
    mov ax, (%2 << 8) | 0x02    ; Map Mask = %2
    out dx, ax
    
    mov si, [bp+8]              ; SI = sprite source
    mov di, [bp+6]              ; DI = screen dest
    add si, %3                  ; offset to pixel data for this plane
    
    ; 16 rows fully unrolled
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
    BLIT_ROW_MIRROR_STRIDED %4, %3
%endmacro

global modex_sprite_blit_aligned_mirror_strided_
global _modex_sprite_blit_aligned_mirror_strided
modex_sprite_blit_aligned_mirror_strided_:
_modex_sprite_blit_aligned_mirror_strided:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov bx, [bp+10]             ; BX = dest_stride (screen)
    mov cx, [bp+12]             ; CX = src_stride (sprite rows)
    
    ; Set GC Read Map to plane 0 ONCE (sprite cache is plane 0 only)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0004              ; Index 4 (Read Map), data 0x00 (plane 0)
    out dx, ax
    
    ; For horizontal mirror, destination plane P needs source plane (3-P)
    ; Dest plane 0 (mask 0x01) <- source pixel at offset 4 (p3), tests mask bit 0x08
    ; Dest plane 1 (mask 0x02) <- source pixel at offset 3 (p2), tests mask bit 0x04
    ; Dest plane 2 (mask 0x04) <- source pixel at offset 2 (p1), tests mask bit 0x02
    ; Dest plane 3 (mask 0x08) <- source pixel at offset 1 (p0), tests mask bit 0x01
    
    BLIT_PLANE_MIRROR_STRIDED 0, 0x01, 4, 0x08    ; Dest plane 0
    BLIT_PLANE_MIRROR_STRIDED 1, 0x02, 3, 0x04    ; Dest plane 1
    BLIT_PLANE_MIRROR_STRIDED 2, 0x04, 2, 0x02    ; Dest plane 2
    BLIT_PLANE_MIRROR_STRIDED 3, 0x08, 1, 0x01    ; Dest plane 3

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
    pop bp
    retf


; ============================================================================
; void modex_save_bg_clipped(uint16_t screen, uint16_t scratch,
;                             uint16_t stride, uint16_t rows)
;
; Save N rows of background using Write Mode 1 latch copy.
; PRE-CONDITION: Write Mode 1 must be set up by caller.
; Saves 5 bytes per row (for COLOR0 sprites with x_offset support).
;
; Parameters:
;   [bp+6]  = screen VRAM offset (source) - PRE-ADJUSTED for clip_top!
;   [bp+8]  = scratch VRAM offset (destination) - PRE-ADJUSTED for clip_top!
;   [bp+10] = stride (for both screen and scratch in strided mode)
;   [bp+12] = rows (1-16) - number of VISIBLE rows to process
; ============================================================================
global modex_save_bg_clipped_
global _modex_save_bg_clipped
modex_save_bg_clipped_:
_modex_save_bg_clipped:
    push bp
    mov bp, sp
    sub sp, 2                   ; Local: [bp-2] = stride adjustment
    push ds
    push es
    push si
    push di
    push cx
    push bx

    ; Check rows > 0 and <= 16
    mov cx, [bp+12]             ; CX = rows
    test cx, cx
    jz .save_clipped_done
    cmp cx, 16
    ja .save_clipped_done

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov si, [bp+6]              ; SI = screen (source)
    mov di, [bp+8]              ; DI = scratch (destination)
    mov ax, [bp+10]             ; AX = stride
    sub ax, 5                   ; stride adjustment (stride - 5 bytes)
    mov [bp-2], ax              ; Save stride adjustment in local

    ; Jump table: skip to row (16 - rows)
    mov ax, 16
    sub ax, cx
    shl ax, 1
    lea bx, [.save_row_table]
    add bx, ax
    mov ax, [cs:bx]
    mov bx, [bp-2]              ; Restore BX = stride adjustment
    jmp ax

.save_row_table:
    dw .save_row0
    dw .save_row1
    dw .save_row2
    dw .save_row3
    dw .save_row4
    dw .save_row5
    dw .save_row6
    dw .save_row7
    dw .save_row8
    dw .save_row9
    dw .save_row10
    dw .save_row11
    dw .save_row12
    dw .save_row13
    dw .save_row14
    dw .save_row15

.save_row0:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row1:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row2:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row3:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row4:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row5:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row6:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row7:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row8:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row9:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row10:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row11:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row12:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row13:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row14:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.save_row15:
    movsb
    movsb
    movsb
    movsb
    movsb
    ; Last row - no stride add needed

.save_clipped_done:
    pop bx
    pop cx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf


; ============================================================================
; void modex_restore_bg_clipped(uint16_t screen, uint16_t scratch,
;                                uint16_t stride, uint16_t rows)
;
; Restore N rows of background using Write Mode 1 latch copy.
; PRE-CONDITION: Write Mode 1 must be set up by caller.
;
; Parameters:
;   [bp+6]  = screen VRAM offset (destination) - PRE-ADJUSTED for clip_top!
;   [bp+8]  = scratch VRAM offset (source) - PRE-ADJUSTED for clip_top!
;   [bp+10] = stride (for both screen and scratch in strided mode)
;   [bp+12] = rows (1-16)
; ============================================================================
global modex_restore_bg_clipped_
global _modex_restore_bg_clipped
modex_restore_bg_clipped_:
_modex_restore_bg_clipped:
    push bp
    mov bp, sp
    sub sp, 2                   ; Local: [bp-2] = stride adjustment
    push ds
    push es
    push si
    push di
    push cx
    push bx

    ; Check rows > 0 and <= 16
    mov cx, [bp+12]             ; CX = rows
    test cx, cx
    jz .restore_clipped_done
    cmp cx, 16
    ja .restore_clipped_done

    ; ES = DS = VGA segment
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    mov si, [bp+8]              ; SI = scratch (source)
    mov di, [bp+6]              ; DI = screen (destination)
    mov ax, [bp+10]             ; AX = stride
    sub ax, 5                   ; stride adjustment (stride - 5 bytes)
    mov [bp-2], ax              ; Save stride adjustment in local

    ; Jump table: skip to row (16 - rows)
    mov ax, 16
    sub ax, cx
    shl ax, 1
    lea bx, [.restore_row_table]
    add bx, ax
    mov ax, [cs:bx]
    mov bx, [bp-2]              ; Restore BX = stride adjustment
    jmp ax

.restore_row_table:
    dw .restore_row0
    dw .restore_row1
    dw .restore_row2
    dw .restore_row3
    dw .restore_row4
    dw .restore_row5
    dw .restore_row6
    dw .restore_row7
    dw .restore_row8
    dw .restore_row9
    dw .restore_row10
    dw .restore_row11
    dw .restore_row12
    dw .restore_row13
    dw .restore_row14
    dw .restore_row15

.restore_row0:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row1:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row2:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row3:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row4:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row5:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row6:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row7:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row8:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row9:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row10:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row11:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row12:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row13:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row14:
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, bx
    add di, bx
.restore_row15:
    movsb
    movsb
    movsb
    movsb
    movsb

.restore_clipped_done:
    pop bx
    pop cx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf


; ============================================================================
; void modex_draw_color0_ram_clipped(uint16_t dest, uint8_t __far *sprite_ram,
;                                     uint16_t stride, uint16_t src_stride,
;                                     uint16_t rows, uint16_t x_offset)
;
; Draw N rows of COLOR0 sprite from RAM with pixel-precise positioning.
; Handles x_offset 0-3 and vertical clipping.
;
; Parameters:
;   [bp+6]  = dest VRAM offset - PRE-ADJUSTED for clip_top!
;   [bp+8]  = sprite_ram offset - PRE-ADJUSTED to skip clip_top rows!
;   [bp+10] = sprite_ram segment
;   [bp+12] = dest_stride
;   [bp+14] = src_stride (16 for 16x16 sprites)
;   [bp+16] = rows (1-16)
;   [bp+18] = x_offset (0-3)
; ============================================================================
global modex_draw_color0_ram_clipped_
global _modex_draw_color0_ram_clipped
modex_draw_color0_ram_clipped_:
_modex_draw_color0_ram_clipped:
    push bp
    mov bp, sp
    sub sp, 6                   ; [bp-2]=src_stride, [bp-4]=dest_stride, [bp-6]=x_offset
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    ; Check rows > 0 and <= 16
    mov cx, [bp+16]
    test cx, cx
    jz .draw_clipped_done
    cmp cx, 16
    ja .draw_clipped_done

    ; Cache strides
    mov ax, [bp+14]
    mov [bp-2], ax              ; src_stride
    mov ax, [bp+12]
    mov [bp-4], ax              ; dest_stride

    ; Cache x_offset (0-3)
    mov ax, [bp+18]
    and al, 3
    mov [bp-6], al

    ; ES = VGA segment for writes
    mov ax, 0xA000
    mov es, ax

    ; Load sprite segment
    mov ds, [bp+10]

%macro DRAW_ROW_C0_PRECISE_CLIPPED 1
    mov al, [si+bx]
    test al, al
    jz %%skip0
    mov [es:di+%1], al
%%skip0:
    mov al, [si+4+bx]
    test al, al
    jz %%skip1
    mov [es:di+%1+1], al
%%skip1:
    mov al, [si+8+bx]
    test al, al
    jz %%skip2
    mov [es:di+%1+2], al
%%skip2:
    mov al, [si+12+bx]
    test al, al
    jz %%skip3
    mov [es:di+%1+3], al
%%skip3:
    add si, [bp-2]
    add di, [bp-4]
%endmacro

    ;------------------------------------------------------------------------
    ; PLANE 0
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0102
    out dx, ax

    mov si, [bp+8]
    mov di, [bp+6]
    mov cx, [bp+16]
    mov bl, 0
    mov al, [bp-6]
    sub bl, al
    and bl, 3
    xor bh, bh
    cmp al, 0
    ja .draw_p0_byte1
.draw_p0_byte0:
    DRAW_ROW_C0_PRECISE_CLIPPED 0
    dec cx
    jnz .draw_p0_byte0
    jmp .draw_p0_done
.draw_p0_byte1:
    DRAW_ROW_C0_PRECISE_CLIPPED 1
    dec cx
    jnz .draw_p0_byte1
.draw_p0_done:

    ;------------------------------------------------------------------------
    ; PLANE 1
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0202
    out dx, ax

    mov si, [bp+8]
    mov di, [bp+6]
    mov cx, [bp+16]
    mov bl, 1
    mov al, [bp-6]
    sub bl, al
    and bl, 3
    xor bh, bh
    cmp al, 1
    ja .draw_p1_byte1
.draw_p1_byte0:
    DRAW_ROW_C0_PRECISE_CLIPPED 0
    dec cx
    jnz .draw_p1_byte0
    jmp .draw_p1_done
.draw_p1_byte1:
    DRAW_ROW_C0_PRECISE_CLIPPED 1
    dec cx
    jnz .draw_p1_byte1
.draw_p1_done:

    ;------------------------------------------------------------------------
    ; PLANE 2
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0402
    out dx, ax

    mov si, [bp+8]
    mov di, [bp+6]
    mov cx, [bp+16]
    mov bl, 2
    mov al, [bp-6]
    sub bl, al
    and bl, 3
    xor bh, bh
    cmp al, 2
    ja .draw_p2_byte1
.draw_p2_byte0:
    DRAW_ROW_C0_PRECISE_CLIPPED 0
    dec cx
    jnz .draw_p2_byte0
    jmp .draw_p2_done
.draw_p2_byte1:
    DRAW_ROW_C0_PRECISE_CLIPPED 1
    dec cx
    jnz .draw_p2_byte1
.draw_p2_done:

    ;------------------------------------------------------------------------
    ; PLANE 3
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0802
    out dx, ax

    mov si, [bp+8]
    mov di, [bp+6]
    mov cx, [bp+16]
    mov bl, 3
    mov al, [bp-6]
    sub bl, al
    and bl, 3
    xor bh, bh
    cmp al, 3
    ja .draw_p3_byte1
.draw_p3_byte0:
    DRAW_ROW_C0_PRECISE_CLIPPED 0
    dec cx
    jnz .draw_p3_byte0
    jmp .draw_p3_done
.draw_p3_byte1:
    DRAW_ROW_C0_PRECISE_CLIPPED 1
    dec cx
    jnz .draw_p3_byte1
.draw_p3_done:

    ; Restore all planes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

.draw_clipped_done:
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
; END OF FILE
; ============================================================================
