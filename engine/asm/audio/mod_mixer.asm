; ============================================================================
; MOD Player - Optimized Software Mixer (8086/286)
; ============================================================================
;
; Two entry points for maximum ISR throughput:
;   mod_mix_channel_asm       — additive mix   (channels 1-3)
;   mod_mix_channel_write_asm — write-only      (first active channel)
;
; The write-only variant replaces the buffer-clear + first-channel mix,
; saving ~7000 cycles/ISR on a 286 at 22050 Hz.
;
; Key optimizations:
;   1. Volume lookup table     — no imul  (saves 80-154 cyc on 8086)
;   2. SS:XLAT for vol lookup  — 5 cyc vs 16 for manual table index
;   3. Absolute SI addressing  — mov al,[si] vs base-add-fetch chain
;   4. jo fall-through         — 3 cyc vs 7 for jno taken (common path)
;   5. jae fall-through        — 3 cyc for looping bounds check
;   6. Single bounds check     — looping uses loop_end only (no 2nd check)
;   7. LOOP instruction        — 8 cyc vs 9 for dec+jnz on 286
;   8. Write-only 1st channel  — no add, no saturation, no buffer clear
;
; Cycle counts per output sample on 286 (common path, 0ws):
;   Additive:    ~49 cycles    Write-only:  ~39 cycles
;
; Budget at 8 MHz 286, 22050 Hz mono, 4 ch, 50 Hz ISR:
;   160 000 cyc/ISR ÷ 1764 mixes = 90 cyc/mix
;   1×39 + 3×49 = avg 46.5 cyc/mix — well within budget.
; ============================================================================

CPU 286

SECTION _TEXT CLASS=CODE PUBLIC ALIGN=2
USE16

; Additive mix entry points
GLOBAL _mod_mix_channel_asm
GLOBAL mod_mix_channel_asm_

; Write-only (first channel) entry points
GLOBAL _mod_mix_channel_write_asm
GLOBAL mod_mix_channel_write_asm_

; ---------------------------------------------------------------------------
; Stack frame — identical for both entry points
; ---------------------------------------------------------------------------
%define ARG_BUF_OFF     bp+6
%define ARG_BUF_SEG     bp+8
%define ARG_LENGTH      bp+10
%define ARG_SMP_OFF     bp+12
%define ARG_SMP_SEG     bp+14
%define ARG_SMP_OFS     bp+16
%define ARG_SMP_FRAC    bp+18
%define ARG_ADD_INT     bp+20
%define ARG_ADD_FRAC    bp+22
%define ARG_VOL_NEAR    bp+24
%define ARG_SMP_END     bp+26
%define ARG_LOOP_START  bp+28
%define ARG_LOOP_END    bp+30

%define LOCAL_SMP_BASE  bp-2


; ====================================================================
; ADDITIVE MIX — mod_mix_channel_asm
;
; Mixes one channel INTO the buffer (read-modify-write with saturation).
; Use for channels 1+ after the first channel has been written.
; ====================================================================

mod_mix_channel_asm_:
_mod_mix_channel_asm:
    push    bp
    mov     bp, sp
    sub     sp, 2
    push    si
    push    di
    push    ds
    push    es

    ; ---- Setup: load far pointers, make SI absolute ----
    lds     ax, [ARG_SMP_OFF]
    mov     [LOCAL_SMP_BASE], ax
    les     di, [ARG_BUF_OFF]
    mov     si, [ARG_SMP_OFS]
    add     si, ax

    ; ---- Pre-adjust bounds by base offset (once) ----
    add     [ARG_SMP_END], ax
    cmp     word [ARG_LOOP_END], 0xFFFF
    je      .a_adj_done
    add     [ARG_LOOP_START], ax
    add     [ARG_LOOP_END], ax
.a_adj_done:

    ; ---- Load constant registers ----
    mov     dl, [ARG_SMP_FRAC]
    mov     dh, [ARG_ADD_FRAC]
    mov     bx, [ARG_VOL_NEAR]
    mov     cx, [ARG_LENGTH]
    jcxz    .a_done

    ; ---- Select looping variant ----
    cmp     word [ARG_LOOP_END], 0xFFFF
    jne     .a_with_wrap

; ---- ADDITIVE NON-LOOPING  (~49 cyc/sample) ----
    ALIGN 2
.a_no_wrap:
    cmp     si, [ARG_SMP_END]      ; 6  bounds check
    jae     .a_done                ; 3  (not taken = common)
    mov     al, [si]               ; 5  read sample
    db      0x36                   ;    SS: prefix
    xlat                           ; 5  vol lookup
    add     al, [es:di]           ; 7  mix
    jo      .anw_sat               ; 3  (not taken = common)
    stosb                          ; 3  store + DI++
    add     dl, dh                 ; 2  frac advance
    adc     si, [ARG_ADD_INT]      ; 7  int advance + carry
    loop    .a_no_wrap             ; 8  CX-- & loop
    jmp     short .a_done

; ---- ADDITIVE LOOPING  (~49 cyc/sample common path) ----
    ALIGN 2
.a_with_wrap:
    cmp     si, [ARG_LOOP_END]     ; 6  single bounds check
    jae     .aw_wrap               ; 3  (not taken = common)
.aw_fetch:
    mov     al, [si]               ; 5
    db      0x36
    xlat                           ; 5
    add     al, [es:di]           ; 7
    jo      .aw_sat                ; 3  (not taken = common)
    stosb                          ; 3
    add     dl, dh                 ; 2
    adc     si, [ARG_ADD_INT]      ; 7
    loop    .a_with_wrap           ; 8
    jmp     short .a_done

.aw_wrap:
    mov     si, [ARG_LOOP_START]
    jmp     short .aw_fetch

; ---- Shared return ----
.a_done:
    sub     si, [LOCAL_SMP_BASE]
    mov     ax, si
    xor     dh, dh
    xchg    ax, dx                 ; DX=smp_ofs, AX=smp_frac
    pop     es
    pop     ds
    pop     di
    pop     si
    add     sp, 2
    pop     bp
    retf

; ---- Saturation handlers (out of hot path) ----
.anw_sat:
    js      .anw_pos
    mov     byte [es:di], 0x80    ; negative overflow → −128
    inc     di
    jmp     short .anw_cont
.anw_pos:
    mov     byte [es:di], 0x7F    ; positive overflow → +127
    inc     di
.anw_cont:
    add     dl, dh
    adc     si, [ARG_ADD_INT]
    loop    .a_no_wrap
    jmp     short .a_done

.aw_sat:
    js      .aw_pos
    mov     byte [es:di], 0x80
    inc     di
    jmp     short .aw_cont
.aw_pos:
    mov     byte [es:di], 0x7F
    inc     di
.aw_cont:
    add     dl, dh
    adc     si, [ARG_ADD_INT]
    loop    .a_with_wrap
    jmp     short .a_done


; ====================================================================
; WRITE-ONLY MIX — mod_mix_channel_write_asm
;
; Writes scaled samples DIRECTLY to buffer (no read, no add, no
; saturation).  Used for the first active channel — replaces both
; the buffer clear and the first-channel mix.
;
; Non-looping: fills remaining buffer with 0 when sample ends.
; Looping:     wraps endlessly, always fills full buffer.
;
; ~39 cyc/sample on 286 (vs 49 for additive).
; Eliminates ~1764 cycles of _fmemset buffer clear as a bonus.
; ====================================================================

mod_mix_channel_write_asm_:
_mod_mix_channel_write_asm:
    push    bp
    mov     bp, sp
    sub     sp, 2
    push    si
    push    di
    push    ds
    push    es

    ; ---- Setup (same as additive) ----
    lds     ax, [ARG_SMP_OFF]
    mov     [LOCAL_SMP_BASE], ax
    les     di, [ARG_BUF_OFF]
    mov     si, [ARG_SMP_OFS]
    add     si, ax

    add     [ARG_SMP_END], ax
    cmp     word [ARG_LOOP_END], 0xFFFF
    je      .w_adj_done
    add     [ARG_LOOP_START], ax
    add     [ARG_LOOP_END], ax
.w_adj_done:

    mov     dl, [ARG_SMP_FRAC]
    mov     dh, [ARG_ADD_FRAC]
    mov     bx, [ARG_VOL_NEAR]
    mov     cx, [ARG_LENGTH]
    jcxz    .w_done

    cmp     word [ARG_LOOP_END], 0xFFFF
    jne     .w_with_wrap

; ---- WRITE NON-LOOPING  (~39 cyc/sample) ----
    ALIGN 2
