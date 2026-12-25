@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

rem Release ???????????????????
set "VCVARS="
if exist "D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (echo vcvars64.bat not found & exit /b 1)
call "%VCVARS%" >nul 2>&1

if not exist "build\release" mkdir "build\release"
if not exist "build\obj-release" mkdir "build\obj-release"
if not exist "build\obj-release\svc" mkdir "build\obj-release\svc"

rc /nologo /fo build\obj-release\app.res res\app.rc
if errorlevel 1 exit /b 1

set "SRCS="
if exist "src\render\*.cpp" for %%f in (src\render\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\core\*.cpp" for %%f in (src\core\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\platform\*.cpp" for %%f in (src\platform\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\ui\main\*.cpp" for %%f in (src\ui\main\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\ui\widgets\*.cpp" for %%f in (src\ui\widgets\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\ui\pages\*.cpp" for %%f in (src\ui\pages\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\third_party\yaml-cpp\src\*.cpp" for %%f in (src\third_party\yaml-cpp\src\*.cpp) do set "SRCS=!SRCS! %%f"

cl /nologo /O2 /MT /GL /DNDEBUG /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /wd4002 /wd4251 /wd4273 /wd4275 /DYAML_CPP_STATIC_DEFINE ^
  /I src /I src\third_party\yaml-cpp\include ^
  /Fobuild\obj-release\ /Fdbuild\obj-release\ ^
  !SRCS! build\obj-release\app.res ^
  /link /LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS /OUT:build\release\ClashVergeNative.exe /IMPLIB:build\obj-release\ClashVergeNative.lib ^
  d3d11.lib dxgi.lib dcomp.lib d2d1.lib dwrite.lib uuid.lib ole32.lib oleaut32.lib ^
  shcore.lib shell32.lib advapi32.lib user32.lib gdi32.lib winhttp.lib wininet.lib bcrypt.lib ^
  windowscodecs.lib ws2_32.lib comdlg32.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 /MT /GL /DNDEBUG /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /wd4002 ^
  /I src /Fobuild\obj-release\svc\ /Fdbuild\obj-release\svc\ ^
  src\service\*.cpp ^
  /link /LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:CONSOLE /OUT:build\release\verge-svc.exe /IMPLIB:build\obj-release\verge-svc.lib ^
  advapi32.lib user32.lib shell32.lib kernel32.lib
if errorlevel 1 exit /b 1

echo built build\release\ClashVergeNative.exe
echo built build\release\verge-svc.exe
