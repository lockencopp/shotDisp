@echo off
setlocal

rem Exports user_manual.html to user_manual.pdf using headless Edge or Chrome.
rem Usage: export_pdf.bat [input.html] [output.pdf]

set "INPUT=%~1"
if "%INPUT%"=="" set "INPUT=%~dp0user_manual.html"
set "OUTPUT=%~2"
if "%OUTPUT%"=="" set "OUTPUT=%~dpn1.pdf"
if "%~1"=="" set "OUTPUT=%~dp0user_manual.pdf"

if not exist "%INPUT%" (
  echo Input file not found: %INPUT%
  exit /b 1
)

set "BROWSER="
for %%P in (
  "%ProgramFiles(x86)%\Microsoft\Edge\Application\msedge.exe"
  "%ProgramFiles%\Microsoft\Edge\Application\msedge.exe"
  "%ProgramFiles%\Google\Chrome\Application\chrome.exe"
  "%ProgramFiles(x86)%\Google\Chrome\Application\chrome.exe"
  "%LocalAppData%\Google\Chrome\Application\chrome.exe"
) do (
  if not defined BROWSER if exist %%P set "BROWSER=%%~P"
)

if not defined BROWSER (
  echo Neither Microsoft Edge nor Google Chrome was found.
  exit /b 1
)

for %%F in ("%INPUT%") do set "INPUT_URL=file:///%%~fF"
set "INPUT_URL=%INPUT_URL:\=/%"

if exist "%OUTPUT%" del "%OUTPUT%" 2>nul
if exist "%OUTPUT%" (
  echo Cannot overwrite %OUTPUT%. Close it in any PDF viewer and try again.
  exit /b 1
)

"%BROWSER%" --headless --disable-gpu --no-pdf-header-footer --print-to-pdf="%OUTPUT%" "%INPUT_URL%"

if not exist "%OUTPUT%" (
  echo PDF export failed.
  exit /b 1
)

echo Created %OUTPUT%
endlocal
