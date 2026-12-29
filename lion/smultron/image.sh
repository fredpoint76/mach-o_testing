#!/bin/bash
# image.sh DIRECTORY KERNEL MACH.KO ARCHIVE...
#
# Prepare DIRECTORY for lancer.sh. The archives, in the cpio format "newc", hold:
# - the files of Mac OS X 10.7 whose names are in lion-files.txt, from your copy;
# - /plists, with copies of the .plist of the services in init;
# - Smultron.app for 10.7, in /Applications (64-bit) and in /App32 (i386 only);
# - /bin/busybox, static, for Linux.
# For another application: NOM=its name, and AJOUTS=a directory to add to the image.
# AQUA=1 if it starts other applications, see ../session-aqua.c.
# Build the programs of the parent directory first, with make. modes.py makes the
# programs of Mac OS X executable again, if the extraction lost that.
set -e
here=$(dirname "$(readlink -f "$0")"); out=${OUT:-$here/../out}
dir=$1 kernel=$2 module=$3; shift 3
mkdir -p "$dir"; cp "$kernel" "$dir/bzImage"; cp "$here/lancer.sh" "$dir/"
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
mkdir -p "$t/usr/local/lib"; cp "$here/init" "$t/"; cp "$module" "$t/mach.ko"
[ -z "$AJOUTS" ] || cp -a "$AJOUTS/." "$t/"
chmod 755 "$t" # it becomes /, which _atsserver has to read
[ -z "$NOM" ] || { echo "$NOM" > "$dir/nom"; echo "APP=$NOM dir=/Applications AQUA=$AQUA" > "$t/app.conf"; }
cp "$out/ecran-pont-64" "$out/font-server-64" "$out/session-aqua-64" "$out/son-pont" "$t/"; cp "$out/event-lock.dylib" "$t/usr/local/lib/"; chmod 755 "$t/init"
b="$t/Library/Audio/Plug-Ins/HAL/SonLinux.driver/Contents"; mkdir -p "$b/MacOS"
cp "$here/../son/Info.plist" "$b/"; cp "$out/SonLinux" "$b/MacOS/"
( cd "$t"; find . | cpio -o -H newc -R 0:0 --quiet ) > "$dir/ours.cpio"
cat "$@" "$dir/ours.cpio" > "$dir/base.cpio"; rm "$dir/ours.cpio"
python3 "$here/modes.py" "$dir/base.cpio"
for b in 64 32; do [ "$b" = 32 ] || [ -z "$SEUL32" ] || continue; echo "BITS=$b" > "$t/conf"; ( cd "$t"; echo conf | cpio -o -H newc --quiet ) > "$dir/bits-$b.cpio"; done
