// Recent versions of the static MSVC STL import Windows 8 functions
// for filesystem operations and system_clock. Supply the older equivalents
// here so the loader does not have to resolve them on Windows 7.
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0602
#undef WINVER
#define WINVER 0x0602
#include <windows.h>

static HANDLE WINAPI openFile7(LPCWSTR path, DWORD access, DWORD sharing, DWORD disposition,
                               LPCREATEFILE2_EXTENDED_PARAMETERS options) {
    return CreateFileW(
        path, access, sharing, options ? options->lpSecurityAttributes : nullptr, disposition,
        options ? options->dwFileAttributes | options->dwFileFlags | options->dwSecurityQosFlags
                : FILE_ATTRIBUTE_NORMAL,
        options ? options->hTemplateFile : nullptr);
}
static HRESULT WINAPI copyFile7(PCWSTR from, PCWSTR to, COPYFILE2_EXTENDED_PARAMETERS *options) {
    if (options && options->pProgressRoutine)
        return E_NOTIMPL;
    if (CopyFileExW(from, to, nullptr, nullptr, options ? options->pfCancel : nullptr,
                    options ? options->dwCopyFlags : 0))
        return S_OK;
    return HRESULT_FROM_WIN32(GetLastError());
}
extern "C" {
decltype(&CreateFile2) __imp_CreateFile2 = openFile7;
decltype(&CopyFile2) __imp_CopyFile2 = copyFile7;
decltype(&GetSystemTimePreciseAsFileTime) __imp_GetSystemTimePreciseAsFileTime =
    GetSystemTimeAsFileTime;
}
