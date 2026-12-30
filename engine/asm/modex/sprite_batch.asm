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

CPU 386
SECTION .text
USE16

; VGA register constants
VGA_SEQ_INDEX   equ 0x3C4
VGA_SEQ_DATA    equ 0x3C5
VGA_GC_INDEX    equ 0x3CE
VGA_GC_DATA     equ 0x3CF

; ============================================================================
; Macros for compile-time constant sprite drawing (must be defined before use)
; ============================================================================

; Macro: Draw one row with compile-time constants
; %1 = pixel_offset (1-4), %2 = mask_bit (0x01, 0x02, 0x04, 0x08)
;
; Register usage in macro:
;   SI = source pointer (sprite data in VRAM)
;   DI = dest pointer (screen in VRAM)
;   BX = src_stride
;   DX = dest_stride
;   AL = temp for mask/pixel
;   ES = VGA segment (destination)
;   DS = VGA segment (source)
;
; Sprite row format (20 bytes):
;   Col 0: [mask][p0][p1][p2][p3]  offsets 0-4
;   Col 1: [mask][p0][p1][p2][p3]  offsets 5-9
;   Col 2: [mask][p0][p1][p2][p3]  offsets 10-14
;   Col 3: [mask][p0][p1][p2][p3]  offsets 15-19
%macro DRAW_ROW_CONST 2
    ; Column 0: mask at 0, pixel at %1
    mov al, [si]
    test al, %2
    jz %%skip_c0
    mov al, [si+%1]
    mov [es:di], al
%%skip_c0:
    ; Column 1: mask at 5, pixel at 5+%1
    mov al, [si+5]
    test al, %2
    jz %%skip_c1
    mov al, [si+5+%1]
    mov [es:di+1], al
%%skip_c1:
    ; Column 2: mask at 10, pixel at 10+%1
    mov al, [si+10]
    test al, %2
    jz %%skip_c2
    mov al, [si+10+%1]
    mov [es:di+2], al
%%skip_c2:
    ; Column 3: mask at 15, pixel at 15+%1
    mov al, [si+15]
    test al, %2
    jz %%skip_c3
    mov al, [si+15+%1]
    mov [es:di+3], al
%%skip_c3:
    add si, bx                  ; src += src_stride (BX now free for this!)
    add di, dx                  ; dest += dest_stride
%endmacro

; Macro: Draw all sprites for one plane with compile-time constants
; %1 = pixel_offset (1-4), %2 = mask_bit
; 
; This is inlined 4 times (once per plane) - trades code size for speed.
; Eliminates: runtime pixel_offset load, mask_bit load, [si+bx+N] addressing
%macro DRAW_ALL_SPRITES_CONST 6
    lds bx, [bp+%3]             ; DS:BX = descriptor pointer
    mov cx, [bp+%4]             ; CX = sprite count
    test cx, cx
    jz near %%done

%%sprite_loop:
    push cx                     ; Save sprite counter
    
    ; Load descriptor
    mov di, [bx]                ; DI = dest_vram
    mov si, [bx+2]              ; SI = src_vram
    add bx, 4
    push bx                     ; Save descriptor pointer
    push ds                     ; Save descriptor segment
    
    ; Point DS to VGA for sprite reads
    mov ax, 0xA000
    mov ds, ax
    
    ; Load BOTH strides into registers (BX now free!)
    mov bx, [bp+%5]             ; BX = src_stride
    mov dx, [bp+%6]             ; DX = dest_stride
    
    ; Unrolled 16 rows with compile-time constants
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    DRAW_ROW_CONST %1, %2
    
    pop ds                      ; Restore descriptor segment
    pop bx                      ; Restore descriptor pointer
    pop cx                      ; Restore sprite counter
    dec cx
    jnz %%sprite_loop
%%done:
%endmacro

; Draw one opaque descriptor list for a compile-time destination plane.
; Descriptor: dest, src, x_offset (5 bytes).
; %1 = plane, %2 = descriptor pointer stack offset, %3 = count stack offset,
; %4 = source stride stack offset, %5 = destination stride stack offset.
%macro DRAW_ALL_OPAQUE_CONST 5
    lds bx, [bp+%2]
    mov cx, [bp+%3]
    test cx, cx
    jz near %%done

%%sprite_loop:
    push cx
    mov di, [bx]
    mov si, [bx+2]
    xor ax, ax
    mov al, [bx+4]
    add bx, 5
    push bx
    push ds

    cmp ax, %1
    jbe %%opaque_dest_ready
    inc di
%%opaque_dest_ready:
    mov dx, %1
    sub dx, ax
    mov ax, dx
    and ax, 3
    mov bx, ax

    mov ax, 0xA000
    mov ds, ax
    mov dx, [bp+%5]
    mov cx, 16
%%row_loop:
    mov al, [si+bx]
    mov [es:di], al
    mov al, [si+bx+4]
    mov [es:di+1], al
    mov al, [si+bx+8]
    mov [es:di+2], al
    mov al, [si+bx+12]
    mov [es:di+3], al
    add si, [bp+%4]
    add di, dx
    loop %%row_loop

    pop ds
    pop bx
    pop cx
    dec cx
    jnz %%sprite_loop
%%done:
%endmacro

; Export symbols


GLOBAL _modex_batch_restore_save_bg
GLOBAL modex_batch_restore_save_bg_
GLOBAL _modex_batch_restore_save_bg_no_mode
GLOBAL modex_batch_restore_save_bg_no_mode_
GLOBAL _modex_batch_restore_save_bg_latch5_strided
GLOBAL modex_batch_restore_save_bg_latch5_strided_
GLOBAL _modex_batch_restore_save_bg_latch5_no_mode
GLOBAL modex_batch_restore_save_bg_latch5_no_mode_
GLOBAL _modex_batch_restore_save_bg_vram_no_mode
GLOBAL modex_batch_restore_save_bg_vram_no_mode_
GLOBAL _modex_restore_save_bg_80x16
GLOBAL modex_restore_save_bg_80x16_
GLOBAL _modex_restore_bg_80x16
GLOBAL modex_restore_bg_80x16_
GLOBAL _modex_save_bg_80x16
GLOBAL modex_save_bg_80x16_

GLOBAL _modex_batch_draw_all_planes
GLOBAL modex_batch_draw_all_planes_
GLOBAL _modex_batch_draw_mixed_all_planes
GLOBAL modex_batch_draw_mixed_all_planes_

GLOBAL _modex_batch_draw_ram_one_plane
GLOBAL modex_batch_draw_ram_one_plane_
GLOBAL _modex_batch_draw_opaque_ram_one_plane
GLOBAL modex_batch_draw_opaque_ram_one_plane_
GLOBAL _modex_batch_restore_bg_ram
GLOBAL modex_batch_restore_bg_ram_
GLOBAL _modex_batch_save_bg_ram
GLOBAL modex_batch_save_bg_ram_
GLOBAL _modex_save_bg_ram_rect
GLOBAL modex_save_bg_ram_rect_
GLOBAL _modex_restore_bg_ram_rect
GLOBAL modex_restore_bg_ram_rect_
GLOBAL _modex_copy_rect_vram
GLOBAL modex_copy_rect_vram_
GLOBAL _modex_fill_rect_bytes
GLOBAL modex_fill_rect_bytes_

; ============================================================================
; void modex_batch_restore_save_bg_vram_no_mode(
;     retro_batch_bg_vram_desc_t far *restore_descs, uint16_t restore_count,
;     retro_batch_bg_vram_desc_t far *save_descs, uint16_t save_count,
;     uint16_t stride)
;
; Descriptor: screen, scratch, rows, row_bytes (8 bytes).
; PRE-CONDITION: Write Mode 1 and all planes are already enabled.
; ============================================================================
modex_batch_restore_save_bg_vram_no_mode_:
_modex_batch_restore_save_bg_vram_no_mode:
    push bp
    mov bp, sp
    sub sp, 2
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov ax, 0xA000
    mov es, ax
    cld

    lds bx, [bp+6]
    mov ax, [bp+10]
    mov [bp-2], ax
    test ax, ax
    jz .vram_bg_restore_done

