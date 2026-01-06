!include build/toolchain.mk

MAKECMD = wmake

all: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile all
	$(MAKECMD) -h -f demos/sprite_demo/makefile all
	$(MAKECMD) -h -f demos/scroll_demo/makefile all
	$(MAKECMD) -h -f demos/blit_smoketest/makefile all

engine: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile all

sprite_demo: .SYMBOLIC
	$(MAKECMD) -h -f demos/sprite_demo/makefile all

scroll_demo: .SYMBOLIC
	$(MAKECMD) -h -f demos/scroll_demo/makefile all

blit_smoketest: .SYMBOLIC
	$(MAKECMD) -h -f demos/blit_smoketest/makefile all

clean: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile clean
	$(MAKECMD) -h -f demos/sprite_demo/makefile clean
	$(MAKECMD) -h -f demos/scroll_demo/makefile clean
	$(MAKECMD) -h -f demos/blit_smoketest/makefile clean

ci: .SYMBOLIC
	$(MAKECMD) -h -f engine/makefile ci
	$(MAKECMD) -h -f demos/sprite_demo/makefile ci
	$(MAKECMD) -h -f demos/scroll_demo/makefile ci
	$(MAKECMD) -h -f demos/blit_smoketest/makefile ci
