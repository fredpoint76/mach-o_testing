@echo off
chcp 65001 >nul
title Installer les logiciels Mac
rem La règle d'exécution ne change que pour ce script, cette fois-ci.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0installer.ps1" %*
echo.
pause
