@echo off
node "%~dp0src\cli\main.ts" %*
exit /b %ERRORLEVEL%
