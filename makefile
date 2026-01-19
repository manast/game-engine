!include build/toolchain.mk

MAKECMD = wmake

all: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile all
	$(MAKECMD) -h -f demos/sprite_demo/makefile all
	$(MAKECMD) -h -f demos/scroll_demo/makefile all
	$(MAKECMD) -h -f demos/blit_smoketest/makefile all
	$(MAKECMD) -h -f demos/tile_demo/makefile all
	$(MAKECMD) -h -f demos/font_demo/makefile all
	$(MAKECMD) -h -f demos/benchmark/makefile all

engine: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile all

sprite_demo: .SYMBOLIC
	$(MAKECMD) -h -f demos/sprite_demo/makefile all

scroll_demo: .SYMBOLIC
	$(MAKECMD) -h -f demos/scroll_demo/makefile all

blit_smoketest: .SYMBOLIC
	$(MAKECMD) -h -f demos/blit_smoketest/makefile all

tile_demo: .SYMBOLIC
	$(MAKECMD) -h -f demos/tile_demo/makefile all

font_demo: .SYMBOLIC
	$(MAKECMD) -h -f demos/font_demo/makefile all

benchmark: .SYMBOLIC
	$(MAKECMD) -h -f demos/benchmark/makefile all

modex_demo: .SYMBOLIC
	$(MAKECMD) -h -f demos/modex_demo/makefile all

clean: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile clean
	$(MAKECMD) -h -f demos/sprite_demo/makefile clean
	$(MAKECMD) -h -f demos/scroll_demo/makefile clean
	$(MAKECMD) -h -f demos/blit_smoketest/makefile clean
	$(MAKECMD) -h -f demos/tile_demo/makefile clean
	$(MAKECMD) -h -f demos/font_demo/makefile clean
	$(MAKECMD) -h -f demos/benchmark/makefile clean

ci: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile ci
	$(MAKECMD) -h -f demos/sprite_demo/makefile ci
	$(MAKECMD) -h -f demos/scroll_demo/makefile ci
	$(MAKECMD) -h -f demos/blit_smoketest/makefile ci
	$(MAKECMD) -h -f demos/tile_demo/makefile ci
	$(MAKECMD) -h -f demos/font_demo/makefile ci
	$(MAKECMD) -h -f demos/benchmark/makefile ci
