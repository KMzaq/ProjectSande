@echo off
setlocal
rem Use a process-scoped policy for this local script on Windows PowerShell.
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0ue.ps1" %*
exit /b %ERRORLEVEL%
