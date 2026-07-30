; Batched GF1 voice starts, pitch, and volume updates for the MOD backend.

CPU 286

SECTION _TEXT CLASS=CODE PUBLIC ALIGN=2
USE16

GLOBAL _gus_voice_update_batch_asm
GLOBAL gus_voice_update_batch_asm_
GLOBAL _gus_voice_start_batch_asm
GLOBAL gus_voice_start_batch_asm_

%define ARG_PORT           bp+6
%define ARG_OUTPUT_RATE    bp+8
%define ARG_ACTIVE_VOICES  bp+10
%define ARG_UPDATES        bp+12
%define ARG_COUNT          bp+16

%define START_ARG_PORT     bp+6
%define START_ARG_STARTS   bp+8
%define START_ARG_COUNT    bp+12

%define UPDATE_FREQUENCY   0x01
%define UPDATE_VOLUME      0x02

%define UPDATE_FREQUENCY_VALUE  0
%define UPDATE_VOICE            2
%define UPDATE_VOLUME_VALUE     3
%define UPDATE_FLAGS            4
%define UPDATE_SIZE             6

%define GUS_PORT_VOICE_SELECT   0x102
%define GUS_PORT_REGISTER       0x103
%define GUS_PORT_DATA           0x104

%define GUS_REG_VOICE_CONTROL   0x00
%define GUS_REG_FREQUENCY       0x01
%define GUS_REG_START_HIGH      0x02
%define GUS_REG_START_LOW       0x03
%define GUS_REG_END_HIGH        0x04
%define GUS_REG_END_LOW         0x05
%define GUS_REG_VOLUME_RATE     0x06
%define GUS_REG_VOLUME_START    0x07
%define GUS_REG_VOLUME_END      0x08
%define GUS_REG_VOLUME          0x09
%define GUS_REG_CURRENT_HIGH    0x0A
%define GUS_REG_CURRENT_LOW     0x0B
%define GUS_REG_PAN             0x0C
%define GUS_REG_VOLUME_CONTROL  0x0D

%define GUS_VOICE_STOPPED       0x01
%define GUS_VOICE_STOP          0x02

%define START_START_HIGH        0
%define START_START_LOW         2
%define START_END_HIGH          4
%define START_END_LOW           6
%define START_CURRENT_HIGH      8
%define START_CURRENT_LOW       10
%define START_WAVE_RATE         12
%define START_VOLUME            14
%define START_PAN               15
%define START_MODE              16
%define START_VOICE             17
%define START_SIZE              18

%macro GUS_DELAY 0
    mov     dx, di
    add     dx, GUS_PORT_VOICE_SELECT
    in      al, dx
    in      al, dx
    in      al, dx
    in      al, dx
    in      al, dx
    in      al, dx
    in      al, dx
    in      al, dx
    in      al, dx
    in      al, dx
    in      al, dx
    in      al, dx
%endmacro

%macro GUS_WRITE16_BX 1
    mov     dx, di
    add     dx, GUS_PORT_REGISTER
    mov     al, %1
    out     dx, al
    inc     dx
    mov     ax, bx
    out     dx, ax
    GUS_DELAY
    mov     dx, di
    add     dx, GUS_PORT_DATA
    mov     ax, bx
    out     dx, ax
%endmacro

%macro GUS_WRITE8_BL 1
    mov     dx, di
    add     dx, GUS_PORT_REGISTER
    mov     al, %1
    out     dx, al
    add     dx, 2
    mov     al, bl
    out     dx, al
    GUS_DELAY
    mov     dx, di
    add     dx, GUS_PORT_DATA + 1
    mov     al, bl
    out     dx, al
%endmacro

gus_voice_update_batch_asm_:
_gus_voice_update_batch_asm:
    push    bp
    mov     bp, sp
    pushf
    cli
    push    bx
    push    cx
    push    dx
    push    si
    push    di
    push    ds

    mov     di, [ss:ARG_PORT]
    lds     si, [ss:ARG_UPDATES]
    mov     cx, [ss:ARG_COUNT]
    jcxz    .empty
    jmp     .next_update
.empty:
    jmp     .done

.next_update:
    test    byte [si + UPDATE_FLAGS], UPDATE_FREQUENCY | UPDATE_VOLUME
    jz      .advance

    xor     ax, ax
    mov     al, [si + UPDATE_VOICE]
    cmp     ax, [ss:ARG_ACTIVE_VOICES]
    jae     .advance

    mov     dx, di
    add     dx, GUS_PORT_VOICE_SELECT
    out     dx, al
    out     dx, al
    out     dx, al

    test    byte [si + UPDATE_FLAGS], UPDATE_FREQUENCY
    jz      .volume

    ; DX:AX = sample frequency << 10, then convert to the GF1 rate.
    mov     ax, [si + UPDATE_FREQUENCY_VALUE]
    mov     dx, ax
    shl     ax, 10
    shr     dx, 6
    div     word [ss:ARG_OUTPUT_RATE]
    mov     bx, ax
    GUS_WRITE16_BX GUS_REG_FREQUENCY

