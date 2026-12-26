.PHONY: all build test test-ui test-e2e test-all run serve clean typecheck
.PHONY: c c-test c-release c-sanitize c-clean c-rp2350pc programs install help release debug

# The C library and its programs in src/c/ are built with CMake, each kind of build in its own
# folder. The full path: GNU Make 4.3 runs a plain "cmake" itself, without the shell, and then takes
# a folder named cmake on PATH (the Emscripten SDK has one) for the program.
CMAKE ?= $(shell command -v cmake)
# The web library has its package.json, its node_modules and its dist/ in src/web.
NPM ?= npm --prefix src/web
C_JOBS := $(shell nproc 2>/dev/null || echo 4)
C_BUILD_DEBUG = src/c/build
C_BUILD_RELEASE = src/c/build-release
C_BUILD_SANITIZE = src/c/build-sanitize
C_BUILD_RP2350PC = src/c/build-rp2350pc
PREFIX ?= /usr/local

# "make": the web terminal and the RELEASE build of the C programs ndterm and ndtermx
# (src/c/build-release/apps). "make debug" for the debug build (src/c/build/apps).
all: build c-release

release: c-release

debug: c

build:
	$(NPM) run build

run: build
	$(NPM) test

serve: build
	@echo "Starting demo server at http://localhost:3000"
	node src/web/demo/serve.mjs

test:
	$(NPM) test

test-ui:
	$(NPM) run test:ui

test-e2e:
	$(NPM) run test:e2e

test-all:
	$(NPM) run test:all

typecheck:
	$(NPM) run typecheck

clean:
	$(NPM) run clean

# C library: debug build
c:
	$(CMAKE) -S src/c -B $(C_BUILD_DEBUG) -DCMAKE_BUILD_TYPE=Debug
	$(CMAKE) --build $(C_BUILD_DEBUG) -- -j$(C_JOBS)

# C library: debug build and all its tests
c-test: c
	cd $(C_BUILD_DEBUG) && ctest --output-on-failure </dev/null

c-release:
	$(CMAKE) -S src/c -B $(C_BUILD_RELEASE) -DCMAKE_BUILD_TYPE=Release
	$(CMAKE) --build $(C_BUILD_RELEASE) -- -j$(C_JOBS)

# C library with the address and undefined behaviour sanitizers, and all its tests.
# src/c/README.md says which two tests fail in this build, and why.
c-sanitize:
	$(CMAKE) -S src/c -B $(C_BUILD_SANITIZE) -DCMAKE_BUILD_TYPE=Debug -DRT_SANITIZE=ON
	$(CMAKE) --build $(C_BUILD_SANITIZE) -- -j$(C_JOBS)
	cd $(C_BUILD_SANITIZE) && ctest --output-on-failure </dev/null

# Removes only the build folders named above.
c-clean:
	rm -rf $(C_BUILD_DEBUG) $(C_BUILD_RELEASE) $(C_BUILD_SANITIZE) $(C_BUILD_RP2350PC)

# ndtermx for the Olimex RP2350pc: src/c/build-rp2350pc/ndtermx_rp2350pc.uf2. Needs PICO_SDK_PATH at
# the version in src/c/ndtermx-rp2350pc/pico-sdk-version.txt and arm-none-eabi-gcc
# (src/c/ndtermx-rp2350pc/README.md).
# RP2350PC_DEBUG=1 (the default) builds the log, RTT, status lines, and log file and screenshots
# on a USB stick; RP2350PC_DEBUG=0 the clean build without any of it
# (src/c/ndtermx-rp2350pc/README.md).
RP2350PC_DEBUG ?= 1
c-rp2350pc:
	$(CMAKE) -S src/c/ndtermx-rp2350pc -B $(C_BUILD_RP2350PC) -DCMAKE_BUILD_TYPE=Release \
		-DRP2350PC_DEBUG=$(if $(filter 0,$(RP2350PC_DEBUG)),OFF,ON)
	$(CMAKE) --build $(C_BUILD_RP2350PC) -- -j$(C_JOBS)

# The programs ndterm and ndtermx, release build: src/c/build-release/apps (ndtermx where SDL 2 is
# found; CMake says so when it is not). The same build as c-release.
programs: c-release

# Copies the programs of "make programs" to $(PREFIX)/bin; it builds nothing, as nd100x, so that
# "sudo make install" does not leave a build folder owned by root. Only the programs: no
# library, no headers. "make install PREFIX=$$HOME/.local" for a folder of one's own.
install:
	@test -x $(C_BUILD_RELEASE)/apps/ndterm || { echo "Run 'make programs' first"; exit 1; }
	$(CMAKE) --install $(C_BUILD_RELEASE) --component programs --prefix $(PREFIX)

help:
	@echo "RetroTermWeb Makefile Help"
	@echo "-------------------------------------------------------------------------------"
	@echo "Targets:"
	@echo "  all (default) - Web terminal (npm run build) and the C release build with"
	@echo "                  ndterm and ndtermx in src/c/build-release/apps"
	@echo "  release       - C release build only: library, ndterm, ndtermx (src/c/build-release)"
	@echo "  debug         - C debug build only: library, ndterm, ndtermx (src/c/build)"
	@echo "  build         - Web terminal only (npm run build)"
	@echo "  run           - Build the web terminal, then run its tests"
	@echo "  serve         - Build and start the demo server at http://localhost:3000"
	@echo "  test          - Web terminal unit tests (npm test)"
	@echo "  test-ui       - Web terminal UI tests"
	@echo "  test-e2e      - Web terminal end-to-end tests"
	@echo "  test-all      - All web terminal tests"
	@echo "  typecheck     - TypeScript type check"
	@echo "  clean         - Remove the web build (npm run clean)"
	@echo "  c             - C library, ndterm and ndtermx, debug build (src/c/build)"
	@echo "  c-test        - Debug build and all C tests (ctest)"
	@echo "  c-release     - C library, ndterm and ndtermx, release build (src/c/build-release)"
	@echo "  c-sanitize    - C build with address and undefined behaviour sanitizers, and tests"
	@echo "  c-rp2350pc    - ndtermx for the Olimex RP2350pc (src/c/build-rp2350pc/*.uf2; needs PICO_SDK_PATH)"
	@echo "  c-clean       - Remove the C build folders"
	@echo "  programs      - ndterm and ndtermx, release build (src/c/build-release/apps)"
	@echo "  install       - Copy the programs of 'make programs' to PREFIX/bin; builds nothing"
	@echo "                  (PREFIX=/usr/local: sudo make install, or"
	@echo "                   make install PREFIX=\$$HOME/.local)"
	@echo "  help          - Show this help"
	@echo ""
	@echo "Options:"
	@echo "  PREFIX=path   Where install puts the programs (default: /usr/local)"
	@echo "  CMAKE=path    The cmake program (default: the one found on PATH)"
	@echo "  RP2350PC_DEBUG=0  c-rp2350pc without log, RTT, status lines and USB stick files"
