#Helpers for the WireView emulator's test VM (New-TestVM.ps1): its test account, and commands run in it through
#PowerShell Direct, which needs no network. Import-Module .\Emulator\VM\TestVM.psm1
$ErrorActionPreference = "Stop"

function Get-TestVMCredential([string]$Name = "WireBar-Test", [string]$Path = "D:\WireBarTest")
{
  $account = Get-Content (Join-Path (Join-Path $Path $Name) "account.json") -Raw | ConvertFrom-Json
  New-Object PSCredential($account.UserName, (ConvertTo-SecureString $account.Password -AsPlainText -Force))
}

#A PowerShell Direct session, once Windows is up
function New-TestVMSession([string]$Name = "WireBar-Test", [string]$Path = "D:\WireBarTest", [int]$TimeoutSeconds = 3600)
{
  $credential = Get-TestVMCredential $Name $Path
  $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
  while ($true)
  {
    try
    {
      return New-PSSession -VMName $Name -Credential $credential -ErrorAction Stop
    }
    catch
    {
      if ((Get-Date) -gt $deadline) { throw "No session with $Name in $TimeoutSeconds s: $_" }
      Start-Sleep -Seconds 15
    }
  }
}

#Waits for the unattended install (its first sign-in's commands, then the restart for test signing)
function Wait-TestVMSetup([string]$Name = "WireBar-Test", [string]$Path = "D:\WireBarTest", [int]$TimeoutSeconds = 5400)
{
  $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
  while ((Get-Date) -lt $deadline)
  {
    try
    {
      $session = New-TestVMSession $Name $Path 60
      $isReady = Invoke-Command -Session $session {
        #Test signing works only after the restart that follows setting it
        $marker = Get-Item C:\WireBarTest\setup-done.txt -ErrorAction SilentlyContinue
        $isTestSigning = [bool]((bcdedit /enum "{current}") -match "testsigning\s+Yes")
        $marker -and $isTestSigning -and (Get-CimInstance Win32_OperatingSystem).LastBootUpTime -gt $marker.LastWriteTime
      }
      Remove-PSSession $session
      if ($isReady) { return }
    }
    catch { }
    Start-Sleep -Seconds 30
  }
  throw "$Name did not finish setting up in $TimeoutSeconds s."
}

#The VM's screen as a PNG, through Hyper-V's thumbnail (no console window needed)
function Save-TestVMScreen([string]$File, [string]$Name = "WireBar-Test", [int]$Width = 0, [int]$Height = 0)
{
  Add-Type -AssemblyName System.Drawing
  $service = Get-CimInstance -Namespace root\virtualization\v2 -ClassName Msvm_VirtualSystemManagementService
  $computer = Get-CimInstance -Namespace root\virtualization\v2 -ClassName Msvm_ComputerSystem -Filter "ElementName='$Name'"

  #The thumbnail fails (32775) when asked for more than the guest's resolution: by default, take the guest's own
  if (-not $Width -or -not $Height)
  {
    $head = Get-CimAssociatedInstance -InputObject $computer -ResultClassName Msvm_VideoHead | Select-Object -First 1
    $Width = $head.CurrentHorizontalResolution
    $Height = $head.CurrentVerticalResolution
  }
  $settings = Get-CimAssociatedInstance -InputObject $computer -ResultClassName Msvm_VirtualSystemSettingData | Where-Object VirtualSystemType -eq "Microsoft:Hyper-V:System:Realized"
  $result = Invoke-CimMethod -InputObject $service -MethodName GetVirtualSystemThumbnailImage -Arguments @{ TargetSystem = $settings; WidthPixels = [uint16]$Width; HeightPixels = [uint16]$Height }
  if (-not $result.ImageData) { throw "No screen from $Name (is it running?)." }

  #RGB565
  $bitmap = New-Object Drawing.Bitmap($Width, $Height, [Drawing.Imaging.PixelFormat]::Format16bppRgb565)
  $data = $bitmap.LockBits((New-Object Drawing.Rectangle(0, 0, $Width, $Height)), [Drawing.Imaging.ImageLockMode]::WriteOnly, $bitmap.PixelFormat)
  for ($row = 0; $row -lt $Height; $row++)
  {
    [Runtime.InteropServices.Marshal]::Copy($result.ImageData, $row * $Width * 2, [IntPtr]($data.Scan0.ToInt64() + $row * $data.Stride), $Width * 2)
  }
  $bitmap.UnlockBits($data)
  $bitmap.Save($File, [Drawing.Imaging.ImageFormat]::Png)
  $bitmap.Dispose()
}

