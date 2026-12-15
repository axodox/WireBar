# Game Bar checklist (spike)

Game Bar cannot be screen-captured or driven from scripts, so these steps need a person. Every step leaves its trace in
the logs and snapshots in `%LOCALAPPDATA%\Packages\Axodox.WireBar_asy5p9gk2jzay\LocalState`, which Claude reads
afterwards, so there is nothing to copy back: only note what you saw where it differs from the expected result.

The spike's tray app sends a made-up power reading, around 575 W, once a second: there is no device code yet.

Before starting: the Debug package is registered (`.\Register-Package.ps1`), and the WireBar icon is in the tray. If it
is not, start WireBar from Start.

1. **Widget gets live values.** Press Win+G. Open WireBar from the Widgets menu (it may already be in the bar as a
   favorite).
   Expected: POWER shows a value around 575 W that changes every second, "Connected · #n" under it, and "Hosted in Game
   Bar" at the bottom.
2. **Pinned overlay.** Pin the widget, then close Game Bar (Win+G or Esc).
   Expected: the widget stays on the desktop, still updating.
3. **Settings widget.** Open Game Bar again and press the widget's settings (gear) button.
   Expected: a settings widget opens in Game Bar with "Opened in Game Bar" and the same live value.
4. **Settings window beside the pinned widget.** Close Game Bar with the widget still pinned. Open WireBar from Start,
   or left-click the tray icon.
   Expected: a regular window opens with "Opened as a window" and the live value, and the pinned widget keeps updating.
   With the window still open, open Game Bar and press the widget's gear button again: the settings widget must still
   open in Game Bar.
5. **Snapshots.** Game Bar hides the tray while it is open, so either let Claude take them (keep Game Bar open with the
   widget and the settings widget, and say so: Claude runs `WireBar.exe /snapshot`), or right-click the tray icon, pick
   "Save snapshots in 10 seconds (debug)", and open Game Bar within that time.
   Expected: `Snapshot-Widget.png`, `Snapshot-SettingsWidget.png` and `Snapshot-SettingsWindow.png` appear in LocalState.
6. **Tray restarted by the widget.** Exit WireBar from the tray menu. In Game Bar, close the widget (its X), then open
   it again from the Widgets menu: the widget starts the tray app only when Game Bar activates it.
   Expected: the tray icon comes back within a few seconds and the widget shows "Connected" again.

Afterwards: `.\Register-Package.ps1 -Remove` unregisters the package; it also stops WireBar starting at sign-in.
