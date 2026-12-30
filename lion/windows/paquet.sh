#!/bin/bash
# paquet.sh DOSSIER-WINDOWS LANCEURS : sur le PC où les logiciels marchent, dans Debian.
# Fait dans DOSSIER-WINDOWS tout ce qu'il faut copier sur un autre PC : le paquet, son
# empreinte et l'installateur. LANCEURS est le dossier Windows qui contient les .cmd.
# Vos fichiers (/root/mach-o/fichiers) n'y sont pas. LOGICIELS=camino pour un seul.
#
# Le paquet contient des fichiers de Mac OS X 10.7 : gardez-le sur vos PC.
set -e
here=$(dirname "$(readlink -f "$0")"); sortie=$1 lanceurs=$2; mkdir -p "$sortie"
t=$(mktemp -d /root/mach-o/.paquet.XXXXXX); trap 'rm -rf "$t"' EXIT; mkdir "$t/cmd"
for x in ${LOGICIELS:-fenetre camino fugu cyberduck}; do
	[ -e "/root/mach-o/$x/bzImage" ] || { echo "/root/mach-o/$x manque"; exit 1; }
	mkdir "$t/$x"
	( cd "/root/mach-o/$x"; for f in bzImage base.cpio bits-*.cpio nom message; do [ ! -e "$f" ] || ln "$(readlink -f "$f")" "$t/$x/$f"; done )
	cp "$here/../smultron/lancer.sh" "$t/$x/" # le plus récent
	case $x in fenetre) c=Smultron;; camino) c=Camino;; fugu) c=Fugu;; cyberduck) c=Cyberduck;; esac
	cp "$(find "$lanceurs" -maxdepth 2 -name "$c.cmd" -not -path '*anciens*' | head -1)" "$t/cmd/"
done
( cd "$t"; find . -type f ! -name SHA256SUMS -exec sha256sum {} + > SHA256SUMS )
# zstd, s'il est là, est bien plus rapide ; le nouveau PC l'installe
p=$sortie/logiciels-mac.tar.zst
tar -C "$t" -cf - . | zstd -q -T0 -10 -f -o "$p"
( cd "$sortie"; sha256sum "$(basename "$p")" > "$(basename "$p").sha256" )
cp "$here"/{installer.ps1,Installer.cmd,deballer.sh} "$sortie/"
ls -lh "$sortie"
