#define WIN32_LEAN_AND_MEAN
#include "input_options.h"
#include "profile_path.h"

#define MOD_SECTION L"Input"

static volatile LONG options = CURSOR_LOCK | COMBAT_HIDE | COMBAT_MOVEMENT | COMBAT_RECOVERY;
static SRWLOCK config_lock = SRWLOCK_INIT;
static WCHAR options_path[PROFILE_PATH_SIZE];

static const struct {
    enum InputOption flag;
    const WCHAR *key;
} mod_entries[] = {
    {CURSOR_LOCK, L"CursorLock"},
    {COMBAT_HIDE, L"HideCombatCursor"},
    {COMBAT_MOVEMENT, L"BlockCombatMouseMovement"},
    {COMBAT_RECOVERY, L"RecoverCombatInput"}
};

BOOL option_enabled(enum InputOption option)
{
    return (InterlockedCompareExchange(&options, 0, 0) & option) != 0;
}

static void set_flag(enum InputOption option, BOOL checked)
{
    if (checked) {
        InterlockedOr(&options, option);
    } else {
        InterlockedAnd(&options, ~option);
    }
}

void settings_load(void)
{
    AcquireSRWLockExclusive(&config_lock);
    if (profile_path(options_path, ARRAYSIZE(options_path),
                     L"\\Sandfall\\Saved\\Expedition33CursorLock.ini")) {
        for (UINT i = 0; i < ARRAYSIZE(mod_entries); i++) {
            set_flag(mod_entries[i].flag, GetPrivateProfileIntW(MOD_SECTION, mod_entries[i].key,
                                                               1, options_path) != 0);
        }
    }
    ReleaseSRWLockExclusive(&config_lock);
}

BOOL settings_set_option(enum InputOption option, BOOL checked)
{
    for (UINT i = 0; i < ARRAYSIZE(mod_entries); i++) {
        if (mod_entries[i].flag == option) {
            AcquireSRWLockExclusive(&config_lock);
            const BOOL saved = options_path[0] &&
                WritePrivateProfileStringW(MOD_SECTION, mod_entries[i].key, checked ? L"1" : L"0",
                                           options_path);
            set_flag(option, checked);
            ReleaseSRWLockExclusive(&config_lock);
            combat_refresh_cursor();
            log_native("Setting %ls=%d saved=%d", mod_entries[i].key, checked, saved);
            return saved;
        }
    }
    return FALSE;
}
