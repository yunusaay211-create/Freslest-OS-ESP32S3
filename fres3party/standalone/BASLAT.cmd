@echo off
chcp 65001 >nul
cd /d "%~dp0"
title Fres3Party
if exist "runtime\node.exe" (
    "runtime\node.exe" start.mjs --open
) else (
    node start.mjs --open
)
if errorlevel 1 pause
