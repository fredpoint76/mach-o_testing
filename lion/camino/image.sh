#!/bin/bash
# image.sh DIRECTORY KERNEL MACH.KO ARCHIVE...
#
# Prepare DIRECTORY for Camino.cmd: like ../smultron/image.sh, with Camino.app 2.1.2
# (i386) in /Applications instead of Smultron, the files of Mac OS X 10.7 of
# lion-files.txt too, a reader of news feeds, and a small web site in the virtual machine, which has no network.
set -e
here=$(dirname "$(readlink -f "$0")"); a=$(mktemp -d); trap 'rm -rf "$a"' EXIT
# not /var, which is a link to private/var
p="$a/private/var/root/Library/Application Support/Camino"; mkdir -p "$p"
cp -a "$here/www" "$a/www"; python3 "$here/site.py" "$a/www"; cp "$here/prefs.js" "$p/prefs.js"
d="$a/Applications/Camino.app/Contents/MacOS/defaults/pref"; mkdir -p "$d"
cp "$here/defauts.js" "$d/lion.js"
# Camino gives news feeds to another application
f="$a/Applications/Lecteur de flux.app/Contents"; mkdir -p "$f/MacOS"
cp "$here/../flux/Info.plist" "$f/"; cp "${OUT:-$here/../out}/lecteur-flux-32" "$f/MacOS/lecteur-flux"
NOM=Camino AQUA=1 AJOUTS=$a SEUL32=1 "$here/../smultron/image.sh" "$@"
