@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
if "%~1"=="" exit /b 2
for %%I in ("%~1") do set "OUT=%%~fI"
set "TEMP=%OUT%\tmp"
set "TMP=%TEMP%"
if not exist "%TEMP%" mkdir "%TEMP%" || exit /b 1
set "VSROOT="
for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%OUT%" || exit /b 1
cl /nologo /std:c++latest /utf-8 /O2 /MT /W4 /EHsc /DUNICODE /D_UNICODE "%ROOT%\tests\test_mesh_gpu.cpp" "%ROOT%\tests\MeshProxy.cpp" /Fe:test_mesh_gpu.exe
if errorlevel 1 exit /b 1
if /i "%~2"=="--hardware" (
  "%OUT%\test_mesh_gpu.exe" --hardware
) else (
  "%OUT%\test_mesh_gpu.exe"
)
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
