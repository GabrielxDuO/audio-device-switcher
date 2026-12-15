#include "audio.h"
#include "i18n.h"
#include "icon.h"
#include "menu.h"
#include "panel.h"
#include "startup.h"
#include "tray.h"
#include "worker.h"

#include <windowsx.h>
#include <string_view>
#include <utility>

namespace ads {
namespace {

std::wstring errorCode(HRESULT code) {
    wchar_t text[16]{};
    swprintf_s(text, 16, L"0x%08lX", static_cast<unsigned long>(code));
    return text;
}

class Application {
public:
    explicit Application(HWND window)
        : window_(window), tray_(window), panel_(window, snapshot_),
          worker_(window, changed, ready) {}

    int run() {
        SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        tray_.restore();
        worker_.refresh();
        const int result = messageLoop();
        SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
        return result;
    }

    LRESULT message(UINT msg, WPARAM wp, LPARAM lp) {
        if (taskbarCreated_ && msg == taskbarCreated_) {
            tray_.restore();
            return 0;
        }
        switch (msg) {
        case trayEvent:
            switch (LOWORD(lp)) {
            case WM_LBUTTONUP:
            case NIN_SELECT:
            case NIN_KEYSELECT:
                // Some shells report both button-up and NIN_SELECT for one click.
                if (LOWORD(lp) == NIN_SELECT && GetTickCount64() - mouseUp_ < 150) break;
                if (LOWORD(lp) == WM_LBUTTONUP) mouseUp_ = GetTickCount64();
                if (IsWindowVisible(window_)) panel_.hide();
                else if (LOWORD(lp) == NIN_KEYSELECT || GetTickCount64() - dismissed_ > 250)
                    show(LOWORD(lp) == NIN_KEYSELECT);
                break;
            case WM_CONTEXTMENU:
                menu({-1, -1});
                break;
            }
            return 0;
        case openApp:
            show(true);
            return 0;
        case changed:
            if (!scheduled_) scheduled_ = SetTimer(window_, Debounce, 150, nullptr) != 0;
            return 0;
        case ready:
            for (auto& result : worker_.take()) receive(std::move(result));
            return 0;
        case WM_TIMER:
            if (wp == Restore) tray_.restore();
            if (wp == Retry) worker_.refresh(true);
            if (wp == Debounce) {
                KillTimer(window_, Debounce);
                scheduled_ = false;
                worker_.refresh();
            }
            return 0;
        case WM_POWERBROADCAST:
            if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND)
                worker_.refresh(true);
            return TRUE;
        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
        case WM_DWMCOLORIZATIONCOLORCHANGED:
        case WM_SYSCOLORCHANGE:
            tray_.updateTheme();
            updatePanel();
            return 0;
        case WM_DISPLAYCHANGE:
            panel_.hide();
            tray_.updateTheme();
            return 0;
        case WM_DPICHANGED:
            tray_.updateTheme();
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && IsWindowVisible(window_) && !inMenu_) {
                POINT cursor{};
                GetCursorPos(&cursor);
                RECT icon = tray_.bounds();
                if (PtInRect(&icon, cursor)) dismissed_ = GetTickCount64();
                panel_.hide();
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(window_, &ps);
            EndPaint(window_, &ps);
            if (IsWindowVisible(window_) && !panel_.paint()) panel_.hide();
            return 0;
        }
        case WM_NCHITTEST:
            return panel_.contains({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}) ? HTCLIENT : HTTRANSPARENT;
        case WM_PRINT: case WM_PRINTCLIENT:
            panel_.print(reinterpret_cast<HDC>(wp));
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_KEYUP:
        case WM_KEYDOWN:
            // The pointer can stay still while Ctrl changes the action.
            if (wp == VK_CONTROL) {
                InvalidateRect(window_, nullptr, FALSE);
                return 0;
            }
            if (msg == WM_KEYUP) break;
            [[fallthrough]];
        case WM_MOUSEMOVE:
        case WM_MOUSELEAVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
        case WM_MOUSEWHEEL:
            execute(panel_.input(msg, wp, lp));
            return 0;
        case WM_CONTEXTMENU:
            if (IsWindowVisible(window_)) menu({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            return 0;
        case WM_CLOSE:
        case WM_DESTROY:
            if (inMenu_) EndMenu();
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(window_, msg, wp, lp);
    }

private:
    void show(bool keyboard) {
        if (inMenu_) return;
        if (useNativeMenu() || !panel_.show(tray_.bounds(), keyboard)) menu({-1, -1});
    }

    void menu(POINT point) {
        if (inMenu_) return;
        inMenu_ = true;
        if (point.x == -1 && point.y == -1) {
            const RECT icon = tray_.bounds();
            point = {icon.right, icon.top};
        }
        panel_.hide();
        auto command = showMenu(window_, point, snapshot_, status_);
        inMenu_ = false;
        execute(std::move(command));
    }

    void execute(Command command) {
        switch (command.action) {
        case Action::Select:
            if (status_ != Status::Ready) break;
            if (GetKeyState(VK_CONTROL) < 0) command.selection.role = Role::Both;
            ++pending_;
            error_ = nullptr;
            worker_.select(std::move(command.selection));
            break;
        case Action::Refresh:
            error_ = nullptr;
            worker_.refresh(true);
            break;
        case Action::Sound:
            error_ = soundSettings(window_) ? nullptr : s_.settingsFailed;
            if (!error_) panel_.hide();
            break;
        case Action::Startup:
            error_ = setStartup(!startupEnabled()) ? nullptr : s_.startupFailed;
            break;
        case Action::Exit:
            PostQuitMessage(0);
            return;
        case Action::None:
            return;
        }
        updatePanel();
    }

    void updatePanel(bool devicesChanged = false) {
        panel_.update(status_, pending_ ? s_.busy : error_, devicesChanged);
    }

    void receive(Result result) {
        const bool ok = SUCCEEDED(result.readStatus);
        bool devicesChanged = false;
        status_ = ok ? Status::Ready : Status::Offline;
        if (ok) {
            prepareNames(result.snapshot.playback);
            prepareNames(result.snapshot.recording);
            devicesChanged = snapshot_.playback.devices != result.snapshot.playback.devices ||
                             snapshot_.recording.devices != result.snapshot.recording.devices;
            snapshot_ = std::move(result.snapshot);
        }

        if (ok && result.watching) KillTimer(window_, Retry);
        else SetTimer(window_, Retry, ok ? 30000 : 5000, nullptr);

        if (result.selection) {
            --pending_;
            const auto& request = *result.selection;
            const auto& endpoints = snapshot_.get(request.flow);
            if (FAILED(result.switchStatus) || !ok || !endpoints.matches(request.id, request.role))
                error_ = s_.switchFailed;
        }
        updatePanel(devicesChanged);
        tray_.setTip(ok ? tooltip(snapshot_, s_) : s_.offline);
    }

    const Strings& s_ = strings();
    const UINT taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    HWND window_;
    Snapshot snapshot_;
    Tray tray_;
    Panel panel_;
    Worker worker_;
    Status status_ = Status::Loading;
    bool scheduled_ = false, inMenu_ = false;
    unsigned pending_ = 0;
    const wchar_t* error_ = nullptr;
    ULONGLONG dismissed_ = 0, mouseUp_ = 0;
};

// No tray, registry writes, or default changes. Server runners may have no
// audio service. Even then, the worker must return a handled result and join.
int selfTest(HWND window) {
    AppIcon icon;
    if (!icon.get(16, RGB(21, 24, 28)) || !icon.get(48, RGB(0, 120, 212))) return 10;
    if (!hasAppResources(GetModuleHandleW(nullptr))) return 11;

    Worker worker(window, changed, ready);
    worker.refresh();
    MSG msg{};
    if (!SetTimer(window, Retry, 10000, nullptr)) return 12;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_TIMER) break;
        if (msg.message == ready) {
            auto results = worker.take();
            if (results.size() != 1 || results[0].selection ||
                results[0].readStatus == E_PENDING) return 13;
            return tooltip(results[0].snapshot, strings()).size() <= 127 ? 0 : 14;
        }
        DispatchMessageW(&msg);
    }
    return 15;
}

int listDevices() {
    AudioBackend backend;
    Snapshot snapshot;
    HRESULT hr = backend.connect(nullptr, 0);
    if (SUCCEEDED(hr)) hr = backend.read(snapshot);
    std::wstring report;
    if (SUCCEEDED(hr)) {
        for (Flow flow : {Flow::Playback, Flow::Recording}) {
            report += flow == Flow::Playback ? L"[Playback]\r\n" : L"[Recording]\r\n";
            const auto& endpoints = snapshot.get(flow);
            for (const auto& d : endpoints.devices) {
                report += d.id == endpoints.primary ? L"[Default] " : L"          ";
                report += d.id == endpoints.communications ? L"[Comms] " : L"        ";
                report += d.name + L"\t" + d.id + L"\r\n";
            }
        }
        hr = AudioBackend::checkPolicy();
        report += SUCCEEDED(hr) ? L"PolicyConfig: OK\r\n" : L"PolicyConfig: " + errorCode(hr) + L"\r\n";
    } else {
        report = L"Core Audio: " + errorCode(hr) + L"\r\n";
    }

    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE) {
        AttachConsole(ATTACH_PARENT_PROCESS);
        out = GetStdHandle(STD_OUTPUT_HANDLE);
    }
    DWORD written = 0;
    if (!WriteConsoleW(out, report.data(), static_cast<DWORD>(report.size()), &written, nullptr)) {
        int length = WideCharToMultiByte(CP_UTF8, 0, report.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string utf8(length, '\0');
        if (!length || !WideCharToMultiByte(CP_UTF8, 0, report.c_str(), -1, utf8.data(),
                                             length, nullptr, nullptr) ||
            !WriteFile(out, utf8.data(), length - 1, &written, nullptr)) return 3;
    }
    return FAILED(hr) ? 2 : 0;
}

int start(HINSTANCE instance, std::wstring_view args) {
    if (args == L"--list") return listDevices();
    const bool test = args == L"--self-test";
    if (!test && !args.empty()) return 2;

    return runWindow(instance, test, windowProc<Application>, [](HWND window, bool testing) {
        return testing ? selfTest(window) : Application(window).run();
    });
}

} // namespace
} // namespace ads

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR arguments, int) {
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(hr)) return 1;
    const int result = ads::start(instance, arguments);
    CoUninitialize();
    return result;
}
