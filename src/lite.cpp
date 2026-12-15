// Menu-only build. No STL allocation or static constructors in this target:
// its only runtime dependencies are the inbox Windows DLLs.
#include "lite_worker.h"
#include "startup.h"

namespace ads {
namespace {

using namespace lite;

class LiteApp {
    HWND window_;
    Tray tray_;
    Devices current_;
    LiteWorker worker_;
    UINT taskbar_ = RegisterWindowMessageW(L"TaskbarCreated");
    bool inMenu_ = false;
    bool testing_;

    void receive() {
        if (inMenu_ || !worker_.take(current_)) return;
        if (testing_) {
            TrayMenu menu(current_.status);
            current_.populate(menu);
            PostQuitMessage(0);
            return;
        }
        current_.updateTip(tray_);
        if (current_.watching) KillTimer(window_, Retry);
        else SetTimer(window_, Retry, current_.status == Status::Ready ? 30000 : 5000, nullptr);
    }

    void execute(UINT command) {
        if (command >= TrayMenu::firstDevice) {
            Flow flow{};
            Role role{};
            if (PCWSTR id = current_.resolve(command, flow, role))
                worker_.select(flow, GetKeyState(VK_CONTROL) < 0 ? Role::Both : role, id);
            return;
        }
        switch (static_cast<Action>(command)) {
        case Action::Refresh: worker_.refresh(true); break;
        case Action::Sound: soundSettings(window_); break;
        case Action::Startup: setStartup(!startupEnabled()); break;
        case Action::Exit: PostQuitMessage(0); break;
        default: break;
        }
    }

    void menu() {
        if (inMenu_ || testing_) return;
        inMenu_ = true;
        const auto icon = tray_.bounds();
        TrayMenu popup(current_.status);
        current_.populate(popup);
        execute(popup.track(window_, {icon.right, icon.top}));
        inMenu_ = false;
        receive();
    }

public:
    LiteApp(HWND window, bool testing) :
        window_(window), tray_(window), worker_(window), testing_(testing) {}

    int run() {
        SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        if (testing_) {
            AppIcon icon;
            if (!icon.get(16, RGB(21, 24, 28)) || !SetTimer(window_, TestTimeout, 10000, nullptr))
                return 10;
        } else tray_.restore();
        if (!worker_.start()) return 11;
        return messageLoop();
    }

    LRESULT message(UINT msg, WPARAM wp, LPARAM lp) {
        if (!testing_ && taskbar_ && msg == taskbar_) { tray_.restore(); return 0; }
        switch (msg) {
        case trayEvent:
            // Version-4 shell notifications: both mouse buttons and Enter
            // open the same menu. Ignore raw button-up duplicates.
            if (LOWORD(lp) == WM_CONTEXTMENU || LOWORD(lp) == NIN_SELECT ||
                LOWORD(lp) == NIN_KEYSELECT) menu();
            return 0;
        case openApp: menu(); return 0;
        case changed: SetTimer(window_, Debounce, 150, nullptr); return 0;
        case ready: receive(); return 0;
        case WM_TIMER:
            if (wp == Restore) tray_.restore();
            if (wp == Retry) worker_.refresh(true);
            if (wp == Debounce) { KillTimer(window_, Debounce); worker_.refresh(); }
            if (wp == TestTimeout) PostQuitMessage(12);
            return 0;
        case WM_SETTINGCHANGE: case WM_THEMECHANGED: case WM_DPICHANGED:
            if (!testing_) tray_.updateTheme();
            return 0;
        case WM_POWERBROADCAST:
            if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND)
                worker_.refresh(true);
            return TRUE;
        case WM_CLOSE: case WM_DESTROY:
            if (inMenu_) EndMenu();
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(window_, msg, wp, lp);
    }
};

} // namespace

int runLite() {
    int count = 0;
    auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    const bool testing = args && count == 2 && !wcscmp(args[1], L"--self-test");
    LocalFree(args);
    if (!testing && count != 1) return 2;
    HINSTANCE instance = GetModuleHandleW(nullptr);
    if (testing && !hasAppResources(instance)) return 3;
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return 4;
    const int result = runWindow(instance, testing, windowProc<LiteApp>, [](HWND window, bool test) {
        LiteApp app(window, test);
        const int code = app.run();
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        return code;
    });
    CoUninitialize();
    return result;
}
} // namespace ads

#ifdef __MINGW32__
extern "C" [[noreturn]] void WINAPI liteStart() {
    ExitProcess(ads::runLite());
}
#else
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return ads::runLite();
}
#endif