.w_no_wrap:
    cmp     si, [ARG_SMP_END]      ; 6
    jae     .w_fill_rest           ; 3  (not taken = common)
    mov     al, [si]               ; 5
    db      0x36
    xlat                           ; 5
    stosb                          ; 3  (no add, no saturation!)
    add     dl, dh                 ; 2
    adc     si, [ARG_ADD_INT]      ; 7
    loop    .w_no_wrap             ; 8
    jmp     short .w_done

; ---- WRITE LOOPING  (~39 cyc/sample common path) ----
    ALIGN 2
.w_with_wrap:
    cmp     si, [ARG_LOOP_END]     ; 6
    jae     .ww_wrap               ; 3  (not taken = common)
.ww_fetch:
    mov     al, [si]               ; 5
    db      0x36
    xlat                           ; 5
    stosb                          ; 3
    add     dl, dh                 ; 2
    adc     si, [ARG_ADD_INT]      ; 7
    loop    .w_with_wrap           ; 8
    jmp     short .w_done

.ww_wrap:
    mov     si, [ARG_LOOP_START]
    jmp     short .ww_fetch

; ---- Fill remaining buffer with signed zero (sample ended) ----
.w_fill_rest:
    xor     al, al
    rep     stosb                  ; fill CX remaining bytes with 0

; ---- Write return (same as additive) ----
.w_done:
    sub     si, [LOCAL_SMP_BASE]
    mov     ax, si
    xor     dh, dh
    xchg    ax, dx
    pop     es
    pop     ds
    pop     di
    pop     si
    add     sp, 2
    pop     bp
    retf


; ====================================================================
; ALL-IN-ONE 16-BIT ACCUMULATOR MIX — mod_mix_all_asm
;
; Architecture:
;   Phase 1 — Mix all channels into a 16-bit NEAR buffer.
;             First active channel writes (cbw + stosw).
;             Remaining channels add (cbw + add [es:di],ax).
;             No saturation needed — 16 bits can't overflow with ≤8 ch.
;             Inner loops ×4 unrolled with pre-computed safe threshold
;             to eliminate per-sample bounds checks.
;
;   Phase 2 — Convert 16-bit near buffer → 8-bit unsigned far DMA buffer.
;             Clip to [-128,+127] then convert to unsigned via add+test
;             trick (matches ProTracker/FT2/MikMod — no divide).
;
; Eliminates:
;   - Per-channel far call/ret + register save/restore overhead
;   - C parameter marshaling
;   - Per-channel vol table switching (_fmemcpy)
;   - All saturation branches from inner loops
;   - Per-sample bounds checks (safe threshold + ×4 unroll)
;   - Separate C signed→unsigned XOR conversion loop
;
; Parameters (large model far call):
;   [bp+6]  uint8_t __far *dma_buffer   Far DMA output
;   [bp+10] uint16_t       length       Samples to mix
;   [bp+12] void __near   *states       Channel state array (DGROUP)
;   [bp+14] uint16_t       num_channels Slots to iterate
;   [bp+16] int16_t __near *mix_buf16   16-bit intermediate buffer
;
; Channel state struct (mod_mix_state_t, 20 bytes each):
;   +0  uint16_t smp_off         Far ptr: offset
;   +2  uint16_t smp_seg         Far ptr: segment
;   +4  uint16_t smp_ofs         Current sample position
;   +6  uint8_t  smp_frac        Fractional position
;   +7  uint8_t  add_frac        Fractional increment
;   +8  uint16_t add_int         Integer increment
;   +10 uint16_t vol_near        Near vol table offset (SS:)
;   +12 uint16_t smp_end         Sample end offset
;   +14 uint16_t loop_start      Loop start (0xFFFF = no loop)
;   +16 uint16_t loop_end        Loop end (0xFFFF = no loop)
;   +18 uint8_t  active          1 = mix, 0 = skip
;   +19 uint8_t  (pad)
;
; Updated in place: smp_ofs (+4), smp_frac (+6).
; ====================================================================

; --- Struct field offsets ---
%define MIX_SMP_OFF     0
%define MIX_SMP_SEG     2
%define MIX_SMP_OFS     4
%define MIX_SMP_FRAC    6
%define MIX_ADD_FRAC    7
%define MIX_ADD_INT     8
%define MIX_VOL_NEAR    10
%define MIX_SMP_END     12
%define MIX_LOOP_START  14
%define MIX_LOOP_END    16
%define MIX_ACTIVE      18
%define MIX_STATE_SIZE  20

; --- Local stack frame ---
%define L_SMP_BASE      bp-2
%define L_SMP_END       bp-4
%define L_LOOP_START    bp-6
%define L_LOOP_END      bp-8
%define L_ADD_INT       bp-10
%define L_MIX_OFF       bp-12   ; start of mix_buf16 (reset DI per channel)
%define L_LENGTH        bp-14
%define L_STATE_PTR     bp-16
%define L_CH_LEFT       bp-18
%define L_FIRST         bp-20
%define L_DMA_OFF       bp-24   ; } pair: les di,[L_DMA_OFF] loads
%define L_DMA_SEG       bp-22   ; }   DI=[bp-24] ES=[bp-22]
%define L_SAFE_THRESH   bp-26   ; SI < this → 4 samples safe (no bounds check)
%define L_COUNT         bp-28   ; outer CX save for interp ×4 (interp uses CX)
%define L_INTERP        bp-30   ; 1 = linear interpolation enabled
%define L_FINAL_PTR     bp-32   ; final active state (mono nearest fusion)
%define L_FRAME         32

; ---- Sample body macros ----

; Tail-path additive: uses memory-indirect adc (≤3 samples, negligible)
%macro MIX_SAMPLE_ADD 0
    mov     al, [si]
    db      0x36
    xlat
    cbw
    add     [es:di], ax
    add     di, 2
    add     dl, dh
    adc     si, [L_ADD_INT]
%endmacro

; Tail-path write-only: uses memory-indirect adc
%macro MIX_SAMPLE_WRITE 0
    mov     al, [si]
    db      0x36
    xlat
    cbw
    stosw
    add     dl, dh
    adc     si, [L_ADD_INT]
%endmacro

; Fast-path additive: self-modifying adc si, imm16.
; %1 = unique label suffix for patch site.
; On 286: 3 cyc vs 7 cyc memory-indirect (saves 4 cyc/sample).
; On 8086: 4 cyc vs 18 cyc memory-indirect (saves 14 cyc/sample!).
%macro MIX_SAMPLE_ADD_SMC 1
    mov     al, [si]
    db      0x36
    xlat
    cbw
    add     [es:di], ax
    add     di, 2
    add     dl, dh
    db      0x81, 0xD6          ; adc si, imm16
.smc_%1: dw 0                  ; ← patched with add_int before loop
%endmacro

; Fast-path write-only: self-modifying adc si, imm16.
%macro MIX_SAMPLE_WRITE_SMC 1
    mov     al, [si]
    db      0x36
    xlat
    cbw
    stosw
    add     dl, dh
    db      0x81, 0xD6          ; adc si, imm16
.smc_%1: dw 0                  ; ← patched with add_int before loop
%endmacro

; Final single-channel path: write unsigned bytes directly to far DMA.
; The volume table result is already a valid signed 8-bit sample, so XOR
; performs the signed-to-unsigned conversion without a 16-bit intermediate.
%macro MIX_SAMPLE_FINAL_WRITE_SMC 1
    mov     al, [si]
    db      0x36
    xlat
    xor     al, 0x80
    stosb
    add     dl, dh
    db      0x81, 0xD6          ; adc si, imm16
.smc_%1: dw 0
%endmacro

; Final additive path: BP is temporarily the near 16-bit mix cursor while
; ES:DI owns the far DMA cursor. Add the last channel, clip once, and emit.
%macro MIX_SAMPLE_FINAL_ADD_SMC 1
    mov     al, [si]
    db      0x36
    xlat
    cbw
    add     ax, [ss:bp]
    add     ax, 128
    test    ah, ah
    jnz     .fclip_%1
.fclip_%1r:
    stosb
    add     bp, 2
    add     dl, dh
    db      0x81, 0xD6          ; adc si, imm16
.smc_%1: dw 0
%endmacro

%macro FINAL_CLIP_HANDLER 1
.fclip_%1:
    mov     al, 0xFF
    test    ah, 0x80
    jz      .fclip_%1r
    xor     al, al
    jmp     .fclip_%1r
%endmacro

; Patch 4 fast-path sites. %1 = prefix (e.g. anl). AX = add_int.
%macro PATCH4 1
    mov     word [cs:.smc_%1_0], ax
    mov     word [cs:.smc_%1_1], ax
    mov     word [cs:.smc_%1_2], ax
    mov     word [cs:.smc_%1_3], ax
%endmacro

