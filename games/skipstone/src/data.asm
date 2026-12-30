; Artwork, one far segment per file. See games/skipstone/art/make_art.py.

%macro ART 2
GLOBAL _%1
SEGMENT %1_DATA PUBLIC ALIGN=16 CLASS=FAR_DATA USE16
_%1: incbin %2
%endmacro

ART art_sky0,    "games/skipstone/data/sky0.bin"
ART art_sky1,    "games/skipstone/data/sky1.bin"
ART art_water,   "games/skipstone/data/water.bin"
ART art_ground,  "games/skipstone/data/ground.bin"
ART art_sprite0, "games/skipstone/data/sprite0.bin"
ART art_sprite1, "games/skipstone/data/sprite1.bin"
ART art_palette, "games/skipstone/data/palette.bin"
