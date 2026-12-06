@echo off

setlocal
set "GOBIN=%~dp0bin"
set "TOOL_VERSIONS=%~dp0go-tools.versions"

if not exist "%TOOL_VERSIONS%" exit /b 1
if not exist "%GOBIN%" mkdir "%GOBIN%"
go build -trimpath -ldflags="-s -w" -o "%GOBIN%\liteide-go.exe" "%~dp0src\tools\liteide-go\main.go"
if errorlevel 1 exit /b 1

for /f "usebackq tokens=1,2" %%A in ("%TOOL_VERSIONS%") do (
    call :install_tool "%%A" "%%B"
    if errorlevel 1 exit /b 1
)
exit /b 0

:install_tool
if "%~1"=="legacy" if "%LITEIDE_LEGACY_GO_TOOLS%"=="0" exit /b 0
echo install %~2 ...
go install -v -trimpath -ldflags="-s -w" "%~2"
exit /b %ERRORLEVEL%
