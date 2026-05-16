@echo off
setlocal
cd /d "%~dp0"

if not exist "assets\app.png" (
    echo Put your PNG icon at assets\app.png before building.
    exit /b 1
)

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1

cmake --build build --config Release
if errorlevel 1 exit /b 1

echo.
echo Done. EXE location:
echo   build\AutoRearm.exe
echo If you build with Visual Studio generator, check:
echo   build\Release\AutoRearm.exe
