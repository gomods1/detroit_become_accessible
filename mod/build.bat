@echo off
rem Builds build\dinput8.dll (x64, RelWithDebInfo). Then run deploy.ps1 to copy it into the game.
cd /d "%~dp0"
rem Header dependencies: ninja reads them from cl /showIncludes lines ("Nota: inclusion del archivo:" here). Objects
rem compiled from a console whose codepage garbles that prefix get no dependencies, so a header change leaves them
rem stale (2026-12-02: a gesture::Spec member added in gesture.h, reconstruct.cpp not rebuilt, crash in ~Spec).
rem After building, any object without dependencies is rebuilt from scratch.
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build\build.ninja cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo || exit /b 1
cmake --build build || exit /b 1
ninja -C build -t deps | findstr /C:"#deps 0" >nul && (echo objects without header dependencies: clean rebuild & cmake --build build --clean-first || exit /b 1)
ninja -C build -t deps | findstr /C:"#deps 0" && (echo WARNING: header dependencies still missing & exit /b 1)
exit /b 0
