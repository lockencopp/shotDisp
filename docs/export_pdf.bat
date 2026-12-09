@echo off
setlocal

rem Exports user_manual.html to user_manual.pdf using WeasyPrint.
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

where weasyprint >nul 2>nul
if errorlevel 1 (
  echo WeasyPrint was not found. Install it and add it to PATH.
  exit /b 1
)

weasyprint --stylesheet "%~dp0manual_pdf.css" "%INPUT%" "%OUTPUT%"
if errorlevel 1 (
  echo PDF export failed.
  exit /b 1
)

if not exist "%OUTPUT%" (
  echo PDF export failed.
  exit /b 1
)

echo Created %OUTPUT%
endlocal
