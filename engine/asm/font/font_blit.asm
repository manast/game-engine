; Fast Font Rendering using VGA Write Mode 3
; 
; Write Mode 3 is ideal for text over scrolling backgrounds:
;   1. Read destination -> latches background pixels
;   2. CPU data (font byte) ANDed with Bit Mask (0xFF) = final mask
;   3. Where mask bit = 1: Set/Reset color written
;   4. Where mask bit = 0: Latched background preserved
;
; This gives us hardware-accelerated transparency with no software overhead!

CPU 386
BITS 16

SECTION _TEXT CLASS=CODE PUBLIC ALIGN=2

; ============================================================================
; EXPORTS
; ============================================================================
GLOBAL _retro_font_blit_char_wm3
GLOBAL retro_font_blit_char_wm3_

GLOBAL _retro_font_blit_char_opaque
GLOBAL retro_font_blit_char_opaque_

GLOBAL _retro_font_blit_string_wm3
GLOBAL retro_font_blit_string_wm3_

GLOBAL _retro_font_blit_string_wm3_vram
GLOBAL retro_font_blit_string_wm3_vram_

; ============================================================================
; VGA CONSTANTS
; ============================================================================
VGA_SEQ_INDEX       equ 0x3C4
VGA_SEQ_DATA        equ 0x3C5
VGA_GC_INDEX        equ 0x3CE
VGA_GC_DATA         equ 0x3CF
VGA_MAP_MASK        equ 0x02
VGA_GC_MODE         equ 0x05
VGA_GC_SET_RESET    equ 0x00
VGA_GC_ENABLE_SR    equ 0x01
VGA_GC_DATA_ROTATE  equ 0x03
VGA_BIT_MASK        equ 0x08

; ============================================================================
; WRITE MODE 3 CHARACTER BLIT - Transparent Background
; ============================================================================
; void retro_font_blit_char_wm3(uint16_t dest_offset,
;                               const uint8_t __far *font_data,
;                               uint8_t height,
;                               uint8_t fg_color,
;                               uint16_t stride);
;
; Stack frame (large model):
;   [bp+6]  = dest_offset
;   [bp+8]  = font_data offset
;   [bp+10] = font_data segment
;   [bp+12] = height (8, 14, or 16)
;   [bp+14] = fg_color (0-15)
;   [bp+16] = stride
;
; Write Mode 3 flow per row:
;   1. Set GC Set/Reset to foreground color
;   2. Set GC Enable Set/Reset to 0x0F (all planes)
;   3. Set Write Mode 3
;   4. Set Bit Mask to 0xFF (font byte will be ANDed with this)
;   5. Read dest byte (latches background)
;   6. Write font byte (VGA applies color where font bit=1, keeps bg where 0)
; ============================================================================

retro_font_blit_char_wm3_:
_retro_font_blit_char_wm3:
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
    
    ; Load font pointer
    mov si, [bp+8]          ; font_data offset
    mov ax, [bp+10]         ; font_data segment
    mov ds, ax
    
    ; DI = dest_offset
    mov di, [bp+6]
    
    ; BX = stride
    mov bx, [bp+16]
    dec bx                  ; stride - 1 (we advance by 1 after stosb)
    
    ; CX = height (loop counter)
    xor cx, cx
    mov cl, [bp+12]
    
    ; Setup VGA for Write Mode 3
    mov dx, VGA_GC_INDEX
    
    ; Set/Reset = foreground color
    mov ah, [bp+14]         ; fg_color
    mov al, VGA_GC_SET_RESET
    out dx, ax
    
    ; Enable Set/Reset = all planes
    mov ax, 0x0F00 | VGA_GC_ENABLE_SR
    out dx, ax
    
    ; Data Rotate = 0 (no rotation, no logical op)
    mov ax, 0x0000 | VGA_GC_DATA_ROTATE
    out dx, ax
    
    ; Write Mode 3 + bit 6 (256-color shift, required for Mode X)
    mov ax, 0x4300 | VGA_GC_MODE
    out dx, ax
    
    ; Bit Mask = 0xFF (font byte will AND with this)
    mov ax, 0xFF00 | VGA_BIT_MASK
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    
    ; Main loop - one row per iteration