#Starts a program on the VM's desktop, in the test account's signed-in session (PowerShell Direct's own session has no
#desktop, and its programs end with it): through a scheduled task, as the user, not elevated
function Start-TestVMProgram([System.Management.Automation.Runspaces.PSSession]$Session, [string]$Program, [string]$Arguments = "", [string]$TaskName = "WireBarTest")
{
  Invoke-Command -Session $Session {
    $action = if ($using:Arguments) { New-ScheduledTaskAction -Execute $using:Program -Argument $using:Arguments } else { New-ScheduledTaskAction -Execute $using:Program }
    $principal = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive -RunLevel Limited
    $settings = New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries
    Register-ScheduledTask -TaskName $using:TaskName -Action $action -Principal $principal -Settings $settings -Force | Out-Null
    Start-ScheduledTask -TaskName $using:TaskName
  }
}

#Copies the emulator (bin\x64\<configuration>\EmulatorDrop, from Emulator\build.ps1) into the VM and installs its driver
function Install-TestVMEmulator([System.Management.Automation.Runspaces.PSSession]$Session, [string]$Configuration = "Release")
{
  $drop = Join-Path (Split-Path (Split-Path $PSScriptRoot)) "bin\x64\$Configuration\EmulatorDrop"
  if (-not (Test-Path $drop)) { throw "No ${drop}: run Emulator\build.ps1 first." }

  Invoke-Command -Session $Session { Remove-Item C:\WireBarTest\EmulatorDrop -Recurse -Force -ErrorAction SilentlyContinue; New-Item C:\WireBarTest -ItemType Directory -Force | Out-Null }
  Copy-Item $drop -Destination C:\WireBarTest\EmulatorDrop -ToSession $Session -Recurse
  Invoke-Command -Session $Session { Set-ExecutionPolicy Bypass -Scope Process -Force; & C:\WireBarTest\EmulatorDrop\Install-Emulator.ps1 }
}

#Starts the emulator on the VM's desktop, in its own console window
function Start-TestVMEmulator([System.Management.Automation.Runspaces.PSSession]$Session, [string]$Arguments = "")
{
  Start-TestVMProgram $Session "C:\WireBarTest\Emulator\WireBar.Emulator.exe" $Arguments "WireBarEmulator"
}

#A command for the running emulator ("help" lists them); its answer
function Send-TestVMEmulator([System.Management.Automation.Runspaces.PSSession]$Session, [string]$Command)
{
  $words = $Command.Split(" ")
  Invoke-Command -Session $Session { & C:\WireBarTest\Emulator\WireBar.Emulator.exe --send $using:words }
}

