#!/bin/bash
# image.sh DIRECTORY KERNEL MACH.KO ARCHIVE...
#
# Prepare DIRECTORY for Camino.cmd: like ../smultron/image.sh, with Camino.app 2.1.2
# (i386) in /Applications instead of Smultron, the files of Mac OS X 10.7 of
# lion-files.txt too, and a small web site in the virtual machine, which has no network.
set -e
here=$(dirname "$(readlink -f "$0")"); a=$(mktemp -d); trap 'rm -rf "$a"' EXIT
# not /var, which is a link to private/var
p="$a/private/var/root/Library/Application Support/Camino"; mkdir -p "$p"
cp -a "$here/www" "$a/www"; python3 "$here/site.py" "$a/www"; cp "$here/prefs.js" "$p/prefs.js"
NOM=Camino AJOUTS=$a SEUL32=1 "$here/../smultron/image.sh" "$@"
