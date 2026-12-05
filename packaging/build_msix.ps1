$ErrorActionPreference = 'Stop'

$RootDir = Split-Path -Parent $PSScriptRoot
$StageDir = Join-Path $RootDir "dist_pkg"
$ReleaseDir = Join-Path $RootDir "release"
$AssetsDir = Join-Path $StageDir "Assets"
$MsixPath = Join-Path $ReleaseDir "Naag-1.0.0-win64.msix"
$CerPath = Join-Path $ReleaseDir "NaagDevCert.cer"
$ManifestPath = Join-Path $StageDir "AppxManifest.xml"

if (-not (Test-Path (Join-Path $StageDir "bin\nvm.exe")) -or -not (Test-Path (Join-Path $StageDir "bin\naag_idle.exe"))) {
    throw "dist_pkg is incomplete. Run packaging\stage_dist.bat first."
}

New-Item -ItemType Directory -Force -Path $ReleaseDir | Out-Null
New-Item -ItemType Directory -Force -Path $AssetsDir | Out-Null

# 1. Generate clean PNG icon assets for MSIX Start Menu tiles
Add-Type -AssemblyName System.Drawing
function New-NaagIcon {
    param([string]$OutFile, [int]$Size)
    $bmp = New-Object System.Drawing.Bitmap($Size, $Size)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.Clear([System.Drawing.Color]::FromArgb(10, 14, 23))
    $pen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(34, 211, 238), [Math]::Max(2, [int]($Size / 16)))
    $pad = [int]($Size * 0.12)
    $g.DrawRectangle($pen, $pad, $pad, $Size - 2 * $pad, $Size - 2 * $pad)
    $fontSize = [Math]::Max(8, [int]($Size * 0.34))
    $font = New-Object System.Drawing.Font("Consolas", $fontSize, [System.Drawing.FontStyle]::Bold)
    $brush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(34, 211, 238))
    $sf = New-Object System.Drawing.StringFormat
    $sf.Alignment = [System.Drawing.StringAlignment]::Center
    $sf.LineAlignment = [System.Drawing.StringAlignment]::Center
    $g.DrawString("NG", $font, $brush, [System.Drawing.RectangleF]::new(0, 0, $Size, $Size), $sf)
    $bmp.Save($OutFile, [System.Drawing.Imaging.ImageFormat]::Png)
    $sf.Dispose(); $brush.Dispose(); $font.Dispose(); $pen.Dispose(); $g.Dispose(); $bmp.Dispose()
}

New-NaagIcon -OutFile (Join-Path $AssetsDir "StoreLogo.png") -Size 50
New-NaagIcon -OutFile (Join-Path $AssetsDir "Square44x44Logo.png") -Size 44
New-NaagIcon -OutFile (Join-Path $AssetsDir "Square150x150Logo.png") -Size 150

# 2. Write AppxManifest.xml
$manifestXml = @'
<?xml version="1.0" encoding="utf-8"?>
<Package
  xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10"
  xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10"
  xmlns:uap5="http://schemas.microsoft.com/appx/manifest/uap/windows10/5"
  xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities"
  IgnorableNamespaces="uap uap5 rescap">

  <Identity
    Name="ARLabs.Naag"
    Publisher="CN=A.R. Labs"
    Version="1.0.0.0"
    ProcessorArchitecture="x64" />

  <Properties>
    <DisplayName>Naag 1.0 (64-bit)</DisplayName>
    <PublisherDisplayName>A.R. Labs</PublisherDisplayName>
    <Logo>Assets\StoreLogo.png</Logo>
  </Properties>

  <Dependencies>
    <TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.17763.0" MaxVersionTested="10.0.26100.0" />
  </Dependencies>

  <Resources>
    <Resource Language="en-us" />
  </Resources>

  <Applications>
    <Application Id="Naag" Executable="bin\nvm.exe" EntryPoint="Windows.FullTrustApplication">
      <uap:VisualElements
        DisplayName="Naag 1.0 (64-bit)"
        Description="Naag Programming Language Interactive REPL and VM"
        BackgroundColor="#0A0E17"
        Square150x150Logo="Assets\Square150x150Logo.png"
        Square44x44Logo="Assets\Square44x44Logo.png" />
      <Extensions>
        <uap5:Extension Category="windows.appExecutionAlias">
          <uap5:AppExecutionAlias>
            <uap5:ExecutionAlias Alias="nvm.exe" />
          </uap5:AppExecutionAlias>
        </uap5:Extension>
      </Extensions>
    </Application>

    <Application Id="NaagIDLE" Executable="bin\naag_idle.exe" EntryPoint="Windows.FullTrustApplication">
      <uap:VisualElements
        DisplayName="Naag IDLE (1.0 64-bit)"
        Description="Naag Integrated Development and Learning Environment"
        BackgroundColor="#0A0E17"
        Square150x150Logo="Assets\Square150x150Logo.png"
        Square44x44Logo="Assets\Square44x44Logo.png" />
      <Extensions>
        <uap:Extension Category="windows.fileTypeAssociation">
          <uap:FileTypeAssociation Name="naag-source-file">
            <uap:DisplayName>Naag Source File</uap:DisplayName>
            <uap:SupportedFileTypes>
              <uap:FileType>.ng</uap:FileType>
            </uap:SupportedFileTypes>
          </uap:FileTypeAssociation>
        </uap:Extension>
        <uap5:Extension Category="windows.appExecutionAlias">
          <uap5:AppExecutionAlias>
            <uap5:ExecutionAlias Alias="naag_idle.exe" />
          </uap5:AppExecutionAlias>
        </uap5:Extension>
      </Extensions>
    </Application>
  </Applications>

  <Capabilities>
    <rescap:Capability Name="runFullTrust" />
  </Capabilities>
