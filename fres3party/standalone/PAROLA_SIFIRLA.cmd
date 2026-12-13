@echo off
chcp 65001 >nul
cd /d "%~dp0"
"runtime\node.exe" start.mjs --reset-owner
pause