.vram_bg_restore_loop:
    mov di, [bx]
    mov si, [bx+2]
    mov cx, [bx+4]
    mov ax, [bx+6]
    push bx
    push ds
    mov bx, ax
    mov ax, 0xA000
    mov ds, ax

.vram_bg_restore_rows:
    push cx
    mov cx, bx
    rep movsb
    pop cx
    mov ax, [bp+18]
    sub ax, bx
    add si, ax
    add di, ax
    loop .vram_bg_restore_rows

    pop ds
    pop bx
    add bx, 8
    dec word [bp-2]
    jnz .vram_bg_restore_loop

.vram_bg_restore_done:
    lds bx, [bp+12]
    mov ax, [bp+16]
    mov [bp-2], ax
    test ax, ax
    jz .vram_bg_done

.vram_bg_save_loop:
    mov si, [bx]
    mov di, [bx+2]
    mov cx, [bx+4]
    mov ax, [bx+6]
    push bx
    push ds
    mov bx, ax
    mov ax, 0xA000
    mov ds, ax

.vram_bg_save_rows:
    push cx
    mov cx, bx
    rep movsb
    pop cx
    mov ax, [bp+18]
    sub ax, bx
    add si, ax
    add di, ax
    loop .vram_bg_save_rows

    pop ds
    pop bx
    add bx, 8
    dec word [bp-2]
    jnz .vram_bg_save_loop

.vram_bg_done:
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
; RAM SPRITE BACKGROUND TRANSFERS
;
; Descriptor (10 bytes):
;   +0  word screen_vram
;   +2  word rows (1-16)
;   +4  dword scratch_ram (offset:segment)
;   +8  word row_bytes (4 aligned, 5 precise)
;
; Scratch is plane-major with an 80-byte slot per plane. Aligned sprites use
; 4 bytes per row inside each slot; precise sprites use all 5 bytes per row.
; These routines never change the VGA write mode. Restore requires Write Mode
; 0; save only reads VRAM. Plane switches are outside the descriptor loop.
; ============================================================================

; Copy a full 16-row, 4-byte-wide background. DS:SI -> ES:DI.
%macro COPY_BG4_16_ROWS 1
%rep 16
    movsw
    movsw
    add %1, [bp-8]
%endrep
%endmacro

; Copy a full 16-row, 5-byte-wide background. DS:SI -> ES:DI.
%macro COPY_BG5_16_ROWS 1
%rep 16
    movsw
    movsw
    movsb
    add %1, [bp-8]
%endrep
%endmacro

; Copy CX rows, 4 bytes each. DS:SI -> ES:DI.
%macro COPY_BG4_CLIPPED_ROWS 1
%%row_loop:
    movsw
    movsw
    add %1, [bp-8]
    loop %%row_loop
%endmacro

; Copy CX rows, 5 bytes each. DS:SI -> ES:DI.
%macro COPY_BG5_CLIPPED_ROWS 1
%%row_loop:
    movsw
    movsw
    movsb
    add %1, [bp-8]
    loop %%row_loop
%endmacro

; void modex_batch_restore_bg_ram(descs far*, count, screen_stride)
; RAM -> VRAM, caller guarantees Write Mode 0.
modex_batch_restore_bg_ram_:
_modex_batch_restore_bg_ram:
    push bp
    mov bp, sp
    sub sp, 14                  ; plane, stride delta, plane offset, count, width
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    cmp word [bp+10], 0
    je near .ram_restore_done

    mov ax, 0xA000
    mov es, ax
    mov word [bp-6], 0          ; plane
    mov word [bp-10], 0         ; plane scratch offset

.ram_restore_plane:
    ; Select one destination plane. Write Mode remains untouched.
    mov cx, [bp-6]
    mov ah, 1
    shl ah, cl
    mov al, 0x02
    mov dx, VGA_SEQ_INDEX
    out dx, ax

    lds bx, [bp+6]
    mov [bp-2], ds              ; descriptor segment
    mov [bp-4], bx              ; descriptor offset
    mov ax, [bp+10]
    mov [bp-12], ax             ; descriptors remaining

.ram_restore_desc:
    mov ds, [bp-2]
    mov bx, [bp-4]
    mov di, [bx]
    mov dx, [bx+2]              ; visible rows
    mov ax, [bx+8]
    mov [bp-14], ax             ; bytes copied per row
    mov cx, [bp+12]
    sub cx, ax
    mov [bp-8], cx              ; screen stride - row bytes
    lds si, [bx+4]
    add si, [bp-10]             ; select plane in RAM scratch
    add word [bp-4], 10

    mov cx, dx
    cmp word [bp-14], 4
    jne .ram_restore_copy5
    cmp cx, 16
    jne .ram_restore_clipped4
    COPY_BG4_16_ROWS di
    jmp near .ram_restore_next

.ram_restore_clipped4:
    test cx, cx
    jz near .ram_restore_next
    COPY_BG4_CLIPPED_ROWS di
    jmp near .ram_restore_next

.ram_restore_copy5:
    cmp cx, 16
    jne .ram_restore_clipped5
    COPY_BG5_16_ROWS di
    jmp short .ram_restore_next

.ram_restore_clipped5:
    test cx, cx
    jz short .ram_restore_next
    COPY_BG5_CLIPPED_ROWS di

.ram_restore_next:
    dec word [bp-12]
    jnz .ram_restore_desc

    inc word [bp-6]
    add word [bp-10], 80
    cmp word [bp-6], 4
    jb .ram_restore_plane

    ; Leave all planes enabled for the tile latch phase.
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

.ram_restore_done:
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

; void modex_batch_save_bg_ram(descs far*, count, screen_stride)
; VRAM -> RAM. Write mode is irrelevant because this routine only reads VRAM.
modex_batch_save_bg_ram_:
_modex_batch_save_bg_ram:
    push bp
    mov bp, sp
    sub sp, 14                  ; plane, stride delta, plane offset, count, width
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    cmp word [bp+10], 0
    je near .ram_save_done

    mov word [bp-6], 0          ; plane
    mov word [bp-10], 0         ; plane scratch offset

.ram_save_plane:
    ; Select one source plane for VRAM reads.
    mov ax, [bp-6]
    mov ah, al
    mov al, 0x04
    mov dx, VGA_GC_INDEX
    out dx, ax

    lds bx, [bp+6]
    mov [bp-2], ds              ; descriptor segment
    mov [bp-4], bx              ; descriptor offset
    mov ax, [bp+10]
    mov [bp-12], ax             ; descriptors remaining

.ram_save_desc:
    mov ds, [bp-2]
    mov bx, [bp-4]
    mov si, [bx]
    mov dx, [bx+2]              ; visible rows
    mov ax, [bx+8]
    mov [bp-14], ax             ; bytes copied per row
    mov cx, [bp+12]
    sub cx, ax
    mov [bp-8], cx              ; screen stride - row bytes
    les di, [bx+4]
    add di, [bp-10]             ; select plane in RAM scratch
    add word [bp-4], 10

    mov ax, 0xA000
    mov ds, ax
    mov cx, dx
    cmp word [bp-14], 4
    jne .ram_save_copy5
    cmp cx, 16
    jne .ram_save_clipped4
    COPY_BG4_16_ROWS si
    jmp near .ram_save_next

.ram_save_clipped4:
    test cx, cx
    jz near .ram_save_next
    COPY_BG4_CLIPPED_ROWS si
    jmp near .ram_save_next

.ram_save_copy5:
    cmp cx, 16
    jne .ram_save_clipped5
    COPY_BG5_16_ROWS si
    jmp short .ram_save_next

.ram_save_clipped5:
    test cx, cx
    jz short .ram_save_next
    COPY_BG5_CLIPPED_ROWS si

.ram_save_next:
    dec word [bp-12]
    jnz .ram_save_desc

    inc word [bp-6]
    add word [bp-10], 80
    cmp word [bp-6], 4
    jb .ram_save_plane

.ram_save_done:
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