#Registers WireBar's package in the VM (developer mode, as Register-Package.ps1 does here): the latest one the build
#made in obj\x64\<configuration>\AppPackages, with its frameworks; its package family name
function Install-TestVMWireBar([System.Management.Automation.Runspaces.PSSession]$Session, [string]$Configuration = "Debug")
{
  $root = Split-Path (Split-Path $PSScriptRoot)
  $package = Get-ChildItem (Join-Path $root "obj\x64\$Configuration\AppPackages") -Filter "*.msix" -Recurse | Sort-Object LastWriteTime -Descending | Select-Object -First 1
  if (-not $package) { throw "No package in obj\x64\$Configuration\AppPackages: build WireBar first." }

  #The frameworks a fresh Windows lacks: WinUI 2.8 and the Visual C++ runtime (the debug one for Debug builds), as the
  #SDK and the WinUI package have them
  $extensionSdks = Join-Path ${env:ProgramFiles(x86)} "Microsoft SDKs\Windows Kits\10\ExtensionSDKs"
  $flavor = if ($Configuration -eq "Debug") { "Debug" } else { "Retail" }
  $frameworks = @(
    (Join-Path $root "packages\Microsoft.UI.Xaml.2.8.7\tools\AppX\x64\Release\Microsoft.UI.Xaml.2.8.appx"),
    (Get-ChildItem (Join-Path $extensionSdks "Microsoft.VCLibs\14.0\Appx\$flavor\x64") -Filter *.appx).FullName,
    (Get-ChildItem (Join-Path $extensionSdks "Microsoft.VCLibs.Desktop\14.0\Appx\$flavor\x64") -Filter *.appx).FullName
  )

  $makeAppx = Get-ChildItem (Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\bin") -Filter makeappx.exe -Recurse | Where-Object { $_.FullName -match "\\x64\\" } | Sort-Object FullName -Descending | Select-Object -First 1
  $layout = Join-Path $root "obj\x64\$Configuration\TestVMLayout"
  if (Test-Path $layout) { Remove-Item $layout -Recurse -Force }
  & $makeAppx.FullName unpack /o /p $package.FullName /d $layout | Out-Null
  if ($LASTEXITCODE -ne 0) { throw "Unpacking $($package.Name) failed." }

  Invoke-Command -Session $Session {
    Get-AppxPackage -Name "Axodox.WireBar" | Remove-AppxPackage
    Remove-Item C:\WireBarTest\WireBar -Recurse -Force -ErrorAction SilentlyContinue
    New-Item C:\WireBarTest\WireBar -ItemType Directory -Force | Out-Null
  }
  Copy-Item $layout -Destination C:\WireBarTest\WireBar\Layout -ToSession $Session -Recurse
  Invoke-Command -Session $Session { New-Item C:\WireBarTest\WireBar\Dependencies -ItemType Directory -Force | Out-Null }
  foreach ($framework in $frameworks) { Copy-Item $framework -Destination C:\WireBarTest\WireBar\Dependencies -ToSession $Session }

  Write-Host "Registering $($package.Name) ($($package.LastWriteTime)) in the VM..." -ForegroundColor Magenta
  Invoke-Command -Session $Session {
    Get-ChildItem C:\WireBarTest\WireBar\Dependencies -Filter *.appx -ErrorAction SilentlyContinue | ForEach-Object {
      try { Add-AppxPackage $_.FullName -ForceApplicationShutdown -ErrorAction Stop } catch { if ($_ -notmatch "0x80073D06") { throw } } #a newer one is there
    }
    Add-AppxPackage -Register C:\WireBarTest\WireBar\Layout\AppxManifest.xml -ForceApplicationShutdown
    (Get-AppxPackage -Name "Axodox.WireBar").PackageFamilyName
  }
}

#Starts WireBar's tray app on the VM's desktop
function Start-TestVMWireBar([System.Management.Automation.Runspaces.PSSession]$Session)
{
  $family = Invoke-Command -Session $Session { (Get-AppxPackage -Name "Axodox.WireBar").PackageFamilyName }
  if (-not $family) { throw "WireBar is not installed in the VM (Install-TestVMWireBar)." }
  Start-TestVMProgram $Session "explorer.exe" "shell:AppsFolder\$family!Tray" "WireBarTray"
}

#The tray app's log (Tray.log in its LocalState), the last lines
function Get-TestVMWireBarLog([System.Management.Automation.Runspaces.PSSession]$Session, [int]$Tail = 40)
{
  Invoke-Command -Session $Session {
    $family = (Get-AppxPackage -Name "Axodox.WireBar").PackageFamilyName
    Get-Content (Join-Path $env:LOCALAPPDATA "Packages\$family\LocalState\Tray.log") -Tail $using:Tail -ErrorAction SilentlyContinue
  }
}

Export-ModuleMember -Function Get-TestVMCredential, New-TestVMSession, Wait-TestVMSetup, Save-TestVMScreen, Start-TestVMProgram,
  Install-TestVMEmulator, Start-TestVMEmulator, Send-TestVMEmulator, Install-TestVMWireBar, Start-TestVMWireBar, Get-TestVMWireBarLog