.row_loop:
    ; Read dest byte to latch background
    mov al, [es:di]
    
    ; Load font byte (this becomes the mask in Write Mode 3)
    lodsb
    
    ; Write font byte - VGA does the magic:
    ;   Where font bit=1: Set/Reset color written
    ;   Where font bit=0: Latched background preserved
    stosb
    
    ; Advance to next row
    add di, bx
    
    loop .row_loop
    
    ; Restore VGA state: Write Mode 0 + bit 6, disable Set/Reset
    mov dx, VGA_GC_INDEX
    
    ; Write Mode 0 + bit 6 (preserve 256-color shift for Mode X)
    mov ax, 0x4000 | VGA_GC_MODE
    out dx, ax
    
    ; Disable Set/Reset
    mov ax, 0x0000 | VGA_GC_ENABLE_SR
    out dx, ax
    
    ; Bit Mask = 0xFF
    mov ax, 0xFF00 | VGA_BIT_MASK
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
; OPAQUE CHARACTER BLIT - Both FG and BG colors
; ============================================================================
; void retro_font_blit_char_opaque(uint16_t dest_offset,
;                                   const uint8_t __far *font_data,
;                                   uint8_t height,
;                                   uint8_t fg_color,
;                                   uint8_t bg_color,
;                                   uint16_t stride);
;
; Stack frame (large model):
;   [bp+6]  = dest_offset
;   [bp+8]  = font_data offset
;   [bp+10] = font_data segment
;   [bp+12] = height
;   [bp+14] = fg_color
;   [bp+16] = bg_color
;   [bp+18] = stride
;
; This uses a two-pass approach with Write Mode 3:
;   Pass 1: Fill with background color (Bit Mask = ~font_byte)
;   Pass 2: Fill with foreground color (Bit Mask = font_byte)
;
; Actually, simpler approach using Write Mode 2:
;   For each row:
;     1. Set Bit Mask = font_byte
;     2. Write fg_color (affects font pixels)
;     3. Set Bit Mask = ~font_byte  
;     4. Write bg_color (affects background pixels)
; ============================================================================

retro_font_blit_char_opaque_:
_retro_font_blit_char_opaque:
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
    
    ; Load font pointer
    mov si, [bp+8]          ; font_data offset
    mov ax, [bp+10]         ; font_data segment
    mov ds, ax
    
    ; DI = dest_offset
    mov di, [bp+6]
    
    ; BX = stride
    mov bx, [bp+18]
    
    ; CX = height
    xor cx, cx
    mov cl, [bp+12]
    
    ; Setup VGA for Write Mode 2 + bit 6 (256-color shift for Mode X)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4200 | VGA_GC_MODE    ; Write Mode 2 + bit 6
    out dx, ax
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    
    ; Pre-load colors
    mov ah, [bp+14]         ; fg_color in AH
    ; bg_color accessed via [bp+16]
    
