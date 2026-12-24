@echo off
rem Collect Qt runtime with windeployqt for release build
setlocal
set QTDIR=D:\sw\Qt6.12.0\6.12.1\mingw_64
set PATH=%QTDIR%\bin;%PATH%
cd /d %~dp0\..
if not exist pack\output mkdir pack\output
copy /y release\ai_chat.exe pack\output\ >nul
"%QTDIR%\bin\windeployqt.exe" --release --no-translations --no-opengl-sw pack\output\ai_chat.exe
endlocal
