**English** | [Русский](README.ru.md)

# MusicBar 1.0.0 · Windows 11 x64

[![Windows build](https://github.com/qonty27/MusicBar/actions/workflows/windows.yml/badge.svg?branch=main)](https://github.com/qonty27/MusicBar/actions/workflows/windows.yml)
[![Latest release](https://img.shields.io/github/v/release/qonty27/MusicBar?color=5277b0)](https://github.com/qonty27/MusicBar/releases/latest)
[![Total downloads](https://img.shields.io/github/downloads/qonty27/MusicBar/total?color=408675)](https://github.com/qonty27/MusicBar/releases)
[![GPL v3 license](https://img.shields.io/badge/license-GPLv3-7963a9)](LICENSE)

MusicBar puts playback controls right on your Windows taskbar. You can play or pause music, skip tracks, adjust volume, and automatically pause playback when a browser starts playing audio. Everything runs on built-in Windows media sessions, so no account is required.

By default, MusicBar uses your Windows display language, and you can switch it anytime under **Settings → General → Language**.

[Changelog](CHANGELOG.md)


<table>
  <tr>
    <th>Yandex Music</th>
    <th>Universal media control</th>
  </tr>
  <tr>
    <td valign="top">
      <img src="assets/player_interface.png" width="420">
    </td>
    <td valign="top">
      <img src="assets/interface.png" width="420">
    </td>
  </tr>
</table>

## Installation and migration

- **Portable ZIP.** Extract the archive into any writable folder and leave `MusicBar.portable.ini` next to `MusicBar.exe`—that file turns on portable mode and provides the default settings. On first launch, MusicBar creates `MusicBar.ini` in the same folder to store your preferences, visible buttons, hotkeys, widget position, and selected audio source. The archive only contains `MusicBar.exe`, `MusicBar.portable.ini`, and `LICENSE.txt` with license info and credits.
- **Installer.** Installs to `%LOCALAPPDATA%\Programs\MusicBar` by default, so no admin rights are needed (and you can pick a different writable folder if you prefer). On a fresh install, the Start menu shortcut is checked by default while the desktop shortcut is unchecked; feel free to uncheck both. A `MusicBar.installed` marker file tells the app to keep its config in `%LOCALAPPDATA%\MusicBar\MusicBar.ini`, which stays untouched when you reinstall. Moving from a standalone build? Just copy your existing INI file there before launching for the first time. Windows-level preferences remain in HKCU.

### Updating

Close MusicBar. If Yandex Music is running, quit it from the system tray.

- **Installed version.** Run the new installer and select the same folder. Your settings will be preserved.
- **Portable version.** Extract the new ZIP into the existing folder. Keep your `MusicBar.ini`. MusicBar still recognizes the older `MusicBar.portable` and `MusicBar.defaults.ini` files.

## Getting started

1. Run `MusicBar.exe` as a standard user (if you built from source, check `dist`) and start playing something so Windows registers a media session.
2. Right-click the taskbar pill to pop open the player card, hit the gear icon for settings, or right-click the tray icon for quick actions.
3. Under **Settings → General**, pick a specific player or leave it on automatic—when multiple players are running, MusicBar favors whichever one is actively playing. Manual picks stick across restarts.
4. If the volume slider controls the wrong app, assign your **Volume source** manually. You can also move the pill and pick your monitor under **Widget position**.

When nothing is playing, only the Play button stays visible. Whether skipping and seeking work depends on what your player supports. You can hide buttons you don't need under **Controls**, or bind Ctrl/Alt shortcuts under **Hotkeys** (remember to click **Save**).

## Browsers and volume

Browsers are intentionally excluded from both automatic and manual player selection, though audio from browser tabs will still trigger auto-pause.

Click the speaker icon on the pill to adjust the app's volume. Hit the round button or press `M` to mute, use the Left and Right arrow keys for fine tweaks, `Page Up` and `Page Down` to jump in 10% steps, and `Esc` to close the popup.

## Auto-pause

At the bottom of **General**, turn on **Pause when a browser plays audio**. The left field sets how long MusicBar waits before pausing, and the right one sets the delay before resuming once the browser goes quiet (both default to 5 seconds). You can quickly toggle auto-pause from the tray menu without losing your configured delays.

MusicBar only resumes the same track if it actually confirmed that its own pause command went through.

## Appearance

- **Studio** pulls accent colors straight from your cover art. You can turn pulsing off, switch to a gentle breathing effect, or sync it to audio levels.
- **Minimal** switches to a clean monochrome look while keeping your Studio glow and pulse settings safe until you switch back.
- **Glow** adjusts from 0% to 100% (55% by default). Older 25%, 55%, and 85% presets continue to work seamlessly.
- **Background transparency** dials the background opacity of both the pill and the card between 0% and 80% (0% leaves the original look intact). Only the backdrop and glow fade out—text, album art, icons, and buttons keep their full brightness, and menus and settings windows stay solid.

Drag either slider or tab over to it: arrow keys nudge the value by 1%, while `Home` and `End` jump straight to the min and max. You can open both sliders directly from the tray via **Appearance → Glow and transparency…**.

## Yandex Music

Go to **Services → Yandex Music → Connect** and follow the [manual sign-in guide (Russian)](OAUTH.md). MusicBar keeps your token safely in Windows Credential Manager—just be sure never to share your token or redirect URL.

- Under **Playlists**, pick your default playlist for the **+** button, or click **Play playlist** to start one right away.
- On the card, you can like a track, pick a My Wave mode, or temporarily snooze a track. Right-click **Snooze** to choose how long to hide it, or bring it back early from **Snoozed**.
- Turn on **Services → Player sync** for background launch, My Wave controls, and queue sync. If the Yandex Music desktop app is already open, close it completely from the tray first and launch it through MusicBar instead. If sync stops working after a player update, turn off **Player sync** under **Services** and start the player manually. You can still use the standard Windows media controls. [Setup and troubleshooting](ynison/README.md).

**Snoozed** displays seven tracks per page, ordered by whichever is coming back soonest. Click any track to clear its temporary dislike early.

## Settings and removal

- **Read-only folders.** If MusicBar can't write to its local INI, it falls back to `%LOCALAPPDATA%\MusicBar` (using `Portable.ini` in portable mode or `MusicBar.ini` otherwise), copying over your existing config on the first fallback. Once the original folder becomes writable again, it switches back to the INI next to the executable—note that changes between the two aren't merged automatically.
- **Windows user data.** Your token lives in Credential Manager, while snooze timers, player path, device ID, and startup registration are tied to the current Windows user. If you move the app elsewhere, turn off startup in the old copy before enabling it in the new one.
- **Uninstalling.** If you want to clear your token too, disconnect your account in settings first. Close MusicBar and uninstall it from Windows Settings. Settings are kept by default during uninstall; if you explicitly choose to wipe them, it removes your installed `MusicBar.ini` and the shared `HKCU\Software\MusicBar` registry key (including snooze timers used by other copies). `Portable.ini` and files beside a portable executable are never touched—just remember to disable startup before deleting a portable folder.

## Building and updating

You'll need Visual Studio 2022 with the **Desktop development with C++** workload, MSVC v143, the Windows SDK, and CMake. Before updating or rebuilding, exit Yandex Music from the tray and close MusicBar—a helper process can keep a lock on the executable until the player fully exits.

~~~powershell
.\build.bat
.\dist\MusicBar.exe
~~~

Wait for the build to finish before launching. The script compiles Release x64, runs CTest, and outputs the executable, `build-info.json`, and `SHA256SUMS.txt` into `dist`, leaving any existing `MusicBar.ini` intact. Local builds save language, appearance, and delays inside the `[MusicBar]` section of the INI next to the executable, while Windows-specific settings like widget position and volume source live in `HKCU\Software\MusicBar`.

### Packaging and release checks

To build just the portable ZIP from the project root:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\package.ps1 -PortableOnly
~~~

To build both the ZIP and the installer, install Inno Setup 6.3+ with Russian language support and drop `-PortableOnly` (pass `-Iscc` if the compiler is in a custom path):

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\package.ps1
~~~

Run this from a clean Git checkout: it builds Release x64, runs CTest, verifies the executable against the build report, and validates the contents and SHA-256 checksum of every file inside the ZIP. When it finishes, you'll find `MusicBar-1.0.0-x64-portable.zip`, `MusicBar-1.0.0-x64-setup.exe`, and their `.sha256` files in `dist`, with the commit ID recorded in `build-info.json`. Leave the root `MusicBar.ini` at its factory defaults, since it serves as the packaged config template.

Before shipping, test a standard-user install, launching from the Start menu, reinstalling over existing settings, and uninstalling. For the portable ZIP, test both a fresh folder and extracting over an older copy with saved settings:

- run without an account and check playback, volume, auto-pause, and resume;
- switch languages and settings tabs (including Hotkeys), and snap the pill to both edges of the screen;
- with an account connected, test snoozed tracks and launching with player sync;
- exit both apps from the tray, verify their processes actually quit, and relaunch to confirm your settings persisted.

### Local checks without GitHub Actions

On Windows, run `build.bat` from the repo root, or use `powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\build.ps1` for headless/automated runs (it exits with a non-zero code if building or testing fails). Run `.\package.ps1 -PortableOnly` to verify packaging. None of these use GitHub Actions minutes.

On Linux with CMake 3.20+ and a C++20 compiler, four checks are available covering core logic, placement, resources, and packaging scripts (the Ynison protocol test only runs on Windows):

~~~sh
cmake -S . -B build-local -DCMAKE_BUILD_TYPE=Release
cmake --build build-local --parallel
ctest --test-dir build-local --output-on-failure
~~~

## Development

UI strings live in [hub/translations.inc](hub/translations.inc) and are added via the `MB_TEXT` macro. English is used as the base language, while other localizations can be contributed by native speakers. The `selection` test checks language switching, ensures strings aren't blank, and verifies that placeholder names match. Track titles, app names, and playlists come straight from their media sources.

## Credits

MusicBar adapts taskbar, media and UI components from [BatteryHub](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor) by krisgfx9 and contributors.

Sources · [Taskbar and media controls](https://github.com/qonty27/Wireless-Device-Battery-Monitor/tree/1f964ae12d515db57d58ed150707927ab30bf7b9) · [Menu and rendering](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/tree/c46ba83205b33097d26b7e22fb43f7fad679c5ec/src)

## License

[GNU General Public License v3.0](LICENSE)
