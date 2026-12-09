@echo off

setlocal
set "OUTPUT=%~dp0..\build\tools"
if not "%~1"=="" set "OUTPUT=%~f1"
if not exist "%OUTPUT%" (
    mkdir "%OUTPUT%" || exit /b 1
)
go build -trimpath -ldflags="-s -w" -o "%OUTPUT%\liteide-go.exe" "%~dp0..\liteide\src\tools\liteide-go\main.go"
exit /b %ERRORLEVEL%
