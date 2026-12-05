#ifndef E33_INPUT_OPTIONS_H
#define E33_INPUT_OPTIONS_H

#include <windows.h>

enum InputOption {
    CURSOR_LOCK = 1,
    COMBAT_HIDE = 2,
    COMBAT_MOVEMENT = 4,
    COMBAT_RECOVERY = 8
};

BOOL option_enabled(enum InputOption option);
void log_native(const char *format, ...);
void combat_start(HMODULE module);
void combat_watch_window(HWND window);
void combat_set_sequence(BOOL active);
void combat_log_input_state(void);
void combat_refresh_cursor(void);
void combat_set_menu_open(BOOL open);
void combat_stop(void);
void settings_load(void);
BOOL settings_set_option(enum InputOption option, BOOL checked);
void settings_mark_log(void);
void settings_menu_initialize(HMODULE module);
BOOL settings_open_repo(void);
void settings_toggle_window(HWND game);
void settings_close_window(void);
BOOL settings_handle_message(MSG *message);

#endif
