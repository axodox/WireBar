#Installs the WireView emulator's driver in the test VM, from the folder Emulator\build.ps1 makes (EmulatorDrop), which
#this script is part of. Run it in the VM as an administrator; the VM needs test signing on (New-TestVM.ps1 does that).
#Never on a PC with a real WireView: it trusts the emulator's test certificate machine-wide.
#  .\Install-Emulator.ps1           (installs, or updates the driver)
#  .\Install-Emulator.ps1 -Remove   (removes the device and the driver)
param(
  [switch]$Remove
)

$ErrorActionPreference = "Stop"
$hardwareId = "WireBar\VID_0483&PID_5740"
$devcon = Join-Path $PSScriptRoot "devcon.exe"
$inf = Join-Path $PSScriptRoot "Driver\WireViewEmulator.inf"

if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator))
{
  throw "Run it as an administrator."
}

$isInstalled = [bool](Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.HardwareID -contains $hardwareId })

if ($Remove)
{
  if ($isInstalled) { & $devcon remove $hardwareId | Out-Host }
  Get-WindowsDriver -Online | Where-Object { $_.OriginalFileName -like "*wireviewemulator.inf" } | ForEach-Object { pnputil /delete-driver $_.Driver /uninstall /force | Out-Host }
  Write-Host "The emulator's driver is removed." -ForegroundColor Green
  return
}

#The driver's test certificate, trusted for code (the test-signed driver) and as a publisher (no prompt to install)
#(certutil: Import-Certificate is refused through PowerShell Direct)
foreach ($store in "Root", "TrustedPublisher")
{
  certutil -f -addstore $store (Join-Path $PSScriptRoot "WireViewEmulatorTest.cer") | Out-Null
  if ($LASTEXITCODE -ne 0) { throw "Trusting the test certificate in $store failed: $LASTEXITCODE." }
}

if (-not ((bcdedit /enum "{current}") -match "testsigning\s+Yes")) { Write-Warning "Test signing is off: the driver will not load." }

#A root device with the WireView's USB IDs in its hardware ID, so programs find it as they find the real one
if ($isInstalled) { & $devcon update $inf $hardwareId | Out-Host }
else { & $devcon install $inf $hardwareId | Out-Host }
if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne 1) { throw "devcon failed: $LASTEXITCODE." } #1: restart needed

#An update can start the new driver before the old one let go of the COM port's name (code 31): once more
$device = Get-PnpDevice | Where-Object { $_.HardwareID -contains $hardwareId }
if ($device.Status -ne "OK") { pnputil /restart-device $device.InstanceId | Out-Null }

#The emulator, where the tests start it
$emulator = "C:\WireBarTest\Emulator"
New-Item $emulator -ItemType Directory -Force | Out-Null
Copy-Item (Join-Path $PSScriptRoot "WireBar.Emulator.exe") $emulator -Force

Get-PnpDevice | Where-Object { $_.HardwareID -contains $hardwareId } | Select-Object Status, FriendlyName, InstanceId | Format-Table -AutoSize | Out-Host
Write-Host "Installed. Start $emulator\WireBar.Emulator.exe to plug the emulated WireView in." -ForegroundColor Green
