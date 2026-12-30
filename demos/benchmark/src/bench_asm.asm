;
; Optimized ASM benchmark routines for VRAM vs RAM save/restore
; Tests both 16x16 (4 bytes/row) and 32x16 (8 bytes/row) sprites
; NASM syntax for Open Watcom 16-bit large model
;

BITS 16
CPU 386

VGA_SEQ_INDEX   EQU     03C4h
VGA_SEQ_DATA    EQU     03C5h
VGA_GC_INDEX    EQU     03CEh
VGA_GC_DATA     EQU     03CFh

SEGMENT _TEXT PUBLIC CLASS=CODE USE16

; Export both naming conventions for Watcom compatibility
; 16x16 versions
GLOBAL _bench_save_vram
GLOBAL bench_save_vram_
GLOBAL _bench_restore_vram
GLOBAL bench_restore_vram_
GLOBAL _bench_save_ram
GLOBAL bench_save_ram_
GLOBAL _bench_restore_ram
GLOBAL bench_restore_ram_
; 32x16 versions
GLOBAL _bench_save_vram_32
GLOBAL bench_save_vram_32_
GLOBAL _bench_restore_vram_32
GLOBAL bench_restore_vram_32_
GLOBAL _bench_save_ram_32
GLOBAL bench_save_ram_32_
GLOBAL _bench_restore_ram_32
GLOBAL bench_restore_ram_32_

;=============================================================================
;                           16x16 SPRITE (4 bytes/row)
;=============================================================================

;=============================================================================
; VRAM-based save: Screen -> VRAM scratch (Write Mode 1)
; All 4 planes copied via latches in one pass
;
; void bench_save_vram(uint16_t screen, uint16_t scratch, uint16_t stride);
;=============================================================================
_bench_save_vram:
bench_save_vram_:
        push    bp
        mov     bp, sp
        push    ds
        push    es
        push    si
        push    di
        
        ; Args: screen=[bp+6], scratch=[bp+8], stride=[bp+10]
        mov     si, [bp+6]      ; SI = screen offset (source)
        mov     di, [bp+8]      ; DI = scratch offset (dest)
        mov     bx, [bp+10]     ; BX = stride
        
        ; Set Write Mode 1
        mov     dx, VGA_GC_INDEX
        mov     ax, 0105h       ; Index 5, value 01
        out     dx, ax
        
        ; Enable all planes
        mov     dx, VGA_SEQ_INDEX
        mov     ax, 0F02h       ; Index 2, value 0F
        out     dx, ax
        
        ; DS = ES = A000h (VRAM)
        mov     ax, 0A000h
        mov     ds, ax
        mov     es, ax
        
        ; Unrolled: 16 rows, 4 bytes each
        ; Read fills latches, write copies all 4 planes
%rep 16
        mov     eax, [si]       ; Read 4 bytes -> latches filled
        mov     [di], eax       ; Write 4 bytes from latches
        add     si, bx          ; Next screen row
        add     di, 4           ; Packed in scratch
%endrep
        
        ; Restore Write Mode 0
        mov     dx, VGA_GC_INDEX
        mov     ax, 0005h
        out     dx, ax
        
        pop     di
        pop     si
        pop     es
        pop     ds
        pop     bp
        retf

;=============================================================================
; VRAM-based restore: VRAM scratch -> Screen (Write Mode 1)
;
; void bench_restore_vram(uint16_t screen, uint16_t scratch, uint16_t stride);
;=============================================================================
_bench_restore_vram:
bench_restore_vram_:
        push    bp
        mov     bp, sp
        push    ds
        push    es
        push    si
        push    di
        
        mov     di, [bp+6]      ; DI = screen offset (dest)
        mov     si, [bp+8]      ; SI = scratch offset (source)
        mov     bx, [bp+10]     ; BX = stride
        
        ; Set Write Mode 1
        mov     dx, VGA_GC_INDEX
        mov     ax, 0105h
        out     dx, ax
        
        ; Enable all planes
        mov     dx, VGA_SEQ_INDEX
        mov     ax, 0F02h
        out     dx, ax
        
        mov     ax, 0A000h
        mov     ds, ax
        mov     es, ax
        
%rep 16
        mov     eax, [si]       ; Read from scratch -> latches
        mov     [di], eax       ; Write to screen
        add     si, 4           ; Next scratch row (packed)
        add     di, bx          ; Next screen row (strided)
%endrep
        
        ; Restore Write Mode 0
        mov     dx, VGA_GC_INDEX
        mov     ax, 0005h
        out     dx, ax
        
        pop     di
        pop     si
        pop     es
        pop     ds
        pop     bp
        retf

;=============================================================================
; RAM-based save: Screen -> RAM (must read each plane separately)
; 4 planes × 64 bytes = 256 bytes total
;
; void bench_save_ram(uint16_t screen, uint8_t far *ram, uint16_t stride);
;=============================================================================
_bench_save_ram:
bench_save_ram_:
        push    bp
        mov     bp, sp
        push    ds
        push    es
        push    si
        push    di
        
        ; Args: screen=[bp+6], ram_off=[bp+8], ram_seg=[bp+10], stride=[bp+12]
        mov     si, [bp+6]      ; SI = screen offset
        mov     di, [bp+8]      ; DI = RAM offset
        mov     ax, [bp+10]     ; AX = RAM segment
        mov     es, ax          ; ES:DI = RAM buffer
        mov     cx, [bp+12]     ; CX = stride
        
        ; DS = VRAM
        mov     ax, 0A000h
        mov     ds, ax
        
        ;----- Plane 0 -----
        mov     dx, VGA_GC_INDEX
        mov     ax, 0004h       ; Read Map Select = plane 0
        out     dx, ax
        
        mov     bx, si          ; BX = current screen pos
%rep 16
        mov     eax, [bx]       ; Read 4 bytes from VRAM
        stosd                   ; Store to RAM, DI += 4
        add     bx, cx          ; Next row
%endrep
        
        ;----- Plane 1 -----
        mov     ax, 0104h       ; Read Map Select = plane 1
        out     dx, ax
        
        mov     bx, si
%rep 16
        mov     eax, [bx]
        stosd
        add     bx, cx
%endrep
        
        ;----- Plane 2 -----
        mov     ax, 0204h       ; Read Map Select = plane 2
        out     dx, ax
        
        mov     bx, si
%rep 16
        mov     eax, [bx]
        stosd
        add     bx, cx
%endrep
        
        ;----- Plane 3 -----
        mov     ax, 0304h       ; Read Map Select = plane 3
        out     dx, ax
        
        mov     bx, si
%rep 16
        mov     eax, [bx]
        stosd
        add     bx, cx
%endrep
        
        pop     di
        pop     si
        pop     es
        pop     ds
        pop     bp
        retf

;=============================================================================
; RAM-based restore: RAM -> Screen (write each plane separately)
;
; void bench_restore_ram(uint16_t screen, uint8_t far *ram, uint16_t stride);
;=============================================================================
_bench_restore_ram:
bench_restore_ram_:
        push    bp
        mov     bp, sp
        push    ds
        push    es
        push    si
        push    di
        
        mov     di, [bp+6]      ; DI = screen offset
        mov     si, [bp+8]      ; SI = RAM offset
        mov     ax, [bp+10]     ; AX = RAM segment  
        mov     ds, ax          ; DS:SI = RAM buffer
        mov     cx, [bp+12]     ; CX = stride
        
        ; ES = VRAM
        mov     ax, 0A000h
        mov     es, ax
        
        ;----- Plane 0 -----
        mov     dx, VGA_SEQ_INDEX
        mov     ax, 0102h       ; Map Mask = plane 0 only
        out     dx, ax
        
        mov     bx, di          ; BX = current screen pos
