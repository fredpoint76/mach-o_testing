#!/bin/busybox sh
# shellcheck shell=dash
# Runs as init in the test VM, see vm-test.sh
/bin/busybox --install -s /bin
mkdir -p /proc /sys /tmp /dev
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs dev /dev 2>/dev/null
echo 5 > /proc/sys/kernel/printk
uname -rm
[ ! -e /binfmt_mach-o.ko ] || insmod /binfmt_mach-o.ko || echo "FAIL: insmod"
cd /t || exit
if grep -q ' darwin_abi_enable$' /proc/kallsyms; then
	echo "Darwin system calls are translated: args-* cannot run, skipped"
else
	for prog in args-i386 args-x86_64 args-aarch64 args-fat args-fat-i386; do
		./run "./$prog" one "two words" || echo FAIL
	done
	# Programs damaged on purpose do crash: do not log it
	echo 0 > /proc/sys/debug/exception-trace
	case $(uname -m) in
		x86_64)		progs="args-i386 args-x86_64" ;;
		*)		progs=args-i386 ;;
	esac
	for prog in $progs; do
		./run -b /tmp "./$prog"
		./run -f 1500 /tmp "./$prog"
	done
	echo 1 > /proc/sys/debug/exception-trace
fi
echo "== Darwin programs (mmap_min_addr $(cat /proc/sys/vm/mmap_min_addr))"
su user -s /bin/sh -c "./run ./hello-static-Darwin-i386"
echo 4096 > /proc/sys/vm/mmap_min_addr
su user -s /bin/sh -c "./run ./hello-static-Darwin-i386"
for prog in hello-static* hello-dynamic* func-* args*Darwin*; do
	echo "-- $prog"
	./run "./$prog" one | head -n 14
done
# args-Darwin-i386 reads its stack up to 0xbffffffc: it must not move, although
# the kernel makes addresses random
if grep -q ' darwin_abi_enable$' /proc/kallsyms; then
	failed=0
	for _ in $(seq 40); do
		./run ./args-Darwin-i386 one > /tmp/args 2>&1
		# It then prints its whole stack, which may outlast the time limit
		if grep -q 'killed by signal 11' /tmp/args ||
			! grep -q '^at BFFFFFFC' /tmp/args; then
			failed=$((failed + 1))
		fi
	done
	echo "== args-Darwin-i386 with random addresses" \
		"($(cat /proc/sys/kernel/randomize_va_space)): $failed failures out of 40"
fi
[ ! -e /binfmt_mach-o.ko ] || { rmmod binfmt_mach_o && echo "module removed"; }
# QEMU's CPU model makes 32-bit kernels complain about AMD and SMP
dmesg | grep -E 'BUG|WARNING|Oops|Bad page' |
	grep -v -i amd > /tmp/problems
echo "== kernel: $(wc -l < /tmp/problems) problems"
cat /tmp/problems
echo "== end"
reboot -f
