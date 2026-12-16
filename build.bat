@echo off
rem Compila Kiri (y su motor, Angelical Engine) con Visual Studio 2022 (Build Tools) + Ninja
setlocal
set "VSDEV="
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VSDEV=%%i"
if "%VSDEV%"=="" (
  echo No se encontro Visual Studio 2022. Instala "Desktop development with C++".
  exit /b 1
)
call "%VSDEV%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "CFG=%1"
if "%CFG%"=="" set "CFG=Release"
cmake -S "%~dp0." -B "%~dp0build" -G Ninja -DCMAKE_BUILD_TYPE=%CFG% || exit /b 1
cmake --build "%~dp0build" --parallel || exit /b 1
echo.
echo Listo: build\bin\horizonte_game.exe
