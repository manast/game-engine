; ============================================================================
; sprite_batch_386.asm — 386 DWORD-READ variant of batch sprite blitter
; ============================================================================
;
; Separated into its own file to get a distinct code segment, avoiding the
; 64KB segment limit when combined with sprite_batch.asm's large unrolled code.
;
; On 386+, we can read all 4 plane-major pixels in a single `mov eax, [si+N]`
; from system RAM. This saves 1 read per row vs the 286 word-read version.
; The slow path (clipped/misaligned) still uses 286 word reads.
;
; IMPORTANT: Only call this on 386+ CPUs! On 286 this will crash.
;
; Sprite RAM format: PLANE-MAJOR (same as sprite_batch.asm)
;   Each 16-byte row: [Group0: p0,p4,p8,p12][Group1: p1,p5,p9,p13]
;                     [Group2: p2,p6,p10,p14][Group3: p3,p7,p11,p15]
;   Each group = one VGA plane's 4 screen-byte columns, contiguous.
; ============================================================================

CPU 386
SECTION SPRB386 CLASS=CODE PUBLIC ALIGN=2
USE16

VGA_SEQ_INDEX   equ 0x3C4

%include "engine/asm/modex/sprite_batch_macros.inc"

GLOBAL _modex_cpu_is_386
GLOBAL modex_cpu_is_386_

; Returns nonzero on a 386 or newer CPU without executing a 386 instruction.
; In real mode, FLAGS bits 12-15 are fixed high on 8086/186, fixed low on 286,
; and at least one can be set and cleared on 386+.
modex_cpu_is_386_:
_modex_cpu_is_386:
    pushf
    pop ax
    mov cx, ax
    and ax, 0x0FFF
    push ax
    popf
    pushf
    pop ax
    and ax, 0xF000
    cmp ax, 0xF000
    je .cpu_before_386

    mov ax, cx
    or ax, 0xF000
    push ax
    popf
    pushf
    pop ax
    and ax, 0xF000
    jz .cpu_before_386
    mov ax, 1
    jmp .cpu_probe_done

.cpu_before_386:
    xor ax, ax
.cpu_probe_done:
    push cx
    popf
    retf

; ============================================================================
; 386-SPECIFIC MACROS
; ============================================================================

; Macro: Draw one row with 386 dword read (all 4 pixels in one read)
; %1 = group (0-3), %2 = byte_offset (0 or 1)
; DS:SI = RAM sprite, ES:DI = VRAM dest
; BX = src_stride, DX = dest_stride
%macro DRAW_ROW_C0_PRECISE_386 2
    mov eax, [si+%1*4]         ; EAX = [col3][col2][col1][col0]
    test al, al
    jz %%skip_c0
    mov [es:di+%2], al
%%skip_c0:
    test ah, ah
    jz %%skip_c1
    mov [es:di+%2+1], ah
%%skip_c1:
    shr eax, 16                ; AX = [col3][col2]
    test al, al
    jz %%skip_c2
    mov [es:di+%2+2], al
%%skip_c2:
    test ah, ah
    jz %%skip_c3
    mov [es:di+%2+3], ah
%%skip_c3:
    add si, bx                 ; src += src_stride (RAM)
    add di, dx                 ; dest += dest_stride
%endmacro

; Macro: Draw all sprites for one plane (386 fast path + 286 slow path)
; %1 = plane (0-3)
; Fast path uses DRAW_ROW_C0_PRECISE_386, slow path uses DRAW_16_ROWS_JUMPABLE
%macro DRAW_ALL_SPRITES_UNIFIED_PLANE_386 1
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
    mov ax, [bx+2]              ; AL = x_offset, AH = rows

    mov si, [bx+4]
    mov ds, [bx+6]

    add word [bp-4], 8

    mov bx, [bp+14]             ; BX = src_stride
    mov dx, [bp-6]              ; DX = dest_stride

    ; FAST PATH: x_offset=0 AND rows=0 → aligned full sprite (most common)
    test ax, ax
    jnz near %%slow_path

    ; === 386 ALIGNED FULL 16-ROW FAST PATH (dword reads) ===
%rep 16
    DRAW_ROW_C0_PRECISE_386 %1, 0
%endrep
    jmp near %%done

%%slow_path:
    ; Slow path: uses 286 word-read macros (via DRAW_16_ROWS_JUMPABLE)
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


; ============================================================================
; ENTRY POINT
; ============================================================================

GLOBAL _modex_batch_draw_color0_ram_clipped_386
GLOBAL modex_batch_draw_color0_ram_clipped_386_

; ============================================================================
; void modex_batch_draw_color0_ram_clipped_386(
;     retro_batch_draw_ram_precise_desc_t __far *descriptors,
;     uint16_t count, uint16_t dest_stride, uint16_t src_stride)
;
; 386 VARIANT: Uses 32-bit reads for the aligned fast path (~19% faster).
; Slow path (clipped/misaligned) uses 286 word reads.
;
; ONLY CALL ON 386+ CPUs! Will crash on 8086/286.
;
; Stack frame (large model, far call):
;   [bp+6]  = descriptors (far pointer: offset, segment)
;   [bp+10] = count
;   [bp+12] = dest_stride
;   [bp+14] = src_stride
;
; Local vars:
;   [bp-2] = descriptor segment
;   [bp-4] = descriptor offset
;   [bp-6] = dest_stride
;   [bp-8] = rows (per-sprite)
; ============================================================================
modex_batch_draw_color0_ram_clipped_386_:
_modex_batch_draw_color0_ram_clipped_386:
    push bp
    mov bp, sp
    sub sp, 8                   ; 4 locals
    push ds
    push es
    push si
    push di
    push bx
    push cx

    mov cx, [bp+10]
    test cx, cx
    jz .clipped_386_done

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0102
    out dx, ax
    DRAW_ALL_SPRITES_UNIFIED_PLANE_386 0

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0202
    out dx, ax
    DRAW_ALL_SPRITES_UNIFIED_PLANE_386 1

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0402
    out dx, ax
    DRAW_ALL_SPRITES_UNIFIED_PLANE_386 2

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0802
    out dx, ax
    DRAW_ALL_SPRITES_UNIFIED_PLANE_386 3

    mov dx, VGA_SEQ_INDEX
    mov ax, 0x0F02
    out dx, ax

.clipped_386_done:
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    mov sp, bp
    pop bp
    retf
