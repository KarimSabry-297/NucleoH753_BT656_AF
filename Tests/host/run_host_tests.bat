@echo off
rem Build and run the host-side service tests with the Visual Studio toolchain.
setlocal
set ROOT=%~dp0..\..
set OUT=%~dp0build
if not exist "%OUT%" mkdir "%OUT%"

call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
  echo ERROR: vcvars64.bat not found. Adjust the path in run_host_tests.bat.
  exit /b 1
)

cl /nologo /W4 /O2 /Fe:"%OUT%\test_services.exe" /Fo:"%OUT%\\" ^
  /I"%ROOT%\Services\Inc" ^
  "%~dp0test_services.c" ^
  "%ROOT%\Services\Src\bt656_luma.c" ^
  "%ROOT%\Services\Src\focus_metric.c" ^
  "%ROOT%\Services\Src\focus_sweep.c"
if errorlevel 1 exit /b 1

"%OUT%\test_services.exe"
exit /b %errorlevel%
