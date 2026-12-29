@echo off
chcp 65001 >nul
title Camino sous Linux
echo.
echo   Camino s'ouvre dans une dizaine de secondes.
echo.
echo   Ctrl gauche = touche Commande : Ctrl+C, Ctrl+V, Ctrl+T, Ctrl+Q...
echo   Ctrl droit  = touche Control        Alt gauche = touche Option
echo.
echo   Pas d'Internet : seul le site d'essai http://serveur.essai/ répond.
echo   Il est dans la machine virtuelle elle-même.
echo.
echo   Vos téléchargements et vos réglages sont gardés. Depuis Windows, ils sont dans
echo   \\wsl.localhost\Debian\root\mach-o\fichiers\Camino\maison
echo.
echo   Pour finir : fermez la fenêtre, ou Ctrl+Q.
echo   Fermer cette fenêtre-ci arrête aussi tout, sans rien demander.
echo.
wsl.exe -d Debian -u root --cd / -- /root/mach-o/camino/lancer.sh 32 veille
if errorlevel 1 pause
