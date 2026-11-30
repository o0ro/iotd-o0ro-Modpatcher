@echo off
REM Starts the mod patcher GUI (ModPatcher.ps1) without a console window.
start "" powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0ModPatcher.ps1"
