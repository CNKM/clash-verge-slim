@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0..\.."

call build-service.cmd
if errorlevel 1 exit /b 1

set "VCVARS="
if exist "D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (echo vcvars64.bat not found & exit /b 1)
call "%VCVARS%" >nul 2>&1

if not exist "build\tests\S01" mkdir "build\tests\S01"
cl /nologo /O2 /MT /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /wd4002 ^
  /I src /Fobuild\tests\S01\svc_test.obj /Febuild\tests\S01\svc_test.exe ^
  tests\S01\svc_test.cpp /link winhttp.lib
if errorlevel 1 exit /b 1

build\tests\S01\svc_test.exe --svc "build\verge-svc.exe" --core "D:\Program Files\Clash Verge\verge-mihomo.exe" --sandbox "F:\VAI\home\temp\clash-verge-plan\sandbox-S01"
