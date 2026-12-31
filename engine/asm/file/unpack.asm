; Unpacker for packs (retro/pack.h): deflate, RFC 1951, for the 386
;
; While it runs:
;   DS:SI  next word of the packed data, in the work buffer
;   ES:DI  next byte of output, which is also the window
;   EBP    bits, the next one is bit 0
;   DL     how many of them are valid
;   FS     the work segment, the same as DS except in copies
; Data is taken a word at a time, so entries start at even places in the file.

CPU 386
SECTION .text
USE16

; retro_pack_t
PACK_FILE     equ 0
PACK_WORK     equ 2
PACK_NEXT     equ 6
PACK_LIMIT    equ 8
PACK_POSITION equ 10
PACK_FIRST    equ 14
PACK_READ     equ 16

; The work segment. Codes of up to 10 bits are looked up in one step.
TABLE_BITS    equ 10
TABLE_BYTES   equ 2 << TABLE_BITS
; A code set: the table, then for longer codes the number of codes per length
; and the symbols in the order of their codes.
SET_COUNTS    equ TABLE_BYTES
SET_SYMBOLS   equ SET_COUNTS + 32
LITERALS      equ 0
DISTANCES     equ LITERALS + SET_SYMBOLS + 288 * 2
LENGTHS       equ DISTANCES + SET_SYMBOLS + 32 * 2
VARIABLES     equ LENGTHS + 320 + 4
V_NEXT_READ   equ VARIABLES
V_LIMIT       equ VARIABLES + 2
V_FILE        equ VARIABLES + 4
V_STACK       equ VARIABLES + 6
V_START       equ VARIABLES + 8
V_READ        equ VARIABLES + 10        ; dword, bytes read from the file
V_LAST        equ VARIABLES + 14
V_COUNTS_END  equ VARIABLES + 52
V_READ_SIZE   equ VARIABLES + 54
V_LITERALS    equ VARIABLES + 16
V_ALL         equ VARIABLES + 18
V_FIRST       equ VARIABLES + 20        ; 16 words, for build
TABLES_END    equ VARIABLES + 56
DATA          equ 5200                  ; RETRO_PACK_TABLES
%if TABLES_END > DATA
%error "RETRO_PACK_TABLES is too small"
%endif

; A table entry has the length of the code in bits 0-3 and the symbol in the
; high byte. Bit 7 is set for symbols from 256 on. 0 is a longer code. Shifts
; ignore bits 5 to 7 of CL.
NOT_LITERAL   equ 80h

; Have 16 valid bits at least. Changes EAX and CL.
%macro NEED16 0
    cmp dl, 16
    jae %%enough
    cmp si, [fs:V_LIMIT]
    jb %%more
    call read_more
%%more:
    movzx eax, word [si]
    add si, 2
    mov cl, dl
    shl eax, cl
    or ebp, eax
    add dl, 16
%%enough:
%endmacro

; Read the next part of the file. Keeps all but SI and flags.
read_more:
    pushad
    mov bx, [fs:V_FILE]
    mov cx, [fs:V_READ_SIZE]
    xchg cx, [fs:V_NEXT_READ]
    mov dx, DATA
    mov ah, 3Fh
    int 21h
    jc failed
    test ax, ax
    jz failed
    movzx eax, ax
    add [fs:V_READ], eax
    add ax, DATA
    mov [fs:V_LIMIT], ax
    popad
    mov si, DATA
    ret

failed:
    mov sp, [fs:V_STACK]
    xor ax, ax
    jmp finish

; Take CL bits, at most 16, into AX.
take_bits:
    push cx
    NEED16
    pop cx
    mov ax, 1
    shl eax, cl
    dec ax
    and ax, bp
    shr ebp, cl
    sub dl, cl
    ret

; Decode a symbol with the code set at BX into AX. Changes CX.
symbol:
    push bx
    NEED16
    mov ax, bp
    and ax, (1 << TABLE_BITS) - 1
    add ax, ax
    add bx, ax
    mov ax, [fs:bx]
    pop bx
    test al, al
    jz long_code
    mov cl, al
    and cl, 15
    shr ebp, cl
    sub dl, cl
    shr al, 7
    xchg al, ah
    ret

; The same for a code that is not in the table: bit by bit, from the first
; code of each length. Needs 16 valid bits.
long_code:
    push bx
    push di
    push si
    lea di, [bx+SET_COUNTS]
    lea si, [bx+SET_SYMBOLS]
    lea ax, [di+30]
    mov [fs:V_COUNTS_END], ax
    xor ax, ax                          ; the code so far
    xor bx, bx                          ; first code of this length
