#ifndef E33_PROFILE_PATH_H
#define E33_PROFILE_PATH_H

#include <windows.h>
#include <wchar.h>

#define PROFILE_PATH_SIZE 32768

static inline BOOL profile_path(WCHAR *path, DWORD capacity, const WCHAR *suffix)
{
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", path, capacity);
    if (!length || length >= capacity || wcslen(suffix) + 1 > capacity - length) {
        path[0] = L'\0';
        return FALSE;
    }
    wcscpy(path + length, suffix);
    return TRUE;
}

#endif
