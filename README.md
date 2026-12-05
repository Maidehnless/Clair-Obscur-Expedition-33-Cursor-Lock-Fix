# Expedition 33 – Cursor Lock Fix

A UE4SS mod for Clair Obscur: Expedition 33 that keeps the cursor inside the focused game window and adds optional input fixes for timed combat.

## Features

- Cursor confinement during gameplay and menus, with release on Alt+Tab.
- Optional cursor hiding, mouse movement filtering, and input recovery during timed combat.
- A compact in-game settings menu opened with **Ctrl+Alt+F8**.
- Diagnostic logging for cursor confinement and combat input.
- A prebuilt DLL and source code.

## Requirements

- Clair Obscur: Expedition 33 on Windows through Steam.
- [UE4SS](https://github.com/UE4SS-RE/RE-UE4SS/releases).

> [!NOTE]
> This build targets the Windows Steam version. Compatibility with other platforms and storefronts is unverified.

## Installation

### 1. Install UE4SS

1. Download [UE4SS](https://github.com/UE4SS-RE/RE-UE4SS/releases). The reference archive for this guide is `UE4SS_v4.0.0.zip`.
2. In your Steam Library, right-click Expedition 33 and select **Manage → Browse local files**.
3. Open `Sandfall\Binaries\Win64` and extract the contents of the UE4SS archive directly into that directory.

### 2. Install Cursor Lock Fix

1. Close the game. If you are upgrading, move the old Cursor Lock mod folder out of `ue4ss\Mods`.
2. Create `Sandfall\Binaries\Win64\ue4ss\Mods\Expedition33CursorLock`.
3. Extract the contents of the mod ZIP directly into that folder. You should see `enabled.txt` and `Scripts` immediately inside it.
4. Launch Expedition 33 through Steam.

## Directory Structure

The files relevant to this mod should look like this:

```text
Win64/
├── dwmapi.dll
├── SandFall-Win64-Shipping.exe
└── ue4ss/
    ├── UE4SS.dll
    └── Mods/
        └── Expedition33CursorLock/
            ├── enabled.txt
            ├── README.md
            ├── Scripts/
            │   ├── Cinzel/
            │   ├── E33CursorGuard.dll
            │   ├── E33Menu.ini
            │   └── main.lua
            └── Source/
```

> [!IMPORTANT]
> Avoid an extra nested mod folder. The entry script should be at `ue4ss\Mods\Expedition33CursorLock\Scripts\main.lua`.

## In-Game Settings

With the game focused, press **Ctrl+Alt+F8** to open **Input Settings** in the upper-right corner. Click **Done**, press **Esc**, or press **Ctrl+Alt+F8** again to close it.

| Toggle | What it does |
| --- | --- |
| **Lock cursor to game** | Keeps the pointer inside the game window while it has focus, including in menus. Alt+Tab releases the pointer. |
| **Hide cursor in combat** | Hides the pointer during detected timed combat sequences, such as enemy attacks. The game can show it again when the sequence ends. |
| **Block combat mouse movement** | Filters mouse movement during timed combat sequences to reduce interference with keyboard dodges and parries. Clicks and scrolling still pass through. |
| **Recover combat inputs** | Sends a brief F24 pulse before the first eligible keypress or click in a timed sequence. Mouse movement that reaches the game can trigger another pulse before the next eligible input. The original keypress or click passes through once. Keep F24 unbound when this option is enabled. |

All four options are enabled by default. Changes take effect immediately and are saved to `%LOCALAPPDATA%\Sandfall\Saved\Expedition33CursorLock.ini`. The combat options apply during timed sequences, so normal mouse movement is available between them.

To change the menu text size, edit `FontScale` in `Scripts\E33Menu.ini` and restart the game.

## Diagnostics and Bug Reporting

Open Input Settings with **Ctrl+Alt+F8** and click **Logging** near the issue to mark the session log at `%TEMP%\Expedition33CursorLock.log`. The log records cursor confinement, focus changes, combat sequence boundaries, filtered mouse movement, and input priming.

When opening a GitHub issue, include the following details:

- Game, UE4SS, and Windows versions.
- Display mode and number of connected monitors.
- Which toggles were enabled.
- What happened and the steps to reproduce it.
- A copy of `Expedition33CursorLock.log`, if available.

## Troubleshooting

- Verify that UE4SS is installed in `Sandfall\Binaries\Win64`.
- Confirm that `enabled.txt` is in `ue4ss\Mods\Expedition33CursorLock` and that `main.lua` and `E33CursorGuard.dll` are in `Scripts`.
- Check `UE4SS.log` for entries mentioning `Expedition33CursorLock` if the menu never opens or the diagnostic log is missing.
- Temporarily disable other mods that affect cursor locking or combat input, including separate installations of Expedition33InputFix and InstantTimeInputTrace.
- To test cursor confinement by itself, enable **Lock cursor to game** and switch off the three combat options.

## Uninstallation

1. Close Expedition 33.
2. Open `Sandfall\Binaries\Win64\ue4ss\Mods`.
3. Remove the `Expedition33CursorLock` folder.

You can keep UE4SS installed for other mods.
