#Installs WireBar from its MSIX bundle, signed with the self-signed CN=Axodox certificate: trusts the certificate on this
#PC once (one administrator prompt), then installs the bundle for the current user, with the frameworks it needs (the
#.appx files next to it). Run it from the folder with the release's files, or name the bundle:
#  powershell -ExecutionPolicy Bypass -File .\Install.ps1
#  powershell -ExecutionPolicy Bypass -File .\Install.ps1 -Package .\WireBar-0.1.12.msixbundle
param(
  [string]$Package = "",
  [switch]$TrustOnly  #used by the elevated copy of this script
)

$ErrorActionPreference = "Stop"
$certificateFile = Join-Path $PSScriptRoot "WireBar.cer"
if (-not (Test-Path $certificateFile)) { throw "WireBar.cer is missing; it belongs next to this script." }
$certificate = New-Object System.Security.Cryptography.X509Certificates.X509Certificate2 $certificateFile

#Trusted for packages on this PC: in the local machine's Trusted People store, which needs administrator rights
$isTrusted = [bool](Get-ChildItem Cert:\LocalMachine\TrustedPeople | Where-Object Thumbprint -eq $certificate.Thumbprint)
if ($TrustOnly)
{
  if (-not $isTrusted) { Import-Certificate -FilePath $certificateFile -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null }
  return
}

if (-not $isTrusted)
{
  Write-Host "Trusting the WireBar certificate ($($certificate.Subject), valid until $($certificate.NotAfter.ToString('yyyy-MM-dd'))): approve the administrator prompt." -ForegroundColor Magenta
  $process = Start-Process powershell.exe -Verb RunAs -Wait -PassThru -ArgumentList @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "`"$PSCommandPath`"", "-TrustOnly")
  if ($process.ExitCode -ne 0 -or -not (Get-ChildItem Cert:\LocalMachine\TrustedPeople | Where-Object Thumbprint -eq $certificate.Thumbprint))
  {
    throw "The certificate was not trusted, so Windows refuses the package."
  }
}

if (-not $Package)
{
  $Package = Get-ChildItem $PSScriptRoot -Filter "WireBar-*.msixbundle" | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
  if (-not $Package) { throw "No WireBar bundle next to this script." }
}

#This PC's frameworks: WinUI 2.8 and the Visual C++ runtime; Windows skips those already installed
$architecture = if ($env:PROCESSOR_ARCHITECTURE -eq "ARM64") { "arm64" } else { "x64" }
$dependencies = @(Get-ChildItem $PSScriptRoot -Filter "*.appx" | Where-Object { $_.Name -match "\.$architecture\." } | ForEach-Object { $_.FullName })

Write-Host "Installing $(Split-Path $Package -Leaf)..." -ForegroundColor Magenta
if ($dependencies) { Add-AppxPackage -Path $Package -DependencyPath $dependencies -ForceUpdateFromAnyVersion -ForceApplicationShutdown }
else { Add-AppxPackage -Path $Package -ForceUpdateFromAnyVersion -ForceApplicationShutdown }
Write-Host "Done: WireBar is in the Start menu and starts at sign-in; its widget is in Game Bar (Win+G)." -ForegroundColor Green