.bit:
    cmp di, [fs:V_COUNTS_END]
    je failed
    add di, 2
    mov cx, [fs:di]                     ; codes of this length
    add bx, bx
    dec dl
    shr ebp, 1
    adc ax, ax
    sub ax, bx
    cmp ax, cx
    jb .found
    add ax, bx
    add bx, cx
    add si, cx
    add si, cx
    jmp .bit
.found:
    add ax, ax
    add si, ax
    mov ax, [fs:si]
    pop si
    pop di
    pop bx
    ret

; Make the code set at BX from the CX code lengths at FS:SI.
; Changes AX, CX and SI.
build:
    push es
    push ds
    push dx
    push di
    push ebp
    push bx
    mov ax, fs
    mov es, ax
    mov ds, ax
    push cx
    mov di, bx                          ; an empty table
    xor eax, eax
    mov cx, (TABLE_BYTES + 32) / 4
    rep stosd
    pop cx
    push cx
    push si
.count:
    lodsb
    movzx di, al
    add di, di
    inc word [bx+di+SET_COUNTS]
    dec cx
    jnz .count
    mov word [bx+SET_COUNTS], 0
    ; Where the symbols of each length start
    xor ax, ax
    xor di, di
.places:
    mov [di+V_FIRST], ax
    add ax, [bx+di+SET_COUNTS]
    add di, 2
    cmp di, 32
    jb .places
    pop si
    pop cx
    mov dx, cx
    xor cx, cx                          ; the symbol
.sort:
    lodsb
    test al, al
    jz .unused
    movzx di, al
    add di, di
    mov ax, [di+V_FIRST]
    inc word [di+V_FIRST]
    mov di, ax
    add di, di
    mov [bx+di+SET_SYMBOLS], cx
.unused:
    inc cx
    cmp cx, dx
    jb .sort
    ; Fill the table. A code of n bits stands at every place whose low n bits
    ; are the code in reverse. EBP is the reversed code, counted from its top.
    lea si, [bx+SET_SYMBOLS]
    xor ebp, ebp
    mov cx, 1                           ; length
.length:
    mov di, cx
    add di, di
    mov dx, [bx+di+SET_COUNTS]
    test dx, dx
    jz .next_length
.code:
    lodsw                               ; the entry for this symbol
    xchg al, ah
    neg al                              ; 1 or 0 to 80h or 0
    and al, NOT_LITERAL
    or al, cl
    mov di, bp
    add di, di
    push dx
    mov dx, 2
    shl dx, cl
.fill:
    mov [bx+di], ax
    add di, dx
    cmp di, TABLE_BYTES
    jb .fill
    ; Add 1 to the reversed code: clear ones from the top, then set a zero.
    mov dx, 1
    dec cl
    shl dx, cl
    inc cl
.carry:
    test dx, dx
    jz .added
    xor bp, dx
    test bp, dx
    jnz .added
    shr dx, 1
    jmp .carry
.added:
    pop dx
    dec dx
    jnz .code
.next_length:
    inc cx
    cmp cx, TABLE_BITS
    jbe .length
    pop bx
    pop ebp
    pop di
    pop dx
    pop ds
    pop es
    ret

; uint16_t retro_unpack(retro_pack_t *pack, uint8_t __far *dest)
GLOBAL _retro_unpack
GLOBAL retro_unpack_
retro_unpack_:
_retro_unpack:
    push bp
    mov bp, sp
    push ds
    push fs
    push si
    push di
    push bp
    lds bx, [bp+6]
    les di, [bp+10]
    mov fs, [bx+PACK_WORK]
    mov ax, [bx+PACK_FIRST]
    mov [fs:V_NEXT_READ], ax
    mov ax, [bx+PACK_READ]
    mov [fs:V_READ_SIZE], ax
    mov ax, [bx+PACK_LIMIT]
    mov [fs:V_LIMIT], ax
    mov ax, [bx+PACK_FILE]
    mov [fs:V_FILE], ax
    mov dword [fs:V_READ], 0
    mov [fs:V_STACK], sp
    mov [fs:V_START], di
    mov si, [bx+PACK_NEXT]
    mov ax, fs
    mov ds, ax
    cld
    xor ebp, ebp
    xor dx, dx
