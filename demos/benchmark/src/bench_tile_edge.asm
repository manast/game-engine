; Compare like-for-like opaque Mode X edge updates. One mode switch per edge,
; one map ID and one source-offset lookup per tile. The only variables in
; each unrolled loop are the tile dimensions and the layout under test.
CPU 386
SECTION .text
USE16

; DS maps VGA, FS:BX walks a contiguous column or row of map IDs,
; GS:BP points at the cache address table. The caller passes count > 0.
%macro edge 3                         ; width, height, vertical
.edge%1x%2v%3:
    movzx si, byte [fs:bx]
    inc bx
    shl si, 1
    mov si, [gs:bp+si]
%assign row 0
%rep %2
%assign col 0
%rep %1/4
%if %3
    ; Interleaved sources and destination both wrap at 256 scanlines.
    mov al, [si+row*256+col]
    mov [di+row*256+col], al
%else
    ; Packed sources. Both halves of a 336-pixel mirrored ring take
    ; the same four pixels from the latches after a single VGA read.
    mov al, [si+row*(%1/4)+col]
    mov [di+row*168+col], al
    mov [di+row*168+col+84], al
%endif
%assign col col+1
%endrep
%assign row row+1
%endrep
%if %3
    add di, %1/4
%else
    add di, %2*168
%endif
    dec cx
    jnz .edge%1x%2v%3
    jmp .done
%endmacro

; void bench_edge(ids, offsets, dest, count, shape)
GLOBAL bench_edge_
bench_edge_:
    push bp
    mov bp, sp
    push ds
    push fs
    push gs
    push bx
    push si
    push di
    mov ax, 0xA000
    mov ds, ax
    mov dx, 0x3C4
    mov ax, 0x0F02
    out dx, ax
    mov dx, 0x3CE
    mov ax, 0x4105
    out dx, ax
    lfs bx, [bp+6]
    mov di, [bp+14]
    mov cx, [bp+16]
    mov si, [bp+18]
    shl si, 1
    lgs bp, [bp+10]
    jmp word [cs:si+.table]

; Order matches width() and height() in bench_tile_size.c
.table:
%assign v 0
%rep 2
%assign w 4
%rep 3
    dw .edge%[w]x8v%[v], .edge%[w]x16v%[v], .edge%[w]x18v%[v]
%assign w w*2
%endrep
%assign v v+1
%endrep

%assign v 0
%rep 2
%assign w 4
%rep 3
    edge w, 8, v
    edge w, 16, v
    edge w, 18, v
%assign w w*2
%endrep
%assign v v+1
%endrep

.done:
    mov ax, 0x4005
    out dx, ax
    pop di
    pop si
    pop bx
    pop gs
    pop fs
    pop ds
    pop bp
    retf
