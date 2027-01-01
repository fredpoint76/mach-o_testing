# Programs that run applications of macOS 14 for arm64, such as TextEdit, in a
# window: see README.md. Needs clang, lld, llvm, python3 and the arm64 compiler of Linux.
# No file of Apple is here, nor needed to build this.

OUT ?= out
CROSS_COMPILE ?= aarch64-linux-gnu-
# Debian only has it with the version in its name
LD64 ?= $(or $(shell command -v ld64.lld),$(lastword $(sort $(wildcard /usr/bin/ld64.lld-*))))
CFLAGS = -target arm64-apple-macosx14.0 -O1 -Wall -fno-stack-protector -fno-builtin \
	-nostdinc -fblocks -Wno-deprecated-non-prototype
LDFLAGS = -arch arm64 -platform_version macos 14.0 14.0 -adhoc_codesign

PROGRAMS = mini-launchd session with-stubs window-server display
LINUX_PROGRAMS = init display-linux

all: $(addprefix $(OUT)/,$(PROGRAMS) $(LINUX_PROGRAMS) stubs.dylib stubs-arm64e.dylib zbitmap)

$(OUT):
	mkdir -p $@

$(OUT)/%.o: %.c common.h display.h interpose.h | $(OUT)
	clang $(CFLAGS) -c -o $@ $<

$(addprefix $(OUT)/,$(PROGRAMS)): $(OUT)/%: $(OUT)/%.o tbd.py
	$(LD64) $(LDFLAGS) -e _main -o $@ $< $$(python3 tbd.py $@ $<)

$(OUT)/stubs.dylib: $(OUT)/stubs.o $(OUT)/iosurface.o tbd.py
	$(LD64) $(LDFLAGS) -dylib -install_name /t/stubs.dylib -o $@ $(filter %.o,$^) \
		$$(python3 tbd.py $@ $(filter %.o,$^))

# Programs of Apple are arm64e, and dyld refuses to put an arm64 library in them. With
# signed pointers off, as the kernel does, the code is the same: only the header changes.
$(OUT)/stubs-arm64e.dylib: $(OUT)/stubs.dylib
	cp $< $@
	printf '\002\000\000\200' | dd of=$@ bs=1 seek=8 conv=notrunc status=none

$(addprefix $(OUT)/,$(LINUX_PROGRAMS)): $(OUT)/%: %.c display.h | $(OUT)
	$(CROSS_COMPILE)gcc -O2 -Wall -static -o $@ $<

# This one is for the machine that makes the disk
$(OUT)/zbitmap: zbitmap.c | $(OUT)
	cc -O2 -Wall -o $@ $<

clean:
	rm -rf $(OUT)

.PHONY: all clean
.SECONDARY:
