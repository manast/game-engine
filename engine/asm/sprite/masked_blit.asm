; Planar masked blitter - 16x16 sprites using VGA hardware bit mask
; Uses GC Bit Mask register for transparency

CPU 386
BITS 16

SECTION _TEXT CLASS=CODE PUBLIC ALIGN=2

GLOBAL _retro_sprite_masked_blit_planar
GLOBAL retro_sprite_masked_blit_planar_

; VGA ports
VGA_SEQ_INDEX       equ 0x3C4
VGA_SEQ_DATA        equ 0x3C5
VGA_GC_INDEX        equ 0x3CE
VGA_GC_DATA         equ 0x3CF
VGA_MAP_MASK        equ 0x02    ; Sequencer index
VGA_BIT_MASK        equ 0x08    ; GC index

; RetroSpriteBlitCommand struct offsets (large model: far pointers are 4 bytes)
CMD_WIDTH_BYTES     equ 0
CMD_HEIGHT_LINES    equ 2
CMD_DEST_STRIDE     equ 4
CMD_DEST_SEGMENT    equ 6
CMD_DEST_OFFSET     equ 8
CMD_MASK_OFF        equ 10
CMD_MASK_SEG        equ 12
CMD_PLANE0_OFF      equ 14
CMD_PLANE0_SEG      equ 16

; Stack frame:
; [bp-2]  = dest stride
; [bp-4]  = dest offset base
; [bp-6]  = cmd offset  
; [bp-8]  = cmd segment
; [bp-10] = mask offset
; [bp-12] = mask segment

; Macro: blit one row (2 bytes) using VGA hardware masking
; Row number passed as parameter (0-15)
; Inputs: DS:SI=src row start, ES:DI=dest, mask ptr at [bp-12]:[bp-10]
%macro BLIT_ROW_HW 1
    ; Load mask segment temporarily to read mask bytes
    push ds
    mov ax, [ss:bp-12]
    mov ds, ax
    mov bx, [ss:bp-10]
    
    ; Byte 0: set bit mask, read dest (latch), write src
    mov al, [ds:bx + (%1*2)]        ; mask byte 0
    mov dx, VGA_GC_INDEX
    mov ah, VGA_BIT_MASK
    xchg al, ah
    out dx, ax                       ; set bit mask in one OUT
    
    pop ds                           ; restore src segment
    
    mov al, [es:di]                  ; read dest -> fills latches
    mov al, [ds:si]                  ; get src byte
    mov [es:di], al                  ; write - VGA applies mask
    
    ; Byte 1
    push ds
    mov ax, [ss:bp-12]
    mov ds, ax
    mov bx, [ss:bp-10]
    mov al, [ds:bx + (%1*2) + 1]    ; mask byte 1
    mov dx, VGA_GC_INDEX
    mov ah, VGA_BIT_MASK
    xchg al, ah
    out dx, ax
    pop ds
    
    mov al, [es:di+1]                ; read dest -> latches
    mov al, [ds:si+1]                ; get src
    mov [es:di+1], al                ; write with mask
    
    ; Advance to next row
    add si, 2
    add di, [ss:bp-2]
%endmacro

; Macro: blit all 16 rows for one plane
%macro BLIT_PLANE_HW 0
    BLIT_ROW_HW 0
    BLIT_ROW_HW 1
    BLIT_ROW_HW 2
    BLIT_ROW_HW 3
    BLIT_ROW_HW 4
    BLIT_ROW_HW 5
    BLIT_ROW_HW 6
    BLIT_ROW_HW 7
    BLIT_ROW_HW 8
    BLIT_ROW_HW 9
    BLIT_ROW_HW 10
    BLIT_ROW_HW 11
    BLIT_ROW_HW 12
    BLIT_ROW_HW 13
    BLIT_ROW_HW 14
    BLIT_ROW_HW 15
%endmacro

retro_sprite_masked_blit_planar_:
_retro_sprite_masked_blit_planar:
    push bp
    mov bp, sp
    sub sp, 12              ; local storage
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; Load cmd pointer into DS:SI
    lds si, [bp+6]
    
    ; Save cmd pointer
    mov [ss:bp-6], si
    mov ax, ds
    mov [ss:bp-8], ax
    
    ; Save stride and dest offset
    mov ax, [si+CMD_DEST_STRIDE]
    mov [ss:bp-2], ax
    mov ax, [si+CMD_DEST_OFFSET]
    mov [ss:bp-4], ax
    
    ; Save mask pointer
    mov ax, [si+CMD_MASK_OFF]
    mov [ss:bp-10], ax
    mov ax, [si+CMD_MASK_SEG]
    mov [ss:bp-12], ax
    
    ; Set up VGA: Map Mask index stays at 2
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    
    ; Load dest segment into ES
    mov ax, [si+CMD_DEST_SEGMENT]
    mov es, ax
    
    ; ----- PLANE 0 -----
    mov dx, VGA_SEQ_DATA
    mov al, 0x01
    out dx, al
    
    mov di, [ss:bp-4]               ; dest offset
    mov ax, [si+CMD_PLANE0_OFF+2]   ; plane 0 segment
    mov bx, [si+CMD_PLANE0_OFF]     ; plane 0 offset
    mov ds, ax
    mov si, bx
    
    BLIT_PLANE_HW
    
    ; Reload cmd pointer
    mov si, [ss:bp-6]
    mov ax, [ss:bp-8]
    mov ds, ax
    
    ; ----- PLANE 1 -----
    mov dx, VGA_SEQ_DATA
    mov al, 0x02
    out dx, al
    
    mov di, [ss:bp-4]
    mov ax, [si+CMD_PLANE0_OFF+6]
    mov bx, [si+CMD_PLANE0_OFF+4]
    mov ds, ax
    mov si, bx
    
    BLIT_PLANE_HW
    
    ; Reload cmd pointer
    mov si, [ss:bp-6]
    mov ax, [ss:bp-8]
    mov ds, ax
    
    ; ----- PLANE 2 -----
    mov dx, VGA_SEQ_DATA
    mov al, 0x04
    out dx, al
    
    mov di, [ss:bp-4]
    mov ax, [si+CMD_PLANE0_OFF+10]
    mov bx, [si+CMD_PLANE0_OFF+8]
    mov ds, ax
    mov si, bx
    
    BLIT_PLANE_HW
    
    ; Reload cmd pointer
    mov si, [ss:bp-6]
    mov ax, [ss:bp-8]
    mov ds, ax
    
    ; ----- PLANE 3 -----
    mov dx, VGA_SEQ_DATA
    mov al, 0x08
    out dx, al
    
    mov di, [ss:bp-4]
    mov ax, [si+CMD_PLANE0_OFF+14]
    mov bx, [si+CMD_PLANE0_OFF+12]
    mov ds, ax
    mov si, bx
    
    BLIT_PLANE_HW
    
    ; Reset bit mask to 0xFF (all bits writable)
    mov dx, VGA_GC_INDEX
    mov ax, 0xFF00 + VGA_BIT_MASK
    out dx, ax
    
    ; Restore and return
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    ret
