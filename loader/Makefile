# Test programs for the Mach-O loader alone. Needs clang, lld and python3, on
# any Linux host.

ARCHS   = i386 x86_64 aarch64
OUT     = out
M32     =
CFLAGS  = -O1 -Wall -ffreestanding -fno-stack-protector -nostdlib -static
LDFLAGS = -fuse-ld=lld -Wl,-z,max-page-size=0x4000,-z,separate-code,--build-id=none

FLAGS_i386    = -fno-pic -Wl,--image-base=0x1000000
FLAGS_x86_64  = -fpie -Wl,--image-base=0x100000000
FLAGS_aarch64 = -fno-pic -Wl,--image-base=0x100000000

MACHO = $(ARCHS:%=$(OUT)/args-%)

# Programs that ask for a dynamic linker, and a tiny one: see dyld.c. The
# dyn-moved ones take the place of dyld. The -darwin ones use the system calls
# of Darwin.
DYN_i386    = i386-linux-gnu -Wl,--image-base=0x1004000
DYN_x86_64  = x86_64-linux-gnu -Wl,--image-base=0x100004000
DYN_moved-i386   = i386-linux-gnu -Wl,--image-base=0x8fe04000
DYN_moved-x86_64 = x86_64-linux-gnu -Wl,--image-base=0x7fff5fc04000
DYLD_i386   = i386-linux-gnu -Wl,--image-base=0x8fe00000 -DDYLD_BASE=0x8fe00000
DYLD_x86_64 = x86_64-linux-gnu -Wl,--image-base=0x7fff5fc00000 \
	-DDYLD_BASE=0x7fff5fc00000

DYN_NAMES = i386 x86_64 moved-i386 moved-x86_64
DYN       = $(DYN_NAMES:%=$(OUT)/dyn-%) $(DYN_NAMES:%=$(OUT)/dyn-%-darwin) \
	$(OUT)/dyld $(OUT)/dyld-darwin $(OUT)/dyld-i386 \
	$(OUT)/dyld-i386-darwin

all: $(MACHO) $(DYN) $(OUT)/args-fat $(OUT)/args-fat-i386 $(OUT)/run

$(OUT)/args-%.elf: args.c sys.h | $(OUT)
	clang -target $*-linux-gnu $(CFLAGS) $(FLAGS_$*) $(LDFLAGS) $< -o $@

$(OUT)/args-%: $(OUT)/args-%.elf elf2macho.py
	python3 elf2macho.py $< $@
	chmod +x $@

$(OUT)/dyn-%-darwin: args.c sys.h elf2macho.py | $(OUT)
	clang -target $(DYN_$*) $(CFLAGS) -fpie -DDARWIN $(LDFLAGS) $< -o $@.elf
	python3 elf2macho.py --dyld /usr/lib/dyld $@.elf $@
	chmod +x $@

$(OUT)/dyn-%: args.c sys.h elf2macho.py | $(OUT)
	clang -target $(DYN_$*) $(CFLAGS) -fpie $(LDFLAGS) $< -o $@.elf
	python3 elf2macho.py --dyld /usr/lib/dyld $@.elf $@
	chmod +x $@

$(OUT)/dyld-%-darwin: dyld.c sys.h elf2macho.py | $(OUT)
	clang -target $(DYLD_$*) $(CFLAGS) -fpie -DDARWIN $(LDFLAGS) $< -o $@.elf
	python3 elf2macho.py --dylinker $@.elf $@

$(OUT)/dyld-%: dyld.c sys.h elf2macho.py | $(OUT)
	clang -target $(DYLD_$*) $(CFLAGS) -fpie $(LDFLAGS) $< -o $@.elf
	python3 elf2macho.py --dylinker $@.elf $@

$(OUT)/dyld: $(OUT)/dyld-x86_64 $(OUT)/dyld-i386
	python3 elf2macho.py --fat $@ $^
	chmod +x $@

$(OUT)/dyld-darwin: $(OUT)/dyld-x86_64-darwin $(OUT)/dyld-i386-darwin
	python3 elf2macho.py --fat $@ $^
	chmod +x $@

# The loader must choose x86_64 or aarch64 here...
$(OUT)/args-fat: $(MACHO)
	python3 elf2macho.py --fat $@ $^
	chmod +x $@

# ... and i386 here on x86
$(OUT)/args-fat-i386: $(OUT)/args-aarch64 $(OUT)/args-i386
	python3 elf2macho.py --fat $@ $^
	chmod +x $@

$(OUT)/run: run.c | $(OUT)
	$(CC) $(M32) -O1 -Wall -static $< -o $@

$(OUT):
	mkdir -p $@

clean:
	rm -rf out out32

.PHONY: all clean
.SECONDARY:
