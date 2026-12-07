@echo off
setlocal
if not defined LITEIDE_ROOT set "LITEIDE_ROOT=%~dp0..\liteidex"
if defined QTDIR set "PATH=%QTDIR%\bin;%PATH%"

lupdate -no-obsolete "%LITEIDE_ROOT%\liteidex.pro"
exit /b %ERRORLEVEL%
