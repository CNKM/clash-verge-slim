@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0..\.."

set "VCVARS="
if exist "D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (echo vcvars64.bat not found & exit /b 1)
call "%VCVARS%" >nul 2>&1

if not exist "build\tests\C01" mkdir "build\tests\C01"

cl /nologo /O2 /MT /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /DYAML_CPP_STATIC_DEFINE /W3 /wd4002 ^
  /I src /I src\third_party\yaml-cpp\include ^
  /Fobuild\tests\C01\ /Fdbuild\tests\C01\ ^
  tests\C01\test_main.cpp ^
  src\core\yaml_util.cpp src\core\settings.cpp src\core\node_filter.cpp src\core\profiles.cpp src\core\runtime_config.cpp ^
  src\third_party\yaml-cpp\src\*.cpp ^
  /link /SUBSYSTEM:CONSOLE /OUT:build\tests\C01\c01_tests.exe winhttp.lib bcrypt.lib ws2_32.lib
if errorlevel 1 exit /b 1

set "CVS_APP_DIR=F:\VAI\home\temp\clash-verge-plan\sandbox-C01"
if not exist "%CVS_APP_DIR%" mkdir "%CVS_APP_DIR%"
build\tests\C01\c01_tests.exe
