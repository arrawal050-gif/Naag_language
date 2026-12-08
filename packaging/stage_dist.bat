@echo off
setlocal
cd /d "%~dp0\.."

set "STAGE=%CD%\dist_pkg"

echo [1/6] Cleaning staging directory: %STAGE%
if exist "%STAGE%" rmdir /s /q "%STAGE%"
mkdir "%STAGE%"
mkdir "%STAGE%\bin"
mkdir "%STAGE%\Doc"
mkdir "%STAGE%\include"
mkdir "%STAGE%\libs"
mkdir "%STAGE%\examples"
mkdir "%STAGE%\vscode-naag"

echo [2/6] Copying binaries (nvm.exe, naag_idle.exe)...
if not exist "bin\nvm.exe" (
    echo [ERROR] bin\nvm.exe not found! Run build.bat first.
    exit /b 1
)
if not exist "bin\naag_idle.exe" (
    echo [ERROR] bin\naag_idle.exe not found! Run build.bat first.
    exit /b 1
)
copy /y "bin\nvm.exe" "%STAGE%\bin\nvm.exe" >nul
copy /y "bin\naag_idle.exe" "%STAGE%\bin\naag_idle.exe" >nul

echo [3/6] Copying offline documentation...
if exist "D:\AR_Labs_Site\dist\docs.html" (
    copy /y "D:\AR_Labs_Site\dist\docs.html" "%STAGE%\Doc\docs.html" >nul
    if exist "D:\AR_Labs_Site\dist\docs.css" copy /y "D:\AR_Labs_Site\dist\docs.css" "%STAGE%\Doc\docs.css" >nul
    if exist "D:\AR_Labs_Site\dist\style.css" copy /y "D:\AR_Labs_Site\dist\style.css" "%STAGE%\Doc\style.css" >nul
) else if exist "Doc\docs.html" (
    copy /y "Doc\docs.html" "%STAGE%\Doc\docs.html" >nul
    if exist "Doc\docs.css" copy /y "Doc\docs.css" "%STAGE%\Doc\docs.css" >nul
    if exist "Doc\style.css" copy /y "Doc\style.css" "%STAGE%\Doc\style.css" >nul
)
if exist "Doc\GUIDE.md" copy /y "Doc\GUIDE.md" "%STAGE%\Doc\GUIDE.md" >nul
if exist "README.md" copy /y "README.md" "%STAGE%\Doc\README.md" >nul

echo [4/6] Copying C++ headers (include\) and examples...
xcopy "include\*" "%STAGE%\include\" /E /I /Q /Y >nul
xcopy "examples\*" "%STAGE%\examples\" /E /I /Q /Y >nul
echo Naag Standard Library Modules: math_box, file_box, table, web (built into nvm.exe) > "%STAGE%\libs\README.txt"

echo [5/6] Copying vscode-naag extension...
if exist "vscode-naag" (
    xcopy "vscode-naag\*" "%STAGE%\vscode-naag\" /E /I /Q /Y >nul
)

echo [6/6] Writing LICENSE.txt and NEWS.txt...
if exist "LICENSE.txt" (
    copy /y "LICENSE.txt" "%STAGE%\LICENSE.txt" >nul
) else (
    (
        echo MIT License
        echo.
        echo Copyright ^(c^) 2026 Anuj Rawal / A.R. Labs
        echo.
        echo Permission is hereby granted, free of charge, to any person obtaining a copy
        echo of this software and associated documentation files ^(the "Software"^), to deal
        echo in the Software without restriction, including without limitation the rights
        echo to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
        echo copies of the Software, and to permit persons to whom the Software is
        echo furnished to do so, subject to the following conditions:
        echo.
        echo The above copyright notice and this permission notice shall be included in all
        echo copies or substantial portions of the Software.
    ) > "%STAGE%\LICENSE.txt"
)

if exist "NEWS.txt" (
    copy /y "NEWS.txt" "%STAGE%\NEWS.txt" >nul
) else (
    (
        echo Naag Programming Language 1.0.0 ^(NVM + Naag IDLE^)
        echo ==================================================
        echo - Interactive ^>^>^> REPL mode in nvm.exe with persistent variables, functions, and imports
        echo - Native Win32 GUI editor and shell ^(naag_idle.exe^) with F5 Run Module support
        echo - Stack-based C++17 Naag Virtual Machine ^(.ngc bytecode^)
        echo - Built-in standard library: math_box, file_box, table ^(CSV^), web ^(HTTP server^)
        echo - VS Code and Antigravity IDE syntax highlighting + DAP debugger support
    ) > "%STAGE%\NEWS.txt"
)

echo Staging complete: %STAGE%
