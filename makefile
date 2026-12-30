!include build/toolchain.mk

MAKECMD = wmake

all: .SYMBOLIC engine modex_demo starter_game dragon_lake benchmark

engine: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile all

modex_demo: .SYMBOLIC engine
	$(MAKECMD) -h -f demos/modex_demo/makefile demos

dragon_lake: .SYMBOLIC engine
	$(MAKECMD) -h -f demos/dragon_lake/makefile all

starter_game: .SYMBOLIC engine
	$(MAKECMD) -h -f demos/starter_game/makefile all

benchmark: .SYMBOLIC engine
	$(MAKECMD) -h -f demos/benchmark/makefile all

clean: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile clean
	$(MAKECMD) -h -f demos/modex_demo/makefile clean
	$(MAKECMD) -h -f demos/starter_game/makefile clean
	$(MAKECMD) -h -f demos/dragon_lake/makefile clean
	$(MAKECMD) -h -f demos/benchmark/makefile clean

ci: .SYMBOLIC all
