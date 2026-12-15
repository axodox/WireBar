#Restores packages and builds the solution: the tray app (WireBar.exe) and the Game Bar app (WireBar.App), whose build
#makes the package, obj\<platform>\<configuration>\AppPackages\WireBar.App_<version>_<platform>[_Debug]_Test\*.msix.
#Examples:
#  .\build.ps1                                      (Debug x64)
#  .\build.ps1 -Configurations Debug,Release -Platforms x64,ARM64
param(
  [string[]]$Configurations = @("Debug"),
  [string[]]$Platforms = @("x64")
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

#Tools
$nuget = Join-Path $root ".tools\nuget.exe"
if (-not (Test-Path $nuget))
{
  New-Item (Split-Path $nuget) -ItemType Directory -Force | Out-Null
  Invoke-WebRequest "https://dist.nuget.org/win-x86-commandline/latest/nuget.exe" -OutFile $nuget -UseBasicParsing
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$visualStudio = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -property installationPath
$msbuild = Join-Path $visualStudio "MSBuild\Current\Bin\amd64\MSBuild.exe"

#Packages: nuget.org, and axodox-common's AppVeyor project feed (public), which has the Axodox.Common prereleases built
#from its branches
Write-Host "Restoring packages..." -ForegroundColor Magenta
$sources = @("https://api.nuget.org/v3/index.json", "https://ci.appveyor.com/nuget/axodox-common-y9xf835cfw51")
$sourceArguments = $sources | ForEach-Object { "-Source"; $_ }
& $nuget restore (Join-Path $root "Build\packages.config") -PackagesDirectory (Join-Path $root "packages") @sourceArguments -NonInteractive -Verbosity quiet
if ($LASTEXITCODE -ne 0) { throw "Package restore failed." }

#Build
foreach ($platform in $Platforms)
{
  foreach ($configuration in $Configurations)
  {
    Write-Host "Building $configuration $platform..." -ForegroundColor Magenta
    #The 64-bit compilers for every platform, also for ARM64, whose default is the 32-bit ones
    & $msbuild (Join-Path $root "WireBar.sln") -p:Configuration=$configuration -p:Platform=$platform -p:PreferredToolArchitecture=x64 -m -v:m -nologo
    if ($LASTEXITCODE -ne 0) { throw "Building $configuration $platform failed." }
  }
}

Write-Host "Done." -ForegroundColor Green
