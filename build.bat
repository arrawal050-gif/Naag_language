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

g++ -std=c++17 -O2 -Wall -Wextra -static %EXTRA_FLAGS% -Iinclude src/autofix.cpp src/compiler.cpp src/dap.cpp src/lexer.cpp src/main.cpp src/serializer.cpp src/stdlib.cpp src/vm.cpp -o D:\Naag_language\bin\nvm.exe -lws2_32 -lgdi32 -luser32 -lwinhttp -lwinmm
if %ERRORLEVEL% neq 0 (
    echo Build failed: nvm.exe
    exit /b %ERRORLEVEL%
)
strip --strip-all D:\Naag_language\bin\nvm.exe >nul 2>&1

g++ -std=c++17 -O2 -Wall -Wextra -static %EXTRA_FLAGS% -mwindows src/naag_idle.cpp -o D:\Naag_language\bin\naag_idle.exe -lcomdlg32 -lgdi32 -luser32 -lshell32
if %ERRORLEVEL% neq 0 (
    echo Build failed: naag_idle.exe
    exit /b %ERRORLEVEL%
)
strip --strip-all D:\Naag_language\bin\naag_idle.exe >nul 2>&1

echo Build succeeded: D:\Naag_language\bin\nvm.exe and D:\Naag_language\bin\naag_idle.exe