; ---- Interpolated sample macros (one MUL, exact 9-bit signed delta) ----
; Pre-xlat linear interpolation: result = s0 + ((s1-s0) * frac) >> 8.
; Biasing signed PCM to unsigned makes the SUB carry represent a negative
; full-width delta. If d = low - 256*borrow, then:
;   (d*frac)>>8 = high(low*frac) - borrow*frac
; This handles the complete -255..+255 delta range with one 8-bit MUL.
; Uses CX (caller must save/restore outer count via L_COUNT).

%macro INTERPOLATE_SAMPLE 0
    mov     ch, [si]            ; signed s0
    mov     al, [si+1]          ; signed s1
    xor     ch, 0x80            ; biased unsigned s0
    xor     al, 0x80            ; biased unsigned s1
    sub     al, ch              ; low byte of delta, CF = negative delta
    sbb     cl, cl              ; 0xFF when delta < 0, otherwise 0
    mul     dl                  ; low(delta) * frac
    and     cl, dl              ; frac when delta < 0, otherwise 0
    sub     ah, cl              ; exact signed correction (low byte)
    xor     ch, 0x80            ; restore signed s0
    mov     al, ch
    add     al, ah              ; interpolated signed sample
%endmacro

%macro MIX_SAMPLE_ADD_INTERP_SMC 1
    INTERPOLATE_SAMPLE
    db      0x36
    xlat
    cbw
    add     [es:di], ax
    add     di, 2
    add     dl, dh
    db      0x81, 0xD6          ; adc si, imm16
.smc_%1: dw 0
%endmacro

%macro MIX_SAMPLE_WRITE_INTERP_SMC 1
    INTERPOLATE_SAMPLE
    db      0x36
    xlat
    cbw
    stosw
    add     dl, dh
    db      0x81, 0xD6          ; adc si, imm16
.smc_%1: dw 0
%endmacro

; Initialize an exact interpolation recurrence for one source interval.
; Input: DS:SI = source pair, DL = phase, DH = phase increment.
; Output: CX = current signed 8.8 sample, BP = signed 8.8 step.
; The caller must have saved the stack-frame BP and must not use BP-relative
; locals until restoring it. AX is clobbered; all other registers survive.
%macro INTERP_RECURRENCE_INIT 1
    mov     ah, [si]            ; signed s0
    mov     al, [si+1]          ; signed s1
    xor     ah, 0x80            ; biased unsigned s0
    xor     al, 0x80            ; biased unsigned s1
    sub     al, ah
    sbb     ah, ah              ; AX = signed delta encoding
    mov     cl, ah              ; retain sign mask across MUL
    mov     bp, ax              ; retain delta across both multiplies

    mul     dl                  ; low(delta) * current phase
    and     cl, dl
    sub     ah, cl              ; account for delta's -256 high part
    add     ah, [si]            ; s0.8 + delta * phase
    push    ax                  ; save current signed 8.8 sample

    mov     ax, bp
    mov     cl, ah              ; recover sign mask before MUL
    mul     dh                  ; low(delta) * phase increment
    and     cl, dh
    sub     ah, cl              ; exact signed 8.8 recurrence step
    mov     bp, ax
    pop     cx
%endmacro

; Counted recurrence variant for generic write/add paths. CX remains the output
; count, BP receives the current signed 8.8 sample, and the signed 8.8 interval
; step is patched into the hot loop's add bp,imm16.
%macro INTERP_RECURRENCE_INIT_COUNTED 2
    push    cx
    mov     ah, [si]
    mov     al, [si+1]
    xor     ah, 0x80
    xor     al, 0x80
    sub     al, ah
    sbb     ah, ah
    mov     cl, ah
    mov     bp, ax

    mul     dl
    and     cl, dl
    sub     ah, cl
    add     ah, [si]
    push    ax

    mov     ax, bp
    mov     cl, ah
    mul     dh
    and     cl, dh
    sub     ah, cl
    mov     word [cs:%2], ax
    pop     bp
    pop     cx
%endmacro

; Final-add recurrence variant: BP remains the near mix cursor, CX receives
; the current signed 8.8 sample, and the interval step is patched into the
; hot loop's add cx,imm16 instruction.
%macro INTERP_RECURRENCE_INIT_SMC 1
    mov     ah, [si]
    mov     al, [si+1]
    xor     ah, 0x80
    xor     al, 0x80
    sub     al, ah
    sbb     ah, ah
    mov     cx, ax

    mul     dl
    test    cx, cx
    jns     .ris_current_positive_%1
    sub     ah, dl
.ris_current_positive_%1:
    add     ah, [si]
    push    ax

    mov     ax, cx
    mul     dh
    test    cx, cx
    jns     .ris_step_positive_%1
    sub     ah, dh
.ris_step_positive_%1:
    mov     word [cs:.smc_far_step], ax
    pop     cx
%endmacro

; --- Outer arguments ---
%define O_DMA_OFF       bp+6
%define O_DMA_SEG       bp+8
%define O_LENGTH        bp+10
%define O_STATES        bp+12
%define O_NUM_CH        bp+14
%define O_MIX_BUF       bp+16
%define O_INTERP        bp+18

GLOBAL _mod_mix_all_asm
GLOBAL mod_mix_all_asm_

; Stereo interleaved conversion: two 16-bit near buffers → interleaved 8-bit unsigned
GLOBAL _mod_stereo_convert_asm
GLOBAL mod_stereo_convert_asm_

mod_mix_all_asm_:
_mod_mix_all_asm:
    push    bp
    mov     bp, sp
    sub     sp, L_FRAME
    push    si
    push    di
    push    ds
    push    es

    ; ---- Copy constant args to locals ----
    mov     ax, [O_DMA_OFF]
    mov     [L_DMA_OFF], ax
    mov     ax, [O_DMA_SEG]
    mov     [L_DMA_SEG], ax
    mov     ax, [O_LENGTH]
    mov     [L_LENGTH], ax
    mov     ax, [O_STATES]
    mov     [L_STATE_PTR], ax
    mov     ax, [O_NUM_CH]
    mov     [L_CH_LEFT], ax
    mov     ax, [O_MIX_BUF]
    mov     [L_MIX_OFF], ax
    mov     ax, [O_INTERP]
    mov     [L_INTERP], ax
    mov     word [L_FIRST], 1
    mov     word [L_FINAL_PTR], 0

    ; Mono output can fuse the final active channel with clipping. Interpolated
    ; channels are eligible when their zero integer step can use recurrence.
    ; NULL-DMA stereo passes keep the generic accumulator path.
    mov     ax, [L_DMA_SEG]
    or      ax, [L_DMA_OFF]
    jz      .schedule_done
    mov     bx, [L_STATE_PTR]
    mov     cx, [L_CH_LEFT]
    jcxz    .schedule_done
.schedule_scan:
    cmp     byte [ss:bx + MIX_ACTIVE], 0
    je      .schedule_next
    mov     [L_FINAL_PTR], bx
.schedule_next:
    add     bx, MIX_STATE_SIZE
    loop    .schedule_scan
    cmp     word [L_INTERP], 0
    je      .schedule_done
    mov     bx, [L_FINAL_PTR]
    test    bx, bx
    jz      .schedule_done
    cmp     word [ss:bx + MIX_ADD_INT], 0
    je      .schedule_done
    mov     word [L_FINAL_PTR], 0
.schedule_done:

; ======================== CHANNEL LOOP ========================

.next_ch:
    cmp     word [L_CH_LEFT], 0
    jle     .all_ch_done
    dec     word [L_CH_LEFT]

    ; BX = near ptr to current channel state (in SS/DGROUP)
    mov     bx, [L_STATE_PTR]
    add     word [L_STATE_PTR], MIX_STATE_SIZE

    ; Skip inactive channels
    cmp     byte [ss:bx + MIX_ACTIVE], 0
    je      .next_ch

    ; ---- Load channel state into registers + locals ----

    ; Sample base offset (for absolute SI addressing)
    mov     ax, [ss:bx + MIX_SMP_OFF]
    mov     [L_SMP_BASE], ax

    ; SI = absolute sample position
    mov     si, [ss:bx + MIX_SMP_OFS]
    add     si, ax

    ; smp_end (pre-adjusted by base)
    mov     cx, [ss:bx + MIX_SMP_END]
    add     cx, ax
    mov     [L_SMP_END], cx

    ; loop_end / loop_start (pre-adjusted, or 0xFFFF sentinel)
    mov     cx, [ss:bx + MIX_LOOP_END]
    cmp     cx, 0xFFFF
    je      .no_loop_adj
    mov     dx, [ss:bx + MIX_LOOP_START]
    add     dx, ax
    mov     [L_LOOP_START], dx
    add     cx, ax
