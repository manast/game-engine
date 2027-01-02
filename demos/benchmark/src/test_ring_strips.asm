; Same picture, two different compile-time layouts. Mixed RAM rows are
; deliberately out of order. See prepare_strips() in test_ring_scroll.c.
%include "ring_strips.inc"
RETRO_RING_STRIPS cached, 108
RETRO_RING_STRIPS mixed, 108, 107, 3, 80, 11