.opaque_row_loop:
    push cx
    push di
    
    ; Load font byte
    lodsb                   ; AL = font byte
    push ax                 ; Save font byte
    
    ; --- Draw foreground pixels ---
    mov dx, VGA_GC_INDEX
    mov al, VGA_BIT_MASK
    out dx, al
    mov dx, VGA_GC_DATA
    pop ax                  ; Restore font byte
    push ax
    out dx, al              ; Bit Mask = font byte (1s = fg pixels)
    
    ; Read to latch, write fg color
    mov al, [es:di]         ; Latch
    mov al, [bp+14]         ; fg_color
    mov [es:di], al         ; Write fg where font bit = 1
    
    ; --- Draw background pixels ---
    mov dx, VGA_GC_INDEX
    mov al, VGA_BIT_MASK
    out dx, al
    mov dx, VGA_GC_DATA
    pop ax                  ; Font byte
    not al                  ; Invert: 0s become 1s (bg pixels)
    out dx, al              ; Bit Mask = ~font byte
    
    ; Read to latch, write bg color
    mov al, [es:di]         ; Latch
    mov al, [bp+16]         ; bg_color
    mov [es:di], al         ; Write bg where font bit = 0
    
    pop di
    pop cx
    
    ; Next row
    add di, bx
    loop .opaque_row_loop
    
    ; Restore VGA state
    mov dx, VGA_GC_INDEX
    mov ax, 0x4000 | VGA_GC_MODE    ; Write Mode 0 + bit 6
    out dx, ax
    mov ax, 0xFF00 | VGA_BIT_MASK   ; Bit Mask = 0xFF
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
; WRITE MODE 3 STRING BLIT - Fast string rendering with sub-byte alignment
; ============================================================================
; void retro_font_blit_string_wm3(uint16_t dest_offset,
;                                  const char __far *str,
;                                  const uint8_t __far *font_base,
;                                  uint8_t height,
;                                  uint8_t fg_color,
;                                  uint16_t stride,
;                                  uint8_t bit_shift);
;
; Stack frame (large model):
;   [bp+6]  = dest_offset
;   [bp+8]  = str offset
;   [bp+10] = str segment
;   [bp+12] = font_base offset
;   [bp+14] = font_base segment
;   [bp+16] = height
;   [bp+18] = fg_color
;   [bp+20] = stride
;   [bp+22] = bit_shift (0-7, for pel_pan alignment)
;
; Optimized for strings: VGA setup done once, characters processed in tight loop
; When bit_shift > 0, font patterns are split across two bytes for sub-pixel alignment
; ============================================================================

retro_font_blit_string_wm3_:
_retro_font_blit_string_wm3:
    push bp
    mov bp, sp
    sub sp, 6               ; Local variables
    ; [bp-2] = current dest_offset
    ; [bp-4] = string pointer offset
    ; [bp-6] = bit_shift (cached locally)
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; Store initial dest_offset
    mov ax, [bp+6]
    mov [bp-2], ax
    
    ; Store string pointer
    mov ax, [bp+8]
    mov [bp-4], ax
    
    ; Cache bit_shift locally (SS-relative access always works)
    mov al, [bp+22]
    mov [bp-6], al
    
    ; ES = VGA segment
    mov ax, 0xA000
    mov es, ax
    
    ; Setup VGA for Write Mode 3 (ONCE for entire string)
    mov dx, VGA_GC_INDEX
    
    ; Set/Reset = foreground color
    mov ah, [bp+18]         ; fg_color
    mov al, VGA_GC_SET_RESET
    out dx, ax
    
    ; Enable Set/Reset = all planes
    mov ax, 0x0F00 | VGA_GC_ENABLE_SR
    out dx, ax
    
    ; Data Rotate = 0
    mov ax, 0x0000 | VGA_GC_DATA_ROTATE
    out dx, ax
    
    ; Write Mode 3 + bit 6 (Mode X)
    mov ax, 0x4300 | VGA_GC_MODE
    out dx, ax
    
    ; Bit Mask = 0xFF
    mov ax, 0xFF00 | VGA_BIT_MASK
    out dx, ax
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    
    ; Check if we need shifted rendering
    mov al, [bp-6]          ; bit_shift (from local cache)
    test al, al
    jnz .shifted_path
    
; ============================================================================
; ALIGNED PATH (bit_shift == 0) - Original fast path
; ============================================================================
.aligned_next_char:
    ; Load next character from string
    mov ds, [bp+10]         ; str segment
    mov si, [bp-4]          ; str offset
    lodsb                   ; AL = char, SI++
    mov [bp-4], si          ; Save updated pointer
    
    ; Check for null terminator
    test al, al
    jz .done
    
    ; Calculate font data offset: font_base + (char * height)
    xor ah, ah              ; AX = character code
    mov cl, [bp+16]         ; height
    xor ch, ch
    push cx                 ; Save height for row loop
    mul cx                  ; AX = char * height
    add ax, [bp+12]         ; AX = font_base offset + char offset
    mov si, ax
    mov ds, [bp+14]         ; font_base segment
    
    ; DI = current dest_offset
    mov di, [bp-2]
    
    ; BX = stride - 1
    mov bx, [bp+20]
    dec bx
    
    ; CX = height
    pop cx
    
    ; Draw character rows (aligned)
