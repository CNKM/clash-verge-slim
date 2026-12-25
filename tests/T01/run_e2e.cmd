@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0run_e2e.ps1" %*
echo exit=%errorlevel%
