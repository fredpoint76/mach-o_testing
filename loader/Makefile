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

all: $(MACHO) $(OUT)/args-fat $(OUT)/args-fat-i386 $(OUT)/run

$(OUT)/args-%.elf: args.c | $(OUT)
	clang -target $*-linux-gnu $(CFLAGS) $(FLAGS_$*) $(LDFLAGS) $< -o $@

$(OUT)/args-%: $(OUT)/args-%.elf elf2macho.py
	python3 elf2macho.py $< $@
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
