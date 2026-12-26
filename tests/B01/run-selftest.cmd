@echo off
setlocal
cd /d "%~dp0..\.."
set "OUT=%~1"
if "%OUT%"=="" set "OUT=F:\VAI\home\temp\clash-verge-plan\sandbox-B01\out"
if not exist "%OUT%" mkdir "%OUT%"
set "CVS_APP_DIR=F:\VAI\home\temp\clash-verge-plan\sandbox-B01"
if exist "data\language" (
  if not exist "%CVS_APP_DIR%\language" mkdir "%CVS_APP_DIR%\language"
  copy /y "data\language\*.json" "%CVS_APP_DIR%\language\" >nul
)
"build\ClashVergeSlim.exe" --selftest --out "%OUT%"
echo exit=%errorlevel%
dir /b "%OUT%"
