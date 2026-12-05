# Expedition 33 Cursor Lock diagnostics

This Windows Steam build records how the cursor guard behaves in-game. It uses the same confinement behavior as the original release.

## Install

1. Download the latest version of [UE4SS installation](https://github.com/UE4SS-RE/RE-UE4SS/releases), for reference the current version is "UE4SS_v4.0.0.zip".
2. Extract the contents to `Expedition 33\Sandfall\Binaries\Win64`.
3. Now extract the mod folder into `Sandfall\Binaries\Win64\ue4ss\Mods`.


Your Win64 folder should look like this:

Win64
│   amd_fidelityfx_framegeneration_dx12.dll
│   amd_fidelityfx_upscaler_dx12.dll
│   dwmapi.dll
│   OpenColorIO_2_3.dll
│   OpenImageDenoise.dll
│   SandFall-Win64-Shipping.exe
│   tbb.dll
│   tbb12.dll
│   tbbmalloc.dll
│
├───D3D12
│
└───ue4ss
    │   LICENSE
    │
    ├───Mods
    │   │   mods.txt
    │   │
    │   ├───BPML_GenericFunctions
    │   │
    │   ├───BPModLoaderMod
    │   │
    │   ├───CheatManagerEnablerMod
    │   │
    │   ├───ConsoleCommandsMod
    │   │
    │   ├───ConsoleEnablerMod
    │   │
    │   ├───Expedition33CursorLock
    │   │   │   enabled.txt
    │   │   │   README.md
    │   │   │
    │   │   ├───Scripts
    │   │   │       E33CursorGuard.dll
    │   │   │       main.lua
    │   │   │
    │   │   └───Source
    │   │           cursor_guard.c
    │   │
    │   ├───Keybinds
    │   │
    │   ├───LineTraceMod
    │   │
    │   ├───shared
    │   │
    │   └───SplitScreenMod
    │
    └───UE4SS_SDK_Backends