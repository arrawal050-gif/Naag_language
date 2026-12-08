@echo off
setlocal
cd /d "%~dp0"

if not exist bin mkdir bin

set "EXTRA_FLAGS="
if exist "C:\mingw64\bin\g++.exe" (
    set "PATH=C:\mingw64\bin;%PATH%"
)
if exist "C:\mingw64\x86_64-w64-mingw32\lib\default-manifest.o" (
    set "EXTRA_FLAGS=-B C:/mingw64/x86_64-w64-mingw32/lib/"
)

g++ -std=c++17 -O2 -Wall -Wextra -static %EXTRA_FLAGS% -Iinclude src/autofix.cpp src/compiler.cpp src/dap.cpp src/lexer.cpp src/main.cpp src/pkg.cpp src/platform.cpp src/serializer.cpp src/stdlib.cpp src/vm.cpp -o bin\nvm.exe -lws2_32 -lgdi32 -luser32 -lwinhttp -lwinmm
if %ERRORLEVEL% neq 0 (
    echo Build failed: nvm.exe
    exit /b %ERRORLEVEL%
)
strip --strip-all bin\nvm.exe >nul 2>&1

windres src/naag_idle.rc -O coff -o bin\naag_idle_res.o
if %ERRORLEVEL% neq 0 (
    echo Build failed: windres naag_idle.rc
    exit /b %ERRORLEVEL%
)

g++ -std=c++17 -O2 -Wall -Wextra -static %EXTRA_FLAGS% -Iinclude -mwindows src/naag_idle.cpp bin\naag_idle_res.o -o bin\naag_idle.exe -lcomdlg32 -lgdi32 -luser32 -lshell32
if %ERRORLEVEL% neq 0 (
    echo Build failed: naag_idle.exe
    exit /b %ERRORLEVEL%
)
del /q bin\naag_idle_res.o >nul 2>&1
strip --strip-all bin\naag_idle.exe >nul 2>&1

echo Build succeeded: %CD%\bin\nvm.exe and %CD%\bin\naag_idle.exe
