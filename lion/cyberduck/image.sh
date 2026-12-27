#!/bin/bash
# image.sh PACKAGES DIRECTORY KERNEL MACH.KO ARCHIVE...
#
# Prepare DIRECTORY for Cyberduck.cmd: like ../smultron/image.sh, with Cyberduck.app
# 4.7.3 (x86_64, with its own Java) in /Applications instead of Smultron, the files of
# Mac OS X 10.7 of lion-files.txt too, and an FTP and SFTP server in the virtual
# machine, which has no network. For PACKAGES, see ../fugu/serveur.sh; extract vsftpd
# and libwrap0 there too. The kernel needs fileport_makeport (BSD call 430).
set -e
here=$(dirname "$(readlink -f "$0")"); a=$(mktemp -d); trap 'rm -rf "$a"' EXIT
x=$1; shift; mkdir -p "$1"; d=$(readlink -f "$1")
# not /var, which is a link to private/var
h=$a/private/var/root; b="$h/Library/Application Support/Cyberduck/Bookmarks"; mkdir -p "$b" "$h/Library/Preferences" "$h/Desktop" "$a/Library/Preferences"
printf 'Bonjour depuis le Mac.\nL’été à Orléans : 25 €.\n' > "$h/Desktop/lettre.txt"; head -c 2000000 /dev/urandom > "$h/Desktop/a-envoyer.bin"

# plist FILE KEYS
plist() {
	cat > "$1" <<Z
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple Computer//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>$2</dict></plist>
Z
}
# The installer of Mac OS X writes this one. Without it, Java has no language and stops.
for f in "$a/Library/Preferences" "$h/Library/Preferences"; do
	plist "$f/.GlobalPreferences.plist" '<key>AppleLanguages</key><array><string>en</string></array><key>AppleLocale</key><string>en_US</string>'
done
# Two bookmarks
n=0
for p in ftp:21 sftp:22; do
	n=$((n + 1)); u=00000000-0000-4000-8000-00000000000$n
	plist "$b/$u.duck" "<key>Protocol</key><string>${p%:*}</string><key>Nickname</key><string>Serveur d’essai, en $(echo ${p%:*} | tr a-z A-Z)</string><key>UUID</key><string>$u</string><key>Hostname</key><string>serveur.essai</string><key>Port</key><string>${p#*:}</string><key>Username</key><string>essai</string>"
done
FTP=1 "$here/../fugu/serveur.sh" "$a" "$x" "$d/message"
NOM=Cyberduck AJOUTS=$a "$here/../smultron/image.sh" "$@"
