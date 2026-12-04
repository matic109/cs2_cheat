@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Build-Internal.ps1" %*
exit /b %errorlevel%
