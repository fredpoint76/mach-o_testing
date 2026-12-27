#!/bin/sh
# Test the Mach-O loader for arm64 in VMs, each with a program as its init.
#
#	arm64-test.sh IMAGE
#
# The kernel needs DARWIN_SYSCALLS, DARWIN_MACH and pages of 16 KB.
# Needs qemu-system-aarch64, cpio, clang and lld.
set -e
here=$(cd "$(dirname "$0")" && pwd)
image=$1
[ -f "$image" ] || { echo "usage: $0 IMAGE" >&2; exit 1; }

make -s -C "$here" out/arm64/dyn-arm64 out/arm64/dyn-arm64e out/arm64/dyld
out=$here/out/arm64
tmp=$(mktemp -d)
trap 'rm -rf "${tmp:?}"' EXIT
failed=0

# boot CPU PROGRAM TEXT...: every text must be in what the VM prints
boot()
{
	cpu=$1 prog=$2
	shift 2
	root=$(mktemp -d "$tmp/XXXXXX")
	mkdir -p "$root/usr/lib"
	cp "$out/$prog" "$root/init"
	cp "$out/dyld" "$root/usr/lib"
	(cd "$root" && find . | cpio -o -H newc --quiet) > "$tmp/initrd"
	# QEMU 8.2 has faults that do not exist without MOPS
	timeout "${TIMEOUT:-60}" qemu-system-aarch64 -M virt -cpu "$cpu" -m 512 \
		-smp 2 -nographic -no-reboot -kernel "$image" \
		-initrd "$tmp/initrd" -append \
		"console=ttyAMA0 arm64.nomops rdinit=/init panic=-1 loglevel=5" \
		< /dev/null 2> /dev/null | tr -d '\r' > "$tmp/log" || :
	echo "== $prog on $cpu"
	grep -a -E '^(dyld|argv|apple|FAIL)' "$tmp/log" || :
	bad=0
	for text; do
		grep -a -q "$text" "$tmp/log" ||
			{ echo "FAIL: no \"$text\""; bad=1; }
	done
	! grep -a -q FAIL "$tmp/log" || bad=1
	[ $bad = 0 ] || { failed=1; tail -n 30 "$tmp/log"; }
}

# Status 42 of init, as the kernel shows it
good=exitcode=0x00002a00
hex=0x[0-9a-f]*
boot max dyn-arm64 $good "built for arm64e" "A does nothing" "B signs" \
	"^apple=executable_path=/init$" "^apple=stack_guard=$hex$" \
	"^apple=malloc_entropy=$hex,$hex$" "^apple=ptr_munge=$hex$" \
	"^apple=main_stack=$hex,$hex,$hex,$hex$" "^apple=arm64e_abi=all$"
# Its keys are off too, and it is told so
boot max dyn-arm64e $good "built for arm64e" "A does nothing" "B signs" \
	"^apple=ptrauth_disabled=1$"
boot cortex-a76 dyn-arm64 $good "built for arm64$" "B does nothing"
# Without pointer authentication, there is nothing to run arm64e
boot cortex-a76 dyn-arm64e "error -8"
[ $failed = 0 ] && echo "all good"