.no_loop_adj:
    mov     [L_LOOP_END], cx

    ; Integer increment
    mov     cx, [ss:bx + MIX_ADD_INT]
    mov     [L_ADD_INT], cx

    ; ---- Pre-compute safe threshold for ×4 unrolled inner loops ----
    ; margin = (add_int + 1) × 4 + 1 = max SI advance + 1 for [si+1] reads
    ; threshold = boundary - margin  (if SI < threshold, 4 safe)
    ; Looping:     boundary = loop_end
    ; Non-looping: boundary = smp_end
    inc     cx                          ; add_int + 1
    shl     cx, 1
    shl     cx, 1                       ; CX = (add_int+1)*4
    inc     cx                          ; +1 for safe [si+1] reads (interp)
    cmp     word [L_LOOP_END], 0xFFFF
    je      .thresh_noloop
    mov     ax, [L_LOOP_END]
    jmp     short .thresh_store
.thresh_noloop:
    mov     ax, [L_SMP_END]
.thresh_store:
    sub     ax, cx
    jnc     .thresh_ok
    xor     ax, ax                      ; margin > distance: always careful
.thresh_ok:
    mov     [L_SAFE_THRESH], ax

    ; Register-resident: fractional state
    mov     dl, [ss:bx + MIX_SMP_FRAC]
    mov     dh, [ss:bx + MIX_ADD_FRAC]

    ; Vol table base and sample segment (LAST reads before BX changes)
    push    word [ss:bx + MIX_SMP_SEG]     ; save sample segment
    mov     bx, [ss:bx + MIX_VOL_NEAR]     ; BX = vol table for XLAT

    ; Switch DS to sample data segment
    pop     ds

    ; ES:DI = 16-bit near mix buffer (ES = SS = DGROUP)
    mov     ax, ss
    mov     es, ax
    mov     di, [L_MIX_OFF]

    ; Loop counter
    mov     cx, [L_LENGTH]
    test    cx, cx
    jz      .ch_save

    ; ---- Dispatch: fused final output, write-only, or additive? ----
    mov     ax, [L_STATE_PTR]
    sub     ax, MIX_STATE_SIZE
    cmp     ax, [L_FINAL_PTR]
    jne     .dispatch_generic
    cmp     word [L_FIRST], 1
    je      .do_final_write
    jmp     .do_final_add

.dispatch_generic:
    cmp     word [L_FIRST], 1
    je      .do_write

    cmp     word [L_INTERP], 0
    je      .ma_standard
    cmp     word [L_ADD_INT], 0
    je      .mar_setup

.ma_standard:

; ============================================================
; ADDITIVE INNER LOOPS — ×4 unrolled, self-modifying ADC
; Optional linear interpolation via mul + branchless sign.
;
; No-interp 286: ~33 cyc/sample | Interp 286: ~69 cyc/sample
; ============================================================

    cmp     word [L_LOOP_END], 0xFFFF
    jne     .ma_looping

; ---- Additive non-looping ----
    mov     ax, [L_ADD_INT]
    cmp     word [L_INTERP], 0
    jne     .ma_nl_interp
    PATCH4  anl
    cmp     cx, 4
    jb      .ma_nl_tail

    ALIGN 2
.ma_nl_fast4:
    cmp     si, [L_SAFE_THRESH]
    jae     .ma_nl_tail
    MIX_SAMPLE_ADD_SMC anl_0
    MIX_SAMPLE_ADD_SMC anl_1
    MIX_SAMPLE_ADD_SMC anl_2
    MIX_SAMPLE_ADD_SMC anl_3
    sub     cx, 4
    cmp     cx, 4
    jae     .ma_nl_fast4
    jmp     .ma_nl_tail

.ma_nl_interp:
    PATCH4  anli
    cmp     cx, 4
    jb      .ma_nl_tail
    mov     [L_COUNT], cx
    ALIGN 2
.ma_nl_interp4:
    cmp     si, [L_SAFE_THRESH]
    jae     .ma_nl_interp_done
    MIX_SAMPLE_ADD_INTERP_SMC anli_0
    MIX_SAMPLE_ADD_INTERP_SMC anli_1
    MIX_SAMPLE_ADD_INTERP_SMC anli_2
    MIX_SAMPLE_ADD_INTERP_SMC anli_3
    sub     word [L_COUNT], 4
    cmp     word [L_COUNT], 4
    jae     .ma_nl_interp4
.ma_nl_interp_done:
    mov     cx, [L_COUNT]

.ma_nl_tail:
    test    cx, cx
    jz      .ch_save
    ALIGN 2
.ma_nl_1:
    cmp     si, [L_SMP_END]
    jae     .ch_save
    MIX_SAMPLE_ADD
    loop    .ma_nl_1
    jmp     .ch_save

; ---- Additive looping ----
.ma_looping:
    mov     ax, [L_ADD_INT]
    cmp     word [L_INTERP], 0
    jne     .ma_lp_interp
    PATCH4  alp
    cmp     cx, 4
    jb      .ma_lp_tail

    ALIGN 2
.ma_lp_fast4:
    cmp     si, [L_SAFE_THRESH]
    jae     .ma_lp_tail
    MIX_SAMPLE_ADD_SMC alp_0
    MIX_SAMPLE_ADD_SMC alp_1
    MIX_SAMPLE_ADD_SMC alp_2
    MIX_SAMPLE_ADD_SMC alp_3
    sub     cx, 4
    cmp     cx, 4
    jae     .ma_lp_fast4
    jmp     .ma_lp_tail

.ma_lp_interp:
    PATCH4  alpi
    cmp     cx, 4
    jb      .ma_lp_tail
    mov     [L_COUNT], cx
    ALIGN 2
.ma_lp_interp4:
    cmp     si, [L_SAFE_THRESH]
    jae     .ma_lp_interp_done
    MIX_SAMPLE_ADD_INTERP_SMC alpi_0
    MIX_SAMPLE_ADD_INTERP_SMC alpi_1
    MIX_SAMPLE_ADD_INTERP_SMC alpi_2
    MIX_SAMPLE_ADD_INTERP_SMC alpi_3
    sub     word [L_COUNT], 4
    cmp     word [L_COUNT], 4
    jae     .ma_lp_interp4
.ma_lp_interp_done:
    mov     cx, [L_COUNT]

.ma_lp_tail:
    test    cx, cx
    jz      .ch_save
    ALIGN 2
.ma_lp_1:
    cmp     si, [L_LOOP_END]
    jae     .ma_lp_wrap
    MIX_SAMPLE_ADD
    loop    .ma_lp_1
    jmp     .ch_save

.ma_lp_wrap:
    mov     si, [L_LOOP_START]
    cmp     word [L_INTERP], 0
    jne     .ma_lp_wrap_interp
    cmp     cx, 4
    jae     .ma_lp_fast4
    jmp     .ma_lp_1
.ma_lp_wrap_interp:
    mov     [L_COUNT], cx
    cmp     cx, 4
    jae     .ma_lp_interp4
    jmp     .ma_lp_1

; ---- Interpolated additive recurrence (add_int == 0) ----
.mar_setup:
    mov     ax, [L_LOOP_END]
    cmp     ax, 0xFFFF
    jne     .mar_loop_setup

    mov     ax, [L_SMP_END]
    mov     [cs:.mar_source_end], ax
    dec     ax
    mov     [cs:.mar_source_last], ax
    push    bp
    cmp     si, [cs:.mar_source_end]
    jae     .mar_complete
    cmp     si, [cs:.mar_source_last]
    jae     .mar_nl_nearest
    INTERP_RECURRENCE_INIT_COUNTED mar_nl_init, .smc_mar_step
    jmp     short .mar_nl_sample

    ALIGN 2
.mar_nl_sample:
    mov     ax, bp
    mov     al, ah
    db      0x36
    xlat
    cbw
    add     [es:di], ax
    add     di, 2
    add     dl, dh
    jc      .mar_nl_carry
    db      0x81, 0xC5          ; add bp, imm16
.smc_mar_step: dw 0
    loop    .mar_nl_sample
    jmp     .mar_complete

.mar_nl_carry:
    inc     si
    loop    .mar_nl_more
    jmp     .mar_complete
.mar_nl_more:
    cmp     si, [cs:.mar_source_end]
    jae     .mar_complete
    cmp     si, [cs:.mar_source_last]
    jae     .mar_nl_nearest
    INTERP_RECURRENCE_INIT_COUNTED mar_nl_next, .smc_mar_step
    jmp     .mar_nl_sample

    ALIGN 2
.mar_nl_nearest:
    mov     al, [si]
    db      0x36
    xlat
    cbw
    add     [es:di], ax
    add     di, 2
    add     dl, dh
    jc      .mar_nl_carry
    loop    .mar_nl_nearest
    jmp     .mar_complete

