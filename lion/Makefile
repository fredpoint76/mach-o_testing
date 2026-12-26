# Dynamic programs that use the real libraries of Mac OS X 10.7: a CFRunLoop,
# threads, locks and libdispatch, sockets, and network interfaces. Needs clang, lld, nm and python3.
#
# To run them, the machine needs a kernel with the darwin/integration branch of
# mach-o_kernel, the Mach module, and dyld and the libraries of a Mac OS X that
# you have, at their usual paths. No file of Apple is here: the .tbd files only
# name the symbols that these programs use. Exit code 0 is a success.

OUT ?= out
CFLAGS = -O1 -fno-stack-protector -fno-builtin -nostdinc
# Debian only has it with the version in its name
LD64 ?= $(or $(shell command -v ld64.lld),$(lastword $(sort $(wildcard /usr/bin/ld64.lld-*))))
LD64FLAGS = -arch x86_64 -platform_version macos 10.6 10.7 -e start \
	-no_fixup_chains -no_pie -headerpad 0x400

all: $(foreach p,cfloop threads net netif,$(OUT)/$(p)-32 $(OUT)/$(p)-64)

LIBS_cfloop = corefoundation.tbd system.tbd
LIBS_threads = system.tbd
LIBS_net = system.tbd
LIBS_netif = system.tbd

$(OUT):
	mkdir -p $@

$(OUT)/%-32: %.c link386.py corefoundation.tbd system.tbd | $(OUT)
	python3 link386.py $< $@ $(LIBS_$*)

$(OUT)/%-64: %.c unixthread.py corefoundation.tbd system.tbd | $(OUT)
	clang -target x86_64-apple-macosx10.6 $(CFLAGS) -c $< -o $@.o
	$(LD64) $(LD64FLAGS) -o $@.tmp $@.o $(LIBS_$*)
	python3 unixthread.py $@.tmp $@
	chmod +x $@
	rm -f $@.o $@.tmp

clean:
	rm -rf $(OUT)

.PHONY: all clean