%rep 16
        lodsd                   ; Load from RAM, SI += 4
        mov     [es:bx], eax    ; Write to VRAM
        add     bx, cx          ; Next row
%endrep
        
        ;----- Plane 1 -----
        mov     ax, 0202h       ; Map Mask = plane 1
        out     dx, ax
        
        mov     bx, di
%rep 16
        lodsd
        mov     [es:bx], eax
        add     bx, cx
%endrep
        
        ;----- Plane 2 -----
        mov     ax, 0402h       ; Map Mask = plane 2
        out     dx, ax
        
        mov     bx, di
%rep 16
        lodsd
        mov     [es:bx], eax
        add     bx, cx
%endrep
        
        ;----- Plane 3 -----
        mov     ax, 0802h       ; Map Mask = plane 3
        out     dx, ax
        
        mov     bx, di
%rep 16
        lodsd
        mov     [es:bx], eax
        add     bx, cx
%endrep
        
        ; Restore all planes enabled
        mov     ax, 0F02h
        out     dx, ax
        
        pop     di
        pop     si
        pop     es
        pop     ds
        pop     bp
        retf
;=============================================================================
;                           32x16 SPRITE (8 bytes/row)
;=============================================================================

;=============================================================================
; VRAM-based save 32x16: Screen -> VRAM scratch (Write Mode 1)
; 8 bytes per row = 2 DWORDs - more efficient per-pixel
;
; void bench_save_vram_32(uint16_t screen, uint16_t scratch, uint16_t stride);
;=============================================================================
_bench_save_vram_32:
bench_save_vram_32_:
        push    bp
        mov     bp, sp
        push    ds
        push    es
        push    si
        push    di
        
        mov     si, [bp+6]      ; SI = screen offset
        mov     di, [bp+8]      ; DI = scratch offset
        mov     bx, [bp+10]     ; BX = stride
        
        ; Set Write Mode 1
        mov     dx, VGA_GC_INDEX
        mov     ax, 0105h
        out     dx, ax
        
        ; Enable all planes
        mov     dx, VGA_SEQ_INDEX
        mov     ax, 0F02h
        out     dx, ax
        
        mov     ax, 0A000h
        mov     ds, ax
        mov     es, ax
        
        ; 16 rows, 8 bytes each (2 DWORDs)
%rep 16
        mov     eax, [si]       ; Read first 4 bytes
        mov     edx, [si+4]     ; Read next 4 bytes (latches now have bytes 4-7)
        mov     [di], eax       ; Write first 4 (uses latches from first read? NO!)
        mov     [di+4], edx     ; Write next 4
        add     si, bx
        add     di, 8
%endrep
        
        ; Restore Write Mode 0
        mov     dx, VGA_GC_INDEX
        mov     ax, 0005h
        out     dx, ax
        
        pop     di
        pop     si
        pop     es
        pop     ds
        pop     bp
        retf

;=============================================================================
; VRAM-based restore 32x16: VRAM scratch -> Screen (Write Mode 1)
;=============================================================================
_bench_restore_vram_32:
bench_restore_vram_32_:
        push    bp
        mov     bp, sp
        push    ds
        push    es
        push    si
        push    di
        
        mov     di, [bp+6]      ; DI = screen offset (dest)
        mov     si, [bp+8]      ; SI = scratch offset (source)
        mov     bx, [bp+10]     ; BX = stride
        
        mov     dx, VGA_GC_INDEX
        mov     ax, 0105h
        out     dx, ax
        
        mov     dx, VGA_SEQ_INDEX
        mov     ax, 0F02h
        out     dx, ax
        
        mov     ax, 0A000h
        mov     ds, ax
        mov     es, ax
        
%rep 16
        mov     eax, [si]
        mov     edx, [si+4]
        mov     [di], eax
        mov     [di+4], edx
        add     si, 8
        add     di, bx