block:
    mov cl, 3
    call take_bits
    shr al, 1
    setc [fs:V_LAST]
    jz stored
    dec al
    jz fixed
    dec al
    jz dynamic
    jmp failed

stored:
    mov cl, dl                          ; to the next whole byte
    and cl, 7
    shr ebp, cl
    sub dl, cl
    mov cl, 16
    call take_bits
    mov bx, ax
    mov cl, 16
    call take_bits
    test bx, bx
    jz block_done
.byte:
    mov cl, 8
    call take_bits
    stosb
    dec bx
    jnz .byte
    jmp block_done

fixed:
    push es
    push di
    mov ax, fs
    mov es, ax
    mov di, LENGTHS
    mov al, 8
    mov cx, 144
    rep stosb
    mov al, 9
    mov cx, 112
    rep stosb
    mov al, 7
    mov cx, 24
    rep stosb
    mov al, 8
    mov cx, 8
    rep stosb
    mov al, 5
    mov cx, 32
    rep stosb
    pop di
    pop es
    mov word [fs:V_LITERALS], 288
    mov word [fs:V_ALL], 288 + 32
    jmp codes

dynamic:
    mov cl, 5
    call take_bits
    add ax, 257
    mov [fs:V_LITERALS], ax
    mov cl, 5
    call take_bits
    inc ax
    add ax, [fs:V_LITERALS]
    mov [fs:V_ALL], ax
    mov cl, 4
    call take_bits
    add ax, 4
    push ax
    xor eax, eax                        ; 19 lengths of 3 bits, in odd order
    mov [fs:LENGTHS], eax
    mov [fs:LENGTHS+4], eax
    mov [fs:LENGTHS+8], eax
    mov [fs:LENGTHS+12], eax
    mov [fs:LENGTHS+16], eax
    xor bx, bx
.order:
    mov cl, 3
    call take_bits
    push di
    movzx di, byte [cs:length_order+bx]
    mov [fs:di+LENGTHS], al
    pop di
    inc bx
    pop ax
    push ax
    cmp bx, ax
    jb .order
    pop ax
    push si
    mov si, LENGTHS
    mov cx, 19
    mov bx, DISTANCES
    call build
    pop si
    push di
    xor di, di
.next:
    mov bx, DISTANCES
    call symbol
    cmp al, 16
    jae .repeat
    mov [fs:di+LENGTHS], al
    inc di
    jmp .check
.repeat:
    mov bh, 0
    mov cx, 3 << 8 | 2                  ; 16: the last one, 3 to 6 times
    je .last
    mov cx, 3 << 8 | 3                  ; 17: 3 to 10 zeros
    cmp al, 17
    je .times
    mov cx, 11 << 8 | 7                 ; 18: 11 to 138 zeros
    jmp .times
.last:
    test di, di
    jz .bad
    mov bh, [fs:di+LENGTHS-1]
.times:
    push cx
    call take_bits
    pop cx
    add al, ch
    mov cl, al
.again:
    mov [fs:di+LENGTHS], bh
    inc di
    cmp di, 320
    ja .bad
    dec cl
    jnz .again
.check:
    cmp di, [fs:V_ALL]
    jb .next
    pop di
    jmp codes
.bad:
    jmp failed

codes:
    push si
    mov si, LENGTHS
    mov cx, [fs:V_LITERALS]
    mov bx, LITERALS
    call build
    mov si, LENGTHS
    mov cx, [fs:V_LITERALS]
    add si, cx
    sub cx, [fs:V_ALL]
    neg cx
    mov bx, DISTANCES
    call build
    pop si
    jmp next_symbol

align 16
literal:
    shr ebp, cl
    sub dl, cl
    mov al, ah
    stosb
next_symbol:
    NEED16
    mov bx, bp
    and bx, (1 << TABLE_BITS) - 1
    add bx, bx
    mov ax, [fs:bx+LITERALS]
    mov cl, al
    test al, al
    jg literal
    jz .long
    and cl, 15
    shr ebp, cl
    sub dl, cl
    movzx bx, ah
    jmp .length
.long:
    mov bx, LITERALS
    call long_code
    mov bx, ax
    test bh, bh
    jnz .length
    stosb
    jmp next_symbol
.length:
    mov bh, 0
    test bx, bx
    jz block_done
    movzx cx, byte [cs:length_base+bx]
    add cx, 3
    cmp bx, 9                           ; no extra bits up to length 10
    jb .distance
    cmp bl, 29
    jb .extra
    ja .bad
    mov cx, 258
    jmp .distance
