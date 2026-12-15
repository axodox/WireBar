#Registers the built package for development (developer mode, no signing): unpacks the MSIX the build made into
#obj\<Platform>\<Configuration>\Layout and registers it there. -Remove unregisters it.
param(
  [string]$Configuration = "Debug",
  [string]$Platform = "x64",
  [switch]$Remove
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

Get-AppxPackage -Name "Axodox.WireBar" | Remove-AppxPackage
if ($Remove) { return }

$package = Get-ChildItem (Join-Path $root "obj\$Platform\$Configuration\AppPackages") -Filter "*.msix" -Recurse |
  Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $package) { throw "No package in obj\$Platform\$Configuration\AppPackages: build WireBar.App first." }

$kitBin = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\bin"
$makeAppx = Get-ChildItem $kitBin -Filter makeappx.exe -Recurse | Where-Object { $_.FullName -match "\\x64\\" } |
  Sort-Object FullName -Descending | Select-Object -First 1

$layout = Join-Path $root "obj\$Platform\$Configuration\Layout"
if (Test-Path $layout) { Remove-Item $layout -Recurse -Force }
& $makeAppx.FullName unpack /o /p $package.FullName /d $layout | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Unpacking $($package.Name) failed." }

Add-AppxPackage -Register (Join-Path $layout "AppxManifest.xml") -ForceApplicationShutdown
$registered = Get-AppxPackage -Name "Axodox.WireBar"
Write-Host "Registered $($registered.PackageFullName) from $layout"
