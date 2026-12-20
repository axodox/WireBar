#Builds the WireView emulator (docs\emulator.md): its driver, test-signed, and its app, into one folder for the test VM,
#bin\x64\<configuration>\EmulatorDrop. Not part of WireBar.sln: only test machines need it.
#The driver is signed with a self-signed test certificate, obj\EmulatorSigning\WireViewEmulatorTest.pfx, made on the
#first build; the VM trusts it (Install-Emulator.ps1), nothing else should.
#Examples:
#  .\Emulator\build.ps1
#  .\Emulator\build.ps1 -Configuration Debug
param(
  [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot

#Tools and packages: the WDK's NuGet package has the driver's headers and libraries, Inf2Cat and devcon
$nuget = Join-Path $root ".tools\nuget.exe"
if (-not (Test-Path $nuget))
{
  New-Item (Split-Path $nuget) -ItemType Directory -Force | Out-Null
  Invoke-WebRequest "https://dist.nuget.org/win-x86-commandline/latest/nuget.exe" -OutFile $nuget -UseBasicParsing
}

Write-Host "Restoring packages..." -ForegroundColor Magenta
& $nuget restore (Join-Path $PSScriptRoot "packages.config") -PackagesDirectory (Join-Path $root "packages") -Source "https://api.nuget.org/v3/index.json" -NonInteractive -Verbosity quiet
if ($LASTEXITCODE -ne 0) { throw "Package restore failed." }

$wdk = (Get-ChildItem (Join-Path $root "packages") -Directory -Filter "Microsoft.Windows.WDK.x64.*" | Sort-Object Name | Select-Object -Last 1).FullName
$wdkBin = (Get-ChildItem (Join-Path $wdk "c\bin") -Directory | Sort-Object Name | Select-Object -Last 1).FullName
$wdkTools = (Get-ChildItem (Join-Path $wdk "c\tools") -Directory | Where-Object Name -match "^10\." | Sort-Object Name | Select-Object -Last 1).FullName

$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$visualStudio = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -property installationPath
$msbuild = Join-Path $visualStudio "MSBuild\Current\Bin\amd64\MSBuild.exe"
$signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" | Sort-Object FullName | Select-Object -Last 1

#Build
Write-Host "Building $Configuration x64..." -ForegroundColor Magenta
& $msbuild (Join-Path $PSScriptRoot "WireBar.Emulator.sln") -p:Configuration=$Configuration -p:Platform=x64 -m -v:m -nologo
if ($LASTEXITCODE -ne 0) { throw "Building failed." }

#The test certificate
$signing = Join-Path $root "obj\EmulatorSigning"
$pfx = Join-Path $signing "WireViewEmulatorTest.pfx"
$cer = Join-Path $signing "WireViewEmulatorTest.cer"
$pfxPassword = ConvertTo-SecureString "WireViewEmulatorTest" -AsPlainText -Force #a throwaway key, trusted only in the test VM
if (-not (Test-Path $pfx) -or -not (Test-Path $cer))
{
  Write-Host "Making the test signing certificate..." -ForegroundColor Magenta
  New-Item $signing -ItemType Directory -Force | Out-Null
  $certificate = New-SelfSignedCertificate -Subject "CN=WireBar Emulator Test" -Type CodeSigningCert -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(10)
  Export-PfxCertificate -Cert $certificate -FilePath $pfx -Password $pfxPassword | Out-Null
  Export-Certificate -Cert $certificate -FilePath $cer | Out-Null
  Remove-Item "Cert:\CurrentUser\My\$($certificate.Thumbprint)"
}

#The driver package: the DLL, the INF, the signed catalog
Write-Host "Signing the driver..." -ForegroundColor Magenta
$bin = Join-Path $root "bin\x64\$Configuration"
$drop = Join-Path $bin "EmulatorDrop"
$driver = Join-Path $drop "Driver"
Remove-Item $drop -Recurse -Force -ErrorAction SilentlyContinue
New-Item $driver -ItemType Directory -Force | Out-Null
Copy-Item (Join-Path $bin "WireViewEmulator\WireViewEmulator.dll") $driver
Copy-Item (Join-Path $PSScriptRoot "Driver\WireViewEmulator.inf") $driver

& $signtool sign /q /fd sha256 /f $pfx /p "WireViewEmulatorTest" (Join-Path $driver "WireViewEmulator.dll")
if ($LASTEXITCODE -ne 0) { throw "Signing the driver failed." }

& (Join-Path $wdkBin "x86\Inf2Cat.exe") /driver:$driver /os:10_X64 /uselocaltime | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Making the driver's catalog failed." }

& $signtool sign /q /fd sha256 /f $pfx /p "WireViewEmulatorTest" (Join-Path $driver "WireViewEmulator.cat")
if ($LASTEXITCODE -ne 0) { throw "Signing the driver's catalog failed." }

#What the VM gets
Copy-Item $cer $drop
Copy-Item (Join-Path $wdkTools "x64\devcon.exe") $drop
Copy-Item (Join-Path $bin "WireBar.Emulator\WireBar.Emulator.exe") $drop
Copy-Item (Join-Path $PSScriptRoot "VM\Install-Emulator.ps1") $drop

Write-Host "Done: $drop" -ForegroundColor Green