.extra:
    push cx
    mov cl, [cs:length_extra+bx]
    call take_bits
    pop cx
    add cx, ax
.distance:
    push cx
    mov bx, DISTANCES
    call symbol
    cmp ax, 30
    jae .bad
    mov bx, ax
    add bx, bx
    mov cl, [cs:distance_extra+bx]
    mov bx, [cs:distance_base+bx]
    test cl, cl
    jz .copy
    call take_bits
    add bx, ax
.copy:
    pop cx
    mov ax, di                          ; not from before the output
    sub ax, [fs:V_START]
    cmp ax, bx
    jb .bad
    push si
    mov ax, es
    mov ds, ax
    mov si, di
    sub si, bx
    cmp cx, 12
    jb .bytes
    cmp bx, 4
    jb .bytes
    mov ax, cx
    shr cx, 2
    rep movsd
    mov cx, ax
    and cx, 3
.bytes:
    rep movsb
    mov ax, fs
    mov ds, ax
    pop si
    jmp next_symbol
.bad:
    jmp failed

block_done:
    cmp byte [fs:V_LAST], 0
    je block
    mov ax, di
    sub ax, [fs:V_START]

; AX is the result. SP is as after the pushes above.
finish:
    pop bp
    lds bx, [bp+6]
    mov dx, [fs:V_LIMIT]
    mov [bx+PACK_LIMIT], dx
    mov ecx, [fs:V_READ]
    add [bx+PACK_POSITION], ecx
    pop di
    pop si
    pop fs
    pop ds
    pop bp
    retf

align 2
distance_base:
    dw 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385
    dw 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
distance_extra:
    dw 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7
    dw 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
; By the symbol minus 256, and the lengths minus 3
length_base:
    db 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28
    db 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224
length_extra:
    db 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2
    db 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5
length_order:
    db 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15

; void retro_undo_delta(uint8_t __far *data, uint16_t size, uint16_t pitch)
GLOBAL _retro_undo_delta
GLOBAL retro_undo_delta_
retro_undo_delta_:
_retro_undo_delta:
    push bp
    mov bp, sp
    push ds
    push si
    push di
    lds si, [bp+6]
    mov cx, [bp+10]
    mov bx, [bp+12]
    sub cx, bx
    jbe .done
    lea di, [si+bx]
    mov dx, cx
    and dx, 3
    shr cx, 2
    jz .rest
.four:
%assign i 0
%rep 4
    mov al, [si+i]
    add [di+i], al
%assign i i + 1
%endrep
    add si, 4
    add di, 4
    dec cx
    jnz .four
.rest:
    test dx, dx
    jz .done
.one:
    mov al, [si]
    add [di], al
    inc si
    inc di
    dec dx
    jnz .one
.done:
    pop di
    pop si
    pop ds
    pop bp
    retf

; void retro_planar_rows(uint8_t __far *pixels, uint16_t width, uint16_t rows)
ROW equ 512
GLOBAL _retro_planar_rows
GLOBAL retro_planar_rows_
retro_planar_rows_:
_retro_planar_rows:
    push bp
    mov bp, sp
    sub sp, ROW
    push ds
    push si
    push di
    cld
    mov cx, [bp+10]
    mov dx, cx
    shr dx, 2                           ; bytes per plane
    jz .done
    cmp cx, ROW
    ja .done
    cmp word [bp+12], 0
    je .done
.row:
    lds si, [bp+6]                      ; a copy on the stack,
    mov ax, ss
    mov es, ax
    lea di, [bp-ROW]
    mov cx, dx
    rep movsd
    les di, [bp+6]                      ; then plane by plane back
    mov ax, ss
    mov ds, ax
%assign plane 0
%rep 4
    lea si, [bp-ROW+plane]
    mov cx, dx
pixel_ %+ plane:
    mov al, [si]
    add si, 4
    stosb
    dec cx
    jnz pixel_ %+ plane
%assign plane plane + 1
%endrep
    mov [bp+6], di
    dec word [bp+12]
    jnz _retro_planar_rows.row
_retro_planar_rows.done:
    pop di
    pop si
    pop ds
    mov sp, bp
    pop bp
    retf

; INT 24h while a pack is read: the DOS call fails, and DOS prints nothing.
GLOBAL _retro_disk_error
GLOBAL retro_disk_error_
retro_disk_error_:
_retro_disk_error:
    mov al, 3
    iret
