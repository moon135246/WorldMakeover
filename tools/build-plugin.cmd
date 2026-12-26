@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
if not defined WMP_OUT set "WMP_OUT=%ROOT%\build"
if not "%~1"=="" if /i not "%~1"=="--test-only" (
  echo Usage: build.cmd [--test-only]
  exit /b 2
)
set "WMP_MAJOR="
set "WMP_MINOR="
set "WMP_PATCH="
for /f "usebackq tokens=1,2,3" %%A in ("%ROOT%\src\Version.h") do (
  if "%%A"=="#define" if "%%B"=="WMP_MAJOR" set "WMP_MAJOR=%%C"
  if "%%A"=="#define" if "%%B"=="WMP_MINOR" set "WMP_MINOR=%%C"
  if "%%A"=="#define" if "%%B"=="WMP_PATCH" set "WMP_PATCH=%%C"
)
if not defined WMP_MAJOR exit /b 2
if not defined WMP_MINOR exit /b 2
if not defined WMP_PATCH exit /b 2
set "VERSION=%WMP_MAJOR%.%WMP_MINOR%.%WMP_PATCH%"
set "DIST=%ROOT%\发布"
if defined WMP_RELEASES set "DIST=%WMP_RELEASES%\%VERSION%"
set "PKG=%DIST%\nativePC\plugins"
set "OUT=%WMP_OUT%"
set "TEMP=%OUT%\temp\WMP%WMP_MAJOR%%WMP_MINOR%%WMP_PATCH%\compiler"
set "TMP=%TEMP%"
if not exist "%TEMP%" mkdir "%TEMP%" || exit /b 1
set "VSROOT="
for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
set "LIBDIR=%ROOT%\third_party\safetyhook"
set "SRC=%ROOT%\src"
echo World Makeover %VERSION% ^(x64^)
pushd "%OUT%" || exit /b 1
rc /nologo /c65001 /i "%SRC%" /fo WorldMakeover.res "%SRC%\WorldMakeover.rc"
if errorlevel 1 exit /b 1
rem Keep local build paths out of Zydis assertion strings.
pushd "%LIBDIR%" || exit /b 1
cl /nologo /experimental:deterministic /pathmap:"%ROOT%"=WorldMakeover /TC /O2 /MT /c /DZYDIS_STATIC_BUILD /DZYCORE_STATIC_BUILD /I"%LIBDIR%" Zydis.c /Fo"%OUT%\Zydis.obj"
if errorlevel 1 exit /b 1
popd
cl /nologo /experimental:deterministic /pathmap:"%ROOT%"=WorldMakeover /std:c++latest /utf-8 /O2 /MT /W4 /EHsc /LD /DUNICODE /D_UNICODE /DZYDIS_STATIC_BUILD /DZYCORE_STATIC_BUILD /I"%LIBDIR%" "%SRC%\Plugin.cpp" "%SRC%\WorldUploadHeap\WorldUploadHeap.cpp" "%SRC%\Game.cpp" "%SRC%\HunterVariants.cpp" "%SRC%\Settings.cpp" "%SRC%\NpcLabels.cpp" "%SRC%\NpcRuntime.cpp" "%SRC%\NpcPose.cpp" "%SRC%\NpcVariants.cpp" "%SRC%\Panel.cpp" "%LIBDIR%\safetyhook.cpp" Zydis.obj WorldMakeover.res /FeWorldMakeover.dll /link /Brepro /INCREMENTAL:NO user32.lib gdi32.lib dwmapi.lib gdiplus.lib comctl32.lib
if errorlevel 1 exit /b 1
popd
pushd "%OUT%" || exit /b 1
cl /nologo /experimental:deterministic /pathmap:"%ROOT%"=WorldMakeover /std:c++latest /utf-8 /O2 /MT /W4 /EHsc /LD "%SRC%\AsteraFrame.cpp" /Feworld_makeover_frame.dll /link /Brepro /INCREMENTAL:NO
if errorlevel 1 exit /b 1
popd
if /i "%~1"=="--test-only" exit /b 0
set "ALDIR=%DIST%\AsteraLoader\plugins\world_makeover_frame"
if not exist "%ALDIR%" mkdir "%ALDIR%" || exit /b 1
copy /y "%OUT%\world_makeover_frame.dll" "%ALDIR%\" >nul || exit /b 1
copy /y "%ROOT%\third_party\al\LICENSE" "%ALDIR%\LICENSE.AsteraLoader.txt" >nul || exit /b 1
if not exist "%PKG%\WorldMakeover\licenses" mkdir "%PKG%\WorldMakeover\licenses" || exit /b 1
copy /y "%OUT%\WorldMakeover.dll" "%PKG%\WorldMakeover.dll" >nul || exit /b 1
copy /y "%ROOT%\LICENSE" "%PKG%\WorldMakeover\LICENSE.txt" >nul || exit /b 1
copy /y "%ROOT%\THIRD_PARTY_NOTICES.md" "%PKG%\WorldMakeover\" >nul || exit /b 1
copy /y "%ROOT%\CHANGELOG.md" "%PKG%\WorldMakeover\更新日志.md" >nul || exit /b 1
for %%F in (LICENSE.SafetyHook LICENSE.Zydis LICENSE.Zycore WorldDiff-LICENSE.txt WorldShapeKeys-LICENSE.txt WorldPluginHub-LICENSE.txt) do copy /y "%ROOT%\licenses\%%F" "%PKG%\WorldMakeover\licenses\%%F" >nul || exit /b 1
echo Staged "%PKG%\WorldMakeover.dll"
exit /b 0
