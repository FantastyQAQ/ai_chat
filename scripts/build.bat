@echo off
rem Build ai_chat (run from a plain cmd, not Git Bash)
setlocal
set QTDIR=D:\sw\Qt6.12.0\6.12.1\mingw_64
set MINGWDIR=D:\sw\Qt6.12.0\Tools\mingw1510_64
set PATH=%QTDIR%\bin;%MINGWDIR%\bin;C:\Windows\System32;C:\Windows
cd /d %~dp0\..
if not exist build mkdir build
"%QTDIR%\bin\qmake.exe" ai_chat.pro -spec win32-g++
if errorlevel 1 exit /b 1
"%MINGWDIR%\bin\mingw32-make.exe" -j4
if errorlevel 1 exit /b 1
echo Build finished: release\ai_chat.exe
endlocal
