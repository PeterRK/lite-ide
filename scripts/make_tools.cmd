@echo off

setlocal
set "GOBIN=%~dp0..\build\tools"
if not "%~1"=="" set "GOBIN=%~f1"
set "GOPLS_VERSION_FILE=%~dp0gopls.version"

if not exist "%GOPLS_VERSION_FILE%" exit /b 1
if not exist "%GOBIN%" mkdir "%GOBIN%"
go build -trimpath -ldflags="-s -w" -o "%GOBIN%\liteide-go.exe" "%~dp0..\liteidex\src\tools\liteide-go\main.go"
if errorlevel 1 exit /b 1

set /p GOPLS_MODULE=<"%GOPLS_VERSION_FILE%"
go install -v -trimpath -ldflags="-s -w" "%GOPLS_MODULE%"
exit /b %ERRORLEVEL%
