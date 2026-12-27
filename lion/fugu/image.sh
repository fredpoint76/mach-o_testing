#!/bin/bash
# image.sh PACKAGES DIRECTORY KERNEL MACH.KO ARCHIVE...
#
# Prepare DIRECTORY for Fugu.cmd: like ../smultron/image.sh, with Fugu.app 1.2.1
# (x86_64) in /Applications instead of Smultron, the files of Mac OS X 10.7 of
# lion-files.txt too, and an SFTP server in the virtual machine, which has no network.
# For PACKAGES, see serveur.sh. The kernel needs CONFIG_UNIX98_PTYS.
set -e
here=$(dirname "$(readlink -f "$0")"); a=$(mktemp -d); trap 'rm -rf "$a"' EXIT
x=$1; shift; mkdir -p "$1"; d=$(readlink -f "$1")
# not /var, which is a link to private/var
h=$a/private/var/root; mkdir -p "$h/Library/Preferences"; cp "$here/edu.umich.fugu.plist" "$h/Library/Preferences/"
printf 'Bonjour depuis le Mac.\nL’été à Orléans : 25 €.\n' > "$h/lettre.txt"; head -c 2000000 /dev/urandom > "$h/a-envoyer.bin"
"$here/serveur.sh" "$a" "$x" "$d/message"
NOM=Fugu AJOUTS=$a "$here/../smultron/image.sh" "$@"
