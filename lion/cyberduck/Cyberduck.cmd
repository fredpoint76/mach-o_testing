@echo off
chcp 65001 >nul
title Cyberduck sous Linux
echo.
echo   Cyberduck s'ouvre dans une quinzaine de secondes.
echo.
echo   Double-cliquez sur un des deux signets, FTP ou SFTP, et tapez le mot
echo   de passe écrit plus bas. En FTP, Cyberduck prévient que la connexion
echo   n'est pas chiffrée : cochez « Don't show again », sinon il le redit à
echo   chaque transfert, puis « Continue ». En SFTP, il montre d'abord l'empreinte
echo   de la clé du serveur : cochez « Always », puis « Allow ».
echo   Double-clic sur la taille d'un fichier : le recevoir, sur le bureau du Mac.
echo   Pour envoyer : menu File, puis Upload.
echo   Clic droit : supprimer, renommer (en FTP seulement : en SFTP, cette vieille
echo   version de Cyberduck n'y arrive pas avec un serveur récent).
echo.
echo   Ctrl gauche = touche Commande : Ctrl+C, Ctrl+V, Ctrl+N, Ctrl+Q...
echo   Ctrl droit  = touche Control        Alt gauche = touche Option
echo.
echo   Pas d'Internet : les seuls serveurs sont dans la machine virtuelle.
echo.
echo   ATTENTION : la machine virtuelle vit en mémoire. Les fichiers et les
echo   réglages disparaissent quand elle se ferme.
echo.
echo   Pour finir : Ctrl+Q dans Cyberduck, puis « Later » s'il propose de
echo   faire un don, ou fermez sa fenêtre Linux.
echo   Fermer cette fenêtre-ci arrête aussi tout, sans rien demander.
wsl.exe -d Debian -u root --cd / -- /root/mach-o/cyberduck/lancer.sh 64 veille
if errorlevel 1 pause
