@echo off
chcp 65001 >nul
title Smultron sous Linux
rem Double-clic : choix entre 64 bits et i386. Ou : Smultron.cmd 64, Smultron.cmd 32
set BITS=%1
if "%BITS%"=="64" goto lance
if "%BITS%"=="32" goto lance
echo.
echo   1 : Smultron 64 bits  (choisi tout seul dans 5 secondes)
echo   2 : Smultron i386
echo.
choice /C 12 /T 5 /D 1 /N /M "Votre choix : "
set BITS=64
if errorlevel 2 set BITS=32
:lance
echo.
echo   Smultron s'ouvre dans une dizaine de secondes.
echo.
echo   Ctrl gauche = touche Commande : Ctrl+C, Ctrl+V, Ctrl+S, Ctrl+Q...
echo   Ctrl droit  = touche Control        Alt gauche = touche Option
echo.
echo   Vos fichiers et vos réglages sont gardés. Depuis Windows, ils sont dans
echo   \\wsl.localhost\Debian\root\mach-o\fichiers\Smultron\maison
echo.
echo   Pour finir : fermez la fenêtre de Smultron, ou Ctrl+Q.
echo   Fermer cette fenêtre-ci arrête aussi tout, sans rien demander.
echo.
wsl.exe -d Debian -u root --cd / -- /root/mach-o/fenetre/lancer.sh %BITS% veille
if errorlevel 1 pause
