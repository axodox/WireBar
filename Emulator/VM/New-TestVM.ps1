#Makes the Hyper-V test VM for the WireView emulator and starts Windows' unattended install on it: Generation 2, no
#Secure Boot (test-signed drivers), a local test account which signs in automatically, test signing on. Run it as a
#member of Hyper-V Administrators; it needs no elevation. Then wait for the install with Wait-TestVM.ps1.
#The account's password is random and kept beside the VM in account.json, never in the repository.
#Example:
#  .\New-TestVM.ps1 -Iso D:\WireBarTest\iso\Win11_26H2_Enterprise_Eval_x64.iso
param(
  [Parameter(Mandatory)][string]$Iso,
  [string]$Name = "WireBar-Test",
  [string]$Path = "D:\WireBarTest",
  [int]$Processors = 4,
  [int]$MemoryGB = 8,
  [int]$DiskGB = 80,
  [string]$Switch = "Default Switch",
  [string]$UserName = "tester"
)

$ErrorActionPreference = "Stop"
if (Get-VM -Name $Name -ErrorAction SilentlyContinue) { throw "A VM named $Name exists already." }
if (-not (Test-Path $Iso)) { throw "No ISO at $Iso." }

$vmFolder = Join-Path $Path $Name
New-Item $vmFolder -ItemType Directory -Force | Out-Null

#The test account
$characters = [char[]]"abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789"
$bytes = New-Object byte[] 20
[Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($bytes)
$password = -join ($bytes | ForEach-Object { $characters[$_ % $characters.Length] })
$accountFile = Join-Path $vmFolder "account.json"
@{ UserName = $UserName; Password = $password } | ConvertTo-Json | Set-Content $accountFile -Encoding utf8

#The answer file, on a small ISO of its own: Windows Setup looks for autounattend.xml on every drive
$unattendFolder = Join-Path $vmFolder "unattend"
New-Item $unattendFolder -ItemType Directory -Force | Out-Null
$answers = Get-Content (Join-Path $PSScriptRoot "autounattend.xml") -Raw
$answers = $answers.Replace("{{USERNAME}}", $UserName).Replace("{{PASSWORD}}", [Security.SecurityElement]::Escape($password))
$answers = $answers.Replace("{{COMPUTERNAME}}", ($Name -replace "[^A-Za-z0-9-]", "").Substring(0, [Math]::Min(15, $Name.Length)))
$answers = $answers.Replace("{{TIMEZONE}}", (Get-TimeZone).Id)
Set-Content (Join-Path $unattendFolder "autounattend.xml") $answers -Encoding utf8

if (-not ("IsoWriter" -as [type]))
{
  Add-Type -TypeDefinition @"
using System;
using System.IO;
using System.Runtime.InteropServices.ComTypes;
public static class IsoWriter
{
  public static void Write(string path, object image, int blockSize, int blockCount)
  {
    var stream = (IStream)image;
    var buffer = new byte[blockSize];
    using (var file = File.Create(path))
    {
      for (var block = 0; block < blockCount; block++)
      {
        stream.Read(buffer, blockSize, IntPtr.Zero);
        file.Write(buffer, 0, blockSize);
      }
    }
  }
}
"@
}

$unattendIso = Join-Path $vmFolder "unattend.iso"
$fileSystem = New-Object -ComObject IMAPI2FS.MsftFileSystemImage
$fileSystem.FileSystemsToCreate = 3 #ISO 9660 and Joliet
$fileSystem.VolumeName = "UNATTEND"
$fileSystem.Root.AddTree($unattendFolder, $false)
$image = $fileSystem.CreateResultImage()
[IsoWriter]::Write($unattendIso, $image.ImageStream, $image.BlockSize, $image.TotalBlocks)

#The VM
$vhd = Join-Path $vmFolder "$Name.vhdx"
$vm = New-VM -Name $Name -Generation 2 -MemoryStartupBytes ($MemoryGB * 1GB) -NewVHDPath $vhd -NewVHDSizeBytes ($DiskGB * 1GB) -SwitchName $Switch -Path $Path
Set-VMProcessor $vm -Count $Processors
Set-VMMemory $vm -DynamicMemoryEnabled $false
Set-VM $vm -AutomaticCheckpointsEnabled $false -CheckpointType Standard
Set-VMFirmware $vm -EnableSecureBoot Off
Enable-VMIntegrationService $vm -Name "Guest Service Interface"
$windowsDvd = Add-VMDvdDrive $vm -Path $Iso -Passthru
Add-VMDvdDrive $vm -Path $unattendIso
Set-VMFirmware $vm -FirstBootDevice $windowsDvd

#A Generation 2 VM waits for a key to boot from DVD: press Enter for a while
Start-VM $vm
$computer = Get-CimInstance -Namespace root\virtualization\v2 -ClassName Msvm_ComputerSystem -Filter "ElementName='$Name'"
$keyboard = Get-CimAssociatedInstance -InputObject $computer -ResultClassName Msvm_Keyboard
for ($index = 0; $index -lt 20; $index++)
{
  Start-Sleep -Milliseconds 500
  Invoke-CimMethod -InputObject $keyboard -MethodName TypeKey -Arguments @{ keyCode = 13 } | Out-Null
}

Write-Host "$Name is installing Windows. Its test account is in $accountFile." -ForegroundColor Green