.aligned_row_loop:
    mov al, [es:di]         ; Latch background
    lodsb                   ; Load font byte
    stosb                   ; Write (WM3 magic happens)
    add di, bx              ; Next row
    loop .aligned_row_loop
    
    ; Advance dest_offset by 1 byte (8 pixels = 1 character width)
    inc word [bp-2]
    jmp .aligned_next_char

; ============================================================================
; SHIFTED PATH (bit_shift > 0) - Split font across two bytes
; ============================================================================
.shifted_path:
    
.shifted_next_char:
    ; Load next character from string
    mov ds, [bp+10]         ; str segment
    mov si, [bp-4]          ; str offset
    lodsb                   ; AL = char, SI++
    mov [bp-4], si          ; Save updated pointer
    
    ; Check for null terminator
    test al, al
    jz .done
    
    ; Calculate font data offset: font_base + (char * height)
    xor ah, ah              ; AX = character code
    mov cl, [bp+16]         ; height
    xor ch, ch
    push cx                 ; Save height for row loop
    mul cx                  ; AX = char * height
    add ax, [bp+12]         ; AX = font_base offset + char offset
    mov si, ax
    mov ds, [bp+14]         ; font_base segment
    
    ; DI = current dest_offset
    mov di, [bp-2]
    
    ; BX = stride
    mov bx, [bp+20]
    
    ; CX = height (inner loop counter)
    pop cx
    
.shifted_row_loop:
    push cx                 ; Save row counter
    
    ; Load font byte into AH (preserve it)
    mov ah, [si]            ; AH = font pattern
    inc si
    
    ; Calculate left byte: font >> bit_shift
    mov al, ah
    mov cl, [bp-6]          ; bit_shift from local cache
    shr al, cl              ; AL = left_byte = font >> shift
    
    ; Write left byte (only if non-zero)
    test al, al
    jz .skip_left
    push ax
    mov al, [es:di]         ; Latch background
    pop ax
    mov [es:di], al         ; Write left part
.skip_left:
    
    ; Calculate right byte: font << (8 - bit_shift)
    mov al, ah              ; AL = original font
    mov cl, 8
    sub cl, [bp-6]          ; CL = 8 - bit_shift
    shl al, cl              ; AL = right_byte = font << (8 - shift)
    
    ; Write right byte (only if non-zero)
    test al, al
    jz .skip_right
    push ax
    inc di                  ; Point to next byte
    mov al, [es:di]         ; Latch background at next byte
    pop ax
    mov [es:di], al         ; Write right part
    dec di                  ; Restore DI
.skip_right:
    
    ; Next row
    add di, bx              ; DI += stride
    
    pop cx                  ; Restore row counter
    loop .shifted_row_loop
    
    ; Advance dest_offset by 1 byte (8 pixels = 1 character width)
    inc word [bp-2]
    jmp .shifted_next_char
    
.done:
    ; Restore VGA state
    mov dx, VGA_GC_INDEX
    mov ax, 0x4000 | VGA_GC_MODE
    out dx, ax
    mov ax, 0x0000 | VGA_GC_ENABLE_SR
    out dx, ax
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
; WRITE MODE 3 STRING BLIT (VRAM→VRAM) - Font cached in VRAM
; ============================================================================
; void retro_font_blit_string_wm3_vram(uint16_t dest_offset,
;                                       const char __far *str,
;                                       uint16_t font_vram_offset,
;                                       uint8_t height,
;                                       uint8_t fg_color,
;                                       uint16_t stride,
;                                       uint8_t bit_shift);
;
; Stack frame (large model):
;   [bp+6]  = dest_offset
;   [bp+8]  = str offset
;   [bp+10] = str segment
;   [bp+12] = font_vram_offset (VRAM offset where font data lives)
;   [bp+14] = height
;   [bp+16] = fg_color
;   [bp+18] = stride
;   [bp+20] = bit_shift (0-7, for pel_pan alignment)
;
; Key difference: DS = ES = A000h (VRAM), so no segment switching!
; Font data must be pre-uploaded to VRAM cache.
; ============================================================================

