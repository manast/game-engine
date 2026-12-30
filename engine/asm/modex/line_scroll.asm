; ============================================================================
; Per-line scrolling from RAM (see retro/line_scroll.h)
; ============================================================================
;
; Plane p of a line that starts at source pixel x shows source plane
; (x + p) & 3 from byte (x + p) >> 2.
;
; First every line is turned into runs of cells, with the source address for
; each plane. Then each plane just walks the runs, so the masks and the
; addresses are worked out once and not four times.
; ============================================================================

CPU 386

SEGMENT LINE_RUNS PRIVATE ALIGN=16 CLASS=FAR_DATA USE16
RN_COUNT        equ 0           ; dwords
RN_DEST         equ 2
RN_SEGMENT      equ 4
RN_SOURCE       equ 6           ; one word per plane
RN_SIZE         equ 14
RUNS            equ 256
runs:           times RUNS * RN_SIZE db 0

SECTION .text
USE16

LN_ROW          equ 0
LN_PITCH        equ 4
LN_X            equ 6
LN_SIZE         equ 8

CELLS           equ 21
ALL_CELLS       equ (1 << CELLS) - 1
ROW_RUNS        equ 7           ; most runs in a line, see .partial

; Store SI as the source for plane %1 and step to the next plane. AX counts
; source planes: after plane 3 comes plane 0, one byte further on.
%macro NEXT_SOURCE 1
    mov SOURCE(%1), si
    add si, dx
    inc ax
    cmp ax, 4
    jne %%same_byte
    pop si
    inc si
    push si
%%same_byte:
%endmacro

GLOBAL _modex_draw_lines
GLOBAL modex_draw_lines_

; void modex_draw_lines(const retro_line_t __far *lines,    [bp+6]
;                       const uint32_t __far *cells,        [bp+10]
;                       uint16_t rows,                      [bp+14]
;                       uint16_t dest_vram,                 [bp+16]
;                       uint16_t stride)                    [bp+18]
modex_draw_lines_:
_modex_draw_lines:
    push bp
    mov bp, sp
    sub sp, 10
%define SOURCE(plane) [bp-8+(plane)*2]
%define LINE_SEG      word [bp-10]
    push ds
    push fs
    push gs
    push si
    push di
    cld

    cmp word [bp+14], 0
    je near .done
    mov ax, seg runs
    mov ds, ax
    mov di, runs                ; DS:DI = next run
    lfs bx, [bp+6]              ; FS:BX = line

.line:
    mov ecx, ALL_CELLS
    mov ax, [bp+10]
    or ax, [bp+12]
    jz .have_mask
    les si, [bp+10]
    mov ecx, [es:si]
    add word [bp+10], 4
    test ecx, ecx
    jz near .next_line
.have_mask:

    ; Source address of the line for each plane.
    mov ax, [fs:bx+LN_ROW+2]
    mov LINE_SEG, ax
    mov si, [fs:bx+LN_X]
    mov ax, si
    shr si, 2
    add si, [fs:bx+LN_ROW]      ; SI = plane 0 of the source, from x on
    and ax, 3
    mov dx, [fs:bx+LN_PITCH]
    push si
    jz .first_plane
    push ax
.add_pitch:
    add si, dx
    dec ax
    jnz .add_pitch
    pop ax
.first_plane:
    NEXT_SOURCE 0
    NEXT_SOURCE 1
    NEXT_SOURCE 2
    mov SOURCE(3), si
    pop si

    cmp ecx, ALL_CELLS
    jne .partial
.whole:
    mov ax, CELLS
    xor dx, dx
    call add_run
    jmp .next_line

.partial:
    ; Close gaps of one cell: a new run costs more than drawing it. That
    ; leaves at most one run per three cells. Without room for that many,
    ; the line is drawn as a whole.
    mov ax, runs + (RUNS - ROW_RUNS) * RN_SIZE
    imul dx, [bp+14], RN_SIZE
    sub ax, dx
    cmp di, ax
    ja .whole
    mov eax, ecx
    mov edx, ecx
    add eax, eax
    shr edx, 1
    and eax, edx
    or ecx, eax
    xor dx, dx                  ; DX = byte offset of the cell in bit 0
.find:
    test cx, cx
    jnz .near16
    shr ecx, 16
    add dx, 64
.near16:
    test cl, cl
    jnz .near8
    shr ecx, 8
    add dx, 32
.near8:
    shr ecx, 1
    jc .found
    add dx, 4
    jmp .near8
.found:
    xor ax, ax
.count:
    inc ax
    shr ecx, 1
    jc .count
    call add_run
    test ecx, ecx
    jz .next_line
    inc ax                      ; past the run and the clear bit after it
    shl ax, 2
    add dx, ax
    jmp .find

.next_line:
    mov ax, [bp+18]
    add [bp+16], ax
    add bx, LN_SIZE
    dec word [bp+14]
    jnz near .line

    cmp di, runs
    je .done
    mov ax, ds
    mov fs, ax
    mov gs, di                  ; GS = end of the runs, only a number
    mov ax, 0xA000
    mov es, ax
    xor bp, bp                  ; BP = plane * 2
    mov ax, 0x0102
.plane:
    mov dx, 0x3C4
    out dx, ax
    mov bx, runs
    mov dx, gs
.run:
    mov cx, [fs:bx+RN_COUNT]
    mov di, [fs:bx+RN_DEST]
    mov ds, [fs:bx+RN_SEGMENT]
    mov si, bx
    mov si, [fs:bp+si+RN_SOURCE]
    rep movsd
    add bx, RN_SIZE
    cmp bx, dx
    jb .run
    add ah, ah
    add bp, 2
    cmp bp, 8
    jb .plane

    mov dx, 0x3C4
    mov ax, 0x0F02
    out dx, ax
.done:
    pop di
    pop si
    pop gs
    pop fs
    pop ds
    add sp, 10
    pop bp
    retf

; Append AX dwords at byte DX of the line. DS:DI = run, keeps the rest.
add_run:
    mov [di+RN_COUNT], ax
    mov si, [bp+16]
    add si, dx
    mov [di+RN_DEST], si
    mov si, LINE_SEG
    mov [di+RN_SEGMENT], si
%assign plane 0
%rep 4
    mov si, SOURCE(plane)
    add si, dx
    mov [di+RN_SOURCE+plane*2], si
%assign plane plane+1
%endrep
    add di, RN_SIZE
    ret
