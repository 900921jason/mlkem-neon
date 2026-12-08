# Build the untouched reference (ref/) and the optimised copy (opt/) with the
# same compiler and flags, then compare.  Run inside the Docker image:
#   docker build -t mlkem-neon . && docker run --rm -v "$PWD":/work mlkem-neon make all
CC      := gcc
CFLAGS  ?= -O3 -march=armv8.2-a -fomit-frame-pointer -Wall -Wextra -DKYBER_K=3
SRC      = kem.c indcpa.c polyvec.c poly.c ntt.c cbd.c reduce.c verify.c fips202.c symmetric-shake.c randombytes.c
IMPLS    = ref opt

.PHONY: all test speed clean
all: test speed

.PHONY: ct
ct:
	@sh bench/ct.sh

build/%/speed: bench/speed.c $(wildcard ref/*.[ch] opt/*.[ch])
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$* $(addprefix $*/,$(SRC)) $(wildcard $*/*.S) bench/speed.c -o $@

build/%/test: bench/test.c $(wildcard ref/*.[ch] opt/*.[ch])
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -g -I$* $(addprefix $*/,$(SRC)) $(wildcard $*/*.S) bench/test.c -o $@

test: $(IMPLS:%=build/%/test)
	./build/ref/test > build/ref.txt
	./build/opt/test > build/opt.txt
	@cat build/opt.txt
	@diff build/ref.txt build/opt.txt && echo "PASS: opt/ matches ref/ bit for bit"

speed: $(IMPLS:%=build/%/speed)
	@sh bench/speed.sh

clean:
	rm -rf build

# Instruction-level profile of keygen+encaps+decaps (callgrind counts
# instructions, so it is deterministic and unaffected by machine noise).
build/%/profile: bench/profile.c $(wildcard ref/*.[ch] opt/*.[ch])
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -g -fno-inline -I$* $(addprefix $*/,$(SRC)) $(wildcard $*/*.S) bench/profile.c -o $@

profile-%: build/%/profile
	valgrind --tool=callgrind --callgrind-out-file=build/$*.callgrind ./build/$*/profile 2>/dev/null
	callgrind_annotate --inclusive=no build/$*.callgrind 2>/dev/null | sed -n '1,40p' | grep -E 'Ir|\(' | head -20