</Package>
'@

Set-Content -Path $ManifestPath -Value $manifestXml -Encoding UTF8

# 3. Locate makeappx.exe and signtool.exe from Windows 10/11 SDK or local .sdktools
$kitsRoot = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
$localSdkRoot = Join-Path $PSScriptRoot ".sdktools"
$searchRoots = @($localSdkRoot, $kitsRoot) | Where-Object { Test-Path $_ }
$makeappx = $null
$signtool = $null

foreach ($root in $searchRoots) {
    if (-not $makeappx) {
        $makeappx = Get-ChildItem -Path $root -Filter "makeappx.exe" -Recurse -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\x64\\' } |
            Sort-Object FullName -Descending |
            Select-Object -First 1 -ExpandProperty FullName
    }
    if (-not $signtool) {
        $signtool = Get-ChildItem -Path $root -Filter "signtool.exe" -Recurse -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\x64\\' } |
            Sort-Object FullName -Descending |
            Select-Object -First 1 -ExpandProperty FullName
    }
}

if (-not $makeappx) {
    $cmd = Get-Command makeappx.exe -ErrorAction SilentlyContinue
    if ($cmd) { $makeappx = $cmd.Source }
}
if (-not $signtool) {
    $cmd = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($cmd) { $signtool = $cmd.Source }
}

if (-not $makeappx -or -not $signtool) {
    throw "Windows 10/11 SDK tools (makeappx.exe / signtool.exe) not found under '$kitsRoot'. Install Windows SDK (e.g. winget install Microsoft.WindowsSDK.10.0.22621) and re-run."
}

Write-Host "Using makeappx: $makeappx"
Write-Host "Using signtool: $signtool"

if (Test-Path $MsixPath) { Remove-Item $MsixPath -Force }
& $makeappx pack /d $StageDir /p $MsixPath /o
if ($LASTEXITCODE -ne 0) {
    throw "makeappx.exe failed with exit code $LASTEXITCODE"
}

# 4. Generate self-signed cert and sign the MSIX
$cert = Get-ChildItem Cert:\CurrentUser\My |
    Where-Object { $_.Subject -eq "CN=A.R. Labs" -and $_.EnhancedKeyUsageList.ObjectId -contains "1.3.6.1.5.5.7.3.3" } |
    Sort-Object NotAfter -Descending |
    Select-Object -First 1

if (-not $cert) {
    $cert = New-SelfSignedCertificate `
        -Type Custom `
        -Subject "CN=A.R. Labs" `
        -KeyUsage DigitalSignature `
        -FriendlyName "A.R. Labs Naag Dev Cert" `
        -CertStoreLocation "Cert:\CurrentUser\My" `
        -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")
}

Export-Certificate -Cert $cert -FilePath $CerPath -Force | Out-Null
& $signtool sign /fd SHA256 /sha1 $cert.Thumbprint $MsixPath
if ($LASTEXITCODE -ne 0) {
    throw "signtool.exe failed with exit code $LASTEXITCODE"
}

Write-Host "MSIX built and signed: $MsixPath"
Write-Host "Dev Certificate exported: $CerPath"