; void modex_save_bg_ram_rect(screen, scratch far*, row_bytes, rows, stride)
; VRAM -> plane-major RAM for one aligned rectangle.
modex_save_bg_ram_rect_:
_modex_save_bg_ram_rect:
    push bp
    mov bp, sp
    sub sp, 8                   ; plane, plane size, scratch offset, rows left
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    cmp word [bp+12], 0
    je near .ram_rect_save_done
    cmp word [bp+14], 0
    je near .ram_rect_save_done

    mov ax, [bp+12]
    mul word [bp+14]
    mov [bp-4], ax              ; bytes in one scratch plane
    mov ax, [bp+8]
    mov [bp-6], ax              ; current scratch plane offset
    mov word [bp-2], 0

.ram_rect_save_plane:
    mov ax, [bp-2]
    mov ah, al
    mov al, 0x04
    mov dx, VGA_GC_INDEX
    out dx, ax

    mov ax, 0xA000
    mov ds, ax
    mov si, [bp+6]
    mov es, [bp+10]
    mov di, [bp-6]
    mov bx, [bp+16]
    sub bx, [bp+12]
    mov ax, [bp+14]
    mov [bp-8], ax

.ram_rect_save_row:
    mov cx, [bp+12]
    rep movsb
    add si, bx
    dec word [bp-8]
    jnz .ram_rect_save_row

    mov ax, [bp-4]
    add [bp-6], ax
    inc word [bp-2]
    cmp word [bp-2], 4
    jb .ram_rect_save_plane

    mov dx, VGA_GC_INDEX
    mov ax, 0x0004
    out dx, ax

.ram_rect_save_done:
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


; void modex_restore_bg_ram_rect(screen, scratch far*, row_bytes, rows, stride)
; Plane-major RAM -> VRAM for one aligned rectangle.
modex_restore_bg_ram_rect_:
_modex_restore_bg_ram_rect:
    push bp
    mov bp, sp
    sub sp, 8                   ; plane, plane size, scratch offset, rows left
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    cmp word [bp+12], 0
    je near .ram_rect_restore_done
    cmp word [bp+14], 0
    je near .ram_rect_restore_done

    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
    out dx, ax
    mov ax, [bp+12]
    mul word [bp+14]
    mov [bp-4], ax
    mov ax, [bp+8]
    mov [bp-6], ax
    mov word [bp-2], 0

.ram_rect_restore_plane:
    mov cx, [bp-2]
    mov ah, 1
    shl ah, cl
    mov al, 0x02
    mov dx, VGA_SEQ_INDEX
    out dx, ax

    mov ds, [bp+10]
    mov si, [bp-6]
    mov ax, 0xA000
    mov es, ax
    mov di, [bp+6]
    mov bx, [bp+16]
    sub bx, [bp+12]
    mov ax, [bp+14]
    mov [bp-8], ax

.ram_rect_restore_row:
    mov cx, [bp+12]
    rep movsb
    add di, bx
    dec word [bp-8]
    jnz .ram_rect_restore_row

    mov ax, [bp-4]
    add [bp-6], ax
    inc word [bp-2]
    cmp word [bp-2], 4
    jb .ram_rect_restore_plane

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

.ram_rect_restore_done:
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


; void modex_copy_rect_vram(dest, src, width, rows,
;                           dest_stride, src_stride)
; VRAM -> VRAM rectangle using Write Mode 1 and one REP MOVSB per row.
modex_copy_rect_vram_:
_modex_copy_rect_vram:
    push bp
    mov bp, sp
    sub sp, 4                   ; destination skip, source skip
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    cmp word [bp+10], 0
    je near .vram_rect_copy_done
    cmp word [bp+12], 0
    je near .vram_rect_copy_done

    mov ax, [bp+14]
    sub ax, [bp+10]
    mov [bp-2], ax
    mov ax, [bp+16]
    sub ax, [bp+10]
    mov [bp-4], ax

    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    mov di, [bp+6]
    mov si, [bp+8]
    mov bx, [bp+12]

.vram_rect_copy_row:
    mov cx, [bp+10]
    rep movsb
    add di, [bp-2]
    add si, [bp-4]
    dec bx
    jnz .vram_rect_copy_row

    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
    out dx, ax

.vram_rect_copy_done:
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


; void modex_fill_rect_bytes(screen, row_bytes, rows, stride, color)
; All planes are selected, so one byte write fills four Mode X pixels.
modex_fill_rect_bytes_:
_modex_fill_rect_bytes:
    push bp
    mov bp, sp
    sub sp, 2                   ; rows left
    push es
    push di
    push bx
    push cx
    push dx

    cmp word [bp+8], 0
    je near .rect_fill_done
    cmp word [bp+10], 0
    je near .rect_fill_done

    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
    out dx, ax
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    mov ax, 0xA000
    mov es, ax
    mov di, [bp+6]
    mov bx, [bp+12]
    sub bx, [bp+8]
    mov ax, [bp+10]
    mov [bp-2], ax
    mov al, [bp+14]

.rect_fill_row:
    mov cx, [bp+8]
    rep stosb
    add di, bx
    dec word [bp-2]
    jnz .rect_fill_row

.rect_fill_done:
    pop dx
    pop cx
    pop bx
    pop di
    pop es
    mov sp, bp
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
; ============================================================================
; _no_mode variant: identical but caller manages Write Mode 1 setup/teardown.
; PRE-CONDITION: Write Mode 1 and all planes must already be enabled.
; ============================================================================
modex_batch_restore_save_bg_no_mode_:
_modex_batch_restore_save_bg_no_mode:
    push bp
    mov bp, sp
    sub sp, 4                   ; Locals: [bp-2]=mode_flag, [bp-4]=end_ptr
    push ds
    push es
    push si
    push di
    push bx

    mov ax, 0xA000
    mov es, ax
    mov word [bp-2], 0          ; Flag: DO NOT restore WM0 at exit
    jmp _modex_batch_restore_save_bg.rs_work_start

modex_batch_restore_save_bg_:
_modex_batch_restore_save_bg:
    push bp
    mov bp, sp
    sub sp, 4                   ; Locals: [bp-2]=mode_flag, [bp-4]=end_ptr
    push ds
    push es
    push si
    push di
    push bx

    mov ax, 0xA000
    mov es, ax
    mov word [bp-2], 1          ; Flag: DO restore WM0 at exit
    
    ; Set Write Mode 1 ONCE for both phases
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

.rs_work_start:

    ;------------------------------------------------------------------------
    ; PHASE 1: RESTORE (scratch → screen)
    ;------------------------------------------------------------------------
    lds bx, [bp+6]              ; DS:BX = restore descriptors
    mov ax, [bp+10]             ; AX = restore count
    test ax, ax
    jz .rs_restore_done
    shl ax, 2                   ; AX = count * 4
    add ax, bx                  ; AX = end offset
    mov [bp-4], ax              ; Store end pointer
    
    ; Pre-load VGA segment (AX not clobbered in loop)
    mov ax, 0xA000

.rs_restore_loop:
    mov si, [bx+2]              ; SI = scratch_vram (source)
    mov di, [bx]                ; DI = screen_vram (dest)
    add bx, 4
    push ds                     ; Save descriptor segment (BX not clobbered)
    
    mov cx, [bp+20]             ; CX = scratch_stride - 4 (source)
    sub cx, 4
    mov dx, [bp+18]             ; DX = screen_stride - 4 (dest)
    sub dx, 4
    
    ; AX already = 0xA000
    mov ds, ax
    
%rep 16
    movsb
    movsb
    movsb
    movsb
    add si, cx                  ; SI += scratch_stride - 4
    add di, dx                  ; DI += screen_stride - 4
%endrep
    
    pop ds
    cmp bx, [bp-4]              ; Compare against end pointer
    jb .rs_restore_loop

.rs_restore_done:
    ;------------------------------------------------------------------------
    ; PHASE 2: SAVE (screen → scratch)
    ;------------------------------------------------------------------------
    lds bx, [bp+12]             ; DS:BX = save descriptors
    mov ax, [bp+16]             ; AX = save count
    test ax, ax
    jz .rs_save_done
    shl ax, 2                   ; AX = count * 4
    add ax, bx                  ; AX = end offset
    mov [bp-4], ax              ; Store end pointer
    
    ; Pre-load VGA segment (AX not clobbered in loop)
    mov ax, 0xA000

