; Naag Programming Language 1.0.0 - All-in-One Inno Setup Installer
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
SetupIconFile=..\assets\naag.ico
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
Name: "desktopicon"; Description: "Create a &Desktop shortcut for Naag Studio"; GroupDescription: "Additional icons:"
Name: "addtopath"; Description: "Add Naag (nvm.exe) to PATH"; GroupDescription: "System integration:"
Name: "assocng"; Description: "Associate .ng files (Double-click: Naag Studio, Right-click: Run with Naag VM)"; GroupDescription: "System integration:"
Name: "vscodeext"; Description: "Install Naag syntax highlighting for VS Code & Antigravity IDE"; GroupDescription: "System integration:"

[Files]
Source: "..\dist_pkg\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autodesktop}\Naag Studio"; Filename: "{app}\bin\naag_idle.exe"; IconFilename: "{app}\bin\naag_idle.exe"; Comment: "Launch Naag Studio IDE"; Tasks: desktopicon
Name: "{group}\Naag Studio (Official IDE)"; Filename: "{app}\bin\naag_idle.exe"; Comment: "Launch Naag Studio IDE"
Name: "{group}\Naag CLI Shell (nvm.exe)"; Filename: "{app}\bin\nvm.exe"; Comment: "Launch Naag Interactive REPL"
Name: "{group}\Naag Documentation (HTML)"; Filename: "{app}\Doc\docs.html"; Comment: "Open Offline Naag Documentation"
Name: "{group}\Naag Examples"; Filename: "{app}\examples"; Comment: "Browse Naag Example Programs"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"

[Registry]
; File type association for .ng: Double-click opens Naag Studio, Right-click runs in Naag VM
Root: HKA; Subkey: "Software\Classes\.ng"; ValueType: string; ValueName: ""; ValueData: "Naag.File"; Flags: uninsdeletevalue; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File"; ValueType: string; ValueName: ""; ValueData: "Naag Source File"; Flags: uninsdeletekey; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\naag_idle.exe"",0"; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\shell\open"; ValueType: string; ValueName: ""; ValueData: "Open in Naag Studio"; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\naag_idle.exe"" ""%1"""; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\shell\runnvm"; ValueType: string; ValueName: ""; ValueData: "Run with Naag VM (nvm.exe)"; Tasks: assocng
Root: HKA; Subkey: "Software\Classes\Naag.File\shell\runnvm\command"; ValueType: string; ValueName: ""; ValueData: "cmd.exe /k """"{app}\bin\nvm.exe"" ""%1"""""; Tasks: assocng

; Add {app}\bin to User PATH (Inno Setup broadcasts WM_SETTINGCHANGE automatically via ChangesEnvironment=yes)
Root: HKCU; Subkey: "Environment"; ValueType: expandsz; ValueName: "Path"; ValueData: "{olddata};{app}\bin"; Check: NeedsAddPath(ExpandConstant('{app}\bin')); Tasks: addtopath

[Run]
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -Command ""$src='{app}\vscode-naag'; $vs=Join-Path $env:USERPROFILE '.vscode\extensions'; New-Item -ItemType Directory -Force -Path $vs | Out-Null; $targets=@($vs); foreach ($d in @('.antigravity\extensions','.antigravity-ide\extensions')) {{ $p=Join-Path $env:USERPROFILE $d; if (Test-Path (Split-Path $p -Parent)) {{ New-Item -ItemType Directory -Force -Path $p | Out-Null; $targets += $p }} }}; foreach ($t in $targets) {{ $dst=Join-Path $t 'naag-language-1.0.0'; if (Test-Path $dst) {{ Remove-Item $dst -Recurse -Force }}; Copy-Item $src $dst -Recurse -Force }}"""; Flags: runhidden; Tasks: vscodeext
Filename: "{app}\bin\naag_idle.exe"; Description: "Launch Naag Studio now"; Flags: nowait postinstall skipifsilent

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