.mar_loop_setup:
    mov     [cs:.mar_source_end], ax
    dec     ax
    mov     [cs:.mar_source_last], ax
    mov     ax, [L_LOOP_START]
    mov     [cs:.mar_loop_start], ax
    push    bp
    cmp     si, [cs:.mar_source_end]
    jb      .mar_lp_in_range
    mov     si, [cs:.mar_loop_start]
.mar_lp_in_range:
    cmp     si, [cs:.mar_source_last]
    jae     .mar_lp_nearest
    INTERP_RECURRENCE_INIT_COUNTED mar_lp_init, .smc_mar_lp_step
    jmp     short .mar_lp_sample

    ALIGN 2
.mar_lp_sample:
    mov     ax, bp
    mov     al, ah
    db      0x36
    xlat
    cbw
    add     [es:di], ax
    add     di, 2
    add     dl, dh
    jc      .mar_lp_carry
    db      0x81, 0xC5          ; add bp, imm16
.smc_mar_lp_step: dw 0
    loop    .mar_lp_sample
    jmp     .mar_complete

.mar_lp_carry:
    inc     si
    loop    .mar_lp_more
    jmp     .mar_complete
.mar_lp_more:
    cmp     si, [cs:.mar_source_end]
    jb      .mar_lp_after_wrap
    mov     si, [cs:.mar_loop_start]
.mar_lp_after_wrap:
    cmp     si, [cs:.mar_source_last]
    jae     .mar_lp_nearest
    INTERP_RECURRENCE_INIT_COUNTED mar_lp_next, .smc_mar_lp_step
    jmp     .mar_lp_sample

    ALIGN 2
.mar_lp_nearest:
    mov     al, [si]
    db      0x36
    xlat
    cbw
    add     [es:di], ax
    add     di, 2
    add     dl, dh
    jc      .mar_lp_carry
    loop    .mar_lp_nearest

.mar_complete:
    pop     bp
    jmp     .ch_save

    ALIGN 2
.mar_source_end: dw 0
.mar_source_last: dw 0
.mar_loop_start: dw 0

; ============================================================
; WRITE-ONLY INNER LOOPS — ×4 unrolled, self-modifying ADC
; Optional linear interpolation.
;
; No-interp 286: ~26 cyc/sample | Interp 286: ~62 cyc/sample
; ============================================================

.do_write:
    mov     word [L_FIRST], 0

    ; With a sub-sample source step, interpolate once per source interval and
    ; advance the signed 8.8 result by recurrence between phase carries.
    cmp     word [L_INTERP], 0
    je      .mw_standard
    cmp     word [L_ADD_INT], 0
    je      .mwr_setup

.mw_standard:

    cmp     word [L_LOOP_END], 0xFFFF
    jne     .mw_looping

; ---- Write non-looping ----
    mov     ax, [L_ADD_INT]
    cmp     word [L_INTERP], 0
    jne     .mw_nl_interp
    PATCH4  wnl
    cmp     cx, 4
    jb      .mw_nl_tail

    ALIGN 2
.mw_nl_fast4:
    cmp     si, [L_SAFE_THRESH]
    jae     .mw_nl_tail
    MIX_SAMPLE_WRITE_SMC wnl_0
    MIX_SAMPLE_WRITE_SMC wnl_1
    MIX_SAMPLE_WRITE_SMC wnl_2
    MIX_SAMPLE_WRITE_SMC wnl_3
    sub     cx, 4
    cmp     cx, 4
    jae     .mw_nl_fast4
    jmp     .mw_nl_tail

.mw_nl_interp:
    PATCH4  wnli
    cmp     cx, 4
    jb      .mw_nl_tail
    mov     [L_COUNT], cx
    ALIGN 2
.mw_nl_interp4:
    cmp     si, [L_SAFE_THRESH]
    jae     .mw_nl_interp_done
    MIX_SAMPLE_WRITE_INTERP_SMC wnli_0
    MIX_SAMPLE_WRITE_INTERP_SMC wnli_1
    MIX_SAMPLE_WRITE_INTERP_SMC wnli_2
    MIX_SAMPLE_WRITE_INTERP_SMC wnli_3
    sub     word [L_COUNT], 4
    cmp     word [L_COUNT], 4
    jae     .mw_nl_interp4
.mw_nl_interp_done:
    mov     cx, [L_COUNT]

.mw_nl_tail:
    test    cx, cx
    jz      .ch_save
    ALIGN 2
.mw_nl_1:
    cmp     si, [L_SMP_END]
    jae     .mw_fill_rest
    MIX_SAMPLE_WRITE
    loop    .mw_nl_1
    jmp     .ch_save

; ---- Write looping ----
.mw_looping:
    mov     ax, [L_ADD_INT]
    cmp     word [L_INTERP], 0
    jne     .mw_lp_interp
    PATCH4  wlp
    cmp     cx, 4
    jb      .mw_lp_tail

    ALIGN 2
.mw_lp_fast4:
    cmp     si, [L_SAFE_THRESH]
    jae     .mw_lp_tail
    MIX_SAMPLE_WRITE_SMC wlp_0
    MIX_SAMPLE_WRITE_SMC wlp_1
    MIX_SAMPLE_WRITE_SMC wlp_2
    MIX_SAMPLE_WRITE_SMC wlp_3
    sub     cx, 4
    cmp     cx, 4
    jae     .mw_lp_fast4
    jmp     .mw_lp_tail

.mw_lp_interp:
    PATCH4  wlpi
    cmp     cx, 4
    jb      .mw_lp_tail
    mov     [L_COUNT], cx
    ALIGN 2
.mw_lp_interp4:
    cmp     si, [L_SAFE_THRESH]
    jae     .mw_lp_interp_done
    MIX_SAMPLE_WRITE_INTERP_SMC wlpi_0
    MIX_SAMPLE_WRITE_INTERP_SMC wlpi_1
    MIX_SAMPLE_WRITE_INTERP_SMC wlpi_2
    MIX_SAMPLE_WRITE_INTERP_SMC wlpi_3
    sub     word [L_COUNT], 4
    cmp     word [L_COUNT], 4
    jae     .mw_lp_interp4
.mw_lp_interp_done:
    mov     cx, [L_COUNT]

.mw_lp_tail:
    test    cx, cx
    jz      .ch_save
    ALIGN 2
.mw_lp_1:
    cmp     si, [L_LOOP_END]
    jae     .mw_lp_wrap
    MIX_SAMPLE_WRITE
    loop    .mw_lp_1
    jmp     .ch_save

.mw_lp_wrap:
    mov     si, [L_LOOP_START]
    cmp     word [L_INTERP], 0
    jne     .mw_lp_wrap_interp
    cmp     cx, 4
    jae     .mw_lp_fast4
    jmp     .mw_lp_1
.mw_lp_wrap_interp:
    mov     [L_COUNT], cx
    cmp     cx, 4
    jae     .mw_lp_interp4
    jmp     .mw_lp_1

; ---- Interpolated write recurrence (add_int == 0) ----
.mwr_setup:
    mov     ax, [L_LOOP_END]
    cmp     ax, 0xFFFF
    jne     .mwr_loop_setup

    mov     ax, [L_SMP_END]
    mov     [cs:.mwr_source_end], ax
    dec     ax
    mov     [cs:.mwr_source_last], ax
    push    bp
    cmp     si, [cs:.mwr_source_end]
    jae     .mwr_nl_fill
    cmp     si, [cs:.mwr_source_last]
    jae     .mwr_nl_nearest
    INTERP_RECURRENCE_INIT_COUNTED mwr_nl_init, .smc_mwr_step
    jmp     short .mwr_nl_sample

    ALIGN 2
.mwr_nl_sample:
    mov     ax, bp
    mov     al, ah
    db      0x36
    xlat
    cbw
    stosw
    add     dl, dh
    jc      .mwr_nl_carry
    db      0x81, 0xC5          ; add bp, imm16
.smc_mwr_step: dw 0
    loop    .mwr_nl_sample
    jmp     .mwr_complete

.mwr_nl_carry:
    inc     si
    loop    .mwr_nl_more
    jmp     .mwr_complete
.mwr_nl_more:
    cmp     si, [cs:.mwr_source_end]
    jae     .mwr_nl_fill
    cmp     si, [cs:.mwr_source_last]
    jae     .mwr_nl_nearest
    INTERP_RECURRENCE_INIT_COUNTED mwr_nl_next, .smc_mwr_step
    jmp     .mwr_nl_sample

    ALIGN 2
.mwr_nl_nearest:
    mov     al, [si]
    db      0x36
    xlat
    cbw
    stosw
    add     dl, dh
    jc      .mwr_nl_carry
    loop    .mwr_nl_nearest
    jmp     .mwr_complete

.mwr_nl_fill:
    xor     ax, ax
    rep     stosw
    jmp     .mwr_complete

