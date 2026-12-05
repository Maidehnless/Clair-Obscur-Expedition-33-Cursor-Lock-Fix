#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include "input_options.h"
#include <commctrl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define CURSOR_SUBCLASS 1

static HWND volatile game_window;
static HMODULE dll_module;
static HHOOK game_message_hook;
static DWORD hooked_thread;
static UINT combat_refresh_message;
static BOOL raw_packets_hooked;
static volatile LONG sequence_active, recovery_armed, menu_open;
static volatile LONG filtered_moves, recovered_actions;
static volatile LONG roaming_moves, roaming_raw_messages, roaming_raw_reads;
static HWND hidden_for;
static HCURSOR previous_cursor;

static UINT (WINAPI *original_raw_data)(HRAWINPUT, UINT, LPVOID, PUINT, UINT) = GetRawInputData;
static UINT (WINAPI *original_raw_buffer)(PRAWINPUT, PUINT, UINT) = GetRawInputBuffer;

static HWND current_game_window(void)
{
    return (HWND)InterlockedCompareExchangePointer((void *volatile *)&game_window, NULL, NULL);
}

static BOOL sequence_running(void)
{
    return InterlockedCompareExchange(&sequence_active, 0, 0) != 0;
}

static BOOL foreground_game_input(HWND window)
{
    return window && window == GetForegroundWindow() &&
           InterlockedCompareExchange(&menu_open, 0, 0) == 0;
}

static BOOL combat_in_focus(HWND window)
{
    return window == current_game_window() && sequence_running() && foreground_game_input(window);
}

static void restore_cursor(HWND window)
{
    if (hidden_for == window) {
        // Activation of another application can already have supplied its cursor.
        if (!GetCursor() && GetForegroundWindow() == window) {
            SetCursor(previous_cursor);
        }
        hidden_for = NULL;
        previous_cursor = NULL;
    }
}

static void hide_cursor(HWND window)
{
    const HCURSOR previous = SetCursor(NULL);
    if (hidden_for != window || previous) {
        previous_cursor = previous;
    }
    hidden_for = window;
}

static LRESULT CALLBACK combat_window_proc(HWND window, UINT message, WPARAM wparam,
                                           LPARAM lparam, UINT_PTR id, DWORD_PTR data)
{
    (void)data;
    if (message == WM_NCDESTROY) {
        restore_cursor(window);
        RemoveWindowSubclass(window, combat_window_proc, id);
    } else if (message == WM_KILLFOCUS ||
               (message == WM_ACTIVATE && LOWORD(wparam) == WA_INACTIVE)) {
        restore_cursor(window);
    } else if (message == combat_refresh_message || message == WM_SETCURSOR) {
        const BOOL over_client = message == combat_refresh_message || LOWORD(lparam) == HTCLIENT;
        if (over_client && option_enabled(COMBAT_HIDE) && combat_in_focus(window)) {
            hide_cursor(window);
            return message == WM_SETCURSOR ? TRUE : 0;
        }
        restore_cursor(window);
        if (message == combat_refresh_message) {
            return 0;
        }
    }
    return DefSubclassProc(window, message, wparam, lparam);
}

static BOOL recoverable_action(const MSG *message)
{
    if (GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0 ||
        GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) {
        return FALSE;
    }
    switch (message->message) {
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:
        return TRUE;
    case WM_KEYDOWN: {
        const WPARAM key = message->wParam;
        return !(message->lParam & (1L << 30)) && key != VK_ESCAPE && key != VK_TAB &&
               key != VK_SHIFT && key != VK_CONTROL && key != VK_MENU &&
               key != VK_LSHIFT && key != VK_RSHIFT && key != VK_LCONTROL &&
               key != VK_RCONTROL && key != VK_LMENU && key != VK_RMENU &&
               key != VK_LWIN && key != VK_RWIN && !(key >= VK_F1 && key <= VK_F24);
    }
    default:
        return FALSE;
    }
}

static void prime_input(HWND window)
{
    // Deliver the unbound priming pulse on the game's window thread. Its original
    // queued key or click is still dispatched normally by the game, exactly once.
    const LPARAM scan = (LPARAM)MapVirtualKeyW(VK_F24, MAPVK_VK_TO_VSC) << 16;
    SendMessageW(window, WM_KEYDOWN, VK_F24, scan | 1);
    SendMessageW(window, WM_KEYUP, VK_F24, scan | 1 | (LPARAM)0xC0000000u);
}

static BOOL mouse_has_motion(const RAWMOUSE *mouse)
{
    return mouse->lLastX || mouse->lLastY || (mouse->usFlags & MOUSE_MOVE_ABSOLUTE);
}

static BOOL is_raw_mouse(const RAWINPUT *record, size_t length)
{
    return length >= offsetof(RAWINPUT, data.mouse) + sizeof(RAWMOUSE) &&
           record->header.dwType == RIM_TYPEMOUSE;
}

static BOOL motion_only(const RAWINPUT *record, size_t length)
{
    if (!is_raw_mouse(record, length)) {
        return FALSE;
    }
    const RAWMOUSE *mouse = &record->data.mouse;
    return mouse_has_motion(mouse) && !mouse->usButtonFlags && !mouse->ulRawButtons &&
           !(mouse->usFlags & MOUSE_ATTRIBUTES_CHANGED);
}

static BOOL drop_raw_move(const MSG *message)
{
    RAWINPUT record;
    UINT size = sizeof(record);
    const UINT bytes = original_raw_data((HRAWINPUT)message->lParam, RID_INPUT, &record,
                                         &size, sizeof(RAWINPUTHEADER));
    if (bytes == (UINT)-1 || !motion_only(&record, bytes)) {
        return FALSE;
    }
    // A foreground WM_INPUT normally reaches DefWindowProc for system cleanup.
    DefWindowProcW(message->hwnd, WM_INPUT, message->wParam, message->lParam);
    return TRUE;
}

static BOOL block_movement_message(const MSG *message)
{
    // Let Unreal dispatch WM_INPUT normally when its GetRawInputData call is hooked.
    // The raw hook filters the axes while Unreal keeps ownership of message cleanup.
    return message->message == WM_MOUSEMOVE ||
           (!raw_packets_hooked && message->message == WM_INPUT && drop_raw_move(message));
}

static LRESULT CALLBACK game_get_message(int code, WPARAM wparam, LPARAM lparam)
{
    if (code == HC_ACTION && wparam == PM_REMOVE) {
        MSG *message = (MSG *)lparam;
        const HWND window = current_game_window();
        if (window && message->hwnd == window) {
            DWORD_PTR data;
            if (!GetWindowSubclass(window, combat_window_proc, CURSOR_SUBCLASS, &data)) {
                if (SetWindowSubclass(window, combat_window_proc, CURSOR_SUBCLASS, 0)) {
                    log_native("Attached to the game window's message loop.");
                } else {
                    log_native("Game window subclass registration failed: %lu", GetLastError());
                }
            }

            if (combat_in_focus(window)) {
                BOOL block_movement = option_enabled(COMBAT_MOVEMENT);
                if (block_movement && block_movement_message(message)) {
                    message->message = WM_NULL;
                    InterlockedIncrement(&filtered_moves);
                } else if (message->message == WM_MOUSEMOVE) {
                    InterlockedExchange(&recovery_armed, 1);
                } else if (option_enabled(COMBAT_RECOVERY) && recoverable_action(message) &&
                           InterlockedExchange(&recovery_armed, 0)) {
                    prime_input(window);
                    InterlockedIncrement(&recovered_actions);
                }
            } else if (!sequence_running() && foreground_game_input(window)) {
                if (message->message == WM_MOUSEMOVE) {
                    InterlockedIncrement(&roaming_moves);
                } else if (message->message == WM_INPUT) {
                    InterlockedIncrement(&roaming_raw_messages);
                }
            }
        }
    }
    return CallNextHookEx(NULL, code, wparam, lparam);
}

static void filter_mouse_record(RAWINPUT *record, size_t length, BOOL block_movement)
{
    if (!is_raw_mouse(record, length)) {
        return;
    }

    RAWMOUSE *mouse = &record->data.mouse;
    if (!mouse_has_motion(mouse)) {
        return;
    }

    if (block_movement) {
        // A raw packet can contain movement, buttons and wheel deltas together.
        // Only clear the axes and their absolute-coordinate flags.
        mouse->lLastX = 0;
        mouse->lLastY = 0;
        mouse->usFlags &= ~(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP);
        InterlockedIncrement(&filtered_moves);
    } else {
        InterlockedExchange(&recovery_armed, 1);
    }
}

static UINT WINAPI filter_raw_data(HRAWINPUT handle, UINT command, LPVOID data,
                                    PUINT size, UINT header_size)
{
    const UINT result = original_raw_data(handle, command, data, size, header_size);
    if (result != (UINT)-1 && command == RID_INPUT && data) {
        RAWINPUT *record = data;
        const HWND window = current_game_window();
        if (combat_in_focus(window)) {
            filter_mouse_record(record, result, option_enabled(COMBAT_MOVEMENT));
        } else if (!sequence_running() && foreground_game_input(window) &&
                   is_raw_mouse(record, result) && mouse_has_motion(&record->data.mouse)) {
            InterlockedIncrement(&roaming_raw_reads);
        }
    }
    return result;
}

static RAWINPUT *next_raw_record(RAWINPUT *record)
{
    return (RAWINPUT *)(((uintptr_t)record + record->header.dwSize + 7) & ~(uintptr_t)7);
}

static UINT filter_buffer_records(RAWINPUT *data, UINT capacity, UINT count, BOOL block_movement)
{
    const uintptr_t limit = (uintptr_t)data + capacity;
    RAWINPUT *read = data;
    // Validate the entire buffer before moving records, so malformed input passes through.
    for (UINT i = 0; i < count; i++) {
        if ((uintptr_t)read >= limit || limit - (uintptr_t)read < sizeof(RAWINPUTHEADER) ||
            read->header.dwSize < sizeof(RAWINPUTHEADER) ||
            read->header.dwSize > limit - (uintptr_t)read) {
            return count;
        }
        read = next_raw_record(read);
    }

    read = data;
    RAWINPUT *write = data;
    UINT kept = 0;
    for (UINT i = 0; i < count; i++) {
        const UINT bytes = read->header.dwSize;
        RAWINPUT *next = next_raw_record(read);
        if (block_movement && motion_only(read, bytes)) {
            InterlockedIncrement(&filtered_moves);
        } else {
            filter_mouse_record(read, bytes, block_movement);
            if (write != read) {
                memmove(write, read, bytes);
            }
            write = next_raw_record(write);
            kept++;
        }
        read = next;
    }
    return kept;
}

static UINT WINAPI filter_raw_buffer(PRAWINPUT data, PUINT size, UINT header_size)
{
    const UINT capacity = size ? *size : 0;
    const UINT result = original_raw_buffer(data, size, header_size);
    if (result == (UINT)-1 || !result || !data || !combat_in_focus(current_game_window())) {
        return result;
    }
    return filter_buffer_records(data, capacity, result, option_enabled(COMBAT_MOVEMENT));
}

static BOOL replace_import(ULONG_PTR *slot, ULONG_PTR original, ULONG_PTR replacement)
{
    // Leave any pre-existing replacement by another mod in place.
    if (*slot != original) {
        return FALSE;
    }
    DWORD previous_protection;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &previous_protection)) {
        return FALSE;
    }
    void *const previous = InterlockedCompareExchangePointer((void *volatile *)slot,
                                                             (void *)replacement,
                                                             (void *)original);
    DWORD unused;
    VirtualProtect(slot, sizeof(*slot), previous_protection, &unused);
    return previous == (void *)original;
}

static unsigned int hook_game_raw_input(void)
{
    // Match only the imported User32 entry points in the verified game process.
    const BYTE *base = (const BYTE *)GetModuleHandleW(NULL);
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return 0;
    }
    const IMAGE_NT_HEADERS64 *nt = (const IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return 0;
    }
    const DWORD image_size = nt->OptionalHeader.SizeOfImage;
    const IMAGE_DATA_DIRECTORY imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imports.VirtualAddress || imports.VirtualAddress >= image_size ||
        imports.Size > image_size - imports.VirtualAddress) {
        return 0;
    }

    unsigned int installed = 0;
    const IMAGE_IMPORT_DESCRIPTOR *descriptor = (const IMAGE_IMPORT_DESCRIPTOR *)(base + imports.VirtualAddress);
    const size_t count = imports.Size / sizeof(*descriptor);
    for (size_t i = 0; i < count && descriptor[i].Name; i++) {
        const DWORD offset = descriptor[i].FirstThunk;
        if (!offset || offset >= image_size) {
            continue;
        }
        IMAGE_THUNK_DATA64 *thunk = (IMAGE_THUNK_DATA64 *)(base + offset);
        const size_t slots = (image_size - offset) / sizeof(*thunk);
        for (size_t j = 0; j < slots && thunk[j].u1.Function; j++) {
            ULONG_PTR *slot = (ULONG_PTR *)&thunk[j].u1.Function;
            if (replace_import(slot, (ULONG_PTR)original_raw_data, (ULONG_PTR)filter_raw_data)) {
                installed |= 1;
            } else if (replace_import(slot, (ULONG_PTR)original_raw_buffer, (ULONG_PTR)filter_raw_buffer)) {
                installed |= 2;
            }
        }
    }
    return installed;
}

void combat_start(HMODULE module)
{
    dll_module = module;
    combat_refresh_message = RegisterWindowMessageW(L"Expedition33CursorLock.CombatRefresh");
    const unsigned int installed = hook_game_raw_input();
    raw_packets_hooked = (installed & 1) != 0;
    log_native("Combat raw input hooks: packet=%d buffer=%d wm_input_fallback=%d.",
               raw_packets_hooked, (installed & 2) != 0, !raw_packets_hooked);
}

void combat_log_input_state(void)
{
    const HWND window = current_game_window();
    const DWORD thread = window ? GetWindowThreadProcessId(window, NULL) : 0;
    GUITHREADINFO info = {.cbSize = sizeof(info)};
    const BOOL queried = thread && GetGUIThreadInfo(thread, &info);
    log_native("Camera input probe: sequence=%d foreground_game=%d capture=%s "
               "noncombat_mouse_moves=%ld noncombat_raw_messages=%ld noncombat_raw_mouse_reads=%ld",
               sequence_running(), window && window == GetForegroundWindow(),
               !queried ? "unavailable" : info.hwndCapture == window ? "game" :
               info.hwndCapture ? "other-window" : "none",
               InterlockedCompareExchange(&roaming_moves, 0, 0),
               InterlockedCompareExchange(&roaming_raw_messages, 0, 0),
               InterlockedCompareExchange(&roaming_raw_reads, 0, 0));
}

void combat_watch_window(HWND window)
{
    if (!window || window == current_game_window()) {
        return;
    }

    const DWORD thread = GetWindowThreadProcessId(window, NULL);
    InterlockedExchangePointer((void *volatile *)&game_window, window);
    if (hooked_thread != thread && game_message_hook) {
        UnhookWindowsHookEx(game_message_hook);
        game_message_hook = NULL;
    }
    if (!game_message_hook && thread) {
        game_message_hook = SetWindowsHookExW(WH_GETMESSAGE, game_get_message, dll_module, thread);
        if (!game_message_hook) {
            log_native("Game message hook failed: %lu", GetLastError());
            return;
        }
        hooked_thread = thread;
    }
    combat_refresh_cursor();
}

void combat_refresh_cursor(void)
{
    const HWND window = current_game_window();
    if (window && combat_refresh_message) {
        PostMessageW(window, combat_refresh_message, 0, 0);
    }
}

void combat_set_sequence(BOOL active)
{
    if (active) {
        InterlockedExchange(&recovery_armed, 1);
        InterlockedExchange(&sequence_active, 1);
        log_native("Timed combat sequence began.");
    } else if (InterlockedExchange(&sequence_active, 0)) {
        InterlockedExchange(&recovery_armed, 0);
        log_native("Timed combat sequence ended. filtered_moves=%ld primed_actions=%ld",
                   InterlockedExchange(&filtered_moves, 0), InterlockedExchange(&recovered_actions, 0));
    }
    combat_refresh_cursor();
}

void combat_set_menu_open(BOOL open)
{
    InterlockedExchange(&menu_open, open);
    combat_refresh_cursor();
}

void combat_stop(void)
{
    combat_set_sequence(FALSE);
    if (game_message_hook) {
        UnhookWindowsHookEx(game_message_hook);
        game_message_hook = NULL;
    }
}
