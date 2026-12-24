# The WireView emulator

A WireView Pro II (or WireView II) in software, for testing WireBar without the hardware and without touching a real
PC: wires over their limits, faults, the device disappearing, a slow or silent device, another program holding the port.
It runs in a Hyper-V test VM, where WireBar is free to do everything an alarm does, closing the game and shutting the
PC down included.

## How it works

| Part | What it is |
| --- | --- |
| `Emulator\Driver` | `WireViewEmulator.dll`, a UMDF 2 driver: a virtual COM port, `WireView Emulator (COMx)` in Device Manager. Its hardware ID, `WireBar\VID_0483&PID_5740`, carries the WireView's USB IDs, so WireBar's port search (and the official app's) finds it unchanged. |
| `Emulator\WireBar.Emulator` | `WireBar.Emulator.exe`, the device: it opens the driver's control interface, gets what programs write to the port and the RTS and DTR lines, and answers as the device would (`docs\protocol.md`). |
| `Emulator\VM` | The test VM's scripts: `New-TestVM.ps1` makes it, `TestVM.psm1` drives it from the host, `Install-Emulator.ps1` installs the driver in it. |

The port exists only while the emulator runs: starting it plugs the device in, quitting (or `unplug`) unplugs it, as
pulling the USB cable would. WireBar's own serial code runs unchanged: the DCB, the RTS edge of the welcome, the serial
timeouts (the driver keeps `COMMTIMEOUTS` as `serial.sys` does), the sensor mutex, one transaction per open.

The driver is test-signed with a self-signed certificate (`obj\EmulatorSigning`, made by the first build), which only
the VM trusts; the VM runs with test signing on and Secure Boot off. **Never install the driver on a PC with a real
WireView**, or on one that should stay as it is.

The emulator holds the test device's limits: 660 W, 55 A, 10.5 A a wire, 80 °C, imbalance 40 % above 6 A, power-off
after 10 s. It sets the fault bits itself from them, and latches them in the fault log until cleared (command `0x0E`).
Commands which would change a real device (writing its configuration, flash, reset, the bootloader) are logged as
**violations**, and `status` counts them: WireBar must never send one.

## Building

```powershell
.\Emulator\build.ps1
```

Restores the WDK's NuGet package (no WDK install needed), builds both, makes the driver's catalog, signs it, and puts
what the VM needs in `bin\x64\Release\EmulatorDrop`. It is not part of `WireBar.sln`, so the CI does not build it.

## The test VM

Once, as a member of Hyper-V Administrators (no elevation), with a Windows 11 ISO (the Enterprise evaluation, from
Microsoft's Evaluation Center, works for 90 days):

```powershell
.\Emulator\VM\New-TestVM.ps1 -Iso D:\WireBarTest\iso\Win11_26H2_Enterprise_Eval_x64.iso
```

It makes `WireBar-Test` in `D:\WireBarTest` (Generation 2, 4 processors, 8 GB, 80 GB disk, Default Switch, no Secure
Boot, no TPM) and installs Windows unattended: a local administrator account, `tester`, which signs in automatically,
test signing on, developer mode on, no sleep. The account's random password is in `D:\WireBarTest\WireBar-Test\account.json`.
A checkpoint of the fresh VM makes later resets quick.

From the host, through PowerShell Direct (no network needed):

```powershell
Import-Module .\Emulator\VM\TestVM.psm1
Wait-TestVMSetup                       # after New-TestVM.ps1: the install and its restart
$vm = New-TestVMSession
Install-TestVMEmulator $vm             # the driver and the emulator
Install-TestVMWireBar $vm              # the latest built package (Debug by default), with its frameworks
Start-TestVMEmulator $vm "--scenario gaming"
Start-TestVMWireBar $vm
Send-TestVMEmulator $vm "scenario wire-alarm"
Get-TestVMWireBarLog $vm
Save-TestVMScreen .\vm.png             # the VM's screen, without a console window
```

The emulator and WireBar run on the VM's desktop, in the test account's session, through scheduled tasks; Game Bar and
the toasts work there too. `vmconnect localhost WireBar-Test` shows the desktop.

What to know there:

- The VM has no dedicated GPU. With `WIREBAR_DEBUG=1` in the test account's environment, set before its desktop starts
  (restart the VM after setting it), WireBar watches WARP (Microsoft Basic Render Driver) instead, so an alarm's close
  action ranks the VM's apps by their GPU use. It closes only an app that renders in its own windowed process: Edge's
  GPU work runs in a process without a window, which it rightly leaves alone.
- The shut-down action is not simulated: it powers the VM off, for real. Turn it off in `settings.json` after
  `Start-VM WireBar-Test`, before the next alarm.
- WireBar monitors only once its terms are accepted: accept them in its window, or put `"AcceptedTerms": 1` (the
  current `TermsVersion`) in `settings.json` before it starts. Installing it again removes its settings.
- Write `settings.json` without a byte order mark (`[IO.File]::WriteAllText`, not Windows PowerShell's `Set-Content`),
  or WireBar refuses it and uses the defaults. Turn the siren off there (`"SoundAlarm": false`).
- The driver does not write `HARDWARE\DEVICEMAP\SERIALCOMM`, so `SerialPort.GetPortNames()` and programs that list
  ports from there do not see COM3. WireBar finds it by hardware ID.
- At 640 W, `power-warning` also draws 54 A, so the current warning comes too.

## The emulator's commands

In its console, or from a script with `WireBar.Emulator.exe --send <command>` (`Send-TestVMEmulator` from the host):

| Command | |
| --- | --- |
| `status` | what it is, the last frame, what it was asked, violations |
| `scenarios`, `scenario <name>` | the load: `idle`, `gaming`, `power-warning`, `power-alarm`, `wire-warning`, `wire-alarm`, `temperature-warning`, `temperature-alarm`, `imbalance`, `chip-fault`, `spike`, `cycle` |
| `power <W>`, `pin <1-6> <A>`, `temp <°C>`, `fault <hex>` | force a value on top of the scenario; `off` gives it back |
| `clear` | clear the latched fault log |
| `limit <name> <value>` | change a limit: `power`, `current`, `wire`, `temp`, `imbalance`, `minload`, `delay` |
| `plug`, `unplug` | the device comes and goes |
| `busy <s>` | hold `Global\Access_USB_Sensors`, as HWiNFO or the official app would |
| `stall on`, `truncate on`, `latency <ms>` | no answers, half answers, late answers |
| `welcome <text>`, `model pro\|noctua\|basic\|phanteks`, `config-version <n>` | another device, or none (unplug and plug after) |
| `log on` | every open, line change and command |
| `quit` | unplug and exit |

Starting it: `WireBar.Emulator.exe [--scenario <name>] [--model <model>] [--firmware <n>] [--config-version <n>] [--log]`.
