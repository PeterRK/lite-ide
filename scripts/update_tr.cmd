@echo off
setlocal
if not defined LITEIDE_ROOT set "LITEIDE_ROOT=%~dp0..\liteide"
if defined QTDIR set "PATH=%QTDIR%\bin;%PATH%"

for %%L in ("%LITEIDE_ROOT%\i18n\liteide_*.ts") do (
    lrelease -compress "%%~fL" -qm "%LITEIDE_ROOT%\resources\translations\%%~nL.qm"
    if errorlevel 1 exit /b 1
)
exit /b 0
