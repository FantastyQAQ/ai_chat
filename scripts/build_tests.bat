@echo off
rem Build and run unit tests (one suite per invocation so QtTest output files stay separate)
setlocal enabledelayedexpansion
set QTDIR=D:\sw\Qt6.12.0\6.12.1\mingw_64
set MINGWDIR=D:\sw\Qt6.12.0\Tools\mingw1510_64
set PATH=%QTDIR%\bin;%MINGWDIR%\bin;C:\Windows\System32;C:\Windows
cd /d %~dp0\..\tests
"%QTDIR%\bin\qmake.exe" ai_chat_tests.pro -spec win32-g++
if errorlevel 1 exit /b 1
"%MINGWDIR%\bin\mingw32-make.exe" -j4
if errorlevel 1 exit /b 1
if not exist build mkdir build
set TEST_EXIT=0
for %%S in (sse translator serialization retry attachment history provider data_dir controller token_stats) do (
    set AI_CHAT_TEST_SUITE=%%S
    release\ai_chat_tests.exe -o build\test_%%S.txt,txt
    if not "!errorlevel!"=="0" set TEST_EXIT=1
    if exist build\test_%%S.txt type build\test_%%S.txt
)
set AI_CHAT_TEST_SUITE=
if not "%TEST_EXIT%"=="0" exit /b 1
endlocal
