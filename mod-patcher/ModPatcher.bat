@echo off
REM Double-click to start the mod patcher GUI (ModPatcher.ps1) without a console window.
REM The script asks for administrator rights itself (UAC prompt).
start "" powershell -NoProfile -ExecutionPolicy Bypass -STA -WindowStyle Hidden -File "%~dp0ModPatcher.ps1"
