# cc-tex: plain Makefile, no dependencies beyond a C++17 compiler and zlib.
#   make              native build            -> ./cctex
#   make universal    macOS arm64 + x86_64    -> ./cctex
#   make static       Linux, fully static (e.g. on Alpine/musl) -> ./cctex
#   make install      copy to $(PREFIX)/bin   (default PREFIX=$HOME/.local)
#   make dist         release tarball for this platform
CXX      ?= c++
PREFIX   ?= $(HOME)/.local
CXXFLAGS ?= -O2
OS       := $(shell uname -s)
ARCH     := $(shell uname -m)
SRC       = src/main.cc src/tui.cc src/layout.cc src/formula.cc src/transcript.cc src/raster.cc src/util.cc
HDR       = src/cctex.h src/width.inc

ifeq ($(OS),Darwin)
FLAGS     = -std=c++17 -Wall -Wextra -fno-exceptions -fno-rtti -fvisibility=hidden -flto \
            -mmacosx-version-min=11.0 $(CXXFLAGS)
LIBS      = -lz -Wl,-dead_strip
DIST      = cctex-macos-universal.tar.gz
else
FLAGS     = -std=c++17 -Wall -Wextra -fno-exceptions -fno-rtti -fvisibility=hidden -flto \
            -ffunction-sections -fdata-sections -pthread $(CXXFLAGS)
LIBS      = -lz -Wl,--gc-sections $(LDFLAGS)
DIST      = cctex-linux-$(ARCH).tar.gz
endif

cctex: $(SRC) $(HDR)
	$(CXX) $(FLAGS) $(ARCHS) $(SRC) -o $@ $(LIBS)
	strip $@

universal:
	$(MAKE) -B cctex ARCHS="-arch arm64 -arch x86_64"

static:
	$(MAKE) -B cctex LDFLAGS="-static"

install: cctex
	mkdir -p $(PREFIX)/bin
	install -m 755 cctex $(PREFIX)/bin/cctex

ifeq ($(OS),Darwin)
dist: universal
else
dist: static
endif
	tar czf $(DIST) cctex

clean:
	rm -f cctex cctex-*.tar.gz

.PHONY: universal static install dist clean
