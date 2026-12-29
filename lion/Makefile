# Dynamic programs that use the real libraries of Mac OS X 10.7: a CFRunLoop,
# threads, locks and libdispatch, sockets, and network interfaces. Needs clang, lld, nm and python3.
#
# Eight more, only for x86_64, are for WindowServer and an application, i386 or
# x86_64, without a real screen:
#   event-lock.dylib  gives WindowServer -virtualonly a lock that it lacks
#   type-text-64      types a text and clicks, in the application in front
#   capture-ecran-64  writes the image of the virtual screen in a file
#   font-server-64    font server, in place of fontd, which is encrypted
#   ecran-pont-64     copies the virtual screen to /dev/fb0, and sends the keys and
#                     the mouse of /dev/input to the session
#   session-aqua-64   starts a program in an Aqua session of launchd
#   SonLinux          driver of coreaudiod, for the sound card of Linux
#   lecteur-flux-32   reader of news feeds for Camino. In 32 bits: LaunchServices
#                     refuses a program for x86_64 only with the kernels that do
#                     not have the sysctl hw.optional.x86_64
# The directory smultron starts Smultron with them, in a window.
# In your copy of the .plist of WindowServer, add the argument -virtualonly to
# ProgramArguments, and to EnvironmentVariables, DYLD_INSERT_LIBRARIES =
# /usr/local/lib/event-lock.dylib, after you put the library there.
#
# To run them, the machine needs a kernel with the darwin/integration branch of
# mach-o_kernel, the Mach module, and dyld and the libraries of a Mac OS X that
# you have, at their usual paths. No file of Apple is here: the .tbd files only
# name the symbols that these programs use. Exit code 0 is a success.

OUT ?= out
CFLAGS = -O1 -fno-stack-protector -fno-builtin -nostdinc
# Debian only has it with the version in its name
LD64 ?= $(or $(shell command -v ld64.lld),$(lastword $(sort $(wildcard /usr/bin/ld64.lld-*))))
LD64ARCH = -arch x86_64 -platform_version macos 10.6 10.7 -no_fixup_chains
LD64FLAGS = $(LD64ARCH) -e start -no_pie -headerpad 0x400

all: $(foreach p,cfloop threads net netif,$(OUT)/$(p)-32 $(OUT)/$(p)-64) \
	$(OUT)/event-lock.dylib $(OUT)/type-text-64 $(OUT)/capture-ecran-64 \
	$(OUT)/ecran-pont-64 $(OUT)/font-server-64 $(OUT)/session-aqua-64 \
	$(OUT)/lecteur-flux-32 $(OUT)/son-pont $(OUT)/SonLinux

LIBS_cfloop = corefoundation.tbd system.tbd
LIBS_threads = system.tbd
LIBS_net = system.tbd
LIBS_netif = system.tbd
LIBS_type-text = coregraphics.tbd corefoundation.tbd system.tbd
LIBS_capture-ecran = coregraphics.tbd corefoundation.tbd system.tbd
LIBS_ecran-pont = coregraphics.tbd corefoundation.tbd system.tbd
LIBS_font-server = atsserver.tbd system.tbd
LIBS_session-aqua = system.tbd
LIBS_lecteur-flux = carbon.tbd coreservices.tbd corefoundation.tbd system.tbd
VPATH = flux:son

$(OUT):
	mkdir -p $@

$(OUT)/%-32: %.c link386.py corefoundation.tbd system.tbd carbon.tbd coreservices.tbd | $(OUT)
	python3 link386.py $< $@ $(LIBS_$*)

$(OUT)/%-64: %.c unixthread.py coregraphics.tbd corefoundation.tbd atsserver.tbd system.tbd carbon.tbd coreservices.tbd | $(OUT)
	clang -target x86_64-apple-macosx10.6 $(CFLAGS) -c $< -o $@.o
	$(LD64) $(LD64FLAGS) -o $@.tmp $@.o $(LIBS_$*)
	python3 unixthread.py $@.tmp $@
	chmod +x $@
	rm -f $@.o $@.tmp

# Driver of coreaudiod
$(OUT)/SonLinux: son/son-linux.c corefoundation.tbd system.tbd | $(OUT)
	clang -target x86_64-apple-macosx10.6 $(CFLAGS) -fvisibility=hidden -c $< -o $@.o
	$(LD64) $(LD64ARCH) -bundle -o $@ $@.o corefoundation.tbd system.tbd
	rm -f $@.o

# For Linux
$(OUT)/son-pont: son/son-pont.c | $(OUT)
	gcc -O2 -static -o $@ $<

$(OUT)/%.dylib: %.c system.tbd | $(OUT)
	clang -target x86_64-apple-macosx10.6 $(CFLAGS) -c $< -o $@.o
	$(LD64) $(LD64ARCH) -dylib -install_name /usr/local/lib/$*.dylib -o $@ $@.o system.tbd
	rm -f $@.o

clean:
	rm -rf $(OUT)

.PHONY: all clean
