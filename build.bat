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

g++ -std=c++17 -O2 -Wall -Wextra -static %EXTRA_FLAGS% -Iinclude src/*.cpp -o D:\Naag_language\bin\nvm.exe -lws2_32 -lgdi32 -luser32 -lwinhttp -lwinmm
if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b %ERRORLEVEL%
)
strip --strip-all D:\Naag_language\bin\nvm.exe >nul 2>&1

echo Build succeeded: D:\Naag_language\bin\nvm.exe
