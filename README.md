
# Expedition 33 – Cursor Lock Diagnostics

A cursor confinement mod for **Clair Obscur: Expedition 33**, designed to diagnose and monitor cursor lock behaviour while in-game.

This diagnostic build retains the same cursor confinement behaviour as the original release, while recording additional diagnostic information to assist with troubleshooting.

## Features

- Cursor confinement during gameplay.
- Diagnostic logging of cursor guard behaviour.
- Retains the functionality of the original release.
- Utilises UE4SS for mod loading.
- Includes the cursor guard source code.

## Requirements

- Clair Obscur: Expedition 33 (Windows, Steam).
- [UE4SS](https://github.com/UE4SS-RE/RE-UE4SS/releases).

> [!NOTE]
> This build is intended for the Windows Steam version of Expedition 33. Compatibility with other platforms and storefronts has not been confirmed.

## Installation

### 1. Install UE4SS

1. Download the latest release of [UE4SS](https://github.com/UE4SS-RE/RE-UE4SS/releases).
   - Reference version: `UE4SS_v4.0.0.zip`.
2. Navigate to your Expedition 33 installation directory.

   You can locate this through Steam by right-clicking the game in your Library and selecting **Manage → Browse local files**.

3. Navigate to the following directory:

   ```
   Expedition 33\Sandfall\Binaries\Win64\
   ```

4. Extract the contents of the UE4SS archive directly into the `Win64` directory.

### 2. Install the Cursor Lock Mod

1. Download and extract the mod archive.
2. Move the `Expedition33CursorLockFix` folder into:

   ```
   Sandfall\Binaries\Win64\ue4ss\Mods\
   ```

3. Verify that the mod folder contains `enabled.txt` and the `Scripts` directory.
4. Launch Expedition 33 normally through Steam.

## Directory Structure

Once installed, your `Win64` directory should resemble the following:

```text
Win64/
├── amd_fidelityfx_framegeneration_dx12.dll
├── amd_fidelityfx_upscaler_dx12.dll
├── dwmapi.dll
├── OpenColorIO_2_3.dll
├── OpenImageDenoise.dll
├── SandFall-Win64-Shipping.exe
├── tbb.dll
├── tbb12.dll
├── tbbmalloc.dll
├── D3D12/
└── ue4ss/
    ├── LICENSE
    ├── Mods/
    │   ├── mods.txt
    │   ├── BPML_GenericFunctions/
    │   ├── BPModLoaderMod/
    │   ├── CheatManagerEnablerMod/
    │   ├── ConsoleCommandsMod/
    │   ├── ConsoleEnablerMod/
    │   ├── Expedition33CursorLockFix/
    │   │   ├── enabled.txt
    │   │   ├── README.md
    │   │   ├── Scripts/
    │   │   │   ├── E33CursorGuard.dll
    │   │   │   └── main.lua
    │   │   └── Source/
    │   │       └── cursor_guard.c
    │   ├── Keybinds/
    │   ├── LineTraceMod/
    │   ├── shared/
    │   └── SplitScreenMod/
    └── UE4SS_SDK_Backends/
```

> [!IMPORTANT]
> Ensure the `Expedition33CursorLockFix` folder is not nested inside another folder of the same name. Incorrect folder placement may prevent UE4SS from loading the mod.

## Diagnostics and Bug Reporting

If you encounter issues with cursor confinement, please include the following information when submitting a GitHub issue:

- Game version.
- Installed UE4SS version.
- Windows version.
- Display mode (Fullscreen, Borderless or Windowed).
- Number of connected monitors.
- Description of the issue.
- Steps to reproduce the issue.
- Any available diagnostic logs.

Diagnostic information is particularly useful when investigating inconsistent cursor confinement behaviour.

## Troubleshooting

If the mod does not appear to be functioning:

- Verify that UE4SS is installed in the correct directory.
- Confirm that the `Expedition33CursorLockFix` folder is located within `ue4ss\Mods\`.
- Ensure `enabled.txt` is present.
- Confirm that both `main.lua` and `E33CursorGuard.dll` are present in the `Scripts` directory.
- Check the UE4SS logs for loading errors.
- Temporarily disable other potentially conflicting mods.

## Uninstallation

To uninstall the mod:

1. Close Expedition 33.
2. Navigate to `Sandfall\Binaries\Win64\ue4ss\Mods\`.
3. Delete the `Expedition33CursorLockFix` folder.

UE4SS does not need to be removed if you are using it for other mods.