.volume:
    test    byte [si + UPDATE_FLAGS], UPDATE_VOLUME
    jz      .advance

    xor     bx, bx
    mov     bl, [si + UPDATE_VOLUME_VALUE]
    cmp     bl, 64
    jbe     .volume_in_range
    mov     bl, 64
.volume_in_range:
    shl     bx, 1
    mov     bx, [cs:gus_volume_table + bx]
    GUS_WRITE16_BX GUS_REG_VOLUME

.advance:
    add     si, UPDATE_SIZE
    dec     cx
    jz      .done
    jmp     .next_update

.done:
    pop     ds
    pop     di
    pop     si
    pop     dx
    pop     cx
    pop     bx
    popf
    pop     bp
    retf

gus_voice_start_batch_asm_:
_gus_voice_start_batch_asm:
    push    bp
    mov     bp, sp
    push    bx
    push    cx
    push    dx
    push    si
    push    di
    push    ds

    mov     di, [ss:START_ARG_PORT]
    lds     si, [ss:START_ARG_STARTS]
    mov     cx, [ss:START_ARG_COUNT]
    jcxz    .empty_start
    jmp     .next_start
.empty_start:
    jmp     .start_done

.next_start:
    pushf
    cli
    mov     al, [si + START_VOICE]
    mov     dx, di
    add     dx, GUS_PORT_VOICE_SELECT
    out     dx, al
    out     dx, al
    out     dx, al

    mov     bl, GUS_VOICE_STOPPED | GUS_VOICE_STOP
    GUS_WRITE8_BL GUS_REG_VOICE_CONTROL
    GUS_WRITE8_BL GUS_REG_VOLUME_CONTROL

    mov     bx, [si + START_WAVE_RATE]
    GUS_WRITE16_BX GUS_REG_FREQUENCY
    mov     bx, [si + START_START_HIGH]
    GUS_WRITE16_BX GUS_REG_START_HIGH
    mov     bx, [si + START_START_LOW]
    GUS_WRITE16_BX GUS_REG_START_LOW
    mov     bx, [si + START_END_HIGH]
    GUS_WRITE16_BX GUS_REG_END_HIGH
    mov     bx, [si + START_END_LOW]
    GUS_WRITE16_BX GUS_REG_END_LOW
    mov     bx, [si + START_CURRENT_HIGH]
    GUS_WRITE16_BX GUS_REG_CURRENT_HIGH
    mov     bx, [si + START_CURRENT_LOW]
    GUS_WRITE16_BX GUS_REG_CURRENT_LOW

    xor     bx, bx
    GUS_WRITE8_BL GUS_REG_VOLUME_RATE
    mov     bl, 0xF0
    GUS_WRITE8_BL GUS_REG_VOLUME_START
    GUS_WRITE8_BL GUS_REG_VOLUME_END

    xor     bx, bx
    mov     bl, [si + START_VOLUME]
    shl     bx, 1
    mov     bx, [cs:gus_volume_table + bx]
    GUS_WRITE16_BX GUS_REG_VOLUME

    xor     bx, bx
    mov     bl, [si + START_PAN]
    GUS_WRITE8_BL GUS_REG_PAN
    xor     bx, bx
    GUS_WRITE8_BL GUS_REG_VOLUME_CONTROL
    mov     bl, [si + START_MODE]
    GUS_WRITE8_BL GUS_REG_VOICE_CONTROL
    popf

    add     si, START_SIZE
    dec     cx
    jnz     .next_start

.start_done:
    pop     ds
    pop     di
    pop     si
    pop     dx
    pop     cx
    pop     bx
    pop     bp
    retf

ALIGN 2
gus_volume_table:
    dw 0
%assign GUS_VOLUME 1
%rep 64
    %assign GUS_LINEAR (((GUS_VOLUME * 65535) / 64) - 1)
    %assign GUS_EXPONENT 7
    %rep 8
        %if GUS_LINEAR > 255 && GUS_EXPONENT < 15
            %assign GUS_LINEAR (GUS_LINEAR >> 1)
            %assign GUS_EXPONENT (GUS_EXPONENT + 1)
        %endif
    %endrep
    dw ((GUS_EXPONENT << 12) | (GUS_LINEAR << 4))
%assign GUS_VOLUME (GUS_VOLUME + 1)
%endrep