; Shared ProTracker continuous-effect loop for Sound Blaster and GUS output.

CPU 286

SECTION _TEXT CLASS=CODE PUBLIC ALIGN=2
USE16

GLOBAL _mod_process_effects_asm
GLOBAL mod_process_effects_asm_
GLOBAL _mod_convert_pattern_asm
GLOBAL mod_convert_pattern_asm_

%define CONVERT_SRC_OFF     bp+6
%define CONVERT_SRC_SEG     bp+8
%define CONVERT_DST_OFF     bp+10
%define CONVERT_DST_SEG     bp+12
%define CONVERT_NOTE_COUNT  bp+14

%define ARG_CHANNELS       bp+6
%define ARG_NUM_CHANNELS   bp+8
%define ARG_MIX_FREQ       bp+10
%define ARG_SB_BACKEND     bp+12

%define LOCAL_FREQ_HIGH    bp-2
%define LOCAL_FREQ_LOW     bp-4

%define CH_VOLUME          0
%define CH_PERIOD          1
%define CH_FREQUENCY       3
%define CH_SAMPLE_OFS      10
%define CH_SAMPLE_FRAC     12
%define CH_FREQ_ADDER      20
%define CH_EFFECT_CMD      24
%define CH_EFFECT_PARAM    25
%define CH_PORTA_TARGET    26
%define CH_PORTA_SPEED     28
%define CH_VIB_POS         29
%define CH_VIB_CENTER      30
%define CH_VIB_SPEED       32
%define CH_VIB_DEPTH       33
%define CH_TREM_POS        35
%define CH_TREM_CENTER     36
%define CH_TREM_SPEED      37
%define CH_TREM_DEPTH      38
%define CH_RETRIG_COUNT    39
%define CH_NEW_NOTE        41
%define CH_SIZE            48

%define PAL_CLOCK          3546895

mod_convert_pattern_asm_:
_mod_convert_pattern_asm:
    push    bp
    mov     bp, sp
    push    bx
    push    cx
    push    dx
    push    si
    push    di
    push    ds
    push    es

    lds     si, [CONVERT_SRC_OFF]
    les     di, [CONVERT_DST_OFF]
    mov     cx, [CONVERT_NOTE_COUNT]
    test    cx, cx
    jz      .convert_done

.convert_note:
    mov     al, [si]
    mov     ah, [si + 2]
    mov     bl, al
    and     bl, 0xF0
    mov     dl, ah
    shr     dl, 1
    shr     dl, 1
    shr     dl, 1
    shr     dl, 1
    or      bl, dl
    mov     [es:di], bl
    and     al, 0x0F
    mov     [es:di + 1], al
    mov     al, [si + 1]
    mov     [es:di + 2], al
    and     ah, 0x0F
    mov     [es:di + 3], ah
    mov     al, [si + 3]
    mov     [es:di + 4], al
    add     si, 4
    add     di, 5
    loop    .convert_note

.convert_done:
    pop     es
    pop     ds
    pop     di
    pop     si
    pop     dx
    pop     cx
    pop     bx
    pop     bp
    retf

mod_process_effects_asm_:
_mod_process_effects_asm:
    push    bp
    mov     bp, sp
    sub     sp, 4
    push    bx
    push    cx
    push    dx
    push    si
    push    di

    mov     si, [ARG_CHANNELS]
    mov     di, [ARG_NUM_CHANNELS]
    test    di, di
    jz      .done

.dispatch:
    xor     ah, ah
    mov     al, [si + CH_EFFECT_CMD]
    cmp     al, 0x0E
    ja      .next_channel
    shl     ax, 1
    mov     bx, ax
    jmp     word [cs:.effect_jumps + bx]

.porta_up:
    xor     ax, ax
    mov     al, [si + CH_EFFECT_PARAM]
    sub     [si + CH_PERIOD], ax
    cmp     word [si + CH_PERIOD], 20
    jae     .recalculate
    mov     word [si + CH_PERIOD], 20
    jmp     .recalculate

.porta_down:
    xor     ax, ax
    mov     al, [si + CH_EFFECT_PARAM]
    add     [si + CH_PERIOD], ax
    jmp     .recalculate

.tone_porta:
    mov     al, [si + CH_PORTA_SPEED]
    cbw
    add     ax, [si + CH_PERIOD]
    cmp     byte [si + CH_PORTA_SPEED], 0
    jle     .tone_porta_down
    cmp     ax, [si + CH_PORTA_TARGET]
    jl      .tone_porta_store
    mov     ax, [si + CH_PORTA_TARGET]
    jmp     short .tone_porta_store
.tone_porta_down:
    cmp     ax, [si + CH_PORTA_TARGET]
    jg      .tone_porta_store
    mov     ax, [si + CH_PORTA_TARGET]
.tone_porta_store:
    mov     [si + CH_PERIOD], ax
    jmp     .recalculate

.vibrato:
    xor     bx, bx
    mov     bl, [si + CH_VIB_POS]
    and     bx, 63
    shl     bx, 1
    mov     ax, [cs:vibrato_table + bx]
    xor     dx, dx
    mov     dl, [si + CH_VIB_DEPTH]
    imul    dx
    sar     ax, 7
    add     ax, [si + CH_VIB_CENTER]
    mov     [si + CH_PERIOD], ax
    mov     al, [si + CH_VIB_POS]
    add     al, [si + CH_VIB_SPEED]
    and     al, 63
    mov     [si + CH_VIB_POS], al
    jmp     .recalculate

