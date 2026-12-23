@echo off
chcp 65001 >nul
title CoD2 VR - carte d'essai
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\essai\essai.ps1" %*
if errorlevel 1 pause
