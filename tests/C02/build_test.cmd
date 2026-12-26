@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0..\.."

set "VCVARS="
if exist "D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (echo vcvars64.bat not found & exit /b 1)
call "%VCVARS%" >nul 2>&1

if not exist "build\tests\C02" mkdir "build\tests\C02"

set "INC="
if not exist "src\third_party\nlohmann\json.hpp" if exist "F:\VAI\home\temp\clash-verge-plan\sandbox-C02\inc\third_party\nlohmann\json.hpp" set "INC=/I F:\VAI\home\temp\clash-verge-plan\sandbox-C02\inc"

cl /nologo /O2 /MT /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /I src /I src\core %INC% ^
  src\core\mihomo_client.cpp src\core\core_process.cpp src\core\sysproxy.cpp src\core\autostart.cpp ^
  tests\C02\test_c02.cpp ^
  /Fobuild\tests\C02\ /Fdbuild\tests\C02\ ^
  /link /SUBSYSTEM:CONSOLE /OUT:build\tests\C02\test_c02.exe winhttp.lib wininet.lib ws2_32.lib advapi32.lib user32.lib
if errorlevel 1 exit /b 1
echo built build\tests\C02\test_c02.exe
