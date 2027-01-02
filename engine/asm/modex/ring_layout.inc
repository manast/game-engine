; Shared by the ring and its optional compile-time strip sources.
; Keep in sync with retro/ring_scroll.h.
RING_STRIDE     equ 84
%ifndef RETRO_RING_MAX_ROWS
%define RETRO_RING_MAX_ROWS 200
%endif
RG_MAX_ROWS     equ RETRO_RING_MAX_ROWS
%if RG_MAX_ROWS < 4 || RG_MAX_ROWS > 252 || (RG_MAX_ROWS % 4)
    %error Invalid ring height
%endif
