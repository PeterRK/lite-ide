@echo off
setlocal
if not defined LITEIDE_ROOT set "LITEIDE_ROOT=%~dp0..\liteidex"
if defined QTDIR set "PATH=%QTDIR%\bin;%PATH%"

for %%L in (zh zh_TW de fr ja ru uk) do (
    lrelease -compress "%LITEIDE_ROOT%\translations\liteide_%%L.ts" -qm "%LITEIDE_ROOT%\resources\translations\liteide_%%L.qm"
    if errorlevel 1 exit /b 1
)
exit /b 0
