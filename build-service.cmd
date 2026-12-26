@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

set "VCVARS="
if exist "D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (echo vcvars64.bat not found & exit /b 1)
call "%VCVARS%" >nul 2>&1

if not exist "build\obj\svc" mkdir "build\obj\svc"

cl /nologo /O2 /MT /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /wd4002 ^
  /I src /Fobuild\obj\svc\ /Fdbuild\obj\svc\ ^
  src\service\*.cpp ^
  /link /SUBSYSTEM:CONSOLE /OUT:build\verge-svc.exe /IMPLIB:build\obj\svc\verge-svc.lib ^
  advapi32.lib user32.lib shell32.lib kernel32.lib bcrypt.lib
if errorlevel 1 exit /b 1

echo built build\verge-svc.exe
