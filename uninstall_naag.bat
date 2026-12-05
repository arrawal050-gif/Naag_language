@echo off
setlocal EnableDelayedExpansion
title Naag Language Uninstaller (NVM v1.0)

set "NAAG_BIN=D:\Naag_language\bin"
set "VSCODE_EXT_DEST=%USERPROFILE%\.vscode\extensions\naag-language-1.0.0"
set "ANTIGRAVITY_EXT_DEST=%USERPROFILE%\.antigravity\extensions\naag-language-1.0.0"

echo ========================================================
echo   NAAG PROGRAMMING LANGUAGE UNINSTALLER
echo ========================================================
echo.

:: 1. Remove D:\Naag_language\bin from User PATH safely via PowerShell
echo [1/4] Removing %NAAG_BIN% from User PATH...
powershell -NoProfile -Command ^
    "$bin = '%NAAG_BIN%';" ^
    "$currentPath = [Environment]::GetEnvironmentVariable('Path', 'User');" ^
    "if ($null -ne $currentPath) {" ^
    "    $paths = $currentPath -split ';' | Where-Object { $_ -ne '' -and $_ -ne $bin };" ^
    "    $newPath = $paths -join ';';" ^
    "    [Environment]::SetEnvironmentVariable('Path', $newPath, 'User');" ^
    "    Write-Host '      -> Removed from User PATH successfully.';" ^
    "} else {" ^
    "    Write-Host '      -> User PATH was empty.';" ^
    "}"

:: 2. Delete .ng file association & ProgID from HKCU registry
echo [2/4] Removing .ng file association from registry...
reg query "HKCU\Software\Classes\.ng" >nul 2>&1
if %errorlevel%==0 (
    reg delete "HKCU\Software\Classes\.ng" /f >nul
    echo       -^> Deleted HKCU\Software\Classes\.ng
) else (
    echo       -^> .ng registry key not found, skipping.
)

reg query "HKCU\Software\Classes\NaagSourceFile" >nul 2>&1
if %errorlevel%==0 (
    reg delete "HKCU\Software\Classes\NaagSourceFile" /f >nul
    echo       -^> Deleted HKCU\Software\Classes\NaagSourceFile
) else (
    echo       -^> NaagSourceFile registry key not found, skipping.
)

:: 3. Remove VS Code & Antigravity IDE syntax highlighting extensions
echo [3/4] Removing Syntax Highlighting Extensions...
if exist "%VSCODE_EXT_DEST%" (
    rmdir /s /q "%VSCODE_EXT_DEST%"
    echo       -^> Removed extension from VS Code.
) else (
    echo       -^> VS Code extension not found, skipping.
)

if exist "%ANTIGRAVITY_EXT_DEST%" (
    rmdir /s /q "%ANTIGRAVITY_EXT_DEST%"
    echo       -^> Removed extension from Antigravity IDE.
) else (
    echo       -^> Antigravity extension not found, skipping.
)

:: 4. Broadcast WM_SETTINGCHANGE so Windows refreshes PATH & Explorer file icons immediately
echo [4/4] Refreshing Windows environment...
powershell -NoProfile -Command ^
    "$sig = '[DllImport(\"user32.dll\", SetLastError = true, CharSet = CharSet.Auto)] public static extern IntPtr SendMessageTimeout(IntPtr hWnd, uint Msg, UIntPtr wParam, string lParam, uint fuFlags, uint uTimeout, out UIntPtr lpdwResult);';" ^
    "$type = Add-Type -MemberDefinition $sig -Name 'Win32Utils' -Namespace 'Win32' -PassThru;" ^
    "$result = [UIntPtr]::Zero;" ^
    "$type::SendMessageTimeout([IntPtr]0xffff, 0x001A, [UIntPtr]::Zero, 'Environment', 2, 5000, [ref]$result) | Out-Null"

echo.
echo ========================================================
echo   UNINSTALL COMPLETE!
echo   Note: Your source files in D:\Naag_language were kept
echo   intact. Delete that folder manually if no longer needed.
echo ========================================================
pause