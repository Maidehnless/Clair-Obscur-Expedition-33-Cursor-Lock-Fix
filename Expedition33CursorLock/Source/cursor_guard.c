#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "input_options.h"

#define TIMER_MS 15
#define OPEN_SETTINGS (WM_APP + 1)
#define MARK_GUARD (WM_APP + 2)
#define LOG_FILENAME L"Expedition33CursorLock.log"
#define RECT_FORMAT "%ld,%ld,%ld,%ld"
#define RECT_VALUES(rect) (rect).left, (rect).top, (rect).right, (rect).bottom

static SRWLOCK worker_lock = SRWLOCK_INIT;
static DWORD worker_id;
static HMODULE guard_module;
static HWND focused_game;
static WCHAR log_path[32768];

static HWND clipped_window;
static RECT installed_clip;

// These counters and snapshots are owned by the cursor worker thread.
static unsigned int applied, released, replaced, outside, release_errors;
static DWORD last_release_error;
static ULONGLONG last_poll, max_gap, last_report;
static HWND reported_window;
static RECT reported_target, reported_clip;
static DWORD reported_error;
static const char *reported_status;
static unsigned int reported_applied, reported_replaced, reported_outside, reported_release_errors;

typedef struct {
    HWND window;
    BOOL own_process;
    WCHAR class_name[64];
    DWORD gui_flags;
    RECT client, desktop, target, clip;
    DWORD error;
} CursorSample;

static void prepare_log_path(void)
{
    DWORD length = GetEnvironmentVariableW(L"TEMP", log_path, ARRAYSIZE(log_path));
    if (!length || length >= ARRAYSIZE(log_path)) {
        length = GetEnvironmentVariableW(L"TMP", log_path, ARRAYSIZE(log_path));
    }
    if (!length || length >= ARRAYSIZE(log_path)) {
        length = GetTempPathW(ARRAYSIZE(log_path), log_path);
    }
    if (!length || length + ARRAYSIZE(LOG_FILENAME) + 1 >= ARRAYSIZE(log_path)) {
        log_path[0] = L'\0';
        return;
    }
    if (log_path[length - 1] != L'\\' && log_path[length - 1] != L'/') {
        log_path[length++] = L'\\';
    }
    memcpy(log_path + length, LOG_FILENAME, sizeof(LOG_FILENAME));
}

void log_native(const char *format, ...)
{
    SYSTEMTIME time;
    GetLocalTime(&time);
    char line[1536];
    const int prefix = snprintf(line, sizeof(line), "%02u:%02u:%02u.%03u [Native] ",
                                (unsigned)time.wHour, (unsigned)time.wMinute,
                                (unsigned)time.wSecond, (unsigned)time.wMilliseconds);
    va_list args;
    va_start(args, format);
    vsnprintf(line + prefix, sizeof(line) - (size_t)prefix - 2, format, args);
    va_end(args);
    size_t length = strlen(line);
    memcpy(line + length, "\r\n", 3);
    length += 2;

    HANDLE file = INVALID_HANDLE_VALUE;
    if (log_path[0]) {
        file = CreateFileW(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE |
                           FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (file == INVALID_HANDLE_VALUE) {
        OutputDebugStringA(line);
        return;
    }
    DWORD written;
    WriteFile(file, line, (DWORD)length, &written, NULL);
    CloseHandle(file);
}

static const WCHAR *executable_name(void)
{
    static WCHAR path[32768];
    const DWORD count = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    if (count == 0 || count >= ARRAYSIZE(path)) {
        return NULL;
    }
    const WCHAR *name = wcsrchr(path, L'\\');
    return name ? name + 1 : path;
}

static BOOL desktop_bounds(RECT *desktop)
{
    desktop->left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    desktop->top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    desktop->right = desktop->left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    desktop->bottom = desktop->top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    return !IsRectEmpty(desktop);
}

static BOOL client_bounds(HWND window, RECT *bounds, DWORD *error)
{
    RECT client;
    if (!GetClientRect(window, &client)) {
        *error = GetLastError();
        return FALSE;
    }
    if (IsRectEmpty(&client)) {
        return FALSE;
    }

    POINT top_left = {client.left, client.top};
    POINT bottom_right = {client.right, client.bottom};
    if (!ClientToScreen(window, &top_left) || !ClientToScreen(window, &bottom_right)) {
        *error = GetLastError();
        return FALSE;
    }

    SetRect(bounds, top_left.x, top_left.y, bottom_right.x, bottom_right.y);
    return !IsRectEmpty(bounds);
}

static void release_clip(void)
{
    if (!clipped_window) {
        return;
    }

    RECT current;
    if (!GetClipCursor(&current)) {
        last_release_error = GetLastError();
        release_errors++;
    } else if (EqualRect(&current, &installed_clip)) {
        if (ClipCursor(NULL)) {
            released++;
        } else {
            last_release_error = GetLastError();
            release_errors++;
        }
    } else {
        replaced++;
    }
    clipped_window = NULL;
}

static const char *foreground_blocker(CursorSample *sample)
{
    DWORD pid = 0;
    sample->window = GetForegroundWindow();
    if (!sample->window) {
        return "no-foreground";
    }
    if (!GetWindowThreadProcessId(sample->window, &pid)) {
        sample->error = GetLastError();
        return "window-process-query-failed";
    }

    sample->own_process = pid == GetCurrentProcessId();
    if (!sample->own_process) {
        return "other-process-foreground";
    }
    if (!GetClassNameW(sample->window, sample->class_name, ARRAYSIZE(sample->class_name))) {
        sample->error = GetLastError();
        return "window-class-query-failed";
    }
    if (!IsWindowVisible(sample->window) || IsIconic(sample->window) ||
        GetWindow(sample->window, GW_OWNER)) {
        return "window-hidden-minimized-or-owned";
    }
    if (wcscmp(sample->class_name, L"UnrealWindow") != 0) {
        return "unexpected-window-class";
    }

    GUITHREADINFO info = {.cbSize = sizeof(info)};
    if (GetGUIThreadInfo(0, &info)) {
        sample->gui_flags = info.flags;
        if (info.flags & (GUI_INMOVESIZE | GUI_INMENUMODE | GUI_SYSTEMMENUMODE |
                          GUI_POPUPMENUMODE)) {
            return "native-menu-or-window-resize";
        }
    }
    return NULL;
}

static const char *apply_clip(CursorSample *sample)
{
    const char *blocker = foreground_blocker(sample);
    focused_game = blocker ? NULL : sample->window;
    if (!blocker && !option_enabled(CURSOR_LOCK)) {
        blocker = "disabled";
    }
    if (blocker || sample->window != clipped_window) {
        release_clip();
    }
    if (blocker) {
        return blocker;
    }

    if (!desktop_bounds(&sample->desktop)) {
        release_clip();
        return "invalid-virtual-desktop";
    }
    if (!client_bounds(sample->window, &sample->client, &sample->error)) {
        release_clip();
        return "invalid-client-bounds";
    }
    if (!IntersectRect(&sample->target, &sample->client, &sample->desktop)) {
        release_clip();
        return "client-outside-virtual-desktop";
    }
    if (EqualRect(&sample->target, &sample->desktop)) {
        release_clip();
        return "client-covers-entire-virtual-desktop";
    }
    if (!GetClipCursor(&sample->clip)) {
        sample->error = GetLastError();
        release_clip();
        return "get-clip-failed";
    }

    const BOOL owns_current = clipped_window && EqualRect(&sample->clip, &installed_clip);
    if (!owns_current) {
        if (clipped_window) {
            replaced++;
            clipped_window = NULL;
        }
        if (!EqualRect(&sample->clip, &sample->desktop)) {
            return "preserving-existing-clip";
        }
    }
    if (owns_current && EqualRect(&sample->clip, &sample->target)) {
        return "confined";
    }
    if (GetForegroundWindow() != sample->window) {
        return "focus-changed-before-clip";
    }
    if (!ClipCursor(&sample->target)) {
        sample->error = GetLastError();
        return "set-clip-failed";
    }

    clipped_window = sample->window;
    installed_clip = sample->target;
    applied++;
    if (GetForegroundWindow() != sample->window) {
        release_clip();
        return "focus-changed-after-clip";
    }
    return "confined";
}

static void report_sample(const CursorSample *sample, const char *status,
                          BOOL marked, ULONGLONG now)
{
    const BOOL changed = !reported_status || strcmp(status, reported_status) != 0 ||
                         sample->window != reported_window ||
                         !EqualRect(&sample->target, &reported_target) ||
                         !EqualRect(&sample->clip, &reported_clip) ||
                         sample->error != reported_error || applied != reported_applied ||
                         replaced != reported_replaced || outside != reported_outside ||
                         release_errors != reported_release_errors;
    const ULONGLONG elapsed = now - last_report;
    if (!marked && last_report && !(changed && elapsed >= 500) &&
        !(sample->own_process && elapsed >= 10000)) {
        return;
    }

    RECT monitor = {0};
    if (sample->own_process) {
        MONITORINFO info = {.cbSize = sizeof(info)};
        HMONITOR handle = MonitorFromWindow(sample->window, MONITOR_DEFAULTTONULL);
        if (handle && GetMonitorInfoW(handle, &info)) {
            monitor = info.rcMonitor;
        }
    }
    RECT observed = {0};
    const BOOL got_clip = GetClipCursor(&observed);
    const DWORD probe_error = got_clip ? 0 : GetLastError();

    log_native("%sstate=%s foreground=%p own_process=%d class=%ls gui_flags=0x%lx "
               "monitors=%d monitor=[" RECT_FORMAT "] desktop=[" RECT_FORMAT "] "
               "client=[" RECT_FORMAT "] target=[" RECT_FORMAT "] before=[" RECT_FORMAT "] "
               "observed=[" RECT_FORMAT "] error=%lu observe_error=%lu "
               "applied=%u released=%u replaced=%u outside_samples=%u "
               "release_errors=%u last_release_error=%lu max_poll_gap_ms=%llu",
               marked ? "MARK " : "", status, (void *)sample->window, sample->own_process,
               sample->class_name, sample->gui_flags, GetSystemMetrics(SM_CMONITORS),
               RECT_VALUES(monitor), RECT_VALUES(sample->desktop), RECT_VALUES(sample->client),
               RECT_VALUES(sample->target), RECT_VALUES(sample->clip), RECT_VALUES(observed),
               sample->error, probe_error, applied, released, replaced, outside,
               release_errors, last_release_error, max_gap);

    last_report = now;
    reported_status = status;
    reported_window = sample->window;
    reported_target = sample->target;
    reported_clip = sample->clip;
    reported_error = sample->error;
    reported_applied = applied;
    reported_replaced = replaced;
    reported_outside = outside;
    reported_release_errors = release_errors;
    max_gap = 0;
}

static void update_clip(BOOL marked)
{
    const ULONGLONG now = GetTickCount64();
    if (last_poll && now - last_poll > max_gap) {
        max_gap = now - last_poll;
    }
    last_poll = now;

    CursorSample sample = {0};
    const char *status = apply_clip(&sample);
    combat_watch_window(focused_game);
    POINT cursor;
    // Ignore one-pixel differences at an edge when reporting escapes.
    const RECT target = sample.target;
    if (!IsRectEmpty(&target) && GetForegroundWindow() == sample.window &&
        GetCursorPos(&cursor) &&
        (cursor.x < target.left - 1 || cursor.x > target.right ||
         cursor.y < target.top - 1 || cursor.y > target.bottom)) {
        outside++;
    }
    report_sample(&sample, status, marked, now);
}

static void CALLBACK foreground_changed(HWINEVENTHOOK hook, DWORD event, HWND window,
                                        LONG object, LONG child, DWORD thread, DWORD time)
{
    (void)hook;
    (void)event;
    (void)window;
    (void)object;
    (void)child;
    (void)thread;
    (void)time;
    update_clip(FALSE);
}

static DWORD WINAPI watch_cursor(void *unused)
{
    (void)unused;
    if (!SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
        log_native("SetThreadDpiAwarenessContext failed: %lu", GetLastError());
    }

    MSG message;
    PeekMessageW(&message, NULL, 0, 0, PM_NOREMOVE);
    const UINT_PTR timer = SetTimer(NULL, 0, TIMER_MS, NULL);
    if (!timer) {
        const DWORD error = GetLastError();
        log_native("SetTimer failed: %lu", error);
        return error;
    }

    settings_menu_initialize(guard_module);
    settings_load();
    combat_start(guard_module);
    HWINEVENTHOOK hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                                        NULL, foreground_changed, 0, 0, WINEVENT_OUTOFCONTEXT);
    if (!hook) {
        log_native("SetWinEventHook failed: %lu. Timer is active.", GetLastError());
    }
    log_native("Worker active. Poll interval=%d ms; foreground events=%s.",
               TIMER_MS, hook ? "on" : "off");
    update_clip(FALSE);

    BOOL result;
    while ((result = GetMessageW(&message, NULL, 0, 0)) > 0) {
        if (!message.hwnd && message.message == OPEN_SETTINGS) {
            release_clip();
            settings_toggle_window(focused_game);
            update_clip(FALSE);
        } else if (!message.hwnd && (message.message == MARK_GUARD ||
                   (message.message == WM_TIMER && message.wParam == timer))) {
            update_clip(message.message == MARK_GUARD);
            if (message.message == MARK_GUARD) {
                combat_log_input_state();
            }
        } else if (!settings_handle_message(&message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    if (result < 0) {
        log_native("GetMessageW failed: %lu", GetLastError());
    }
    settings_close_window();
    combat_stop();
    release_clip();
    if (hook) {
        UnhookWinEvent(hook);
    }
    KillTimer(NULL, timer);
    return 0;
}

static void notify_worker(UINT message)
{
    AcquireSRWLockShared(&worker_lock);
    if (!worker_id) {
        log_native("No cursor worker is available to receive message %u.", message);
    } else if (!PostThreadMessageW(worker_id, message, 0, 0)) {
        log_native("PostThreadMessageW failed: %lu", GetLastError());
    }
    ReleaseSRWLockShared(&worker_lock);
}

void settings_mark_log(void)
{
    log_native("Diagnostic marker requested.");
    notify_worker(MARK_GUARD);
}

// Lua C function ABI. These entries do not link against the host's Lua library.
typedef struct lua_State lua_State;

__declspec(dllexport) int luaopen_E33CursorGuard(lua_State *lua)
{
    (void)lua;
    AcquireSRWLockExclusive(&worker_lock);
    if (!worker_id) {
        prepare_log_path();
        const WCHAR *name = executable_name();
        log_native("Native entry point reached. exe=%ls", name ? name : L"(unavailable)");
        if (!name || _wcsicmp(name, L"SandFall-Win64-Shipping.exe") != 0) {
            log_native("Executable does not match the configured Steam Win64 game.");
        } else {
            HMODULE module;
            if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_PIN,
                                    (LPCWSTR)&worker_lock, &module)) {
                log_native("GetModuleHandleExW failed: %lu", GetLastError());
            } else {
                guard_module = module;
                HANDLE thread = CreateThread(NULL, 0, watch_cursor, NULL, 0, &worker_id);
                if (thread) {
                    CloseHandle(thread);
                } else {
                    log_native("CreateThread failed: %lu", GetLastError());
                    worker_id = 0;
                }
            }
        }
    } else {
        log_native("Cursor worker already running.");
    }
    ReleaseSRWLockExclusive(&worker_lock);
    return 0;
}

__declspec(dllexport) int luaopen_E33CursorGuardMenu(lua_State *lua)
{
    (void)lua;
    notify_worker(OPEN_SETTINGS);
    return 0;
}

__declspec(dllexport) int luaopen_E33CursorGuardBeginSequence(lua_State *lua)
{
    (void)lua;
    combat_set_sequence(TRUE);
    return 0;
}

__declspec(dllexport) int luaopen_E33CursorGuardEndSequence(lua_State *lua)
{
    (void)lua;
    combat_set_sequence(FALSE);
    return 0;
}

__declspec(dllexport) int luaopen_E33CursorGuardMark(lua_State *lua)
{
    (void)lua;
    settings_mark_log();
    return 0;
}

__declspec(dllexport) int luaopen_E33CursorGuardHelp(lua_State *lua)
{
    (void)lua;
    settings_open_repo();
    return 0;
}

__declspec(dllexport) int luaopen_E33CursorGuardMenuOpened(lua_State *lua)
{
    (void)lua;
    combat_set_menu_open(TRUE);
    return 0;
}

__declspec(dllexport) int luaopen_E33CursorGuardMenuClosed(lua_State *lua)
{
    (void)lua;
    combat_set_menu_open(FALSE);
    return 0;
}

#define OPTION_SETTERS(name, option) \
__declspec(dllexport) int luaopen_E33CursorGuardEnable##name(lua_State *lua) \
{ (void)lua; settings_set_option(option, TRUE); return 0; } \
__declspec(dllexport) int luaopen_E33CursorGuardDisable##name(lua_State *lua) \
{ (void)lua; settings_set_option(option, FALSE); return 0; }

OPTION_SETTERS(CursorLock, CURSOR_LOCK)
OPTION_SETTERS(HideCombatCursor, COMBAT_HIDE)
OPTION_SETTERS(BlockCombatMouseMovement, COMBAT_MOVEMENT)
OPTION_SETTERS(RecoverCombatInput, COMBAT_RECOVERY)
