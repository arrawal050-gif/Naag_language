@echo off
if exist "D:\Naag_language\bin\nvm.exe" (
    "D:\Naag_language\bin\nvm.exe" --dap
) else (
    nvm.exe --dap
)