.mwr_loop_setup:
    mov     [cs:.mwr_source_end], ax
    dec     ax
    mov     [cs:.mwr_source_last], ax
    mov     ax, [L_LOOP_START]
    mov     [cs:.mwr_loop_start], ax
    push    bp
    cmp     si, [cs:.mwr_source_end]
    jb      .mwr_lp_in_range
    mov     si, [cs:.mwr_loop_start]
.mwr_lp_in_range:
    cmp     si, [cs:.mwr_source_last]
    jae     .mwr_lp_nearest
    INTERP_RECURRENCE_INIT_COUNTED mwr_lp_init, .smc_mwr_lp_step
    jmp     short .mwr_lp_sample

    ALIGN 2
.mwr_lp_sample:
    mov     ax, bp
    mov     al, ah
    db      0x36
    xlat
    cbw
    stosw
    add     dl, dh
    jc      .mwr_lp_carry
    db      0x81, 0xC5          ; add bp, imm16
.smc_mwr_lp_step: dw 0
    loop    .mwr_lp_sample
    jmp     .mwr_complete

.mwr_lp_carry:
    inc     si
    loop    .mwr_lp_more
    jmp     .mwr_complete
.mwr_lp_more:
    cmp     si, [cs:.mwr_source_end]
    jb      .mwr_lp_after_wrap
    mov     si, [cs:.mwr_loop_start]
.mwr_lp_after_wrap:
    cmp     si, [cs:.mwr_source_last]
    jae     .mwr_lp_nearest
    INTERP_RECURRENCE_INIT_COUNTED mwr_lp_next, .smc_mwr_lp_step
    jmp     .mwr_lp_sample

    ALIGN 2
.mwr_lp_nearest:
    mov     al, [si]
    db      0x36
    xlat
    cbw
    stosw
    add     dl, dh
    jc      .mwr_lp_carry
    loop    .mwr_lp_nearest

.mwr_complete:
    pop     bp
    jmp     .ch_save

    ALIGN 2
.mwr_source_end: dw 0
.mwr_source_last: dw 0
.mwr_loop_start: dw 0

; ---- Fill remaining buffer with silence (sample ended) ----
.mw_fill_rest:
    xor     ax, ax
    rep     stosw

; ============================================================
; SAVE STATE + ADVANCE TO NEXT CHANNEL
; ============================================================

.ch_save:
    ; Convert SI back to relative offset
    sub     si, [L_SMP_BASE]

    ; Recover channel state pointer (L_STATE_PTR already advanced)
    mov     bx, [L_STATE_PTR]
    sub     bx, MIX_STATE_SIZE

    ; Write updated position back to struct
    mov     [ss:bx + MIX_SMP_OFS], si
    mov     [ss:bx + MIX_SMP_FRAC], dl

    jmp     .next_ch

; ============================================================
; FINAL ACTIVE CHANNEL — FUSED MONO NEAREST OUTPUT
;
; The scheduler reaches these paths only when DMA is non-NULL and
; interpolation is disabled. The direct path handles one active channel.
; The additive path uses BP as the mix cursor so DS:SI can retain the far
; sample, SS:BX the volume table, and ES:DI the far DMA destination.
; ============================================================

.do_final_write:
    mov     word [L_FIRST], 0
    cmp     word [L_INTERP], 0
    jne     .fwr_setup
    les     di, [L_DMA_OFF]
    mov     ax, [L_ADD_INT]
    cmp     word [L_LOOP_END], 0xFFFF
    jne     .fw_looping

; ---- One active channel, non-looping ----
    PATCH4  fw_nl
    mov     word [cs:.smc_fw_nl_tail], ax
    cmp     cx, 4
    jb      .fw_nl_tail

    ALIGN 2
.fw_nl_fast4:
    cmp     si, [L_SAFE_THRESH]
    jae     .fw_nl_tail
    MIX_SAMPLE_FINAL_WRITE_SMC fw_nl_0
    MIX_SAMPLE_FINAL_WRITE_SMC fw_nl_1
    MIX_SAMPLE_FINAL_WRITE_SMC fw_nl_2
    MIX_SAMPLE_FINAL_WRITE_SMC fw_nl_3
    sub     cx, 4
    cmp     cx, 4
    jae     .fw_nl_fast4

.fw_nl_tail:
    test    cx, cx
    jz      .final_output_save
    ALIGN 2
.fw_nl_1:
    cmp     si, [L_SMP_END]
    jae     .fw_fill_rest
    MIX_SAMPLE_FINAL_WRITE_SMC fw_nl_tail
    loop    .fw_nl_1
    jmp     .final_output_save

.fw_fill_rest:
    mov     al, 0x80
    rep     stosb
    jmp     .final_output_save

; ---- One active channel, looping ----
.fw_looping:
    PATCH4  fw_lp
    mov     word [cs:.smc_fw_lp_tail], ax
    cmp     cx, 4
    jb      .fw_lp_tail

    ALIGN 2
.fw_lp_fast4:
    cmp     si, [L_SAFE_THRESH]
    jae     .fw_lp_tail
    MIX_SAMPLE_FINAL_WRITE_SMC fw_lp_0
    MIX_SAMPLE_FINAL_WRITE_SMC fw_lp_1
    MIX_SAMPLE_FINAL_WRITE_SMC fw_lp_2
    MIX_SAMPLE_FINAL_WRITE_SMC fw_lp_3
    sub     cx, 4
    cmp     cx, 4
    jae     .fw_lp_fast4

.fw_lp_tail:
    test    cx, cx
    jz      .final_output_save
    ALIGN 2
.fw_lp_1:
    cmp     si, [L_LOOP_END]
    jae     .fw_lp_wrap
    MIX_SAMPLE_FINAL_WRITE_SMC fw_lp_tail
    loop    .fw_lp_1
    jmp     .final_output_save

.fw_lp_wrap:
    mov     si, [L_LOOP_START]
    cmp     cx, 4
    jae     .fw_lp_fast4
    jmp     .fw_lp_1

; ---- One active interpolated channel, direct DMA recurrence ----
.fwr_setup:
    les     di, [L_DMA_OFF]
    mov     ax, cx
    add     ax, di
    mov     [cs:.fwr_output_end], ax
    mov     ax, [L_LOOP_END]
    cmp     ax, 0xFFFF
    jne     .fwr_loop_setup

    mov     ax, [L_SMP_END]
    mov     [cs:.fwr_source_end], ax
    dec     ax
    mov     [cs:.fwr_source_last], ax
    push    bp
    cmp     si, [cs:.fwr_source_end]
    jae     .fwr_nl_fill
    cmp     si, [cs:.fwr_source_last]
    jae     .fwr_nl_nearest
    INTERP_RECURRENCE_INIT fwr_nl_init

    ALIGN 2
.fwr_nl_sample:
    mov     al, ch
    db      0x36
    xlat
    xor     al, 0x80
    stosb
    add     dl, dh
    jc      .fwr_nl_carry
    cmp     di, [cs:.fwr_output_end]
    jae     .fwr_complete
    add     cx, bp
    jmp     .fwr_nl_sample

.fwr_nl_carry:
    inc     si
    cmp     di, [cs:.fwr_output_end]
    jae     .fwr_complete
    cmp     si, [cs:.fwr_source_end]
    jae     .fwr_nl_fill
    cmp     si, [cs:.fwr_source_last]
    jae     .fwr_nl_nearest
    INTERP_RECURRENCE_INIT fwr_nl_next
    jmp     .fwr_nl_sample

    ALIGN 2
.fwr_nl_nearest:
    mov     al, [si]
    db      0x36
    xlat
    xor     al, 0x80
    stosb
    add     dl, dh
    jc      .fwr_nl_carry
    cmp     di, [cs:.fwr_output_end]
    jb      .fwr_nl_nearest
    jmp     .fwr_complete

.fwr_nl_fill:
    mov     cx, [cs:.fwr_output_end]
    sub     cx, di
    mov     al, 0x80
    rep     stosb
    jmp     .fwr_complete

.fwr_loop_setup:
    mov     [cs:.fwr_source_end], ax
    dec     ax
    mov     [cs:.fwr_source_last], ax
    mov     ax, [L_LOOP_START]
    mov     [cs:.fwr_loop_start], ax
    push    bp
    cmp     si, [cs:.fwr_source_end]
    jb      .fwr_lp_in_range
    mov     si, [cs:.fwr_loop_start]
.fwr_lp_in_range:
    cmp     si, [cs:.fwr_source_last]
    jae     .fwr_lp_nearest
    INTERP_RECURRENCE_INIT fwr_lp_init

    ALIGN 2