retro_font_blit_string_wm3_vram_:
_retro_font_blit_string_wm3_vram:
    push bp
    mov bp, sp
    sub sp, 12              ; Local variables
    ; [bp-2]  = current dest_offset
    ; [bp-4]  = string pointer offset
    ; [bp-6]  = bit_shift (cached locally)
    ; [bp-8]  = height (cached)
    ; [bp-10] = fg_color (cached)
    ; [bp-12] = stride (cached)
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; Store initial dest_offset
    mov ax, [bp+6]
    mov [bp-2], ax
    
    ; Store string pointer
    mov ax, [bp+8]
    mov [bp-4], ax
    
    ; Cache ALL needed stack values BEFORE changing DS
    mov al, [bp+20]
    mov [bp-6], al          ; bit_shift
    
    mov al, [bp+14]
    mov [bp-8], al          ; height
    
    mov al, [bp+16]
    mov [bp-10], al         ; fg_color
    
    mov ax, [bp+18]
    mov [bp-12], ax         ; stride
    
    ; ES = DS = VGA segment (key optimization!)
    mov ax, 0xA000
    mov es, ax
    mov ds, ax
    
    ; Setup VGA for Write Mode 3 (ONCE for entire string)
    mov dx, VGA_GC_INDEX
    
    ; Set/Reset = foreground color (from local cache)
    mov ah, [bp-10]         ; fg_color from cache
    mov al, VGA_GC_SET_RESET
    out dx, ax
    
    ; Enable Set/Reset = all planes
    mov ax, 0x0F00 | VGA_GC_ENABLE_SR
    out dx, ax
    
    ; Data Rotate = 0
    mov ax, 0x0000 | VGA_GC_DATA_ROTATE
    out dx, ax
    
    ; Write Mode 3 + bit 6 (Mode X)
    mov ax, 0x4300 | VGA_GC_MODE
    out dx, ax
    
    ; Bit Mask = 0xFF
    mov ax, 0xFF00 | VGA_BIT_MASK
    out dx, ax
    
    ; Enable all planes for writing
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F00 | VGA_MAP_MASK
    out dx, ax
    
    ; Set Read Map Select to plane 0 (for reading font data from VRAM cache)
    mov dx, VGA_GC_INDEX
    mov ax, 0x0000 | 0x04       ; GC index 4 = Read Map Select, value 0 = plane 0
    out dx, ax
    
    ; Check if we need shifted rendering
    mov al, [bp-6]          ; bit_shift (from local cache)
    test al, al
    jnz .vram_shifted_path
    
; ============================================================================
; VRAM ALIGNED PATH (bit_shift == 0) - DS=ES=A000h fast path
; ============================================================================
.vram_aligned_next_char:
    ; Load next character from string (need to switch to string segment)
    push ds
    mov ds, [bp+10]         ; str segment
    mov si, [bp-4]          ; str offset
    lodsb                   ; AL = char, SI++
    mov [bp-4], si          ; Save updated pointer
    pop ds                  ; Back to VRAM segment
    
    ; Check for null terminator
    test al, al
    jz .vram_done
    
    ; Calculate font data offset: font_vram_offset + (char * height)
    xor ah, ah              ; AX = character code
    mov cl, [bp-8]          ; height from local cache
    xor ch, ch
    push cx                 ; Save height for row loop
    mul cx                  ; AX = char * height
    add ax, [bp+12]         ; AX = font_vram_offset + char offset (SS-relative)
    mov si, ax              ; SI = font source in VRAM
    
    ; DI = current dest_offset
    mov di, [bp-2]
    
    ; BX = stride - 1
    mov bx, [bp-12]         ; stride from local cache
    dec bx
    
    ; CX = height
    pop cx
    
    ; Draw character rows (aligned, VRAM→VRAM)
