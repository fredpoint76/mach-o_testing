#!/bin/bash
# lancer.sh 64|32 [veille]: open Smultron, or the application whose name is in the
# file "nom", in a window. The file "message" is shown first, if there is one. The virtual machine has no
# network and lives in memory, except its home directory and the files of its server:
# they are directories of this computer, in FICHIERS. With "veille", it also stops at the end of stdin:
# the console of Windows, when it is closed, takes wsl.exe away without a signal.
D=$(dirname "$(readlink -f "$0")"); B=${1:-64}; N=Smultron; [ -f "$D/nom" ] && N=$(cat "$D/nom"); [ "$B" = 32 ] || B=64
exec 9> "$D/verrou"; [ -n "$PLUSIEURS" ] || flock -n 9 || { echo "$N est déjà ouvert."; exit 3; }
[ -e /dev/kvm ] || { echo "KVM manque dans Debian : la machine virtuelle ne peut pas démarrer."; exit 4; }
[ -f "$D/message" ] && cat "$D/message"
F=${FICHIERS:-$(dirname "$D")/fichiers/$N}; mkdir -p "$F/maison" "$F/serveur" || exit 5
# Mac OS X looks for "é" as two characters, and Windows writes one: without this, a
# file added from Windows is in the Open panel but does not open
python3 -I - "$F/maison" <<'Z'
import os, sys, unicodedata
for d, ds, fs in os.walk(sys.argv[1], topdown=False):
    for n in ds + fs:
        m = unicodedata.normalize('NFD', n)
        if m != n and not os.path.lexists(os.path.join(d, m)):
            os.rename(os.path.join(d, n), os.path.join(d, m))
Z
T=$(mktemp -d /dev/shm/$N.XXXXXX); q=
fin() {
	trap '' HUP INT TERM
	if [ -n "$q" ] && kill $q 2>/dev/null; then
		for i in 1 2 3 4 5 6; do kill -0 $q 2>/dev/null || break; sleep .5; done
		kill -9 $q 2>/dev/null
	fi
	rm -rf "$T"
}
trap fin EXIT; trap 'exit 1' HUP INT TERM
cat "$D/base.cpio" "$D/bits-$B.cpio" $EXTRA > "$T/i.cpio"
# 8 GB, or three quarters of what is free: WSL has only half of the memory of the PC.
# The files of Mac OS X are in memory: Cyberduck does not start with 3.5 GB
m=$MEMOIRE
if [ -z "$m" ]; then
	l=$(awk '/MemAvailable/ {print int($2 / 1024)}' /proc/meminfo); m=$((l * 3 / 4))
	[ $m -le 8192 ] || m=8192
	[ $m -ge 4000 ] || m=4000
	[ $l -ge 4300 ] || { echo "Pas assez de mémoire libre dans Debian : $l Mo, il en faut 4300. Fermez les autres logiciels Mac."; exit 6; }
fi
export SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-x11} DISPLAY=${DISPLAY:-:0}
if [ -z "$SON" ]; then # the server of WSLg, or no sound: without its server, QEMU does not start
	SON=none; [ -S /mnt/wslg/PulseServer ] && SON=pa,server=unix:/mnt/wslg/PulseServer
fi
qemu-system-x86_64 -name "$N ($B bits)" -accel kvm -cpu host -m $m -smp 4 \
	-kernel "$D/bzImage" -initrd "$T/i.cpio" -append 'console=ttyS0 panic=-1 quiet initramfs_options=size=90%' \
	-virtfs "local,path=$F/maison,mount_tag=maison,security_model=none,multidevs=remap" \
	-virtfs "local,path=$F/serveur,mount_tag=serveur,security_model=none,multidevs=remap" \
	-audiodev "$SON,id=son" -device virtio-sound-pci,audiodev=son,streams=1 \
	-nic none -no-reboot -monitor none -parallel none \
	-serial "file:$D/dernier-journal${PLUSIEURS:+-$B}.txt" \
	-vga none -device VGA,edid=on,xres=1280,yres=1024 -device virtio-keyboard-pci -device virtio-tablet-pci \
	-display ${AFFICHAGE:-sdl,show-cursor=on,grab-mod=rctrl} $SUPPL 9>&- 2> "$D/dernier-qemu.txt" &
q=$!
( sleep 8; rm -f "$T/i.cpio" ) 9>&- < /dev/null > /dev/null 2>&1 &
# no cat may stay behind: wsl.exe would wait for it
if [ "$2" = veille ]; then
	( trap 'kill $c; exit' TERM; cat <&0 & c=$!; wait $c; kill $$ ) 9>&- <&0 > /dev/null 2>&1 & v=$!
fi
wait $q; r=$?; q=
[ -n "$v" ] && kill $v 2>/dev/null
[ $r = 0 ] || { echo "La machine virtuelle s'est arrêtée avec le code $r :"; tail -5 "$D/dernier-qemu.txt"; }
exit $r