.fwr_lp_sample:
    mov     al, ch
    db      0x36
    xlat
    xor     al, 0x80
    stosb
    add     dl, dh
    jc      .fwr_lp_carry
    cmp     di, [cs:.fwr_output_end]
    jae     .fwr_complete
    add     cx, bp
    jmp     .fwr_lp_sample

.fwr_lp_carry:
    inc     si
    cmp     di, [cs:.fwr_output_end]
    jae     .fwr_complete
    cmp     si, [cs:.fwr_source_end]
    jb      .fwr_lp_after_wrap
    mov     si, [cs:.fwr_loop_start]
.fwr_lp_after_wrap:
    cmp     si, [cs:.fwr_source_last]
    jae     .fwr_lp_nearest
    INTERP_RECURRENCE_INIT fwr_lp_next
    jmp     .fwr_lp_sample

    ALIGN 2
.fwr_lp_nearest:
    mov     al, [si]
    db      0x36
    xlat
    xor     al, 0x80
    stosb
    add     dl, dh
    jc      .fwr_lp_carry
    cmp     di, [cs:.fwr_output_end]
    jb      .fwr_lp_nearest

.fwr_complete:
    pop     bp
    jmp     .final_output_save

    ALIGN 2
.fwr_output_end: dw 0
.fwr_source_end: dw 0
.fwr_source_last: dw 0
.fwr_loop_start: dw 0

.do_final_add:
    cmp     word [L_INTERP], 0
    jne     .far_setup
    cmp     word [L_LOOP_END], 0xFFFF
    jne     .fa_looping_setup

; ---- Final additive channel, non-looping ----
    mov     ax, [L_ADD_INT]
    PATCH4  fa_nl
    mov     word [cs:.smc_fa_nl_tail], ax
    mov     ax, [L_SAFE_THRESH]
    mov     word [cs:.fa_nl_safe], ax
    mov     ax, [L_SMP_END]
    mov     word [cs:.fa_nl_end], ax
    les     di, [L_DMA_OFF]
    mov     ax, [L_MIX_OFF]
    push    bp
    mov     bp, ax
    cmp     cx, 4
    jb      .fa_nl_tail

    ALIGN 2
.fa_nl_fast4:
    db      0x81, 0xFE          ; cmp si, imm16
.fa_nl_safe: dw 0
    jae     .fa_nl_tail
    MIX_SAMPLE_FINAL_ADD_SMC fa_nl_0
    MIX_SAMPLE_FINAL_ADD_SMC fa_nl_1
    MIX_SAMPLE_FINAL_ADD_SMC fa_nl_2
    MIX_SAMPLE_FINAL_ADD_SMC fa_nl_3
    sub     cx, 4
    cmp     cx, 4
    jae     .fa_nl_fast4

.fa_nl_tail:
    test    cx, cx
    jz      .fa_complete
    ALIGN 2
.fa_nl_1:
    db      0x81, 0xFE          ; cmp si, imm16
.fa_nl_end: dw 0
    jae     .fa_convert_rest
    MIX_SAMPLE_FINAL_ADD_SMC fa_nl_tail
    loop    .fa_nl_1
    jmp     .fa_complete

; ---- Final additive channel, looping ----
.fa_looping_setup:
    mov     ax, [L_ADD_INT]
    PATCH4  fa_lp
    mov     word [cs:.smc_fa_lp_tail], ax
    mov     ax, [L_SAFE_THRESH]
    mov     word [cs:.fa_lp_safe], ax
    mov     ax, [L_LOOP_END]
    mov     word [cs:.fa_lp_end], ax
    mov     ax, [L_LOOP_START]
    mov     word [cs:.fa_lp_start], ax
    les     di, [L_DMA_OFF]
    mov     ax, [L_MIX_OFF]
    push    bp
    mov     bp, ax
    cmp     cx, 4
    jb      .fa_lp_tail

    ALIGN 2
.fa_lp_fast4:
    db      0x81, 0xFE          ; cmp si, imm16
.fa_lp_safe: dw 0
    jae     .fa_lp_tail
    MIX_SAMPLE_FINAL_ADD_SMC fa_lp_0
    MIX_SAMPLE_FINAL_ADD_SMC fa_lp_1
    MIX_SAMPLE_FINAL_ADD_SMC fa_lp_2
    MIX_SAMPLE_FINAL_ADD_SMC fa_lp_3
    sub     cx, 4
    cmp     cx, 4
    jae     .fa_lp_fast4

.fa_lp_tail:
    test    cx, cx
    jz      .fa_complete
    ALIGN 2
.fa_lp_1:
    db      0x81, 0xFE          ; cmp si, imm16
.fa_lp_end: dw 0
    jae     .fa_lp_wrap
    MIX_SAMPLE_FINAL_ADD_SMC fa_lp_tail
    loop    .fa_lp_1
    jmp     .fa_complete

.fa_lp_wrap:
    db      0xBE                ; mov si, imm16
.fa_lp_start: dw 0
    cmp     cx, 4
    jae     .fa_lp_fast4
    jmp     .fa_lp_1

; ---- Final additive interpolated channel, fused DMA recurrence ----
.far_setup:
    les     di, [L_DMA_OFF]
    mov     ax, cx
    add     ax, di
    mov     [cs:.far_output_end], ax
    mov     ax, [L_LOOP_END]
    cmp     ax, 0xFFFF
    jne     .far_loop_setup

    mov     ax, [L_SMP_END]
    mov     [cs:.far_source_end], ax
    dec     ax
    mov     [cs:.far_source_last], ax
    mov     byte [cs:.far_is_looping], 0
    mov     ax, [L_MIX_OFF]
    push    bp
    mov     bp, ax
    cmp     si, [cs:.far_source_end]
    jae     .far_nl_convert
    cmp     si, [cs:.far_source_last]
    jae     .far_nl_nearest
    INTERP_RECURRENCE_INIT_SMC far_nl_init
    jmp     .far_sample

.far_nl_carry:
    inc     si
    cmp     di, [cs:.far_output_end]
    jae     .far_complete
    cmp     si, [cs:.far_source_end]
    jae     .far_nl_convert
    cmp     si, [cs:.far_source_last]
    jae     .far_nl_nearest
    INTERP_RECURRENCE_INIT_SMC far_nl_next
    jmp     .far_sample

.far_nl_nearest:
    mov     ch, [si]
    xor     cl, cl
    mov     word [cs:.smc_far_step], 0
    jmp     .far_sample

.far_nl_convert:
    mov     cx, [cs:.far_output_end]
    sub     cx, di
    jmp     .fa_convert_rest

.far_loop_setup:
    mov     [cs:.far_source_end], ax
    dec     ax
    mov     [cs:.far_source_last], ax
    mov     byte [cs:.far_is_looping], 1
    mov     ax, [L_LOOP_START]
    mov     [cs:.far_loop_start], ax
    mov     ax, [L_MIX_OFF]
    push    bp
    mov     bp, ax
    cmp     si, [cs:.far_source_end]
    jb      .far_lp_in_range
    mov     si, [cs:.far_loop_start]
.far_lp_in_range:
    cmp     si, [cs:.far_source_last]
    jae     .far_lp_nearest
    INTERP_RECURRENCE_INIT_SMC far_lp_init
    jmp     short .far_sample

.far_lp_carry:
    inc     si
    cmp     di, [cs:.far_output_end]
    jae     .far_complete
    cmp     si, [cs:.far_source_end]
    jb      .far_lp_after_wrap
    mov     si, [cs:.far_loop_start]
.far_lp_after_wrap:
    cmp     si, [cs:.far_source_last]
    jae     .far_lp_nearest
    INTERP_RECURRENCE_INIT_SMC far_lp_next
    jmp     short .far_sample

.far_lp_nearest:
    mov     ch, [si]
    xor     cl, cl
    mov     word [cs:.smc_far_step], 0

    ALIGN 2
.far_sample:
    mov     al, ch
    db      0x36
    xlat
    cbw
    add     ax, [ss:bp]
    add     ax, 128
    test    ah, ah
    jnz     .far_clip
.far_store:
    stosb
    add     bp, 2
    add     dl, dh
    jc      .far_phase_carry
    cmp     di, [cs:.far_output_end]
    jae     .far_complete
    db      0x81, 0xC1          ; add cx, imm16
.smc_far_step: dw 0
    jmp     .far_sample

.far_phase_carry:
    cmp     byte [cs:.far_is_looping], 0
    jne     .far_lp_carry
    jmp     .far_nl_carry

.far_clip:
    mov     al, 0xFF
    test    ah, 0x80
    jz      .far_store
    xor     al, al
    jmp     .far_store

.far_complete:
    pop     bp
    jmp     .final_output_save

    ALIGN 2
.far_output_end: dw 0
.far_source_end: dw 0
.far_source_last: dw 0
.far_loop_start: dw 0
.far_is_looping: db 0

