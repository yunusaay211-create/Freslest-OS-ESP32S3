@echo off
chcp 65001 >nul
cd /d "%~dp0"
title Fres3Party HTTPS
"runtime\node.exe" start.mjs --public --open
if errorlevel 1 pause