.tone_porta_volume:
    call    .volume_slide
    jmp     .tone_porta

.vibrato_volume:
    call    .volume_slide
    jmp     .vibrato

.tremolo:
    xor     bx, bx
    mov     bl, [si + CH_TREM_POS]
    and     bx, 63
    shl     bx, 1
    mov     ax, [cs:vibrato_table + bx]
    xor     dx, dx
    mov     dl, [si + CH_TREM_DEPTH]
    imul    dx
    sar     ax, 7
    xor     bx, bx
    mov     bl, [si + CH_TREM_CENTER]
    add     ax, bx
    js      .tremolo_zero
    cmp     ax, 64
    jbe     .tremolo_store
    mov     ax, 64
    jmp     short .tremolo_store
.tremolo_zero:
    xor     ax, ax
.tremolo_store:
    mov     [si + CH_VOLUME], al
    mov     al, [si + CH_TREM_POS]
    add     al, [si + CH_TREM_SPEED]
    and     al, 63
    mov     [si + CH_TREM_POS], al
    jmp     .next_channel

.volume_only:
    call    .volume_slide
    jmp     .next_channel

.extended:
    mov     al, [si + CH_EFFECT_PARAM]
    and     al, 0xF0
    cmp     al, 0x90
    jne     .next_channel
    dec     byte [si + CH_RETRIG_COUNT]
    jnz     .next_channel
    mov     al, [si + CH_EFFECT_PARAM]
    and     al, 0x0F
    mov     [si + CH_RETRIG_COUNT], al
    mov     word [si + CH_SAMPLE_OFS], 0
    mov     byte [si + CH_SAMPLE_FRAC], 0
    mov     byte [si + CH_NEW_NOTE], 1
    jmp     .next_channel

.recalculate:
    mov     bx, [si + CH_PERIOD]
    test    bx, bx
    jz      .next_channel

    ; Full 32/16 division: PAL clock / period.
    xor     dx, dx
    mov     ax, PAL_CLOCK >> 16
    div     bx
    mov     [LOCAL_FREQ_HIGH], ax
    mov     ax, PAL_CLOCK & 0xFFFF
    div     bx
    mov     [LOCAL_FREQ_LOW], ax
    mov     [si + CH_FREQUENCY], ax

    cmp     word [ARG_SB_BACKEND], 0
    je      .next_channel

    ; Build the 32-bit value frequency << 8.
    mov     cx, ax
    shr     cx, 8
    shl     ax, 8
    mov     dx, [LOCAL_FREQ_HIGH]
    shl     dx, 8
    or      dx, cx

    ; Full 32/16 division by the active SB mixing rate.
    mov     bx, [ARG_MIX_FREQ]
    test    bx, bx
    jz      .zero_adder
    mov     cx, ax
    mov     ax, dx
    xor     dx, dx
    div     bx
    mov     [si + CH_FREQ_ADDER + 2], ax
    mov     ax, cx
    div     bx
    mov     [si + CH_FREQ_ADDER], ax
    jmp     .next_channel
.zero_adder:
    mov     word [si + CH_FREQ_ADDER], 0
    mov     word [si + CH_FREQ_ADDER + 2], 0
    jmp     .next_channel

.next_channel:
    add     si, CH_SIZE
    dec     di
    jnz     .dispatch

.done:
    pop     di
    pop     si
    pop     dx
    pop     cx
    pop     bx
    add     sp, 4
    pop     bp
    retf

; Updates CH_VOLUME from the current volume-slide parameter.
.volume_slide:
    xor     ax, ax
    mov     al, [si + CH_VOLUME]
    xor     bx, bx
    mov     bl, [si + CH_EFFECT_PARAM]
    cmp     bl, 16
    jb      .volume_slide_down
    shr     bl, 4
    add     ax, bx
    cmp     ax, 64
    jbe     .volume_slide_store
    mov     ax, 64
    jmp     short .volume_slide_store
.volume_slide_down:
    and     bl, 0x0F
    sub     ax, bx
    jns     .volume_slide_store
    xor     ax, ax
.volume_slide_store:
    mov     [si + CH_VOLUME], al
    ret

ALIGN 2
.effect_jumps:
    dw .next_channel
    dw .porta_up
    dw .porta_down
    dw .tone_porta
    dw .vibrato
    dw .tone_porta_volume
    dw .vibrato_volume
    dw .tremolo
    dw .next_channel
    dw .next_channel
    dw .volume_only
    dw .next_channel
    dw .next_channel
    dw .next_channel
    dw .extended

ALIGN 2
vibrato_table:
    dw    0,   25,   49,   74,   97,  120,  141,  162
    dw  181,  197,  213,  226,  236,  244,  251,  254
    dw  256,  254,  251,  244,  236,  226,  213,  197
    dw  181,  162,  141,  120,   97,   74,   49,   25
    dw    0,  -25,  -49,  -74,  -97, -120, -141, -162
    dw -181, -197, -213, -226, -236, -244, -251, -254
    dw -256, -254, -251, -244, -236, -226, -213, -197
    dw -181, -162, -141, -120,  -97,  -74,  -49,  -25