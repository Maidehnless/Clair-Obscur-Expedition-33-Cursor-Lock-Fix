# Expedition 33 Cursor Lock and Combat Input

Windows Steam mod for UE4SS. Press **Ctrl+Alt+F8** for Input Settings in the upper-right corner. **Logging** adds a marker to %TEMP%\Expedition33CursorLock.log. **Done**, **Esc**, or the same hotkey closes the menu. **?** opens the mod's [GitHub repository](https://github.com/Maidehnless/Clair-Obscur-Expedition-33-Cursor-Lock-Fix).

## Install

Close the game. Move the previous Expedition33CursorLock folder out of ue4ss\Mods, then extract this ZIP's contents directly into ue4ss\Mods\Expedition33CursorLock. The script path ends in Scripts\main.lua. Keep separate copies of Expedition33InputFix and InstantTimeInputTrace outside Mods to avoid overlapping hooks.

## Settings

- **Lock cursor to game** confines the pointer while the game is focused. Alt+Tab releases it.
- **Hide cursor in combat** and **Block combat mouse movement** operate during timed sequences. Clicks and wheel input pass through.
- **Recover combat inputs** uses an F24 pulse before the first eligible input and after movement that reached the game. Keep F24 unbound for that option.

This package has its own cursor and combat settings. For a cursor-lock-only comparison, switch off the three combat options and leave cursor locking enabled. If you previously used the Mouse Settings mod, disable it and back up Input.ini before temporarily removing the three mouse keys from its [/Script/Engine.InputSettings] section. Unreal can read those saved values independently of the mod.

The viewport panel fits its rows, with space for a status message only when needed. Change FontScale in Scripts\E33Menu.ini and restart to resize it. Cinzel is bundled under the [SIL Open Font License](Scripts/Cinzel/OFL.txt).

## Camera recovery after combat

If mouse movement stops controlling the camera after returning to exploration, press **Ctrl+Alt+F6** before opening any settings menu. This puts Unreal back in gameplay input mode and clears an active look-input lock if one is reported. The shortcut is available between timed sequences with both mod menus closed.

The diagnostic log records the player's cursor and look-input state after the battle-end callback and before and after the shortcut. The accompanying native probe records actual window capture and how many mouse messages and raw reads reached the game outside timed sequences. If the camera still sticks, include the log from that session so the battle-end and recovery entries can be compared.

## Build

Scripts\E33CursorGuard.dll is included. Rebuild it from the mod directory with MinGW-w64.

~~~sh
x86_64-w64-mingw32-gcc -std=c17 -O2 -Wall -Wextra -Werror -shared -s -Wl,--no-insert-timestamp -o Scripts/E33CursorGuard.dll Source/cursor_guard.c Source/combat_input.c Source/settings_menu.c Source/settings_store.c -lcomctl32 -lgdi32 -luser32 -lshell32
~~~