.rs_save_loop:
    mov si, [bx]                ; SI = screen_vram (source)
    mov di, [bx+2]              ; DI = scratch_vram (dest)
    add bx, 4
    push ds                     ; Save descriptor segment (BX not clobbered)
    
    mov cx, [bp+20]             ; CX = scratch_stride - 4 (dest)
    sub cx, 4
    mov dx, [bp+18]             ; DX = screen_stride - 4 (source)
    sub dx, 4
    
    ; AX already = 0xA000
    mov ds, ax
    
%rep 16
    movsb
    movsb
    movsb
    movsb
    add si, dx                  ; SI += screen_stride - 4
    add di, cx                  ; DI += scratch_stride - 4
%endrep
    
    pop ds
    cmp bx, [bp-4]              ; Compare against end pointer
    jb .rs_save_loop

.rs_save_done:
    ; Conditionally restore Write Mode 0 (skip if _no_mode entry was used)
    cmp word [bp-2], 0
    je .rs_skip_wm0
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
    out dx, ax
.rs_skip_wm0:
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp                  ; Clean up locals
    pop bp
    retf


; ============================================================================
; void modex_restore_save_bg_80x16(
;     uint16_t restore_screen, uint16_t restore_scratch,
;     uint16_t save_screen, uint16_t save_scratch,
;     uint16_t screen_stride, uint16_t scratch_stride)
;
; Restore then save one contiguous, aligned 80x16 background span. The span is
; 20 VGA address bytes wide and all four planes move together in Write Mode 1.
; This removes the descriptor and row setup paid by five adjacent 16x16 slots.
; ============================================================================
modex_restore_save_bg_80x16_:
_modex_restore_save_bg_80x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push dx

    mov ax, 0xA000
    mov ds, ax
    mov es, ax

    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

    mov bx, [bp+14]
    sub bx, 20                  ; Screen row advance after 20 copied bytes
    mov dx, [bp+16]
    sub dx, 20                  ; Scratch row advance after 20 copied bytes

    mov si, [bp+8]
    mov di, [bp+6]
%rep 16
%rep 20
    movsb
%endrep
    add si, dx
    add di, bx
%endrep

    mov si, [bp+10]
    mov di, [bp+12]
%rep 16
%rep 20
    movsb
%endrep
    add si, bx
    add di, dx
%endrep

    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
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
; void modex_restore_bg_80x16(
;     uint16_t screen, uint16_t scratch,
;     uint16_t screen_stride, uint16_t scratch_stride)
;
; Restore one contiguous, aligned 80x16 background span. This split form lets
; page-flipped renderers restore stale sprites before streaming fresh tiles.
; ============================================================================
modex_restore_bg_80x16_:
_modex_restore_bg_80x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push dx

    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    cld

    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

    mov bx, [bp+10]
    sub bx, 20
    mov dx, [bp+12]
    sub dx, 20
    mov si, [bp+8]
    mov di, [bp+6]
%rep 16
%rep 20
    movsb
%endrep
    add si, dx
    add di, bx
%endrep

    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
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
; void modex_save_bg_80x16(
;     uint16_t screen, uint16_t scratch,
;     uint16_t screen_stride, uint16_t scratch_stride)
;
; Save one contiguous, aligned 80x16 background span after hidden-page tile
; streaming has completed.
; ============================================================================
modex_save_bg_80x16_:
_modex_save_bg_80x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push dx

    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    cld

    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

    mov bx, [bp+10]
    sub bx, 20
    mov dx, [bp+12]
    sub dx, 20
    mov si, [bp+6]
    mov di, [bp+8]
%rep 16
%rep 20
    movsb
%endrep
    add si, bx
    add di, dx
%endrep

    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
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
; void modex_batch_restore_save_bg_latch5_strided(uint16_t __far *restore_descs,
;                                                  uint16_t restore_count,
;                                                  uint16_t __far *save_descs,
;                                                  uint16_t save_count,
;                                                  uint16_t stride)
;
; Batch restore/save for COLOR0 precise sprites using latch copy.
; Both screen AND scratch are at 'stride' spacing (5 bytes wide × 16 rows).
; Uses Write Mode 1 once and processes all restores then all saves.
;
; Stack frame (caller pushes right-to-left):
;   [bp+6..9]   = restore_descs (far ptr, 4 bytes)
;   [bp+10..11] = restore_count (2 bytes)
;   [bp+12..15] = save_descs (far ptr, 4 bytes)
;   [bp+16..17] = save_count (2 bytes)
;   [bp+18..19] = stride (2 bytes) - applies to both screen and scratch
;
; Local variables:
;   [bp-2] = mode_flag (1=restore WM0 at exit, 0=skip)
;   [bp-4] = descriptor segment (saved once per phase)
;
; Descriptor format: [screen_vram:2][scratch_vram:2] = 4 bytes each
; ==========================================================================

; _no_mode variant: caller manages Write Mode 1 setup/teardown.
; PRE-CONDITION: Write Mode 1 and all planes must already be enabled.
modex_batch_restore_save_bg_latch5_no_mode_:
_modex_batch_restore_save_bg_latch5_no_mode:
    push bp
    mov bp, sp
    sub sp, 4               ; Locals: [bp-2]=mode_flag, [bp-4]=desc_segment
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov ax, 0xA000
    mov es, ax
    mov word [bp-2], 0          ; Flag: DO NOT restore WM0 at exit

    mov dx, [bp+18]
    sub dx, 5               ; DX = stride - 5 (persistent)
    jmp _modex_batch_restore_save_bg_latch5_strided.latch5s_work_start

modex_batch_restore_save_bg_latch5_strided_:
_modex_batch_restore_save_bg_latch5_strided:
    push bp
    mov bp, sp
    sub sp, 4               ; Locals: [bp-2]=mode_flag, [bp-4]=desc_segment
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx

    mov ax, 0xA000
    mov es, ax
    mov word [bp-2], 1          ; Flag: DO restore WM0 at exit
    
    ; Set Write Mode 1 (preserve bit 6 for Mode X)
    mov dx, VGA_GC_INDEX
    mov ax, 0x4105
    out dx, ax
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax
    
    ; Precompute stride - 5 into DX (kept across all iterations)
    mov dx, [bp+18]
    sub dx, 5               ; DX = stride - 5 (persistent)

.latch5s_work_start:
    ;-----------------------------------------
    ; RESTORE PHASE (scratch → screen)
    ;-----------------------------------------
    lds bx, [bp+6]          ; DS:BX = restore_descs (far pointer)
    mov [bp-4], ds          ; Save descriptor segment once
    mov cx, [bp+10]         ; CX = restore_count
    test cx, cx
    jz near .latch5s_restore_done
    
    mov ax, 0xA000

.latch5s_restore_loop:
    mov di, [bx]            ; DI = screen (dest)
    mov si, [bx+2]          ; SI = scratch (source)
    
    mov ds, ax
    
%rep 16
    movsb
    movsb
    movsb
    movsb
    movsb
    add di, dx
    add si, dx
%endrep

    mov ds, [bp-4]          ; Restore descriptor segment
    add bx, 4
    dec cx
    jnz near .latch5s_restore_loop

.latch5s_restore_done:
    ;-----------------------------------------
    ; SAVE PHASE (screen → scratch)
    ;-----------------------------------------
    lds bx, [bp+12]         ; DS:BX = save_descs (far pointer)
    mov [bp-4], ds          ; Save descriptor segment once
    mov cx, [bp+16]         ; CX = save_count
    test cx, cx
    jz near .latch5s_save_done

    mov ax, 0xA000

.latch5s_save_loop:
    mov si, [bx]            ; SI = screen (source)
    mov di, [bx+2]          ; DI = scratch (dest)
    
    mov ds, ax
    
%rep 16
    movsb
    movsb
    movsb
    movsb
    movsb
    add si, dx
    add di, dx
%endrep

    mov ds, [bp-4]          ; Restore descriptor segment
    add bx, 4
    dec cx
    jnz near .latch5s_save_loop

