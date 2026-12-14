@echo off
rem Build the EM exposure trainer: bin\mlm.exe (GUI) and bin\mlm-console.exe.
rem Normal path uses make (classroom PCs have MinGW make on PATH); the
rem fallback drives g++ directly, so the build works even without make.
rem Run this from the folder that contains it (or via "build.bat").

setlocal
cd /d "%~dp0"

where make >nul 2>nul
if not errorlevel 1 (
    make all
    if not errorlevel 1 goto :ok
    goto :fail
)

where mingw32-make >nul 2>nul
if not errorlevel 1 (
    mingw32-make all
    if not errorlevel 1 goto :ok
    goto :fail
)

echo make not found - building directly with g++...
if not exist bin mkdir bin
g++ -std=c++17 -Wall -Wextra -Wpedantic -g -O0 -Isrc -c src/physics.cpp -o bin/physics.o || goto :fail
g++ -std=c++17 -Wall -Wextra -Wpedantic -g -O0 -Isrc -c src/session.cpp -o bin/session.o || goto :fail
g++ -std=c++17 -Wall -Wextra -Wpedantic -g -O0 -Isrc -c src/report.cpp -o bin/report.o || goto :fail
g++ -std=c++17 -Wall -Wextra -Wpedantic -g -O0 -Isrc -DMLM_GUI -c src/main.cpp -o bin/main-gui.o || goto :fail
g++ -std=c++17 -Wall -Wextra -Wpedantic -g -O0 -Isrc -c src/main.cpp -o bin/main-cli.o || goto :fail
g++ bin/physics.o bin/session.o bin/report.o bin/main-gui.o -o bin/mlm.exe -mwindows -lgdi32 -luser32 -lshell32 || goto :fail
g++ bin/physics.o bin/session.o bin/report.o bin/main-cli.o -o bin/mlm-console.exe || goto :fail

:ok
echo.
echo Build OK: bin\mlm.exe (GUI) and bin\mlm-console.exe (console)
exit /b 0

:fail
echo.
echo BUILD FAILED - check that g++ (MinGW) is on PATH.
exit /b 1
