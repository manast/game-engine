; ============================================================================
; sprite_batch_macros.inc — Shared macros for sprite batch blitters
; ============================================================================
;
; Included by both sprite_batch.asm (286) and sprite_batch_386.asm (386).
; Contains the plane-major row drawing and jump-table dispatch macros.
;
; PLANE-MAJOR LAYOUT: Each 16-byte row is organized as 4 groups of 4 bytes:
;   Group 0 (plane 0): [col0][col1][col2][col3]  offsets 0-3
;   Group 1 (plane 1): [col0][col1][col2][col3]  offsets 4-7
;   Group 2 (plane 2): [col0][col1][col2][col3]  offsets 8-11
;   Group 3 (plane 3): [col0][col1][col2][col3]  offsets 12-15
; ============================================================================

; Macro: Draw one row with precise positioning (286 word reads)
; %1 = group (0-3) — which 4-byte group to read from
; %2 = byte_offset (0 or 1) — destination offset within VRAM byte
; DS:SI = RAM sprite, ES:DI = VRAM dest
; BX = src_stride, DX = dest_stride (both in registers!)
%macro DRAW_ROW_C0_PRECISE 2
    ; Word read: 2 pixels from group %1 at once (286+)
    mov ax, [si+%1*4]           ; AL = column 0, AH = column 1
    test al, al
    jz %%skip_c0
    mov [es:di+%2], al
%%skip_c0:
    test ah, ah
    jz %%skip_c1
    mov [es:di+%2+1], ah
%%skip_c1:
    mov ax, [si+%1*4+2]        ; AL = column 2, AH = column 3
    test al, al
    jz %%skip_c2
    mov [es:di+%2+2], al
%%skip_c2:
    test ah, ah
    jz %%skip_c3
    mov [es:di+%2+3], ah
%%skip_c3:
    add si, bx                  ; src += src_stride (RAM)
    add di, dx                  ; dest += dest_stride
%endmacro

; Macro: Draw up to 16 rows with jump-into-unrolled optimization
; %1 = group (0-3), %2 = byte_offset (0 or 1)
; [bp-8] = rows to draw (1-16)
; For rows>=16: falls through to r0 (zero extra cost)
; For rows<16: jump table selects entry point using xchg trick
%macro DRAW_16_ROWS_JUMPABLE 2
    cmp word [bp-8], 16
    jae near %%r0               ; Full sprite: skip table (predicted taken)

    ; --- Clipped: jump table dispatch (save/restore BX via xchg) ---
    xchg bx, ax                ; AX = saved src_stride, BX = free
    mov bx, [bp-8]             ; BX = rows (1-15)
    shl bx, 1                  ; BX = rows * 2 (word index)
    mov bx, [cs:%%jtable + bx] ; BX = target label address
    xchg bx, ax                ; BX = src_stride restored, AX = jump target
    jmp ax                     ; Near jump into unrolled block

%%jtable:
    dw 0         ; rows=0 (unused, handled as 16)
    dw %%r15     ; rows=1:  draw last 1 row
    dw %%r14     ; rows=2:  draw last 2 rows
    dw %%r13     ; rows=3
    dw %%r12     ; rows=4
    dw %%r11     ; rows=5
    dw %%r10     ; rows=6
    dw %%r9      ; rows=7
    dw %%r8      ; rows=8
    dw %%r7      ; rows=9
    dw %%r6      ; rows=10
    dw %%r5      ; rows=11
    dw %%r4      ; rows=12
    dw %%r3      ; rows=13
    dw %%r2      ; rows=14
    dw %%r1      ; rows=15
    dw %%r0      ; rows=16

%%r0:
    DRAW_ROW_C0_PRECISE %1, %2
%%r1:
    DRAW_ROW_C0_PRECISE %1, %2
%%r2:
    DRAW_ROW_C0_PRECISE %1, %2
%%r3:
    DRAW_ROW_C0_PRECISE %1, %2
%%r4:
    DRAW_ROW_C0_PRECISE %1, %2
%%r5:
    DRAW_ROW_C0_PRECISE %1, %2
%%r6:
    DRAW_ROW_C0_PRECISE %1, %2
%%r7:
    DRAW_ROW_C0_PRECISE %1, %2
%%r8:
    DRAW_ROW_C0_PRECISE %1, %2
%%r9:
    DRAW_ROW_C0_PRECISE %1, %2
%%r10:
    DRAW_ROW_C0_PRECISE %1, %2
%%r11:
    DRAW_ROW_C0_PRECISE %1, %2
%%r12:
    DRAW_ROW_C0_PRECISE %1, %2
%%r13:
    DRAW_ROW_C0_PRECISE %1, %2
%%r14:
    DRAW_ROW_C0_PRECISE %1, %2
%%r15:
    DRAW_ROW_C0_PRECISE %1, %2
%endmacro