.latch5s_save_done:
    ; Conditionally restore Write Mode 0 (skip if _no_mode entry was used)
    cmp word [bp-2], 0
    je .latch5s_skip_wm0
    mov dx, VGA_GC_INDEX
    mov ax, 0x4005
    out dx, ax
.latch5s_skip_wm0:

    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp              ; Deallocate local variables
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
;   [bp-2] = (unused - constants now baked into macros)
;   [bp-4] = (unused - constants now baked into macros)
;   [bp-6] = (unused - both strides in registers now)
; ============================================================================
modex_batch_draw_all_planes_:
_modex_batch_draw_all_planes:
    push bp
    mov bp, sp
    push word [bp+14]
    push word [bp+14]
    push word [bp+12]
    push word 0
    push word 0
    push word 0
    push word [bp+10]
    push word [bp+8]
    push word [bp+6]
    push cs
    call _modex_batch_draw_mixed_all_planes
    add sp, 18
    pop bp
    retf


; ============================================================================
; void modex_batch_draw_mixed_all_planes(masked_descs, masked_count,
;                                        opaque_descs, opaque_count,
;                                        dest_stride, masked_src_stride,
;                                        opaque_src_stride)
;
; Masked entries use the 20-byte [mask,p0,p1,p2,p3] column layout. Opaque
; entries use the 16-byte COLOR0 layout but copy color zero instead of skipping
; it. Both types share one four-plane pass.
; ============================================================================
modex_batch_draw_mixed_all_planes_:
_modex_batch_draw_mixed_all_planes:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx

    mov cx, [bp+10]
    or cx, [bp+16]
    jz .mixed_done

    mov ax, 0xA000
    mov es, ax
    cld

    mov dx, VGA_GC_INDEX
    mov ax, 0x0004
    out dx, ax

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0102
    out dx, ax
    DRAW_ALL_SPRITES_CONST 1, 0x01, 6, 10, 20, 18
    DRAW_ALL_OPAQUE_CONST 0, 12, 16, 22, 18

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0202
    out dx, ax
    DRAW_ALL_SPRITES_CONST 2, 0x02, 6, 10, 20, 18
    DRAW_ALL_OPAQUE_CONST 1, 12, 16, 22, 18

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0402
    out dx, ax
    DRAW_ALL_SPRITES_CONST 3, 0x04, 6, 10, 20, 18
    DRAW_ALL_OPAQUE_CONST 2, 12, 16, 22, 18

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0802
    out dx, ax
    DRAW_ALL_SPRITES_CONST 4, 0x08, 6, 10, 20, 18
    DRAW_ALL_OPAQUE_CONST 3, 12, 16, 22, 18

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

.mixed_done:
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; PRECISE RAM-BASED SPRITE DRAWING (handles x_offset 0-3)
; ============================================================================
;
; For pixel-perfect positioning, we need to handle the byte shift when
; x_offset != 0. A 16-pixel sprite at x_offset > 0 spans 5 bytes instead of 4.
;
; PLANE-MAJOR LAYOUT: Each row has 4 groups of 4 contiguous bytes.
; Group G contains the 4 screen-byte columns for VGA plane G.
;
; For plane P at x_offset X:
;   group = (P - X + 4) mod 4
;   byte_start = (P < X) ? 1 : 0
;   Read 4 contiguous bytes at source offset group * 4
;
; x_offset=0: plane P reads group P (offsets P*4..P*4+3) → writes bytes 0-3
; x_offset=1: plane 0 reads group 3 (offsets 12-15) → writes bytes 1-4
;             plane 1 reads group 0 (offsets 0-3)   → writes bytes 0-3
;             plane 2 reads group 1 (offsets 4-7)   → writes bytes 0-3
;             plane 3 reads group 2 (offsets 8-11)  → writes bytes 0-3
; x_offset=2: plane 0 reads group 2 (offsets 8-11)  → writes bytes 1-4
;             plane 1 reads group 3 (offsets 12-15) → writes bytes 1-4
;             plane 2 reads group 0 (offsets 0-3)   → writes bytes 0-3
;             plane 3 reads group 1 (offsets 4-7)   → writes bytes 0-3
; x_offset=3: plane 0 reads group 1 (offsets 4-7)   → writes bytes 1-4
;             plane 1 reads group 2 (offsets 8-11)  → writes bytes 1-4
;             plane 2 reads group 3 (offsets 12-15) → writes bytes 1-4
;             plane 3 reads group 0 (offsets 0-3)   → writes bytes 0-3
;
; Pattern: For plane P at x_offset X, group = (P - X + 4) mod 4
;          Read offsets: group*4, group*4+1, group*4+2, group*4+3
; ============================================================================

%include "engine/asm/modex/sprite_batch_macros.inc"

; Macro: Draw all sprites for one plane (unified fast + clipped)
; %1 = plane (0-3)
;
; Fast path: x_offset=0 AND rows=0 → single 16-bit test, falls straight
;   into %rep 16 unrolled block. ZERO dispatch overhead.
; Slow path: misaligned or clipped → jump table dispatch.
;
; Local vars (inherited from caller):
;   [bp-2] = descriptor segment
;   [bp-4] = descriptor offset
;   [bp-6] = dest_stride
;   [bp-8] = rows (per-sprite, set only on slow path)
%macro DRAW_ALL_SPRITES_UNIFIED_PLANE 1
    lds ax, [bp+6]
    mov [bp-2], ds
    mov [bp-4], ax
    mov cx, [bp+10]             ; CX = sprite count

    mov ax, [bp+12]
    mov [bp-6], ax

    mov ax, 0xA000
    mov es, ax

%%sprite_loop:
    mov ds, [bp-2]
    mov bx, [bp-4]

    mov di, [bx]                ; DI = dest_vram
    mov ax, [bx+2]              ; AL = x_offset, AH = rows (single 16-bit load)

    mov si, [bx+4]
    mov ds, [bx+6]

    add word [bp-4], 8

    mov bx, [bp+14]             ; BX = src_stride
    mov dx, [bp-6]              ; DX = dest_stride

    ; FAST PATH: x_offset=0 AND rows=0 → aligned full sprite (most common)
    test ax, ax
    jnz near %%slow_path

    ; === ALIGNED FULL 16-ROW FAST PATH (zero dispatch overhead) ===
%rep 16
    DRAW_ROW_C0_PRECISE %1, 0
%endrep
    jmp near %%done

%%slow_path:
    ; AX: AL=x_offset, AH=rows — at least one is nonzero
    ; Extract rows → [bp-8], preserve x_offset for dispatch
    push ax                     ; save x_offset (in AL)
    mov al, ah                  ; AL = rows
    test al, al
    jnz %%rows_ok
    mov al, 16                  ; 0 means full 16 rows
%%rows_ok:
    xor ah, ah
    mov [bp-8], ax              ; [bp-8] = rows (word)
    pop ax                      ; AL = x_offset

    ; Dispatch by x_offset (in AL)
    test al, al
    jz near %%xoff_0
    cmp al, 1
    je near %%xoff_1
    cmp al, 2
    je near %%xoff_2
    jmp near %%xoff_3

%%xoff_0:
    DRAW_16_ROWS_JUMPABLE %1, 0
    jmp near %%done

%%xoff_1:
%if %1 == 0
    DRAW_16_ROWS_JUMPABLE 3, 1
%elif %1 == 1
    DRAW_16_ROWS_JUMPABLE 0, 0
%elif %1 == 2
    DRAW_16_ROWS_JUMPABLE 1, 0
%else
    DRAW_16_ROWS_JUMPABLE 2, 0
%endif
    jmp near %%done

%%xoff_2:
%if %1 == 0
    DRAW_16_ROWS_JUMPABLE 2, 1
%elif %1 == 1
    DRAW_16_ROWS_JUMPABLE 3, 1
%elif %1 == 2
    DRAW_16_ROWS_JUMPABLE 0, 0
%else
    DRAW_16_ROWS_JUMPABLE 1, 0
%endif
    jmp near %%done

%%xoff_3:
%if %1 == 0
    DRAW_16_ROWS_JUMPABLE 1, 1
%elif %1 == 1
    DRAW_16_ROWS_JUMPABLE 2, 1
%elif %1 == 2
    DRAW_16_ROWS_JUMPABLE 3, 1
