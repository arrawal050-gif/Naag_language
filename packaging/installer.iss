; Naag Programming Language 1.0.0 - Inno Setup Installer Script
#ifndef Arch
  #define Arch "win64"
#endif
#if Arch == "win64"
  #define MyAppName "Naag 1.0 (64-bit)"
#else
  #define MyAppName "Naag 1.0 (32-bit)"
#endif
#define MyAppVersion "1.0.0"
#define MyAppPublisher "A.R. Labs (Anuj Rawal)"
#define MyAppURL "https://ar-labs-theta.vercel.app/"

[Setup]
AppId={{8D4F6A2E-1B3C-4E9A-9F50-10A2B3C4D5E6}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
DefaultDirName={autopf}\Naag10
DefaultGroupName=Naag 1.0
AllowNoIcons=yes
LicenseFile=..\dist_pkg\LICENSE.txt
OutputDir=..\release
OutputBaseFilename=NaagSetup-1.0.0-{#Arch}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
#if Arch == "win64"
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif
ChangesEnvironment=yes
ChangesAssociations=yes

[Tasks]
Name: "addtopath"; Description: "Add Naag (nvm.exe) to PATH"; GroupDescription: "Additional options:"
Name: "assocng"; Description: "Associate .ng files with Naag IDLE (Edit) and Naag VM (Run)"; GroupDescription: "Additional options:"
Name: "vscodeext"; Description: "Install Naag syntax highlighting for VS Code / Antigravity IDE"; GroupDescription: "Additional options:"

[Files]
Source: "..\dist_pkg\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Naag IDLE (1.0 64-bit)"; Filename: "{app}\bin\naag_idle.exe"; Comment: "Launch Naag IDLE Editor & Shell"
Name: "{group}\Naag 1.0 (64-bit)"; Filename: "{app}\bin\nvm.exe"; Comment: "Launch Naag Interactive REPL"
Name: "{group}\Naag 1.0 Manuals"; Filename: "{app}\Doc\docs.html"; Comment: "Open Naag Language Documentation"
Name: "{group}\Naag Examples"; Filename: "{app}\examples"; Comment: "Browse Naag Example Programs"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"

[Registry]
; File type association for .ng
Root: HKA; Subkey: "Software\Classes\.ng"; ValueType: string; ValueName: ""; ValueData: "Naag.File"; Flags: uninsdeletevalue; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File"; ValueType: string; ValueName: ""; ValueData: "Naag Source File"; Flags: uninsdeletekey; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\naag_idle.exe"",0"; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\shell\open"; ValueType: string; ValueName: ""; ValueData: "Run with Naag VM"; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\shell\open\command"; ValueType: string; ValueName: ""; ValueData: "cmd.exe /k """"{app}\bin\nvm.exe"" ""%1"""""; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\shell\edit"; ValueType: string; ValueName: ""; ValueData: "Edit with Naag IDLE"; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\shell\edit\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\naag_idle.exe"" ""%1"""; Tasks: assocng

; Add {app}\bin to PATH
Root: HKCU; Subkey: "Environment"; ValueType: expandsz; ValueName: "Path"; ValueData: "{olddata};{app}\bin"; Check: NeedsAddPath(ExpandConstant('{app}\bin')); Tasks: addtopath

[Run]
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -Command ""$src='{app}\vscode-naag'; foreach ($d in @('.vscode\extensions','.antigravity\extensions','.antigravity-ide\extensions')) {{ $p=Join-Path $env:USERPROFILE $d; if (Test-Path $p) {{ $dst=Join-Path $p 'naag-language-1.0.0'; if (Test-Path $dst) {{ Remove-Item $dst -Recurse -Force }}; Copy-Item $src $dst -Recurse -Force }} }}"""; Flags: runhidden; Tasks: vscodeext

[Code]
function NeedsAddPath(Param: string): boolean;
var
  OrigPath: string;
begin
  if not RegQueryStringValue(HKEY_CURRENT_USER, 'Environment', 'Path', OrigPath) then
  begin
    Result := True;
    exit;
  end;
  Result := Pos(';' + Uppercase(Param) + ';', ';' + Uppercase(OrigPath) + ';') = 0;
end;
