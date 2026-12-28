@echo off
rem Puts the build from dist-qt6 over the installed D:\Programs\SciDavIs; the settings there stay as they are.
rem Another folder or only a list of the files: install-local.cmd -Target E:\SciDAVis   install-local.cmd -Preview
pwsh -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\install-local.ps1" %*
set RC=%ERRORLEVEL%
if not defined NOPAUSE pause
exit /b %RC%
