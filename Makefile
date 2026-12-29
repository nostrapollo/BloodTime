SHELL := /bin/bash
.DELETE_ON_ERROR:
ARM := --target=thumbv7em-none-eabihf -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
EXPORTS := meeting_minutes
LLVM_CONFIG ?= llvm-config
LLVM = $(shell $(LLVM_CONFIG) --cxxflags --ldflags --libs --system-libs)

.PHONY: all test clean check inspect FORCE
all: build/watch.o

build:
	mkdir -p $@

# Recheck the compiler paths and versions even when reusing a build directory.
# Only advance the timestamp when the toolchain actually changes.
build/toolchain: FORCE | build
	@compiler/toolchain "$(LLVM_CONFIG)" > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@

build/bloodtime: compiler/port.cpp Makefile build/toolchain | build
	$(CXX) $< $(LLVM) -o $@

build/watch.bc: Makefile workspace.blood firmware $(wildcard firmware/*.blood) compiler/capture-lto build/toolchain | build
	rm -f build/watch.wasm $@
	cd firmware && PINETIME_BC="$(abspath $@)" BLOOD_WASM_LD="$(abspath compiler/capture-lto)" \
	    blood build watch --offline --target wasm32-unknown-unknown --emit cdylib \
	        --lto full --opt z -o "$(abspath build/watch.wasm)"
	test -s $@

build/watch.o: build/watch.bc build/bloodtime
	build/bloodtime $< $@ $(EXPORTS)
	llvm-nm --undefined-only $@ > build/undefined.txt
	test ! -s build/undefined.txt || { cat build/undefined.txt; exit 1; }

build/caller.o: tests/caller.cpp Makefile include/watch.h build/toolchain | build
	clang++ $(ARM) -Oz -ffreestanding -fno-exceptions -fno-rtti -fno-optimize-sibling-calls -Iinclude -c $< -o $@

build/test.elf: build/watch.o build/caller.o tests/link.ld
	ld.lld -T tests/link.ld --no-undefined --gc-sections $(filter %.o,$^) -o $@

check:
	blood check && blood lint && blood test

inspect: build/watch.o
	readelf -A $< > build/attributes.txt
	grep -F 'Tag_CPU_arch: v7E-M' build/attributes.txt
	grep -F 'Tag_THUMB_ISA_use: Thumb-2' build/attributes.txt
	grep -F 'Tag_ABI_VFP_args: VFP registers' build/attributes.txt
	llvm-objdump -d $<

test: check build/test.elf inspect test-face
	python3 tests/emulate.py build/test.elf --random 2048
	python3 tests/reject.py build/bloodtime

clean:
	rm -rf build

# Native simulator. No cross-compilation toolchain needed for these targets.
FACE_SRC := workspace.blood $(wildcard face/*.blood firmware/*.blood)
FACE_LIBS := -lm -lpthread -ldl
SDL_FLAGS ?= $(shell sdl2-config --cflags --libs)

.PHONY: sim test-face test-sim
build/libface.a: $(FACE_SRC) Makefile | build
	blood --version | grep -F 'blood 0.0.26 '
	blood build face --offline --emit staticlib --emit-header build/face-generated.h -o $@

build/face-test: tests/face.c include/face.h build/libface.a
	$(CC) -std=c11 -Wall -Wextra -Iinclude -Ibuild $< build/libface.a $(FACE_LIBS) -o $@

build/simulator: simulator/main.c include/face.h build/libface.a
	$(CC) -std=c11 -Wall -Wextra -Iinclude $< build/libface.a $(SDL_FLAGS) $(FACE_LIBS) -o $@

sim: build/simulator
	$<

test-face: build/face-test
	$<

test-sim: build/simulator
	SDL_VIDEODRIVER=dummy $< --once