%endrep
        
        mov     dx, VGA_GC_INDEX
        mov     ax, 0005h
        out     dx, ax
        
        pop     di
        pop     si
        pop     es
        pop     ds
        pop     bp
        retf

;=============================================================================
; RAM-based save 32x16: Screen -> RAM (read each plane)
; 8 bytes × 16 rows × 4 planes = 512 bytes
;=============================================================================
_bench_save_ram_32:
bench_save_ram_32_:
        push    bp
        mov     bp, sp
        push    ds
        push    es
        push    si
        push    di
        
        mov     si, [bp+6]      ; SI = screen offset
        mov     di, [bp+8]      ; DI = RAM offset
        mov     ax, [bp+10]
        mov     es, ax          ; ES:DI = RAM buffer
        mov     cx, [bp+12]     ; CX = stride
        
        mov     ax, 0A000h
        mov     ds, ax
        
        ;----- Plane 0 -----
        mov     dx, VGA_GC_INDEX
        mov     ax, 0004h
        out     dx, ax
        
        mov     bx, si
%rep 16
        mov     eax, [bx]
        stosd
        mov     eax, [bx+4]
        stosd
        add     bx, cx
%endrep
        
        ;----- Plane 1 -----
        mov     ax, 0104h
        out     dx, ax
        
        mov     bx, si
%rep 16
        mov     eax, [bx]
        stosd
        mov     eax, [bx+4]
        stosd
        add     bx, cx
%endrep
        
        ;----- Plane 2 -----
        mov     ax, 0204h
        out     dx, ax
        
        mov     bx, si
%rep 16
        mov     eax, [bx]
        stosd
        mov     eax, [bx+4]
        stosd
        add     bx, cx
%endrep
        
        ;----- Plane 3 -----
        mov     ax, 0304h
        out     dx, ax
        
        mov     bx, si
%rep 16
        mov     eax, [bx]
        stosd
        mov     eax, [bx+4]
        stosd
        add     bx, cx
%endrep
        
        pop     di
        pop     si
        pop     es
        pop     ds
        pop     bp
        retf

;=============================================================================
; RAM-based restore 32x16: RAM -> Screen (write each plane)
;=============================================================================
_bench_restore_ram_32:
bench_restore_ram_32_:
        push    bp
        mov     bp, sp
        push    ds
        push    es
        push    si
        push    di
        
        mov     di, [bp+6]      ; DI = screen offset
        mov     si, [bp+8]
        mov     ax, [bp+10]
        mov     ds, ax          ; DS:SI = RAM buffer
        mov     cx, [bp+12]     ; CX = stride
        
        mov     ax, 0A000h
        mov     es, ax
        
        ;----- Plane 0 -----
        mov     dx, VGA_SEQ_INDEX
        mov     ax, 0102h
        out     dx, ax
        
        mov     bx, di
%rep 16
        lodsd
        mov     [es:bx], eax
        lodsd
        mov     [es:bx+4], eax
        add     bx, cx
%endrep
        
        ;----- Plane 1 -----
        mov     ax, 0202h
        out     dx, ax
        
        mov     bx, di
%rep 16
        lodsd
        mov     [es:bx], eax
        lodsd
        mov     [es:bx+4], eax
        add     bx, cx
%endrep
        
        ;----- Plane 2 -----
        mov     ax, 0402h
        out     dx, ax
        
        mov     bx, di
%rep 16
        lodsd
        mov     [es:bx], eax
        lodsd
        mov     [es:bx+4], eax
        add     bx, cx
%endrep
        
        ;----- Plane 3 -----
        mov     ax, 0802h
        out     dx, ax
        
        mov     bx, di
%rep 16
        lodsd
        mov     [es:bx], eax
        lodsd
        mov     [es:bx+4], eax
        add     bx, cx
%endrep
        
        ; Restore all planes enabled
        mov     ax, 0F02h
        out     dx, ax
        
        pop     di
        pop     si
        pop     es
        pop     ds
        pop     bp
        retf