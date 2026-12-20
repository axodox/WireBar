# WireBar conventions

WireBar follows the Asgard coding conventions (asgard-docs, `Developer documentation/Coding-Conventions.md`), as warpr,
Unpaint, Lux and axodox-common do. This page lists only what WireBar adds to them or settles where they leave a choice.

## Layout

| Folder | What it is |
| --- | --- |
| `WireBar` | The tray app, `WireBar.exe`: full trust, starts at sign-in, reads the device, raises the alarms, hosts the pipe |
| `WireBar.App` | The UWP app: the Game Bar widget, its settings widget, and the settings window opened from Start or the tray |
| `WireBar.Shared` | Code both use (shared items project): the pipe channel, the messages |
| `Build` | Package list, MSBuild props and targets, asset generator |
| `Packaging` | Install script, signing key script, `.appinstaller` template |
| `Emulator` | The WireView emulator and its test VM (`docs\emulator.md`), outside `WireBar.sln` |
| `docs` | Protocol notes, the emulator, these conventions |

## Code

* Namespaces are under `WireBar` (`WireBar::Ipc`, `WireBar::Infrastructure`); WinRT runtime classes are under
  `winrt::WireBar`. From `winrt::WireBar::implementation`, native code is reached as `::WireBar::...`.
* Each class that logs has its own logger: `inline static const Axodox::Infrastructure::logger _logger{ "ClassName" };`
  in the class, or `const logger _logger{ "Name" };` in a cpp's anonymous namespace.
* In files that use both `std` and `winrt`, write `std::format` and `std::optional` out: `winrt` has a `format` and an
  `optional` too.
* axodox-common first: dependency injection (`dependencies`), events (`event_publisher`, `event_owner`), streams and
  serialization (`memory_stream`, `array_stream`), logging. Code which belongs in axodox-common (the AppContainer named
  pipe) is written there on a branch, and WireBar's copy is removed once it is released.
* Events are subscribed before the object starts raising them: objects which raise events from their own threads
  (`PipeServer`, `PipeClient`) start with `Open()`, called after the subscriptions.
* `WINRT_NO_MAKE_DETECTION` stays undefined: Axodox.Common's static library is built without it, and the linker refuses
  the mix.

## Safety

* WireBar only reads from the WireView Pro II: commands 0x00, 0x01, 0x04, 0x05, and 0x0E to clear faults. It never
  writes the device's configuration and never sends the bootloader command (0xF1).
* The device is opened under the global mutex `Global\Access_USB_Sensors`, which HWiNFO and the official app share.
* Until the user accepts the terms (`TermsVersion`, saved as `AcceptedTerms`), the tray app does not open the device,
  evaluate, toast or act: its icon is grey, its menu offers only the terms, and the window and the settings widget keep
  the terms' dialog (`TermsDialog`) up; Escape does not close it, and its box unlocks only once the terms were scrolled
  to their end. Dialogs are ContentDialogs; their own scroll viewer clips rather than scrolls, so long content brings its
  own ScrollViewer, and a ContentDialog subclass sets `Style="{StaticResource DefaultContentDialogStyle}"`, as implicit
  styles skip subclasses and it would otherwise lose WinUI 2's Windows 11 look.
  Raise `TermsVersion` whenever the terms' text (`TermsDialog.xaml`) changes, so everyone accepts it again. Only the
  tray app's terms command sets `AcceptedTerms`; settings sent by a client cannot change it.
* Right after the terms are accepted, the page that accepted them shows the intro (`IntroDialog`): four pages in a
  FlipView with a PipsPager, Back and Next, an X to end it; Settings' Intro link shows it again. Its pictures in
  `Assets/Intro` are renders of the Intro board's schematic mocks, not screenshots, which read better at that size.
* Ticking "Shut down the PC" asks each time (`ShutdownDialog`): the box stays unticked unless Turn on is confirmed,
  which needs its own box ticked; Keep it off is the default button, so Enter and Esc leave it off. Unticking needs no
  confirmation. Only one ContentDialog can be open at a time, so the settings page shows one only when
  `IsDialogShown()` is false.

## Logging and testing

* Every process logs to the package's LocalState: `Tray.log`, `App-GameBar.log`, `App-Window.log`. Debug builds log at
  debug level.
* The measurement log is the user's, and off by default (`LogMeasurements`). When on, the tray app writes every reading
  to `LocalState\Measurements\WireBar-yyyy-mm-dd.csv`, one file a day, flushed every 5 s and at once during a warning or
  alarm. Nothing is sent anywhere, and nothing deletes old files: about 15 MB a day at the default read rate.
* Settings' "Report an issue" only opens https://github.com/axodox/WireBar/issues in the browser; WireBar sends no logs
  or data itself.
* UI tests run in a SecondShell session, which can capture Game Bar too, so they don't disturb the desktop. Toasts are
  the exception: they don't work in a SecondShell session.
* With the environment variable `WIREBAR_DEBUG=1`, the tray menu can simulate a warning or an alarm, as can starting
  `WireBar.exe /simulate:warning`, `/simulate:alarm` or `/simulate:off` beside the running tray app. They change the
  readings as if over a threshold; a simulated alarm's actions are only logged. Turn the siren off in settings first.
  `/simulate:splash` (or the menu's "Show the monitoring splash screen") shows the pinned widget's splash screen, as a
  game starting would in ambient mode.
* Without a WireView, or to test what the hardware cannot easily show (a wire over its limit, a fault, the device going
  away, a silent device), the WireView emulator runs in a Hyper-V test VM: see `docs\emulator.md`. The driver behind it is
  test-signed and stays in the VM.
* WireBar registers no URI scheme: nothing outside the PC's own programs, such as a website, can drive it. The toasts'
  buttons reach the tray app through its toast activator (COM), the way Windows provides for packaged desktop apps.

## Building and versions

* `build.ps1` restores the packages and builds the solution; the app's build makes the MSIX package.
  `Register-Package.ps1` registers the Debug package for development (`-Remove` unregisters it).
* `package.ps1` makes the signed release files in `artifacts`; `ci.ps1` is what GitHub Actions runs.
* The version is `<major>.<minor>.<build>`: `WireBarMajorMinor` in `Build\WireBar.Cpp.props`, and the CI's run number.
  The build stamps it on the binaries and on the package (`StampWireBarPackageVersion`); `Package.appxmanifest` keeps
  `<major>.<minor>.0.0`.

## Git

* Branches use `snake_case` names (`device_reader`), fixes use `fix_` (`fix_pipe_reconnect`).
* `master` builds are published as releases, other branches' as prereleases.
