@echo off
setlocal
cd /d "%~dp0..\.."

set "VCVARS="
if exist "D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (echo vcvars64.bat not found & exit /b 1)
call "%VCVARS%" >nul 2>&1

if not exist "build\tests\S02" mkdir "build\tests\S02"
cl /nologo /O2 /MT /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /wd4002 ^
  /I src /I src\service /Fobuild\tests\S02\ /Febuild\tests\S02\svc_security_test.exe ^
  tests\S02\svc_security_test.cpp src\service\core_manager.cpp src\service\ipc_server.cpp src\service\svc_common.cpp ^
  /link advapi32.lib bcrypt.lib user32.lib shell32.lib
if errorlevel 1 exit /b 1

if not exist "build\verge-mihomo.exe" if exist "resources\bin\verge-mihomo.exe" copy /y "resources\bin\verge-mihomo.exe" "build\" >nul
build\tests\S02\svc_security_test.exe "%CD%\build\verge-mihomo.exe" "F:\VAI\home\temp\clash-verge-plan\sandbox-S02" "%CD%\build\verge-svc.exe"
exit /b %errorlevel%