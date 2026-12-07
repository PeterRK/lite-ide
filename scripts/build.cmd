@echo off

setlocal

for %%D in ("%~dp0..") do set "REPO=%%~fD"
set "LITEIDE_ROOT=%REPO%\liteidex"
set "BUILD_ROOT=%REPO%\build\package"
if defined QTDIR set "PATH=%QTDIR%\bin;%PATH%"

if "%~1"=="--compile" goto compile_only
if "%~1"=="--stage" goto stage_only
if "%~1"=="--deploy-qt" goto deploy_only
call :compile "%REPO%\build\obj" "%LITEIDE_ROOT%" || exit /b 1

cd /d "%LITEIDE_ROOT%"
call "%~dp0make_tools.cmd" "%REPO%\build\tools"
if ERRORLEVEL 1 goto tools_fail

if exist "%BUILD_ROOT%\liteide" rmdir /q /s "%BUILD_ROOT%\liteide"
call :stage "%BUILD_ROOT%\liteide" || exit /b 1
call :deploy_qt "%BUILD_ROOT%\liteide"
exit /b %ERRORLEVEL%

:stage_only
if "%~2"=="" (
    echo Specify a new package directory
    exit /b 1
)
call :stage "%~f2"
exit /b %ERRORLEVEL%

:stage
setlocal
set "PACKAGE=%~f1"
set "PLUGINS=%PACKAGE%\lib\liteide\plugins"
set "RESOURCES=%PACKAGE%\share\liteide"
if exist "%PACKAGE%" (
    echo Package directory already exists: "%PACKAGE%"
    exit /b 1
)
mkdir "%PACKAGE%" || exit /b 1
mkdir "%PACKAGE%\bin" || goto stage_fail
mkdir "%PLUGINS%" || goto stage_fail
mkdir "%RESOURCES%" || goto stage_fail
for %%F in (LICENSE.LGPL README.md README.zh-CN.md CONTRIBUTORS) do (
    copy /y "%REPO%\%%F" "%PACKAGE%\" || goto stage_fail
)
copy /y "%LITEIDE_ROOT%\LGPL_EXCEPTION.TXT" "%PACKAGE%\" || goto stage_fail
for %%F in (liteide.exe liteapp.dll liteide_ctrlc_stub.exe) do (
    copy /y "%REPO%\build\ide\bin\%%F" "%PACKAGE%\bin\" || goto stage_fail
)
for %%F in (liteide-go.exe gopls.exe) do (
    copy /y "%REPO%\build\tools\%%F" "%PACKAGE%\bin\" || goto stage_fail
)
if not exist "%LITEIDE_ROOT%\src\plugins\components.list" goto stage_fail
for /f "usebackq tokens=1" %%P in ("%LITEIDE_ROOT%\src\plugins\components.list") do (
    copy /y "%REPO%\build\ide\lib\liteide\plugins\%%P.dll" "%PLUGINS%\" || goto stage_fail
)
if not exist "%PLUGINS%\*.dll" goto stage_fail
xcopy "%LITEIDE_ROOT%\resources\*" "%RESOURCES%\" /e /y /i || goto stage_fail
copy /y "%REPO%\packaging\windows\qt.conf" "%RESOURCES%\" || goto stage_fail
pushd "%LITEIDE_ROOT%" || goto stage_fail
go run "%REPO%\tools\exportqrc\main.go" -root . -out "%RESOURCES%\liteapp\qrc"
set "EXPORT_EXIT=%ERRORLEVEL%"
popd
if not "%EXPORT_EXIT%"=="0" goto stage_fail
if not exist "%REPO%\scripts\retired-resources.list" goto stage_fail
for /f "usebackq delims=" %%F in ("%REPO%\scripts\retired-resources.list") do (
    call :remove_resource "%%F" || goto stage_fail
)
endlocal
exit /b 0

:remove_resource
set "RELATIVE=%~1"
set "ITEM=%RESOURCES%\%RELATIVE:/=\%"
if exist "%ITEM%\" (
    rmdir /s /q "%ITEM%" || exit /b 1
) else if exist "%ITEM%" (
    del /f /q "%ITEM%" || exit /b 1
)
exit /b 0

:stage_fail
echo Could not assemble the LiteIDE package: "%PACKAGE%"
rmdir /q /s "%PACKAGE%"
endlocal
exit /b 1

:compile_only
if "%~2"=="" (
    echo Specify the build directory
    exit /b 1
)
set "PROJECT=%LITEIDE_ROOT%"
if not "%~3"=="" set "PROJECT=%~f3"
call :compile "%~f2" "%PROJECT%"
exit /b %ERRORLEVEL%

:compile
where qmake >nul 2>&1 || goto qmake_missing
set "QT_VERSION="
for /f "delims=" %%V in ('qmake -query QT_VERSION') do set "QT_VERSION=%%V"
if not "%QT_VERSION:~0,2%"=="6." goto qt_version_fail
where link.exe || goto build_fail
if not exist "%~1" (
    mkdir "%~1" || goto build_fail
)
cd /d "%~1" || goto build_fail
qmake -spec win32-msvc "%~2" "CONFIG+=release" "CONFIG-=precompile_header" || goto build_fail
nmake || goto build_fail
exit /b 0

:deploy_only
if "%~2"=="" (
    echo Specify the package directory
    exit /b 1
)
call :deploy_qt "%~f2"
exit /b %ERRORLEVEL%

:deploy_qt
where windeployqt >nul 2>&1 || goto deploy_missing
if not exist "%~1\bin\liteapp.dll" goto deploy_fail
windeployqt --no-opengl-sw --dir "%~1\bin" "%~1\bin\liteapp.dll" || goto deploy_fail
rem Some Qt modules are imported solely by LiteIDE plugins.
for %%F in ("%~1\lib\liteide\plugins\*.dll") do (
    windeployqt --no-opengl-sw --dir "%~1\bin" "%%~fF" || goto deploy_fail
)
exit /b 0

:deploy_missing
echo error, windeployqt not found in PATH
exit /b 1

:deploy_fail
echo error, windeployqt failed
exit /b 1

:qmake_missing
echo error, qmake not found in PATH
exit /b 1

:qt_version_fail
echo error, qmake is not Qt 6
exit /b 1

:build_fail
echo error, Qt 6 build failed
exit /b 1

:tools_fail
echo error, Go tools build failed
exit /b 1
