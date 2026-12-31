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

; Store the sources of planes 0 to 3 at %1. In: SI = source of plane 0,
; AX = x & 3, DX = plane pitch, all kept but SI. After source plane 3 comes
; plane 0, one byte further on.
%macro STORE_SOURCES 1
    cmp al, 2
    ja %%three
    je %%two
    test al, al
    jnz %%one
    SOURCES %1, 4
    jmp %%end
%%one:
    SOURCES %1, 3
    jmp %%end
%%two:
    SOURCES %1, 2
    jmp %%end
%%three:
    SOURCES %1, 1
%%end:
%endmacro

; The step after %2 planes is the one from source plane 3 to plane 0.
%macro SOURCES 2
    mov [%1], si
%assign plane 1
%rep 3
%if plane == %2
    sub si, dx
    sub si, dx
    sub si, dx
    inc si
%else
    add si, dx
%endif
    mov [%1+plane*2], si
%assign plane plane+1
%endrep
%endmacro

; Draw plane %1 of all runs. FS = segment of the runs, GS = their end.
%macro DRAW_PLANE 1
    mov dx, 0x3C4
    mov ax, 0x0002 + (0x100 << %1)
    out dx, ax
    mov bx, runs
    mov dx, gs
%%run:
    mov cx, [fs:bx+RN_COUNT]
    mov di, [fs:bx+RN_DEST]
    mov si, [fs:bx+RN_SOURCE+%1*2]
    mov ds, [fs:bx+RN_SEGMENT]
    add bx, RN_SIZE
    rep movsd
    cmp bx, dx
    jb %%run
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
    sub sp, 26
%define SOURCE(plane) [bp-8+(plane)*2]
%define LINE_SEG      word [bp-10]
%define LINE_CELLS    [bp-14]
; The last line that was drawn in part: most lines have the same cells as the
; line before, so its runs are taken over, moved to the new line.
%define LAST_CELLS    [bp-18]
%define LAST_RUNS     word [bp-20]
%define LAST_END      word [bp-22]
%define LAST_DEST     word [bp-24]
    push ds
    push fs
    push gs
    push si
    push di
    cld
    mov dword LAST_CELLS, 0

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
    mov LINE_CELLS, ecx

    ; Source address of the line for each plane.
    mov ax, [fs:bx+LN_ROW+2]
    mov LINE_SEG, ax
    mov si, [fs:bx+LN_X]
    mov ax, si
    shr si, 2
    add si, [fs:bx+LN_ROW]      ; SI = plane 0 of the source, from x on
    and ax, 3
    mov dx, [fs:bx+LN_PITCH]
    jz .first_plane
    push ax
.add_pitch:
    add si, dx
    dec ax
    jnz .add_pitch
    pop ax
.first_plane:
    cmp ecx, ALL_CELLS
    jne near .partial
.whole:
    STORE_SOURCES di+RN_SOURCE
    mov word [di+RN_COUNT], CELLS
    mov ax, [bp+16]
    mov [di+RN_DEST], ax
    mov ax, LINE_SEG
    mov [di+RN_SEGMENT], ax
    add di, RN_SIZE
    jmp .next_line

.partial:
    ; Close gaps of one cell: a new run costs more than drawing it. That
    ; leaves at most one run per three cells. Without room for that many,
    ; the line is drawn as a whole.
    push ax
    mov ax, runs + (RUNS - ROW_RUNS) * RN_SIZE
    imul cx, [bp+14], RN_SIZE
    sub ax, cx
    cmp di, ax
    pop ax
    ja .whole
    STORE_SOURCES bp-8
    mov ecx, LINE_CELLS
    cmp ecx, LAST_CELLS
    je near .same
    mov LAST_CELLS, ecx
    mov LAST_RUNS, di
    mov ax, [bp+16]
    mov LAST_DEST, ax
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
    test cl, 15
    jnz .near4
    shr ecx, 4
    add dx, 16
.near4:
    shr ecx, 1
    jc .found
    add dx, 4
    jmp .near4
.found:
    xor ax, ax
.count:
    inc ax
    shr ecx, 1
    jc .count
    call add_run
    test ecx, ecx
    jz .ended
    inc ax                      ; past the run and the clear bit after it
    shl ax, 2
    add dx, ax
    jmp .find
.ended:
    mov LAST_END, di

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
    DRAW_PLANE 0
    DRAW_PLANE 1
    DRAW_PLANE 2
    DRAW_PLANE 3

    mov dx, 0x3C4
    mov ax, 0x0F02
    out dx, ax
.done:
    pop di
    pop si
    pop gs
    pop fs
    pop ds
    add sp, 26
    pop bp
    retf

; The runs of the last partial line again, for this line.
.same:
    push bx
    mov bx, LAST_RUNS
.same_run:
    mov ax, [bx+RN_COUNT]
    mov [di+RN_COUNT], ax
    mov dx, [bx+RN_DEST]
    sub dx, LAST_DEST           ; DX = byte offset in the line
    mov ax, [bp+16]
    add ax, dx
    mov [di+RN_DEST], ax
    mov ax, LINE_SEG
    mov [di+RN_SEGMENT], ax
%assign plane 0
%rep 4
    mov ax, SOURCE(plane)
    add ax, dx
    mov [di+RN_SOURCE+plane*2], ax
%assign plane plane+1
%endrep
    add bx, RN_SIZE
    add di, RN_SIZE
    cmp bx, LAST_END
    jne .same_run
    pop bx
    jmp .next_line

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