.fa_complete:
    pop     bp

.final_output_save:
    sub     si, [L_SMP_BASE]
    mov     bx, [L_STATE_PTR]
    sub     bx, MIX_STATE_SIZE
    mov     [ss:bx + MIX_SMP_OFS], si
    mov     [ss:bx + MIX_SMP_FRAC], dl
    jmp     .done_ret

; The final non-looping channel ended before the DMA span. Its contribution
; is zero for the remainder, so reuse the existing converter on prior sums.
.fa_convert_rest:
    mov     ax, bp              ; preserve current near mix cursor
    pop     bp
    sub     si, [L_SMP_BASE]
    mov     bx, [L_STATE_PTR]
    sub     bx, MIX_STATE_SIZE
    mov     [ss:bx + MIX_SMP_OFS], si
    mov     [ss:bx + MIX_SMP_FRAC], dl
    mov     si, ax
    mov     ax, ss
    mov     ds, ax
    cmp     cx, 4
    jb      .conv_tail
    jmp     .conv_fast4

; ============================================================
; ALL CHANNELS DONE — CONVERSION PHASE
; ============================================================

.all_ch_done:
    ; Skip conversion/zero-fill if DMA pointer is NULL (stereo two-pass mode)
    mov     ax, [L_DMA_SEG]
    or      ax, [L_DMA_OFF]
    jz      .done_ret

    ; If no channel was active, zero the DMA buffer directly
    cmp     word [L_FIRST], 0
    jne     .zero_dma

    ; ---- Phase 2: Convert 16-bit near → 8-bit unsigned far DMA ----
    ;   add 128 shifts signed to unsigned; test ah detects overflow.
    ;   ×4 unrolled: ~18.5 cyc/sample on 286 (was ~24).
    ;   Clip handlers out of hot path (clipping is rare).
    ; DS:SI = near mix_buf16,  ES:DI = far DMA buffer
    mov     ax, ss
    mov     ds, ax
    mov     si, [L_MIX_OFF]
    les     di, [L_DMA_OFF]
    mov     cx, [L_LENGTH]
    test    cx, cx
    jz      .done_ret

    cmp     cx, 4
    jb      .conv_tail

; ---- ×4 unrolled conversion (hot path) ----
    ALIGN 2
.conv_fast4:
    lodsw
    add     ax, 128
    test    ah, ah
    jnz     .cc0
.cc0r: stosb

    lodsw
    add     ax, 128
    test    ah, ah
    jnz     .cc1
.cc1r: stosb

    lodsw
    add     ax, 128
    test    ah, ah
    jnz     .cc2
.cc2r: stosb

    lodsw
    add     ax, 128
    test    ah, ah
    jnz     .cc3
.cc3r: stosb

    sub     cx, 4
    cmp     cx, 4
    jae     .conv_fast4

; ---- Conversion tail: ≤3 remaining samples ----
.conv_tail:
    test    cx, cx
    jz      .done_ret
    ALIGN 2
.conv_tail1:
    lodsw
    add     ax, 128
    test    ah, ah
    jnz     .cct
.cctr: stosb
    loop    .conv_tail1
    jmp     short .done_ret

; ---- Clip handlers (cold path, rarely taken) ----
; AH bit 7 set → underflow (AL=0x00), clear → overflow (AL=0xFF)
.cc0:
    mov     al, 0xFF
    test    ah, 0x80
    jz      .cc0r
    xor     al, al
    jmp     .cc0r
.cc1:
    mov     al, 0xFF
    test    ah, 0x80
    jz      .cc1r
    xor     al, al
    jmp     .cc1r
.cc2:
    mov     al, 0xFF
    test    ah, 0x80
    jz      .cc2r
    xor     al, al
    jmp     .cc2r
.cc3:
    mov     al, 0xFF
    test    ah, 0x80
    jz      .cc3r
    xor     al, al
    jmp     .cc3r
.cct:
    mov     al, 0xFF
    test    ah, 0x80
    jz      .cctr
    xor     al, al
    jmp     .cctr

; ---- Zero DMA buffer (no channels were active) ----
.zero_dma:
    les     di, [L_DMA_OFF]
    mov     cx, [L_LENGTH]
    mov     al, 0x80                    ; unsigned silence = 128
    rep     stosb

.done_ret:
    pop     es
    pop     ds
    pop     di
    pop     si
    add     sp, L_FRAME
    pop     bp
    retf

; ---- Fused final-add clip handlers (cold path) ----
    FINAL_CLIP_HANDLER fa_nl_0
    FINAL_CLIP_HANDLER fa_nl_1
    FINAL_CLIP_HANDLER fa_nl_2
    FINAL_CLIP_HANDLER fa_nl_3
    FINAL_CLIP_HANDLER fa_nl_tail
    FINAL_CLIP_HANDLER fa_lp_0
    FINAL_CLIP_HANDLER fa_lp_1
    FINAL_CLIP_HANDLER fa_lp_2
    FINAL_CLIP_HANDLER fa_lp_3
    FINAL_CLIP_HANDLER fa_lp_tail


; ====================================================================
; STEREO INTERLEAVED CONVERSION — mod_stereo_convert_asm
;
; Takes two 16-bit near mix buffers (Left, Right) and interleaves them
; into a far DMA buffer as unsigned 8-bit: [L0, R0, L1, R1, ...]
;
; Clip to [-128,+127] then shift to unsigned via add 128.
; ×4 unrolled: processes 4 sample pairs (8 output bytes) per iteration.
;
; ~35 cyc per sample pair on 286 (~17.5 cyc per output byte).
;
; Parameters (large model far call):
;   [bp+6]  uint8_t __far *dma_buffer  Interleaved stereo output
;   [bp+10] uint16_t       length      Number of MONO samples (pairs)
;   [bp+12] int16_t __near *mix_buf_L  Left channel 16-bit buffer
;   [bp+14] int16_t __near *mix_buf_R  Right channel 16-bit buffer
;
; Register allocation:
;   ES:DI = DMA output (far)
;   DS:SI = mix_buf_L (near, DS=SS)
;   BX    = mix_buf_R pointer
;   CX    = sample count
; ====================================================================

; ---- Stereo conversion macros ----
%macro SCONV_L 1
    lodsw                       ; AX = L[i], SI += 2
    add     ax, 128
    test    ah, ah
    jnz     .scl_%1
.scl_%1r:
    stosb
%endmacro

%macro SCONV_R 1
    mov     ax, [bx]            ; AX = R[i]
    add     bx, 2
    add     ax, 128
    test    ah, ah
    jnz     .scr_%1
.scr_%1r:
    stosb
%endmacro

%macro SCLIP_L 1
.scl_%1:
    mov     al, 0xFF
    test    ah, 0x80
    jz      .scl_%1r
    xor     al, al
    jmp     .scl_%1r
%endmacro

%macro SCLIP_R 1
.scr_%1:
    mov     al, 0xFF
    test    ah, 0x80
    jz      .scr_%1r
    xor     al, al
    jmp     .scr_%1r
%endmacro

mod_stereo_convert_asm_:
_mod_stereo_convert_asm:
    push    bp
    mov     bp, sp
    push    si
    push    di
    push    ds
    push    es

    ; Setup registers
    les     di, [bp+6]          ; ES:DI = far DMA output
    mov     ax, ss
    mov     ds, ax              ; DS = DGROUP (near buffers)
    mov     si, [bp+12]         ; SI = mix_buf_L
    mov     bx, [bp+14]         ; BX = mix_buf_R
    mov     cx, [bp+10]         ; CX = sample count
    test    cx, cx
    jz      .sc_done

    cmp     cx, 4
    jb      .sc_tail

; ---- ×4 unrolled stereo interleave (hot path) ----
    ALIGN 2
.sc_fast4:
    SCONV_L 0
    SCONV_R 0
    SCONV_L 1
    SCONV_R 1
    SCONV_L 2
    SCONV_R 2
    SCONV_L 3
    SCONV_R 3
    sub     cx, 4
    cmp     cx, 4
    jae     .sc_fast4

; ---- Tail: ≤3 remaining sample pairs ----
.sc_tail:
    test    cx, cx
    jz      .sc_done
    ALIGN 2
.sc_tail1:
    SCONV_L t
    SCONV_R t
    loop    .sc_tail1

.sc_done:
    pop     es
    pop     ds
    pop     di
    pop     si
    pop     bp
    retf

; ---- Clip handlers (cold path) ----
    SCLIP_L 0
    SCLIP_R 0
    SCLIP_L 1
    SCLIP_R 1
    SCLIP_L 2
    SCLIP_R 2
    SCLIP_L 3
    SCLIP_R 3
    SCLIP_L t
    SCLIP_R t
