#!/bin/bash
# deballer.sh PAQUET DOSSIER-WINDOWS LOGICIELS [remplacer] : installer.ps1 le lance
# dans Debian. LOGICIELS vaut « tous », ou une liste comme « camino,fugu ».
# Met les logiciels du paquet dans /root/mach-o, et les lanceurs dans DOSSIER-WINDOWS.
set -e
set -o pipefail
paquet=$1 cible=$2 choix=$3 remplacer=$4; d=/root/mach-o; mkdir -p $d "$cible"
# d'abord à côté, sur le même disque : une copie interrompue ne laisse rien à moitié
t=$(mktemp -d $d/.installation.XXXXXX); trap 'rm -rf "$t"' EXIT
[ "$choix" != tous ] || choix=fenetre,camino,fugu,cyberduck
morceaux=./SHA256SUMS
for x in ${choix//,/ }; do
	case $x in
	fenetre|smultron) x=fenetre c=Smultron;;
	camino) c=Camino;; fugu) c=Fugu;; cyberduck) c=Cyberduck;;
	*) echo "  $x : logiciel inconnu"; exit 1;;
	esac
	morceaux="$morceaux ./$x ./cmd/$c.cmd"
done
tar -xf "$paquet" -C "$t" $morceaux
( cd "$t" && sha256sum --quiet --ignore-missing -c SHA256SUMS )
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
