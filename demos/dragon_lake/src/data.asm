; Artwork, one far segment per file. See tools/make_dragon_lake_art.py.

%macro ART 2
GLOBAL _%1
SEGMENT %1_DATA PUBLIC ALIGN=16 CLASS=FAR_DATA USE16
_%1: incbin %2
%endmacro

ART art_sky0,    "demos/dragon_lake/data/sky0.bin"
ART art_sky1,    "demos/dragon_lake/data/sky1.bin"
ART art_water,   "demos/dragon_lake/data/water.bin"
ART art_ground,  "demos/dragon_lake/data/ground.bin"
ART art_sprite0, "demos/dragon_lake/data/sprite0.bin"
ART art_sprite1, "demos/dragon_lake/data/sprite1.bin"
ART art_palette, "demos/dragon_lake/data/palette.bin"
