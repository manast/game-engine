; Draw list layout and the code that appends to it (see compiled_sprite.h)

; retro_compiled_sprite_t
CS_ENTRY        equ 0
CS_PIXELS       equ 8
CS_STRIDE       equ 12
CS_ROW_BYTES    equ 16
CS_HEIGHT       equ 17

; retro_draw_list_t
DL_FIRST        equ 0
DL_SEGMENT      equ 2
DL_PITCH        equ 4
DL_CAPACITY     equ 6
DL_COUNT        equ 8
DL_NEXT         equ 10

; Link: the next destination, then the code to jump to
LK_DEST         equ 0
LK_CODE         equ 2
LK_SEGMENT      equ 4
LK_SIZE         equ 6

; Clip record. The link of a clipped sprite holds its offset as destination.
CR_SPRITE       equ 0
CR_DEST         equ 4
CR_XOFF         equ 6
CR_SKIP_COLS    equ 7
CR_COLS         equ 8
CR_SKIP_ROWS    equ 9
CR_ROWS         equ 10
CR_SIZE         equ 12

; Append a completely visible sprite to all four chains.
; In:  FS:BX = compiled sprite, ES:DI = its link in the chain of plane 0,
;      CX = chain pitch, DX = destination, SI = x offset (0-3).
; Destination plane p shows source plane (p - offset) & 3, one byte further
; right when p < offset. Clobbers AX, DX, DI.
%macro LINK_AT 1                ; one x offset, unrolled
%if %1 > 0
    inc dx
%endif
%assign plane 0
%rep 4
%if plane > 0
    add di, cx
%if plane = %1
    dec dx
%endif
%endif
    mov ax, [fs:bx+CS_ENTRY+((plane-%1) & 3)*2]
    mov [es:di+LK_DEST], dx
    mov [es:di+LK_CODE], ax
    mov [es:di+LK_SEGMENT], fs
%assign plane plane+1
%endrep
%endmacro

%macro LINK_SPRITE 0
    add si, si
    jmp [cs:%%table+si]
%%table: dw %%offset0, %%offset1, %%offset2, %%offset3
%%offset0:
    LINK_AT 0
    jmp %%linked
%%offset1:
    LINK_AT 1
    jmp %%linked
%%offset2:
    LINK_AT 2
    jmp %%linked
%%offset3:
    LINK_AT 3
%%linked:
%endmacro
