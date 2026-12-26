@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
if not defined WMP_OUT exit /b 2
if not defined WMP_TEST exit /b 2
if not exist "%WMP_OUT%\NpcPose.obj" exit /b 2
set "VSROOT="
for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%WMP_OUT%" || exit /b 1
set "TESTS=%ROOT%\tests"
set "CXX=/nologo /std:c++latest /utf-8 /O2 /MT /W4 /EHsc /DUNICODE /D_UNICODE /DZYDIS_STATIC_BUILD /DZYCORE_STATIC_BUILD"
set "BASE=Settings.obj NpcLabels.obj NpcVariants.obj Zydis.obj safetyhook.obj"
set "NPC=Game.obj HunterVariants.obj NpcPose.obj %BASE%"
set "UI=WorldUploadHeap.obj NpcRuntime.obj %NPC%"
set "LIBS=/link user32.lib gdi32.lib dwmapi.lib gdiplus.lib comctl32.lib"
for %%F in (test_upload_heap test_npc_pose test_npc_runtime test_outfits test_wardrobe test_peer_refresh test_hub test_lifetime test_handler test_npc_sync test_peer_sync) do (
  call :check %%F
  if errorlevel 1 exit /b 1
)
popd
exit /b 0

:check
set "OBJS=%UI%"
if "%~1"=="test_upload_heap" set "OBJS="
if "%~1"=="test_npc_sync" set "OBJS="
if "%~1"=="test_npc_pose" set "OBJS=NpcPose.obj"
if "%~1"=="test_npc_runtime" set "OBJS=%NPC%"
if "%~1"=="test_outfits" set "OBJS=%NPC%"
if "%~1"=="test_peer_refresh" set "OBJS=%BASE%"
if "%~1"=="test_peer_sync" set "OBJS=%BASE%"
cl %CXX% /I"%ROOT%\third_party\safetyhook" "%TESTS%\%~1.cpp" %OBJS% /Fe"%WMP_OUT%\%~1.exe" %LIBS%
if errorlevel 1 exit /b 1
set "DATA=%WMP_TEST%\%~1"
mkdir "%DATA%\images" || exit /b 1
mkdir "%DATA%\fixture" || exit /b 1
set "ARGS="%DATA%\fixture" "%DATA%\images""
if "%~1"=="test_outfits" set "ARGS="%DATA%\fixture""
if "%~1"=="test_peer_refresh" set "ARGS="%DATA%\fixture""
if "%~1"=="test_npc_pose" set "ARGS="
if "%~1"=="test_npc_runtime" set "ARGS="
"%WMP_OUT%\%~1.exe" %ARGS% > "%DATA%\results.log" 2>&1
rem Native exceptions also return negative exit codes on Windows.
if not "%ERRORLEVEL%"=="0" (
  echo FAIL %~1 exit code %ERRORLEVEL%
  type "%DATA%\results.log"
  exit /b 1
)
echo PASS %~1
exit /b 0
