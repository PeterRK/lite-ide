@echo off

setlocal

for %%D in ("%~dp0..") do set "REPO=%%~fD"
set "LITEIDE_ROOT=%REPO%\liteidex"
set "BUILD_ROOT=%REPO%\build\package"
if not exist "%REPO%\build\obj" mkdir "%REPO%\build\obj" || exit /b 1
cd /d "%REPO%\build\obj" || exit /b 1
if defined QTDIR set "PATH=%QTDIR%\bin;%PATH%"

where qmake >nul 2>&1 || goto qmake_missing
for /f "delims=" %%V in ('qmake -query QT_VERSION') do set "QT_VERSION=%%V"
if not "%QT_VERSION:~0,2%"=="6." goto qt_version_fail

qmake -spec win32-msvc "%LITEIDE_ROOT%" "CONFIG+=release" "CONFIG-=precompile_header"
if ERRORLEVEL 1 goto build_fail
nmake
if ERRORLEVEL 1 goto build_fail

cd /d "%LITEIDE_ROOT%"
call "%~dp0make_tools.cmd" "%REPO%\build\tools"
if ERRORLEVEL 1 goto tools_fail

if not exist "%BUILD_ROOT%" mkdir "%BUILD_ROOT%" || exit /b 1
cd /d "%BUILD_ROOT%" || exit /b 1
if exist liteide rmdir /q /s liteide
mkdir liteide\bin
mkdir liteide\lib\liteide\plugins
mkdir liteide\share\liteide

copy "%LITEIDE_ROOT%\LICENSE.LGPL" liteide\
copy "%LITEIDE_ROOT%\LGPL_EXCEPTION.TXT" liteide\
copy "%LITEIDE_ROOT%\..\README.md" liteide\
copy "%LITEIDE_ROOT%\..\CONTRIBUTORS" liteide\
for %%F in (liteide.exe liteapp.dll liteide_ctrlc_stub.exe) do (
    copy "%REPO%\build\ide\bin\%%F" liteide\bin\ || goto build_fail
)
copy "%REPO%\build\tools\gopls.exe" liteide\bin\ || goto tools_fail
copy "%REPO%\build\tools\liteide-go.exe" liteide\bin\ || goto tools_fail
xcopy "%REPO%\build\ide\lib\liteide\plugins\*.dll" liteide\lib\liteide\plugins /y
for %%P in (liteenv bookmarks liteide_smoke golangcode golangpresent gdbdebugger makefileproject profileproject qsqleditor fakevimedit filebrowser golangpackage golangtool golangplay golanglint liteshell rustedit) do (
    if exist "liteide\lib\liteide\plugins\%%P.dll" del "liteide\lib\liteide\plugins\%%P.dll"
    if exist "liteide\lib\liteide\plugins\%%Pd.dll" del "liteide\lib\liteide\plugins\%%Pd.dll"
)
xcopy "%LITEIDE_ROOT%\resources" liteide\share\liteide /e /y /i
copy /y "%REPO%\packaging\windows\qt.conf" liteide\share\liteide\ || exit /b 1
go run "%REPO%\tools\exportqrc\main.go" -root "%LITEIDE_ROOT%" -out "liteide\share\liteide\liteapp\qrc"
if ERRORLEVEL 1 goto tools_fail
for %%F in (liteide\share\liteide\liteapp\mimetype\qsqleditor.xml liteide\share\liteide\packages\go\godoc\finddoc.html) do if exist "%%F" del "%%F"
for %%T in (default gray) do if exist "liteide\share\liteide\liteapp\qrc\%%T\bookmarks" rmdir /s /q "liteide\share\liteide\liteapp\qrc\%%T\bookmarks"
where windeployqt >nul 2>&1 || goto deploy_missing

for %%F in (
  liteide\lib\liteide\plugins\liteeditor.dll
  liteide\lib\liteide\plugins\welcome.dll
  liteide\lib\liteide\plugins\litebuild.dll
  liteide\lib\liteide\plugins\dlvdebugger.dll
  liteide\bin\liteapp.dll
) do (
  windeployqt --dir liteide\bin %%F
  if ERRORLEVEL 1 goto deploy_fail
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
