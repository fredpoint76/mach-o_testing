@echo off
chcp 65001 >nul
title Fugu sous Linux
echo.
echo   Fugu s'ouvre dans une dizaine de secondes.
echo.
echo   Cliquez sur « Connect », puis « Continue » pour accepter la clé du
echo   serveur, et tapez le mot de passe écrit plus bas.
echo   Glissez les fichiers d'une liste à l'autre pour les envoyer ou les
echo   recevoir. Clic droit : renommer, supprimer...
echo.
echo   Ctrl gauche = touche Commande : Ctrl+C, Ctrl+V, Ctrl+N, Ctrl+Q...
echo   Ctrl droit  = touche Control        Alt gauche = touche Option
echo.
echo   Pas d'Internet : le seul serveur est dans la machine virtuelle.
echo.
echo   Vos fichiers et vos réglages sont gardés. Depuis Windows, ils sont dans
echo   \\wsl.localhost\Debian\root\mach-o\fichiers\Fugu\maison
echo.
echo   Pour finir : Ctrl+Q dans Fugu, ou fermez sa fenêtre Linux.
echo   Fermer cette fenêtre-ci arrête aussi tout, sans rien demander.
wsl.exe -d Debian -u root --cd / -- /root/mach-o/fugu/lancer.sh 64 veille
if errorlevel 1 pause