%else
    DRAW_16_ROWS_JUMPABLE 0, 0
%endif

%%done:
    dec cx
    jnz near %%sprite_loop
%endmacro


GLOBAL _modex_batch_draw_color0_ram_clipped
GLOBAL modex_batch_draw_color0_ram_clipped_

; ============================================================================
; void modex_batch_draw_color0_ram_clipped(
;     retro_batch_draw_ram_precise_desc_t __far *descriptors,
;     uint16_t count, uint16_t dest_stride, uint16_t src_stride)
;
; UNIFIED batch draw for ALL RAM sprites (full + clipped) in 4 plane switches.
; descriptor.rows: 0 or 16 = full 16 rows (unrolled fast path)
;                  1-15     = clipped row count (counted loop)
; descriptor.src_ram must be PRE-ADJUSTED to skip clip_top rows.
;
; For aligned sprites (x_offset=0, full 16 rows) this uses the fastest
; possible path: unrolled %rep 16 with no dispatch overhead.
;
; Parameters: same as modex_batch_draw_color0_ram_precise
; ============================================================================
modex_batch_draw_color0_ram_clipped_:
_modex_batch_draw_color0_ram_clipped:
    push bp
    mov bp, sp
    sub sp, 8                   ; 4 locals: seg, off, dest_stride, rows
    push ds
    push es
    push si
    push di
    push bx
    push cx

    mov cx, [bp+10]
    test cx, cx
    jz .clipped_batch_done

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0102
    out dx, ax
    DRAW_ALL_SPRITES_UNIFIED_PLANE 0
    
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0202
    out dx, ax
    DRAW_ALL_SPRITES_UNIFIED_PLANE 1
    
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0402
    out dx, ax
    DRAW_ALL_SPRITES_UNIFIED_PLANE 2
    
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0802
    out dx, ax
    DRAW_ALL_SPRITES_UNIFIED_PLANE 3
    
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

.clipped_batch_done:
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
; RLE SPRITE BLITTER - Batch writes for transparent sprites
; ============================================================================
;
; RLE SPRITE FORMAT
; -----------------
; Each row: [2-byte mask][visible pixels only, in order]
;   - Bit N of mask = 1 means pixel N is visible
;   - Pixels stored in order 0,1,2,3...15 (only those with mask bit set)
;
; Example: mask = 0x0F0F means pixels 0,1,2,3,8,9,10,11 visible
;          8 pixel bytes follow the mask
;
; Total sprite size: 16 rows × (2 + popcount(mask)) bytes
; Best case (empty sprite): 16 × 2 = 32 bytes
; Worst case (full sprite): 16 × 18 = 288 bytes
; Typical case: ~200 bytes (vs 256 for uncompressed)
;
; BENEFIT: We can skip VRAM writes entirely for transparent areas.
;
; For plane P, we need pixels P, P+4, P+8, P+12 (mask bits P, P+4, P+8, P+12)
;
; NEW DESIGN: Jump table based on 4-bit pattern per plane
; Extract bits P, P+4, P+8, P+12 from mask → 4-bit pattern (0-15)
; Use jump table to specialized handler for each of the 16 patterns.
; ============================================================================

; Export symbols
GLOBAL _modex_batch_draw_rle_ram
GLOBAL modex_batch_draw_rle_ram_

; ============================================================================
; void modex_batch_draw_rle_ram(
;     retro_batch_draw_rle_desc_t __far *descriptors,
;     uint16_t count, uint16_t dest_stride)
;
; Draw RLE-encoded sprites from RAM with jump-table dispatch.
;
; RLE format: [16-bit mask][only visible pixels, in order]
; For each row, we extract the 4 bits relevant to current plane,
; convert to 4-bit pattern, and dispatch to optimized handler.
;
; Parameters:
;   [bp+6]  = far pointer to descriptor array
;   [bp+10] = count
;   [bp+12] = dest_stride
;
; Descriptor structure (6 bytes each):
;   word: dest_vram (2 bytes)
;   dword: src_far_ptr (4 bytes) - points to RLE data
;
; Local variables:
;   [bp-2] = descriptor segment
;   [bp-4] = descriptor offset
;   [bp-6] = dest_stride
;   [bp-8] = saved mask
;   [bp-10] = row counter
; ============================================================================
modex_batch_draw_rle_ram_:
_modex_batch_draw_rle_ram:
    push bp
    mov bp, sp
    sub sp, 10
    push ds
    push es
    push si
    push di
    push bx
    push cx

    mov cx, [bp+10]
    test cx, cx
    jz near .rle_done

    ; Cache dest_stride
    mov ax, [bp+12]
    mov [bp-6], ax

    ;------------------------------------------------------------------------
    ; PLANE 0: mask bits 0,4,8,12 → extract pattern, dispatch
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0102
    out dx, ax
    
    lds ax, [bp+6]
    mov [bp-2], ds
    mov [bp-4], ax
    mov cx, [bp+10]
    
    mov ax, 0xA000
    mov es, ax

.rle_p0_sprite:
    push cx
    
    mov ds, [bp-2]
    mov bx, [bp-4]
    mov di, [bx]                ; DI = dest_vram
    lds si, [bx+2]              ; DS:SI = RLE sprite data
    add word [bp-4], 6
    
    mov word [bp-10], 16        ; Row counter

.rle_p0_row:
    lodsw                       ; AX = mask
    mov [bp-8], ax
    
    ; Extract plane 0 bits: 0,4,8,12 → pack to bits 0,1,2,3
    ; bit0 = (mask >> 0) & 1, bit1 = (mask >> 4) & 1, etc.
    mov bx, ax
    and bx, 0x0001              ; bit 0
    mov cx, ax
    shr cx, 3                   ; bit 4 → bit 1
    and cx, 0x0002
    or bx, cx
    mov cx, ax
    shr cx, 6                   ; bit 8 → bit 2
    and cx, 0x0004
    or bx, cx
    mov cx, ax
    shr cx, 9                   ; bit 12 → bit 3
    and cx, 0x0008
    or bx, cx                   ; BX = 4-bit pattern (0-15)
    
    ; Jump table dispatch
    shl bx, 1                   ; BX = pattern * 2 (word offset)
    jmp [cs:.p0_table + bx]

.p0_table:
    dw .p0_0000, .p0_0001, .p0_0010, .p0_0011
    dw .p0_0100, .p0_0101, .p0_0110, .p0_0111
    dw .p0_1000, .p0_1001, .p0_1010, .p0_1011
    dw .p0_1100, .p0_1101, .p0_1110, .p0_1111

.p0_0000:  ; No pixels visible for plane 0
    jmp .p0_advance

.p0_0001:  ; Only pixel 0
    mov al, [si]
    mov [es:di], al
    jmp .p0_advance

.p0_0010:  ; Only pixel 4 → offset = popcount(mask & 0x000F)
    mov ax, [bp-8]
    and ax, 0x000F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
    jmp .p0_advance

.p0_0011:  ; Pixels 0 and 4
    mov al, [si]
    mov [es:di], al
    mov ax, [bp-8]
    and ax, 0x000F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
    jmp .p0_advance

.p0_0100:  ; Only pixel 8 → offset = popcount(mask & 0x00FF)
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
    jmp .p0_advance

.p0_0101:  ; Pixels 0 and 8
    mov al, [si]
    mov [es:di], al
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
    jmp .p0_advance

.p0_0110:  ; Pixels 4 and 8
    mov ax, [bp-8]
    and ax, 0x000F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
    jmp .p0_advance

.p0_0111:  ; Pixels 0, 4, 8
    mov al, [si]
    mov [es:di], al
    mov ax, [bp-8]
    and ax, 0x000F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
    jmp .p0_advance

.p0_1000:  ; Only pixel 12 → offset = popcount(mask & 0x0FFF)
    mov ax, [bp-8]
    and ax, 0x0FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
    jmp .p0_advance

.p0_1001:  ; Pixels 0 and 12
    mov al, [si]
    mov [es:di], al
    mov ax, [bp-8]
    and ax, 0x0FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
    jmp .p0_advance

