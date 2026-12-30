; ============================================================================
; Compiled Sprite Drawer
; ============================================================================
;
; Calls pre-generated sprite code for each plane.
; The sprite code is a sequence of MOV instructions that write pixels
; directly to VRAM with immediate values (no reads needed).
;
; ============================================================================

CPU 386
SECTION .text
USE16

; VGA register constants
VGA_SEQ_INDEX   equ 0x3C4

; Export symbols
GLOBAL _retro_draw_compiled_sprite_plane
GLOBAL retro_draw_compiled_sprite_plane_

GLOBAL _retro_draw_compiled_sprite
GLOBAL retro_draw_compiled_sprite_


; ============================================================================
; void retro_draw_compiled_sprite_plane(
;     const uint8_t __far *code,   [bp+6]  = far ptr to plane code
;     uint16_t dest_vram,          [bp+10] = destination VRAM offset
;     uint16_t screen_stride       [bp+12] = screen stride
; )
;
; Low-level function: calls generated code for one plane.
; Caller must set Map Mask register before calling.
;
; The generated code expects:
;   DI = dest_vram
;   DX = screen_stride  
;   ES = 0xA000
;
; Stack frame:
;   [bp+6..9]   = code (far pointer)
;   [bp+10..11] = dest_vram
;   [bp+12..13] = screen_stride
; ============================================================================
retro_draw_compiled_sprite_plane_:
_retro_draw_compiled_sprite_plane:
    push bp
    mov bp, sp
    push es
    push di
    push dx
    
    ; ES = VGA segment
    mov ax, 0xA000
    mov es, ax
    
    ; Setup registers for generated code
    mov di, [bp+10]         ; DI = dest_vram
    mov dx, [bp+12]         ; DX = screen_stride
    
    ; Call the generated sprite code (far call)
    call far [bp+6]
    
    pop dx
    pop di
    pop es
    pop bp
    retf


; ============================================================================
; void retro_draw_compiled_sprite(
;     const compiled_sprite_t *sprite,  [bp+6]  = far ptr to sprite struct
;     uint16_t dest_vram,                [bp+10] = destination VRAM offset
;     uint16_t screen_stride             [bp+12] = screen stride
; )
;
; High-level function: draws all 4 planes with Map Mask switching.
;
; compiled_sprite_t structure layout:
;   offset 0:  code[0] (far ptr, 4 bytes)
;   offset 4:  code[1] (far ptr, 4 bytes)
;   offset 8:  code[2] (far ptr, 4 bytes)
;   offset 12: code[3] (far ptr, 4 bytes)
;   offset 16: code_size[0..3] (4 words)
;   offset 24: total_size (word)
;   offset 26: width (byte)
;   offset 27: height (byte)
; ============================================================================
retro_draw_compiled_sprite_:
_retro_draw_compiled_sprite:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push dx
    push bx
    
    ; ES = VGA segment
    mov ax, 0xA000
    mov es, ax
    
    ; Load sprite struct pointer
    lds si, [bp+6]          ; DS:SI = sprite struct
    
    ; Cache dest_vram and stride
    mov bx, [bp+10]         ; BX = dest_vram (saved for each plane)
    mov dx, [bp+12]         ; DX = screen_stride (kept in DX)
    
    ;------------------------------------------------------------------------
    ; PLANE 0
    ;------------------------------------------------------------------------
    ; Set Map Mask to plane 0
    push dx
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0102          ; Map Mask = 0x01
    out dx, ax
    pop dx
    
    ; Setup and call plane 0 code
    mov di, bx              ; DI = dest_vram
    call far [si+0]         ; Call code[0]
    
    ;------------------------------------------------------------------------
    ; PLANE 1
    ;------------------------------------------------------------------------
    push dx
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0202          ; Map Mask = 0x02
    out dx, ax
    pop dx
    
    mov di, bx              ; DI = dest_vram (reset)
    call far [si+4]         ; Call code[1]
    
    ;------------------------------------------------------------------------
    ; PLANE 2
    ;------------------------------------------------------------------------
    push dx
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0402          ; Map Mask = 0x04
    out dx, ax
    pop dx
    
    mov di, bx              ; DI = dest_vram (reset)
    call far [si+8]         ; Call code[2]
    
    ;------------------------------------------------------------------------
    ; PLANE 3
    ;------------------------------------------------------------------------
    push dx
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0802          ; Map Mask = 0x08
    out dx, ax
    pop dx
    
    mov di, bx              ; DI = dest_vram (reset)
    call far [si+12]        ; Call code[3]
    
    ;------------------------------------------------------------------------
    ; Restore all planes
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02          ; Map Mask = 0x0F (all planes)
    out dx, ax
    
    pop bx
    pop dx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf
