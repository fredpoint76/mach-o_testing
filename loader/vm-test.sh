#!/bin/sh
# Test the Mach-O loader in a VM without any disk image.
#
#	vm-test.sh KERNEL [MODULE.ko]
#
# For a 32-bit kernel, set BUSYBOX to a 32-bit one and M32=-m32.
# SYSENTER from 32-bit programs needs an Intel CPU, such as CPU=Nehalem.
# Needs qemu-system-x86_64, cpio, a static busybox, clang and lld. KVM is used if present.
set -e
here=$(cd "$(dirname "$0")" && pwd)
image=$1
module=$2
[ -f "$image" ] || { echo "usage: $0 KERNEL [MODULE.ko]" >&2; exit 1; }

out=out${M32:+32}
make -s -C "$here" OUT="$out" M32="$M32"
out=$here/$out
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
chmod 755 "$root"
mkdir -p "$root/bin" "$root/t" "$root/etc"
cp "${BUSYBOX:-/bin/busybox}" "$root/bin/busybox"
cp "$here/init.sh" "$root/init"
chmod +x "$root/init"
touch "$root/etc/group"
printf "root:x:0:0::/:/bin/sh\nuser:x:1000:1000::/:/bin/sh\n" > "$root/etc/passwd"
cp "$out"/run "$out"/args-i386 "$out"/args-x86_64 \
	"$out"/args-aarch64 "$out"/args-fat "$out"/args-fat-i386 \
	"$out"/dyld "$out"/dyld-darwin \
	"$out"/dyld-i386 "$out"/dyld-i386-darwin "$root/t"
for f in "$out"/dyn-*; do
	case $f in *.elf) ;; *) cp "$f" "$root/t" ;; esac
done
for f in "$here"/../bin-arch/*-Darwin-i386; do
	cp "$f" "$root/t"
done
chmod +x "$root"/t/*
[ -z "$module" ] || cp "$module" "$root/binfmt_mach-o.ko"
(cd "$root" && find . | cpio -o -H newc --quiet | gzip -1) > "$root.gz"
trap 'rm -rf "$root" "$root.gz"' EXIT
timeout "${TIMEOUT:-120}" qemu-system-x86_64 -accel kvm -accel tcg -cpu "${CPU:-max}" \
	-m 512 -smp 2 -kernel "$image" -initrd "$root.gz" \
	-append "console=ttyS0 panic=-1 quiet" -nographic -no-reboot
