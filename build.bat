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

windres src/naag_idle.rc -O coff -o bin\naag_idle_res.o
if %ERRORLEVEL% neq 0 (
    echo Build failed: windres naag_idle.rc
    exit /b %ERRORLEVEL%
)

gcc -O2 -c third_party/monocypher/monocypher.c -Ithird_party/monocypher -o bin\monocypher.o
if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%
gcc -O2 -c third_party/monocypher/monocypher-ed25519.c -Ithird_party/monocypher -o bin\monocypher_ed.o
if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%
gcc -O2 -c third_party/miniz/miniz.c -Ithird_party/miniz -o bin\miniz.o
if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%
gcc -O2 -c third_party/miniz/miniz_tdef.c -Ithird_party/miniz -o bin\miniz_tdef.o
if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%
gcc -O2 -c third_party/miniz/miniz_tinfl.c -Ithird_party/miniz -o bin\miniz_tinfl.o
if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%
gcc -O2 -c third_party/miniz/miniz_zip.c -Ithird_party/miniz -o bin\miniz_zip.o
if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%

g++ -std=c++17 -O2 -Wall -Wextra -static %EXTRA_FLAGS% -Iinclude -Ithird_party/monocypher -Ithird_party/miniz src/autofix.cpp src/compiler.cpp src/dap.cpp src/lexer.cpp src/main.cpp src/native_crypto.cpp src/native_registry.cpp src/pkg.cpp src/platform.cpp src/serializer.cpp src/stdlib.cpp src/vm.cpp bin\monocypher.o bin\monocypher_ed.o bin\miniz.o bin\miniz_tdef.o bin\miniz_tinfl.o bin\miniz_zip.o bin\naag_idle_res.o -o bin\nvm.exe -lws2_32 -lgdi32 -luser32 -lwinhttp -lwinmm -lbcrypt -ladvapi32
if %ERRORLEVEL% neq 0 (
    echo Build failed: nvm.exe
    exit /b %ERRORLEVEL%
)
del /q bin\monocypher.o bin\monocypher_ed.o bin\miniz.o bin\miniz_tdef.o bin\miniz_tinfl.o bin\miniz_zip.o >nul 2>&1
strip --strip-all bin\nvm.exe >nul 2>&1

g++ -std=c++17 -O2 -Wall -Wextra -static %EXTRA_FLAGS% -Iinclude -mwindows src/naag_idle.cpp src/studio_beginner.cpp bin\naag_idle_res.o -o bin\naag_idle.exe -lcomdlg32 -lgdi32 -luser32 -lshell32 -lole32 -loleacc -luuid
if %ERRORLEVEL% neq 0 (
    echo Build failed: naag_idle.exe
    exit /b %ERRORLEVEL%
)
del /q bin\naag_idle_res.o >nul 2>&1
strip --strip-all bin\naag_idle.exe >nul 2>&1

echo Build succeeded: %CD%\bin\nvm.exe and %CD%\bin\naag_idle.exe
