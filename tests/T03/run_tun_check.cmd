@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tun_check.ps1" %*
echo exit=%errorlevel%
