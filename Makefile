# cc-tex: plain Makefile, no dependencies beyond the Xcode command line tools.
#   make              native build            -> ./cctex
#   make universal    arm64 + x86_64 build    -> ./cctex
#   make install      copy to $(PREFIX)/bin   (default PREFIX=$HOME/.local)
#   make dist         universal tarball for a GitHub release
CXX      ?= c++
PREFIX   ?= $(HOME)/.local
CXXFLAGS ?= -O2
FLAGS     = -std=c++17 -Wall -Wextra -fno-exceptions -fno-rtti -fvisibility=hidden -flto \
            -mmacosx-version-min=11.0 $(CXXFLAGS)
LIBS      = -lz -Wl,-dead_strip
SRC       = src/main.cc src/tui.cc src/layout.cc src/formula.cc src/transcript.cc src/raster.cc src/util.cc
HDR       = src/cctex.h src/width.inc

cctex: $(SRC) $(HDR)
	$(CXX) $(FLAGS) $(ARCHS) $(SRC) -o $@ $(LIBS)
	strip $@

universal:
	$(MAKE) -B cctex ARCHS="-arch arm64 -arch x86_64"

install: cctex
	mkdir -p $(PREFIX)/bin
	install -m 755 cctex $(PREFIX)/bin/cctex

dist: universal
	tar czf cctex-macos-universal.tar.gz cctex

clean:
	rm -f cctex cctex-macos-universal.tar.gz

.PHONY: universal install dist clean
