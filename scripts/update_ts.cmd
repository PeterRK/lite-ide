@echo off
setlocal
if not defined LITEIDE_ROOT set "LITEIDE_ROOT=%~dp0..\liteide"
for %%D in ("%LITEIDE_ROOT%\..") do set "PROJECT=%%~fD"
if defined QTDIR set "CMAKE_PREFIX_PATH=%QTDIR%;%CMAKE_PREFIX_PATH%"

set "BUILD_DIR=%PROJECT%\build\translations"
cmake -S "%PROJECT%" -B "%BUILD_DIR%" -G Ninja -DLITEIDE_UPDATE_TRANSLATIONS=ON || exit /b 1
cmake --build "%BUILD_DIR%" --target update_translations
exit /b %ERRORLEVEL%