.p0_1010:  ; Pixels 4 and 12
    mov ax, [bp-8]
    and ax, 0x000F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
    mov ax, [bp-8]
    and ax, 0x0FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
    jmp .p0_advance

.p0_1011:  ; Pixels 0, 4, 12
    mov al, [si]
    mov [es:di], al
    mov ax, [bp-8]
    and ax, 0x000F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
    mov ax, [bp-8]
    and ax, 0x0FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
    jmp .p0_advance

.p0_1100:  ; Pixels 8 and 12
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
    mov ax, [bp-8]
    and ax, 0x0FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
    jmp .p0_advance

.p0_1101:  ; Pixels 0, 8, 12
    mov al, [si]
    mov [es:di], al
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
    mov ax, [bp-8]
    and ax, 0x0FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
    jmp .p0_advance

.p0_1110:  ; Pixels 4, 8, 12
    mov ax, [bp-8]
    and ax, 0x000F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
    mov ax, [bp-8]
    and ax, 0x0FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
    jmp .p0_advance

.p0_1111:  ; All 4 pixels - FAST PATH
    ; If mask == 0xFFFF, all 16 pixels present, use direct offsets
    mov ax, [bp-8]
    cmp ax, 0xFFFF
    jne .p0_1111_sparse
    mov al, [si]
    mov [es:di], al
    mov al, [si+4]
    mov [es:di+1], al
    mov al, [si+8]
    mov [es:di+2], al
    mov al, [si+12]
    mov [es:di+3], al
    jmp .p0_advance
.p0_1111_sparse:
    ; Need popcount for offsets
    mov al, [si]
    mov [es:di], al
    mov ax, [bp-8]
    and ax, 0x000F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
    mov ax, [bp-8]
    and ax, 0x0FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
    jmp .p0_advance

.p0_advance:
    ; Advance SI past visible pixels
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor ch, ch
    add si, cx
    
    ; Advance DI
    add di, [bp-6]
    
    dec word [bp-10]
    jnz near .rle_p0_row
    
    pop cx
    dec cx
    jnz near .rle_p0_sprite

    ;------------------------------------------------------------------------
    ; PLANE 1: Reuse same pattern but with different bit extraction
    ; For brevity, using simpler loop - can optimize later
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0202
    out dx, ax
    
    lds ax, [bp+6]
    mov [bp-2], ds
    mov [bp-4], ax
    mov cx, [bp+10]
    
    mov ax, 0xA000
    mov es, ax

.rle_p1_sprite:
    push cx
    
    mov ds, [bp-2]
    mov bx, [bp-4]
    mov di, [bx]
    lds si, [bx+2]
    add word [bp-4], 6
    
    mov word [bp-10], 16

.rle_p1_row:
    lodsw
    mov [bp-8], ax
    
    ; Fast path: solid row
    cmp ax, 0xFFFF
    jne .p1_check
    mov al, [si+1]
    mov [es:di], al
    mov al, [si+5]
    mov [es:di+1], al
    mov al, [si+9]
    mov [es:di+2], al
    mov al, [si+13]
    mov [es:di+3], al
    add si, 16
    jmp .p1_next

.p1_check:
    ; Pixel 1 (bit 1)
    test ax, 0x0002
    jz .p1_skip1
    mov bx, ax
    and bx, 0x0001
    xor bh, bh
    mov al, [si+bx]
    mov [es:di], al
.p1_skip1:
    ; Pixel 5 (bit 5)
    mov ax, [bp-8]
    test ax, 0x0020
    jz .p1_skip5
    and ax, 0x001F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
.p1_skip5:
    ; Pixel 9 (bit 9)
    mov ax, [bp-8]
    test ax, 0x0200
    jz .p1_skip9
    and ax, 0x01FF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
.p1_skip9:
    ; Pixel 13 (bit 13)
    mov ax, [bp-8]
    test ax, 0x2000
    jz .p1_skip13
    and ax, 0x1FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
.p1_skip13:
    ; Advance SI
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor ch, ch
    add si, cx
.p1_next:
    add di, [bp-6]
    dec word [bp-10]
    jnz near .rle_p1_row
    
    pop cx
    dec cx
    jnz near .rle_p1_sprite

    ;------------------------------------------------------------------------
    ; PLANE 2
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0402
    out dx, ax
    
    lds ax, [bp+6]
    mov [bp-2], ds
    mov [bp-4], ax
    mov cx, [bp+10]
    
    mov ax, 0xA000
    mov es, ax

.rle_p2_sprite:
    push cx
    
    mov ds, [bp-2]
    mov bx, [bp-4]
    mov di, [bx]
    lds si, [bx+2]
    add word [bp-4], 6
    
    mov word [bp-10], 16

.rle_p2_row:
    lodsw
    mov [bp-8], ax
    
    cmp ax, 0xFFFF
    jne .p2_check
    mov al, [si+2]
    mov [es:di], al
    mov al, [si+6]
    mov [es:di+1], al
    mov al, [si+10]
    mov [es:di+2], al
    mov al, [si+14]
    mov [es:di+3], al
    add si, 16
    jmp .p2_next

.p2_check:
    ; Pixel 2 (bit 2)
    test ax, 0x0004
    jz .p2_skip2
    mov bx, ax
    and bx, 0x0003
    xor bh, bh
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di], al
.p2_skip2:
    ; Pixel 6 (bit 6)
    mov ax, [bp-8]
    test ax, 0x0040
    jz .p2_skip6
    and ax, 0x003F
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
.p2_skip6:
    ; Pixel 10 (bit 10)
    mov ax, [bp-8]
    test ax, 0x0400
    jz .p2_skip10
    and ax, 0x03FF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
.p2_skip10:
    ; Pixel 14 (bit 14)
    mov ax, [bp-8]
    test ax, 0x4000
    jz .p2_skip14
    and ax, 0x3FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
.p2_skip14:
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor ch, ch
    add si, cx
.p2_next:
    add di, [bp-6]
    dec word [bp-10]
    jnz near .rle_p2_row
    
    pop cx
    dec cx
    jnz near .rle_p2_sprite

    ;------------------------------------------------------------------------
    ; PLANE 3
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0802
    out dx, ax
    
    lds ax, [bp+6]
    mov [bp-2], ds
    mov [bp-4], ax
    mov cx, [bp+10]
    
    mov ax, 0xA000
    mov es, ax

.rle_p3_sprite:
    push cx
    
    mov ds, [bp-2]
    mov bx, [bp-4]
    mov di, [bx]
    lds si, [bx+2]
    add word [bp-4], 6
    
    mov word [bp-10], 16

.rle_p3_row:
    lodsw
    mov [bp-8], ax
    
    cmp ax, 0xFFFF
    jne .p3_check
    mov al, [si+3]
    mov [es:di], al
    mov al, [si+7]
    mov [es:di+1], al
    mov al, [si+11]
    mov [es:di+2], al
    mov al, [si+15]
    mov [es:di+3], al
    add si, 16
    jmp .p3_next

.p3_check:
    ; Pixel 3 (bit 3)
    test ax, 0x0008
    jz .p3_skip3
    mov bx, ax
    and bx, 0x0007
    xor bh, bh
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di], al
.p3_skip3:
    ; Pixel 7 (bit 7)
    mov ax, [bp-8]
    test ax, 0x0080
    jz .p3_skip7
    mov cl, al
    and cl, 0x7F
    xor bh, bh
    mov bl, cl
    mov cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+1], al
.p3_skip7:
    ; Pixel 11 (bit 11)
    mov ax, [bp-8]
    test ax, 0x0800
    jz .p3_skip11
    and ax, 0x07FF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+2], al
.p3_skip11:
    ; Pixel 15 (bit 15)
    mov ax, [bp-8]
    test ax, 0x8000
    jz .p3_skip15
    and ax, 0x7FFF
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor bh, bh
    mov bl, cl
    mov al, [si+bx]
    mov [es:di+3], al
.p3_skip15:
    mov ax, [bp-8]
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]
    xor ch, ch
    add si, cx
.p3_next:
    add di, [bp-6]
    dec word [bp-10]
    jnz near .rle_p3_row
    
    pop cx
    dec cx
    jnz near .rle_p3_sprite

    ;------------------------------------------------------------------------
    ; Restore all planes
    ;------------------------------------------------------------------------
    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

