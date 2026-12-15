#include "startup.h"
#include "i18n.h"

#include <commctrl.h>
#include <shellapi.h>

namespace ads {
namespace {

constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t appName[] = L"AudioDeviceSwitcher";
constexpr wchar_t windowClass[] = L"AudioDeviceSwitcherMsgV3";
// HKCU Run limits the entire command line, including the quotes, to 260 characters.
constexpr DWORD commandLimit = 260;

DWORD startupCommand(wchar_t (&command)[commandLimit + 1]) {
    const DWORD length = GetModuleFileNameW(nullptr, command + 1, commandLimit - 1);
    if (!length || length > commandLimit - 2) return 0;
    command[0] = command[length + 1] = L'"';
    command[length + 2] = 0;
    return length + 2;
}

} // namespace

int runWindow(HINSTANCE instance, bool testing, WNDPROC proc, int (*run)(HWND, bool)) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_WIN95_CLASSES};
    if (!InitCommonControlsEx(&controls)) return 1;
    HANDLE mutex = nullptr;
    if (!testing) {
        mutex = CreateMutexW(nullptr, FALSE, L"AudioDeviceSwitcher_SingleInstance");
        if (!mutex) return 1;
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            if (HWND previous = FindWindowW(windowClass, nullptr)) {
                DWORD pid = 0;
                GetWindowThreadProcessId(previous, &pid);
                AllowSetForegroundWindow(pid);
                PostMessageW(previous, openApp, 0, 0);
            }
            CloseHandle(mutex);
            return 0;
        }
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.lpszClassName = windowClass;
#ifdef ADS_LITE
    if (testing) wc.lpszClassName = L"AudioDeviceSwitcherLiteTest";
    constexpr DWORD style = WS_EX_TOOLWINDOW;
    const auto title = L"AudioDeviceSwitcherLite";
#else
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    constexpr DWORD style = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED;
    const auto title = strings().title;
#endif
    int result = 1;
    // A message-only HWND would miss Explorer's TaskbarCreated broadcast.
    if (RegisterClassW(&wc)) {
        HWND window = CreateWindowExW(style, wc.lpszClassName, title, WS_POPUP,
                                      0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
        if (window) {
            result = run(window, testing);
            DestroyWindow(window);
        }
    }
    if (mutex) CloseHandle(mutex);
    return result;
}

int messageLoop() {
    MSG msg{};
    int status;
    while ((status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return status < 0 ? 1 : static_cast<int>(msg.wParam);
}

bool hasAppResources(HINSTANCE instance) {
    return FindResourceW(instance, MAKEINTRESOURCEW(1), RT_MANIFEST) &&
           FindResourceW(instance, MAKEINTRESOURCEW(1), RT_VERSION);
}

bool startupEnabled() {
    wchar_t value[commandLimit + 1]{};
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, runKey, appName, RRF_RT_REG_SZ,
                     nullptr, value, &size) != ERROR_SUCCESS)
        return false;

    wchar_t command[commandLimit + 1];
    const DWORD length = startupCommand(command);
    if (!length) return false;
    // Older versions registered the executable without quotes.
    const bool quoted = value[0] == L'"';
    return CompareStringOrdinal(value, -1, quoted ? command : command + 1,
                                quoted ? length : length - 2, TRUE) == CSTR_EQUAL;
}

bool setStartup(bool enabled) {
    if (!enabled) {
        const auto status = RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, appName);
        return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
    }

    wchar_t command[commandLimit + 1];
    const DWORD length = startupCommand(command);
    if (!length) return false;
    return RegSetKeyValueW(HKEY_CURRENT_USER, runKey, appName, REG_SZ,
                           command, (length + 1) * sizeof(wchar_t)) == ERROR_SUCCESS;
}

bool soundSettings(HWND owner) {
    constexpr wchar_t suffix[] = L"\\control.exe";
    wchar_t system[MAX_PATH], control[MAX_PATH];
    const auto length = GetSystemDirectoryW(system, MAX_PATH);
    if (!length || length + ARRAYSIZE(suffix) > MAX_PATH) return false;
    memcpy(control, system, length * sizeof(wchar_t));
    memcpy(control + length, suffix, sizeof(suffix));
    return reinterpret_cast<INT_PTR>(ShellExecuteW(owner, L"open", control,
               L"mmsys.cpl", system, SW_SHOWNORMAL)) > 32;
}

} // namespace ads
