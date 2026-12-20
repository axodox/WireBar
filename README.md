<p align="center"><img src="docs/images/WireBar-store-1-gpu-power-tracking.png" alt="WireBar's Game Bar widget pinned over a game, showing the GPU's power, current and wire readings" width="860"></p>

# WireBar

WireBar tracks your GPU's power use with a [Thermal Grizzly WireView Pro II](https://www.thermal-grizzly.com/). It shows
the readings of the 12V-2x6 cable on an Xbox Game Bar widget over your game and on a dashboard on your desktop. When the
WireView reports a problem, WireBar notifies you, and if you turn these on, it can also try to close the GPU-heavy app
and shut your PC down.

WireBar is free and open source, has no ads and collects nothing.

> [!WARNING]
> **WireBar is not a safety system and must not be relied on to prevent damage.** It relays what the WireView reports
> and may miss a fault or act too late. Closing apps and shutting down from software can fail, and a forced shutdown
> loses unsaved work. You use WireBar at your own risk, without warranty of any kind: see the [license](LICENSE).
> Always follow the guidance of the makers of your graphics card, power supply, cable and WireView.

## Features

* **Game Bar widget**: power, current, the six wires and the temperatures over your game. Pin it to keep it on screen,
  or set it to Ambient: hidden until a warning, an alarm or monitoring goes off, and shown until it clears.
* **Desktop dashboard**: a live view of all six wires, the totals, a one-minute power graph and the temperatures; open
  it from the tray icon.
* **Your own warning levels** for power, total current, wire current and temperature, below the device's own limits.
* **Notifications**: a toast when a reading goes over its warning level, and an alarm sound when it goes over the
  device's limit.
* **Optional actions**, all off until you turn them on: ask the GPU-heavy app to close, then kill it, and as a last
  step shut the PC down.
* **Runs from startup**, in the tray, even with Game Bar closed.
* **Optional measurement log**: every reading to a CSV file a day, only on your PC.

<p align="center">
  <img src="docs/images/WireBar-store-2-notifications-and-actions.png" alt="WireBar's warning toast and the steps it takes when a limit is exceeded" width="420">
  <img src="docs/images/WireBar-store-3-desktop-app.png" alt="WireBar's dashboard and settings windows" width="420">
</p>

## Requirements

* Windows 10 version 2004 (build 19041) or later, or Windows 11; x64 or ARM64
* A Thermal Grizzly WireView Pro II, connected over USB. WireBar is developed and tested with the Pro II (firmware 5);
  other models and firmware may handle its queries differently.
* Xbox Game Bar, for the widget; the tray app and the dashboard work without it

## Install

<!-- TODO: add the Microsoft Store link once the listing is live -->

In PowerShell:

```powershell
irm https://github.com/axodox/WireBar/releases/latest/download/Install.ps1 | iex
```

Or download `Install.ps1` from the [latest release](https://github.com/axodox/WireBar/releases/latest) and run it:

```powershell
powershell -ExecutionPolicy Bypass -File .\Install.ps1
```

Either way, it downloads WireBar's certificate and trusts it on this PC once, which needs an administrator prompt.
Windows then installs WireBar and the frameworks it needs from the latest release, and checks there for updates once a
day when WireBar starts.

To install without going online, download the release's other files next to the script too
(`WireBar-<version>.msixbundle`, the `.appx` frameworks and `WireBar.cer`) and run it with `-Offline`. An offline
install gets no updates: run the script again for a new release.

## Getting started

1. Start WireBar from Start, and accept the terms. WireBar reads nothing from the WireView until you do; until then its
   tray icon is grey.
2. **Game Bar**: press Win + G, click the grid button (the widget menu) and pick WireBar. Its star keeps it on the bar; pin the
   widget to keep it over your game.
3. **Tray**: WireBar's icon may be among the hidden icons behind `^`; drag it onto the taskbar to keep it in view. Click
   it for the dashboard, right-click it for the settings or to exit.
4. **Settings**: set your warning levels, and turn on the actions you want. Shutting down asks you to confirm.

The intro shows these steps again: Settings › Intro.

## How it reads the WireView

The WireView sends nothing by itself: it must be queried. WireBar uses only a few argument-less read commands, the same
ones the official app sends, and never writes the device's configuration or touches its firmware. It opens the port
only for each query, under the global `Global\Access_USB_Sensors` mutex that HWiNFO and the official app share, so they
can take turns with it. The details are in [docs/protocol.md](docs/protocol.md).

## Privacy

WireBar sends nothing anywhere. Its settings and logs stay in
`%LOCALAPPDATA%\Packages\Axodox.WireBar_asy5p9gk2jzay\LocalState`. The measurement log is off by default; when on, it
writes to `LocalState\Measurements`, and nothing deletes old files.

## Reporting a problem

Open an [issue](https://github.com/axodox/WireBar/issues) with what you did and what you saw, and attach the logs from
the folder above: `Tray.log`, `App-Window.log` and `App-GameBar.log`. Settings › Report an issue opens the same page.

## Building

You need Visual Studio 2026 (or 2022) with the *Desktop development with C++* and *Universal Windows Platform
development* workloads, and the Windows SDK 10.0.26100.

```powershell
.\build.ps1
```

It restores the packages, builds the tray app and the Game Bar app (Debug x64 by default; see the script for others),
and makes the MSIX package. With developer mode on, register the build to run it:

```powershell
.\Register-Package.ps1
```

`package.ps1` makes the signed sideloading packages and the Microsoft Store upload; GitHub Actions runs `ci.ps1` on
every push and publishes master's builds as releases.

| Folder | What it is |
| --- | --- |
| `WireBar` | The tray app: full trust, starts at sign-in, reads the device, raises the alarms |
| `WireBar.App` | The UWP app: the Game Bar widgets and the dashboard and settings window |
| `WireBar.Shared` | Code both use: the named pipe between them, the messages, the settings |
| `Build`, `Packaging` | MSBuild props and targets, the asset generator, the install and signing scripts |
| `docs` | The [WireView protocol](docs/protocol.md) and the [conventions](docs/conventions.md) |

## License

WireBar is released under the [MIT license](LICENSE).

WireBar is an independent app, not affiliated with or endorsed by Thermal Grizzly. Thermal Grizzly and WireView are
trademarks of Thermal Grizzly Holding GmbH.
