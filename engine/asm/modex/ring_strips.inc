; RETRO_RING_STRIPS prefix, backed_rows [, ram_row, ...]
; RAM pointers are supplied in the listed order. Every other row, in
; ascending order, belongs to one of four equally sized VGA strips.
; Instantiate once per layout, with the same prefix as RETRO_RING_DEFINE_STRIPS.
%ifndef RETRO_RING_STRIPS_INC
%define RETRO_RING_STRIPS_INC
%include "ring_layout.inc"

CPU 386
SECTION .text
USE16

%macro RETRO_RING_STRIPS 2-*
%assign %%height %2
%assign %%ram %0 - 2
%assign %%step (%%height - %%ram) / 4
%if %%height > RG_MAX_ROWS || %%height <= %%ram || (%%height % 4) || (%%ram % 4)
    %error Invalid ring height or RAM row count
%endif

; (row pointers, planar offset, master column, phase, strip address)
global %1_upload_
%1_upload_:
    push bp
    mov bp, sp
    push ds
    push fs
    push si
    push di
    mov ax, 0xA000
    mov ds, ax
    mov cx, [bp+14]
%if %%ram
    mov ax, 0x0102
    shl ah, cl
    mov dx, 0x3C4
    out dx, ax
%endif
    mov di, [bp+12]
%if %%ram
    mov si, [bp+10]
    push bp
    lfs bp, [bp+6]
%rotate 2
%assign %%i 0
%rep %%ram
    %if %1 < 0 || %1 >= %%height
        %error RAM row outside the master
    %endif
    %assign %%row %1
    %ifdef %%used%[%%row]
        %error Duplicate RAM row
    %endif
    %assign %%used%[%%row] 1
    les bx, [fs:bp + %%i*4]
    mov al, [es:bx + si]
    mov [di + %%row*RING_STRIDE], al
%assign %%i %%i+1
%rotate 1
%endrep
    pop bp
%endif
    mov dx, 0x3C4
    mov ax, 0x0F02
    out dx, ax
    mov dx, 0x3CE
    mov ax, 0x4105
    out dx, ax
    mov si, [bp+16]
    mov bx, cx
    shl bx, 1
    jmp word [cs:bx+.phase]
.phase: dw .part0, .part1, .part2, .part3

; Skip RAM rows at assembly time. Each remaining instruction pair
; transfers four pixels through the VGA latches.
%assign %%phase 0
%assign %%row 0
%rep 4
.part%[%%phase]:
%assign %%i 0
%rep %%step
    %rep %%height
        %ifndef %%used%[%%row]
            %exitrep
        %endif
        %assign %%row %%row+1
    %endrep
    mov al, [si + %%i]
    mov [di + %%row*RING_STRIDE], al
%assign %%row %%row+1
%assign %%i %%i+1
%endrep
%if %%phase < 3
    jmp .done
%endif
%assign %%phase %%phase+1
%endrep
.done:
    mov ax, 0x4005
    out dx, ax
    pop di
    pop si
    pop fs
    pop ds
    pop bp
    retf

; (source, destination) with all planes enabled. Offsets wrap at 64 KiB.
global %1_move_
%1_move_:
    push bp
    mov bp, sp
    push ds
    push si
    push di
    mov ax, 0xA000
    mov ds, ax
    mov si, [bp+6]
    mov di, [bp+8]
    mov dx, 0x3CE
    mov ax, 0x4105
    out dx, ax
%assign %%i 0
%rep %%step
    mov al, [si+%%i]
    mov [di+%%i], al
%assign %%i %%i+1
%endrep
    mov ax, 0x4005
    out dx, ax
    pop di
    pop si
    pop ds
    pop bp
    retf
%endmacro
%endif
