@echo off
setlocal
chcp 65001 >nul
set "WMP_OUT=%~dp0build"
set "WMP_RELEASES="
call "%~dp0tools\build-plugin.cmd" %*
exit /b %ERRORLEVEL%
