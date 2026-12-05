@echo off
setlocal EnableDelayedExpansion
title Naag Language Installer (NVM v1.0)

set "NAAG_ROOT=D:\Naag_language"
set "NAAG_BIN=%NAAG_ROOT%\bin"
set "NVM_EXE=%NAAG_BIN%\nvm.exe"
set "VSCODE_EXT_SRC=%NAAG_ROOT%\vscode-naag"
set "VSCODE_EXT_DEST=%USERPROFILE%\.vscode\extensions\naag-language-1.0.0"
set "ANTIGRAVITY_EXT_DEST=%USERPROFILE%\.antigravity\extensions\naag-language-1.0.0"
set "ANTIGRAVITY_IDE_EXT_DEST=%USERPROFILE%\.antigravity-ide\extensions\naag-language-1.0.0"

echo ========================================================
echo   NAAG PROGRAMMING LANGUAGE INSTALLER
echo ========================================================
echo.

:: 1. Verify nvm.exe exists before configuring anything
if not exist "%NVM_EXE%" (
    echo [ERROR] "%NVM_EXE%" nahi mila!
    echo Pehle build.bat chala kar nvm.exe compile karo.
    pause
    exit /b 1
)

:: 2. Safely add D:\Naag_language\bin to User PATH via PowerShell (prevents duplicate entries & 1024-char setx truncation)
echo [1/4] Adding %NAAG_BIN% to User PATH...
powershell -NoProfile -Command ^
    "$bin = '%NAAG_BIN%';" ^
    "$currentPath = [Environment]::GetEnvironmentVariable('Path', 'User');" ^
    "if ($null -eq $currentPath) { $currentPath = '' }" ^
    "$paths = $currentPath -split ';' | Where-Object { $_ -ne '' };" ^
    "if ($paths -notcontains $bin) {" ^
    "    $newPath = ($paths + $bin) -join ';';" ^
    "    [Environment]::SetEnvironmentVariable('Path', $newPath, 'User');" ^
    "    Write-Host '      -> Added to User PATH successfully.';" ^
    "} else {" ^
    "    Write-Host '      -> Already present in User PATH.';" ^
    "}"

:: 3. Associate .ng files with nvm.exe (User-level HKCU registry - no Admin rights needed)
echo [2/4] Associating .ng files with nvm.exe...
reg add "HKCU\Software\Classes\.ng" /ve /d "NaagSourceFile" /f >nul
reg add "HKCU\Software\Classes\NaagSourceFile" /ve /d "Naag Source Code" /f >nul
reg add "HKCU\Software\Classes\NaagSourceFile\DefaultIcon" /ve /d "\"%NVM_EXE%\",0" /f >nul
reg add "HKCU\Software\Classes\NaagSourceFile\shell\open\command" /ve /d "cmd.exe /k \"\"%NVM_EXE%\" \"%%1\"\"" /f >nul
echo       -^> Double-clicking any .ng file will now run it in NVM!

:: 4. Install VS Code & Antigravity IDE syntax highlighting extensions
echo [3/4] Installing Syntax Highlighting Extension...
if exist "%VSCODE_EXT_SRC%" (
    if exist "%USERPROFILE%\.vscode\extensions" (
        if exist "%VSCODE_EXT_DEST%" rmdir /s /q "%VSCODE_EXT_DEST%"
        xcopy "%VSCODE_EXT_SRC%" "%VSCODE_EXT_DEST%\" /E /I /Q /Y >nul
        echo       -^> Installed for VS Code.
    ) else (
        echo       -^> VS Code extensions folder not found, skipping VS Code.
    )

    if exist "%USERPROFILE%\.antigravity\extensions" (
        if exist "%ANTIGRAVITY_EXT_DEST%" rmdir /s /q "%ANTIGRAVITY_EXT_DEST%"
        xcopy "%VSCODE_EXT_SRC%" "%ANTIGRAVITY_EXT_DEST%\" /E /I /Q /Y >nul
        echo       -^> Installed for Antigravity.
    )

    if exist "%USERPROFILE%\.antigravity-ide\extensions" (
        if exist "%ANTIGRAVITY_IDE_EXT_DEST%" rmdir /s /q "%ANTIGRAVITY_IDE_EXT_DEST%"
        xcopy "%VSCODE_EXT_SRC%" "%ANTIGRAVITY_IDE_EXT_DEST%\" /E /I /Q /Y >nul
        echo       -^> Installed for Antigravity IDE.
    )
) else (
    echo       -^> [WARNING] %VSCODE_EXT_SRC% not found. Skipping extension install.
)

:: 5. Broadcast WM_SETTINGCHANGE so Windows refreshes PATH & file icons immediately
echo [4/4] Refreshing Windows environment...
powershell -NoProfile -Command ^
    "$sig = '[DllImport(\"user32.dll\", SetLastError = true, CharSet = CharSet.Auto)] public static extern IntPtr SendMessageTimeout(IntPtr hWnd, uint Msg, UIntPtr wParam, string lParam, uint fuFlags, uint uTimeout, out UIntPtr lpdwResult);';" ^
    "$type = Add-Type -MemberDefinition $sig -Name 'Win32Utils' -Namespace 'Win32' -PassThru;" ^
    "$result = [UIntPtr]::Zero;" ^
    "$type::SendMessageTimeout([IntPtr]0xffff, 0x001A, [UIntPtr]::Zero, 'Environment', 2, 5000, [ref]$result) | Out-Null"

echo.
echo ========================================================
echo   INSTALLATION COMPLETE!
echo   1. Open a NEW terminal and type: nvm examples\01_basics.ng
echo   2. Restart VS Code / Antigravity to activate .ng colors.
echo ========================================================
pause