.rle_done:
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
; MASKED SPRITE BLITTER (Precomputed Plane Masks + Planar Pixels)
; ============================================================================
;
; FORMAT: 288 bytes per sprite (PLANAR LAYOUT)
; --------
;   Bytes 0-31:    Masks (16 rows × 2 bytes per row)
;                  Byte 0: [plane1<<4 | plane0], Byte 1: [plane3<<4 | plane2]
;   Bytes 32-95:   Plane 0 pixels (16 rows × 4 bytes = 64 bytes)
;   Bytes 96-159:  Plane 1 pixels (64 bytes)
;   Bytes 160-223: Plane 2 pixels (64 bytes)
;   Bytes 224-287: Plane 3 pixels (64 bytes)
;
; OPTIMIZATIONS v2:
; - Stride kept in CX register (no memory access per row)
; - Fully unrolled 16 rows (no loop overhead)
; - Inline 0000 (skip), 1111 (full), 0011, 1100 (common edges)
; - Pixel pointer passed via DX register (not memory!)
; - Redundant AND removed for high-nibble planes
; - 1111 falls through to skip (eliminates JMP)
; - Handlers use MOV BX,DX (2 cycles) not MOV BX,[bp-8] (9 cycles)
;
; ============================================================================
; HELPER: Population count (count set bits) - LOOKUP TABLE VERSION
; ============================================================================

section .data

; 256-byte lookup table: popcount8_lut[i] = number of 1 bits in byte i
popcount8_lut:
    db 0,1,1,2,1,2,2,3,1,2,2,3,2,3,3,4  ; 0x00-0x0F
    db 1,2,2,3,2,3,3,4,2,3,3,4,3,4,4,5  ; 0x10-0x1F
    db 1,2,2,3,2,3,3,4,2,3,3,4,3,4,4,5  ; 0x20-0x2F
    db 2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6  ; 0x30-0x3F
    db 1,2,2,3,2,3,3,4,2,3,3,4,3,4,4,5  ; 0x40-0x4F
    db 2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6  ; 0x50-0x5F
    db 2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6  ; 0x60-0x6F
    db 3,4,4,5,4,5,5,6,4,5,5,6,5,6,6,7  ; 0x70-0x7F
    db 1,2,2,3,2,3,3,4,2,3,3,4,3,4,4,5  ; 0x80-0x8F
    db 2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6  ; 0x90-0x9F
    db 2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6  ; 0xA0-0xAF
    db 3,4,4,5,4,5,5,6,4,5,5,6,5,6,6,7  ; 0xB0-0xBF
    db 2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6  ; 0xC0-0xCF
    db 3,4,4,5,4,5,5,6,4,5,5,6,5,6,6,7  ; 0xD0-0xDF
    db 3,4,4,5,4,5,5,6,4,5,5,6,5,6,6,7  ; 0xE0-0xEF
    db 4,5,5,6,5,6,6,7,5,6,6,7,6,7,7,8  ; 0xF0-0xFF

section .text

; popcount4: Count bits in low nibble of CL
; Input: CL = value (only bits 0-3 used)
; Output: CL = count (0-4), CH = 0
; Clobbers: BX
popcount4:
    xor bh, bh
    mov bl, cl
    and bl, 0x0F
    mov cl, [cs:popcount8_lut + bx]
    xor ch, ch
    ret

; popcount8: Count bits in CL
; Input: CL = 8-bit value
; Output: CL = count (0-8), CH = 0
; Clobbers: BX
popcount8:
    xor bh, bh
    mov bl, cl
    mov cl, [cs:popcount8_lut + bx]
    xor ch, ch
    ret

; popcount16: Count bits in AX
; Input: AX = 16-bit value
; Output: CL = count (0-16), CH = 0
; Clobbers: BX
popcount16:
    push ax
    xor bh, bh
    mov bl, al
    mov cl, [cs:popcount8_lut + bx]  ; Count low byte
    mov bl, ah
    add cl, [cs:popcount8_lut + bx]  ; Add high byte count
    xor ch, ch
    pop ax
    ret


; ============================================================================
; void modex_batch_draw_ram_one_plane(
;     retro_batch_draw_ram_precise_desc_t __far *descriptors,
;     uint16_t count, uint16_t dest_stride, uint16_t src_stride,
;     uint16_t plane)
;
; Draw ALL RAM sprites for a SINGLE plane.  Caller must set Map Mask to
; the target plane BEFORE calling; this function does NOT touch Map Mask.
;
; Parameters:
;   [bp+6]  = far pointer to descriptor array (same as _clipped variant)
;   [bp+10] = count
;   [bp+12] = dest_stride (screen)
;   [bp+14] = src_stride (RAM, typically 16)
;   [bp+16] = plane (0-3)
;
; Local variables (inherited from DRAW_ALL_SPRITES_UNIFIED_PLANE macro):
;   [bp-2] = descriptor segment
;   [bp-4] = descriptor offset
;   [bp-6] = dest_stride
;   [bp-8] = rows (per-sprite)
; ============================================================================
modex_batch_draw_ram_one_plane_:
_modex_batch_draw_ram_one_plane:
    push bp
    mov bp, sp
    sub sp, 8                   ; 4 locals (same layout as _clipped variant)
    push ds
    push es
    push si
    push di
    push bx
    push cx

    mov cx, [bp+10]
    test cx, cx
    jz .one_plane_done

    ; Dispatch by plane parameter
    mov ax, [bp+16]
    test ax, ax
    jz .one_p0
    cmp ax, 1
    je .one_p1
    cmp ax, 2
    je .one_p2
    jmp .one_p3

.one_p0:
    DRAW_ALL_SPRITES_UNIFIED_PLANE 0
    jmp .one_plane_done
.one_p1:
    DRAW_ALL_SPRITES_UNIFIED_PLANE 1
    jmp .one_plane_done
.one_p2:
    DRAW_ALL_SPRITES_UNIFIED_PLANE 2
    jmp .one_plane_done
.one_p3:
    DRAW_ALL_SPRITES_UNIFIED_PLANE 3

.one_plane_done:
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
; void modex_batch_draw_opaque_ram_one_plane(descriptors, count,
;                                            dest_stride, src_stride, plane)
;
; Branch-free pixel copy for plane-major RAM sprites. The caller has selected
; the destination plane. Descriptor rows may be clipped; src_ram is already
; adjusted past clip_top rows.
; ============================================================================
modex_batch_draw_opaque_ram_one_plane_:
_modex_batch_draw_opaque_ram_one_plane:
    push bp
    mov bp, sp
    sub sp, 6               ; descriptor segment, offset, remaining count
    push ds
    push es
    push si
    push di
    push bx
    push cx

    mov ax, [bp+8]
    mov [bp-2], ax
    mov ax, [bp+6]
    mov [bp-4], ax
    mov ax, [bp+10]
    mov [bp-6], ax
    test ax, ax
    jz .opaque_ram_done

    mov ax, 0xA000
    mov es, ax

.opaque_ram_sprite:
    mov ds, [bp-2]
    mov bx, [bp-4]
    mov di, [bx]
    mov ax, [bx+2]          ; AL = x_offset, AH = rows
    mov si, [bx+4]
    mov ds, [bx+6]
    add word [bp-4], 8

    mov cl, ah
    xor ch, ch
    test cx, cx
    jnz .opaque_ram_rows_ready
    mov cx, 16
.opaque_ram_rows_ready:
    xor ah, ah
    mov dx, [bp+16]
    cmp dx, ax
    jae .opaque_ram_dest_ready
    inc di
.opaque_ram_dest_ready:
    sub dx, ax
    and dx, 3
    shl dx, 1
    shl dx, 1
    mov bx, dx

.opaque_ram_row:
    mov ax, [si+bx]
    mov [es:di], ax
    mov ax, [si+bx+2]
    mov [es:di+2], ax
    add si, [bp+14]
    add di, [bp+12]
    loop .opaque_ram_row

    dec word [bp-6]
    jnz .opaque_ram_sprite

.opaque_ram_done:
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf