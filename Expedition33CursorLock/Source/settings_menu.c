#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include "input_options.h"
#include <shellapi.h>
#include <stdint.h>
#include <wchar.h>

#define SETTINGS_CLASS L"E33CursorLockSettings"
#define SETTINGS_TITLE L"Input Settings"
#define CHECKBOX_FIRST_ID 200
#define ID_LOGGING 298
#define ID_STATUS 299
#define ID_REPO_HELP 297

static HWND settings_window, return_window;
static HFONT settings_font;
static WCHAR font_path[32768];
static BOOL font_loaded;

void settings_menu_initialize(HMODULE module)
{
    const DWORD length = GetModuleFileNameW(module, font_path, ARRAYSIZE(font_path));
    static const WCHAR font[] = L"Cinzel\\Cinzel-Regular.ttf";
    WCHAR *filename = length && length < ARRAYSIZE(font_path) ? wcsrchr(font_path, L'\\') : NULL;
    if (filename && ARRAYSIZE(font) <= ARRAYSIZE(font_path) - (size_t)(filename + 1 - font_path)) {
        wcscpy(filename + 1, font);
    } else {
        font_path[0] = L'\0';
    }
}

BOOL settings_open_repo(void)
{
    static const WCHAR url[] = L"https://github.com/Maidehnless/Clair-Obscur-Expedition-33-Cursor-Lock-Fix";
    const INT_PTR result = (INT_PTR)ShellExecuteW(NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL);
    if (result <= 32) {
        log_native("Could not open the mod's GitHub page: %lld", (long long)result);
        return FALSE;
    }
    return TRUE;
}

static const struct {
    enum InputOption flag;
    const WCHAR *label;
} checkboxes[] = {
    {CURSOR_LOCK, L"Lock cursor to game"},
    {COMBAT_HIDE, L"Hide cursor in combat"},
    {COMBAT_MOVEMENT, L"Block combat mouse movement"},
    {COMBAT_RECOVERY, L"Recover combat inputs"}
};

static int scale(int pixels, UINT dpi)
{
    return MulDiv(pixels, dpi, 96);
}

static void show_status(HWND window, const WCHAR *message)
{
    HWND status = GetDlgItem(window, ID_STATUS);
    SetWindowTextW(status, message ? message : L"");
    ShowWindow(status, message ? SW_SHOWNA : SW_HIDE);
}

void settings_close_window(void)
{
    if (!settings_window) {
        return;
    }
    BOOL restore_focus = GetForegroundWindow() == settings_window;
    DestroyWindow(settings_window);
    if (restore_focus && IsWindow(return_window)) {
        if (IsIconic(return_window)) {
            ShowWindowAsync(return_window, SW_RESTORE);
        }
        SetForegroundWindow(return_window);
    }
    return_window = NULL;
}

static LRESULT CALLBACK settings_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_COMMAND: {
        UINT id = LOWORD(wparam);
        if (id == IDOK || id == IDCANCEL) {
            settings_close_window();
            return 0;
        }
        if (id == ID_REPO_HELP && HIWORD(wparam) == BN_CLICKED) {
            if (!settings_open_repo()) {
                show_status(window, L"Could not open GitHub.");
            }
            return 0;
        }
        if (id == ID_LOGGING) {
            settings_mark_log();
            show_status(window, L"Diagnostic marker recorded.");
            return 0;
        }
        if (HIWORD(wparam) == BN_CLICKED && id >= CHECKBOX_FIRST_ID &&
            id < CHECKBOX_FIRST_ID + ARRAYSIZE(checkboxes)) {
            UINT index = id - CHECKBOX_FIRST_ID;
            BOOL checked = IsDlgButtonChecked(window, id) == BST_CHECKED;
            BOOL saved = settings_set_option(checkboxes[index].flag, checked);
            CheckDlgButton(window, id, option_enabled(checkboxes[index].flag) ?
                           BST_CHECKED : BST_UNCHECKED);
            show_status(window, saved ? NULL : L"Settings could not be saved.");
            return 0;
        }
        break;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        SetTextColor((HDC)wparam, RGB(255, 255, 255));
        SetBkColor((HDC)wparam, RGB(0, 0, 0));
        return (LRESULT)GetStockObject(BLACK_BRUSH);
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *item = (const DRAWITEMSTRUCT *)lparam;
        if (item->CtlType != ODT_BUTTON ||
            (item->CtlID != ID_LOGGING && item->CtlID != IDOK && item->CtlID != ID_REPO_HELP)) {
            break;
        }
        RECT area = item->rcItem;
        FillRect(item->hDC, &area, GetStockObject(BLACK_BRUSH));
        SetBkMode(item->hDC, TRANSPARENT);
        SetTextColor(item->hDC, RGB(255, 255, 255));
        HGDIOBJ previous = settings_font ? SelectObject(item->hDC, settings_font) : NULL;
        WCHAR label[16];
        GetWindowTextW(item->hwndItem, label, ARRAYSIZE(label));
        DrawTextW(item->hDC, label, -1, &area, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        if (previous) {
            SelectObject(item->hDC, previous);
        }
        if ((item->itemState & ODS_FOCUS) && !(item->itemState & ODS_NOFOCUSRECT)) {
            DrawFocusRect(item->hDC, &area);
        }
        return TRUE;
    }
    case WM_CLOSE:
        settings_close_window();
        return 0;
    case WM_NCDESTROY:
        settings_window = NULL;
        if (settings_font) {
            DeleteObject(settings_font);
            settings_font = NULL;
        }
        if (font_loaded) {
            RemoveFontResourceExW(font_path, FR_PRIVATE, NULL);
            font_loaded = FALSE;
        }
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static HWND add_control(HWND parent, const WCHAR *class_name, const WCHAR *text, DWORD style,
                        int x, int y, int width, int height, UINT id, UINT dpi)
{
    HWND control = CreateWindowExW(0, class_name, text, WS_CHILD | WS_VISIBLE | style,
                                   scale(x, dpi), scale(y, dpi), scale(width, dpi), scale(height, dpi),
                                   parent, (HMENU)(UINT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (control) {
        SendMessageW(control, WM_SETFONT, (WPARAM)settings_font, FALSE);
    }
    return control;
}

void settings_toggle_window(HWND game)
{
    if (settings_window) {
        settings_close_window();
        return;
    }
    if (!game || GetForegroundWindow() != game) {
        return;
    }

    const HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW cls = {
        .lpfnWndProc = settings_proc, .hInstance = instance,
        .hCursor = LoadCursorW(NULL, IDC_ARROW),
        .hbrBackground = GetStockObject(BLACK_BRUSH), .lpszClassName = SETTINGS_CLASS
    };
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        log_native("Settings window registration failed: %lu", GetLastError());
        return;
    }

    UINT dpi = GetDpiForWindow(game);
    if (!dpi) {
        dpi = 96;
    }
    const DWORD style = WS_CAPTION | WS_SYSMENU;
    const DWORD extended_style = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT;
    const int controls_end = 12 + (int)ARRAYSIZE(checkboxes) * 30;
    RECT frame = {0, 0, scale(390, dpi), scale(controls_end + 69, dpi)};
    AdjustWindowRectExForDpi(&frame, style, FALSE, extended_style, dpi);
    const int width = frame.right - frame.left;
    const int height = frame.bottom - frame.top;
    MONITORINFO monitor = {.cbSize = sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(game, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT work = monitor.rcWork;
    const int x = max(work.left, work.right - width - scale(20, dpi));
    const int y = work.top + scale(20, dpi);

    settings_window = CreateWindowExW(extended_style, SETTINGS_CLASS, SETTINGS_TITLE,
                                      style, x, y, width, height, NULL, NULL, instance, NULL);
    if (!settings_window) {
        log_native("Settings window creation failed: %lu", GetLastError());
        return;
    }

    font_loaded = font_path[0] && AddFontResourceExW(font_path, FR_PRIVATE, NULL) > 0;
    settings_font = CreateFontW(-scale(16, dpi), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH,
                                font_loaded ? L"Cinzel" : L"Segoe UI");
    HWND first = NULL;
    for (UINT i = 0; i < ARRAYSIZE(checkboxes); i++) {
        UINT id = CHECKBOX_FIRST_ID + i;
        HWND checkbox = add_control(settings_window, L"BUTTON", checkboxes[i].label,
                                     BS_AUTOCHECKBOX | WS_TABSTOP, 19, 12 + (int)i * 30,
                                     350, 24, id, dpi);
        if (!i) {
            first = checkbox;
        }
        CheckDlgButton(settings_window, id,
                       option_enabled(checkboxes[i].flag) ? BST_CHECKED : BST_UNCHECKED);
    }
    HWND status = add_control(settings_window, L"STATIC", L"", 0, 19, controls_end + 34, 352, 24,
                              ID_STATUS, dpi);
    ShowWindow(status, SW_HIDE);
    add_control(settings_window, L"BUTTON", L"Logging", BS_OWNERDRAW | WS_TABSTOP,
                19, controls_end, 88, 28, ID_LOGGING, dpi);
    add_control(settings_window, L"BUTTON", L"Done", BS_OWNERDRAW | WS_TABSTOP,
                116, controls_end, 74, 28, IDOK, dpi);
    add_control(settings_window, L"BUTTON", L"?", BS_OWNERDRAW | WS_TABSTOP,
                340, controls_end, 30, 28, ID_REPO_HELP, dpi);
    return_window = game;
    ShowWindow(settings_window, SW_SHOWNORMAL);
    SetForegroundWindow(settings_window);
    if (first) {
        SetFocus(first);
    }
}

BOOL settings_handle_message(MSG *message)
{
    if (!settings_window || !message->hwnd || (message->hwnd != settings_window &&
        !IsChild(settings_window, message->hwnd))) {
        return FALSE;
    }

    if (message->message == WM_KEYDOWN || message->message == WM_SYSKEYDOWN) {
        if (message->wParam == VK_ESCAPE ||
            (message->wParam == VK_F8 && GetKeyState(VK_CONTROL) < 0 &&
             GetKeyState(VK_MENU) < 0)) {
            settings_close_window();
            return TRUE;
        }
    }
    return IsDialogMessageW(settings_window, message);
}
