#!/bin/bash
# deballer.sh PAQUET DOSSIER-WINDOWS [remplacer] : installer.ps1 le lance dans Debian.
# Met les logiciels du paquet dans /root/mach-o, et les lanceurs dans DOSSIER-WINDOWS.
set -e
set -o pipefail
paquet=$1 cible=$2 remplacer=$3; d=/root/mach-o; mkdir -p $d "$cible"
# d'abord à côté, sur le même disque : une copie interrompue ne laisse rien à moitié
t=$(mktemp -d $d/.installation.XXXXXX); trap 'rm -rf "$t"' EXIT
tar -xf "$paquet" -C "$t"
( cd "$t" && sha256sum --quiet -c SHA256SUMS )
for x in fenetre camino fugu cyberduck; do
	[ -n "$remplacer" ] && [ -d "$d/$x" ] || continue
	flock -n "$d/$x/verrou" true || { echo "  $x : ouvert. Fermez-le, puis relancez."; exit 1; }
done
a=$d/anciens-$(date +%Y%m%d-%H%M%S)
for x in fenetre camino fugu cyberduck; do
	[ -d "$t/$x" ] || continue
	if [ -e "$d/$x" ]; then
		if [ -z "$remplacer" ]; then echo "  $x : déjà là, laissé tel quel"; continue; fi
		mkdir -p "$a"; mv "$d/$x" "$a/"; echo "  $x : l'ancien est dans $a"
	fi
	mv "$t/$x" "$d/$x"; echo "  $x : installé"
done
mkdir -p $d/fichiers; cp "$t"/cmd/*.cmd "$cible/"
