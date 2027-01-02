@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

set "VCVARS="
if exist "D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=D:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (echo vcvars64.bat not found & exit /b 1)
call "%VCVARS%" >nul 2>&1

if not exist "build\obj" mkdir "build\obj"

rc /nologo /fo build\obj\app.res res\app.rc
if errorlevel 1 exit /b 1

set "SRCS="
if exist "src\render\*.cpp" for %%f in (src\render\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\core\*.cpp" for %%f in (src\core\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\platform\*.cpp" for %%f in (src\platform\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\ui\main\*.cpp" for %%f in (src\ui\main\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\ui\widgets\*.cpp" for %%f in (src\ui\widgets\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\ui\pages\*.cpp" for %%f in (src\ui\pages\*.cpp) do set "SRCS=!SRCS! %%f"
if exist "src\third_party\yaml-cpp\src\*.cpp" for %%f in (src\third_party\yaml-cpp\src\*.cpp) do set "SRCS=!SRCS! %%f"

cl /nologo /O2 /MT /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /wd4002 /wd4251 /wd4273 /wd4275 /DYAML_CPP_STATIC_DEFINE ^
  /I src /I src\third_party\yaml-cpp\include ^
  /Fobuild\obj\ /Fdbuild\obj\ ^
  !SRCS! build\obj\app.res ^
  /link /SUBSYSTEM:WINDOWS /OUT:build\ClashVergeSlim.exe /IMPLIB:build\obj\ClashVergeSlim.lib ^
  d3d11.lib dxgi.lib dcomp.lib d2d1.lib dwrite.lib uuid.lib ole32.lib oleaut32.lib ^
  shcore.lib shell32.lib advapi32.lib user32.lib gdi32.lib winhttp.lib wininet.lib bcrypt.lib ^
  windowscodecs.lib ws2_32.lib iphlpapi.lib comdlg32.lib
if errorlevel 1 exit /b 1

rem Defaults: core exe at build\ root; GeoIP data under build\data\ (the app data dir; copied from resources\ when missing)
if not exist "build\verge-mihomo.exe" if exist "resources\bin\verge-mihomo.exe" copy /y "resources\bin\verge-mihomo.exe" "build\" >nul
if not exist "build\data" mkdir "build\data"
if not exist "build\data\Country.mmdb" if exist "resources\geo\Country.mmdb" copy /y "resources\geo\Country.mmdb" "build\data\" >nul
if not exist "build\data\geoip.dat" if exist "resources\geo\geoip.dat" copy /y "resources\geo\geoip.dat" "build\data\" >nul
if not exist "build\data\geosite.dat" if exist "resources\geo\geosite.dat" copy /y "resources\geo\geosite.dat" "build\data\" >nul
if not exist "build\data\ASN.mmdb" if exist "resources\geo\ASN.mmdb" copy /y "resources\geo\ASN.mmdb" "build\data\" >nul
if exist "data\language" (
  if not exist "build\data\language" mkdir "build\data\language"
  copy /y "data\language\*.json" "build\data\language\" >nul
)
echo built build\ClashVergeSlim.exe
