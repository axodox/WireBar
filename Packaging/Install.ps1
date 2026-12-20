#Installs WireBar, signed with the self-signed CN=Axodox certificate: trusts the certificate on this PC once (one
#administrator prompt), then installs WireBar for the current user in one of two ways:
#* Online (the default): Windows downloads the bundle and the frameworks it needs from the GitHub release that
#  WireBar.appinstaller names, and remembers the file's address, the latest release's, so it checks there for updates
#  once a day when WireBar starts. This script is the only file needed: it downloads WireBar.cer and WireBar.appinstaller
#  from the latest release unless they are next to it. It also runs from the web, without saving it first:
#    irm https://github.com/axodox/WireBar/releases/latest/download/Install.ps1 | iex
#* From a bundle on this PC, with -Package or -Offline: installs the bundle and the frameworks next to it (the .appx
#  files) without going online, and so gets no updates; run the script again to update.
#Examples:
#  powershell -ExecutionPolicy Bypass -File .\Install.ps1
#  powershell -ExecutionPolicy Bypass -File .\Install.ps1 -Offline
#  powershell -ExecutionPolicy Bypass -File .\Install.ps1 -Package .\WireBar-0.1.12.msixbundle
param(
  [string]$Package = "",
  [switch]$Offline  #installs the newest bundle next to this script instead of using WireBar.appinstaller
)

#In a script block, so that run with iex, it leaves nothing behind in the caller's session
& {
  $ErrorActionPreference = "Stop"
  $ProgressPreference = "SilentlyContinue"  #Invoke-WebRequest is far slower with its progress bar
  $latest = "https://github.com/axodox/WireBar/releases/latest/download"
  $isOnline = -not $Package -and -not $Offline

  #A release file next to this script (none when run with iex), or else, when online, downloaded from the latest release
  $downloads = Join-Path $env:TEMP "WireBar-Install"
  function Get-ReleaseFile([string]$name)
  {
    if ($PSScriptRoot)
    {
      $local = Join-Path $PSScriptRoot $name
      if (Test-Path $local) { return $local }
    }
    if (-not $isOnline) { throw "$name is missing; it belongs next to this script." }

    New-Item $downloads -ItemType Directory -Force | Out-Null
    $file = Join-Path $downloads $name
    Write-Host "Downloading $name from the latest release..." -ForegroundColor Magenta
    Invoke-WebRequest "$latest/$name" -OutFile $file -UseBasicParsing
    return $file
  }

  #Trusted for packages on this PC: in the local machine's Trusted People store, which needs administrator rights
  function Test-Trusted([string]$thumbprint)
  {
    return [bool](Get-ChildItem Cert:\LocalMachine\TrustedPeople | Where-Object Thumbprint -eq $thumbprint)
  }

  $certificateFile = Get-ReleaseFile "WireBar.cer"
  $certificate = New-Object System.Security.Cryptography.X509Certificates.X509Certificate2 $certificateFile
  if ($certificate.Subject -ne "CN=Axodox") { throw "WireBar.cer is not WireBar's certificate: $($certificate.Subject)." }

  if (-not (Test-Trusted $certificate.Thumbprint))
  {
    Write-Host "Trusting the WireBar certificate ($($certificate.Subject), valid until $($certificate.NotAfter.ToString('yyyy-MM-dd'))): approve the administrator prompt." -ForegroundColor Magenta
    $import = "Import-Certificate -FilePath '$($certificateFile -replace "'", "''")' -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null"
    $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($import))
    $process = Start-Process powershell.exe -Verb RunAs -Wait -PassThru -ArgumentList @("-NoProfile", "-EncodedCommand", $encoded)
    if ($process.ExitCode -ne 0 -or -not (Test-Trusted $certificate.Thumbprint))
    {
      throw "The certificate was not trusted, so Windows refuses the package."
    }
  }

  if ($isOnline)
  {
    $appInstaller = Get-ReleaseFile "WireBar.appinstaller"
    Write-Host "Installing WireBar from GitHub; it checks there for updates once a day..." -ForegroundColor Magenta
    Add-AppxPackage -AppInstallerFile -Path $appInstaller -ForceTargetApplicationShutdown
  }
  else
  {
    if (-not $Package)
    {
      $Package = Get-ChildItem $PSScriptRoot -Filter "WireBar-*.msixbundle" | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
      if (-not $Package) { throw "No WireBar bundle next to this script." }
    }

    #This PC's frameworks: WinUI 2.8 and the Visual C++ runtime; Windows skips those already installed
    $architecture = if ($env:PROCESSOR_ARCHITECTURE -eq "ARM64") { "arm64" } else { "x64" }
    $dependencies = @(Get-ChildItem $PSScriptRoot -Filter "*.appx" | Where-Object { $_.Name -match "\.$architecture\." } | ForEach-Object { $_.FullName })

    Write-Host "Installing $(Split-Path $Package -Leaf), without updates..." -ForegroundColor Magenta
    if ($dependencies) { Add-AppxPackage -Path $Package -DependencyPath $dependencies -ForceUpdateFromAnyVersion -ForceApplicationShutdown }
    else { Add-AppxPackage -Path $Package -ForceUpdateFromAnyVersion -ForceApplicationShutdown }
  }
  Write-Host "Done: WireBar is in the Start menu and starts at sign-in; its widget is in Game Bar (Win+G)." -ForegroundColor Green
}
