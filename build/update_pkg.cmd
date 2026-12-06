@echo off

setlocal
if not defined LITEIDE_ROOT set "LITEIDE_ROOT=%CD%\..\liteidex"
pushd "%LITEIDE_ROOT%" || exit /b 1
call make_tools.cmd
set "TOOLS_STATUS=%ERRORLEVEL%"
popd
exit /b %TOOLS_STATUS%