.vram_aligned_row_loop:
    mov al, [es:di]         ; Latch background
    lodsb                   ; Load font byte from VRAM (DS=A000h)
    stosb                   ; Write (WM3 magic happens)
    add di, bx              ; Next row
    loop .vram_aligned_row_loop
    
    ; Advance dest_offset by 1 byte (8 pixels = 1 character width)
    inc word [bp-2]
    jmp .vram_aligned_next_char

; ============================================================================
; VRAM SHIFTED PATH (bit_shift > 0) - Split font across two bytes
; ============================================================================
.vram_shifted_path:
    
.vram_shifted_next_char:
    ; Load next character from string
    push ds
    mov ds, [bp+10]         ; str segment (SS-relative, ok)
    mov si, [bp-4]          ; str offset
    lodsb                   ; AL = char, SI++
    mov [bp-4], si          ; Save updated pointer
    pop ds                  ; Back to VRAM segment
    
    ; Check for null terminator
    test al, al
    jz .vram_done
    
    ; Calculate font data offset: font_vram_offset + (char * height)
    xor ah, ah              ; AX = character code
    mov cl, [bp-8]          ; height from local cache
    xor ch, ch
    push cx                 ; Save height for row loop
    mul cx                  ; AX = char * height
    add ax, [bp+12]         ; AX = font_vram_offset + char offset (SS-relative)
    mov si, ax              ; SI = font source in VRAM
    
    ; DI = current dest_offset
    mov di, [bp-2]
    
    ; BX = stride
    mov bx, [bp-12]         ; stride from local cache
    
    ; CX = height (inner loop counter)
    pop cx
    
.vram_shifted_row_loop:
    push cx                 ; Save row counter
    
    ; Load font byte from VRAM into AH
    mov ah, [si]            ; AH = font pattern (DS=A000h)
    inc si
    
    ; Calculate left byte: font >> bit_shift
    mov al, ah
    mov cl, [bp-6]          ; bit_shift from local cache
    shr al, cl              ; AL = left_byte = font >> shift
    
    ; Write left byte (only if non-zero)
    test al, al
    jz .vram_skip_left
    push ax
    mov al, [es:di]         ; Latch background
    pop ax
    mov [es:di], al         ; Write left part
.vram_skip_left:
    
    ; Calculate right byte: font << (8 - bit_shift)
    mov al, ah              ; AL = original font
    mov cl, 8
    sub cl, [bp-6]          ; CL = 8 - bit_shift
    shl al, cl              ; AL = right_byte = font << (8 - shift)
    
    ; Write right byte (only if non-zero)
    test al, al
    jz .vram_skip_right
    push ax
    inc di                  ; Point to next byte
    mov al, [es:di]         ; Latch background at next byte
    pop ax
    mov [es:di], al         ; Write right part
    dec di                  ; Restore DI
.vram_skip_right:
    
    ; Next row
    add di, bx              ; DI += stride
    
    pop cx                  ; Restore row counter
    loop .vram_shifted_row_loop
    
    ; Advance dest_offset by 1 byte (8 pixels = 1 character width)
    inc word [bp-2]
    jmp .vram_shifted_next_char
    
.vram_done:
    ; Restore VGA state
    mov dx, VGA_GC_INDEX
    mov ax, 0x4000 | VGA_GC_MODE
    out dx, ax
    mov ax, 0x0000 | VGA_GC_ENABLE_SR
    out dx, ax
    mov ax, 0xFF00 | VGA_BIT_MASK
    out dx, ax
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    add sp, 12              ; Clean up 12 bytes of local variables
    pop bp
    retf
