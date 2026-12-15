#include "check.h"
#include "lite_worker.h"

namespace {
int connections = 0;
std::vector<ads::Selection> requests;
struct Item {
    unsigned group;
    std::wstring label;
    UINT id;
    bool checked;
};
std::vector<Item> items;
}

// Test the menu-only cache and its real Win32 thread without hardware.
namespace ads {
AudioBackend::~AudioBackend() = default;
HRESULT AudioBackend::connect(HWND, UINT) {
    return ++connections == 1 ? E_FAIL : S_OK;
}
HRESULT AudioBackend::visit(Flow flow, void* context, Visitor emit) {
    if (flow == Flow::Recording)
        return emit(context, L"mic", L"Mic\tUSB", true, true);
    emit(context, L"b", L"USB & DAC", false, true);
    return emit(context, L"a", L"USB & DAC", true, false);
}
HRESULT AudioBackend::apply(Flow flow, Role role, PCWSTR id) {
    requests.push_back({flow, role, id});
    return S_OK;
}

TrayMenu::TrayMenu(Status) {}
TrayMenu::~TrayMenu() = default;
bool TrayMenu::add(unsigned group, PCWSTR escapedName, UINT id, bool checked) {
    items.push_back({group, escapedName, id, checked});
    return true;
}
} // namespace ads

int main() {
    using namespace ads;
    using namespace ads::lite;
    HWND owner = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                 nullptr, GetModuleHandleW(nullptr), nullptr);
    CHECK(owner);
    {
        Devices devices;
        LiteWorker worker(owner);
        auto receive = [&] {
            MSG msg{};
            return GetMessageW(&msg, owner, ready, ready) > 0 && worker.take(devices);
        };
        CHECK(worker.start());
        CHECK(receive() && devices.status == Status::Offline);
        worker.refresh(true);
        CHECK(receive() && devices.status == Status::Ready);
        TrayMenu menu(devices.status);
        devices.populate(menu);
        CHECK(items.size() == 6);
        CHECK(items[0].group == 0 && items[0].checked && items[0].label == L"USB && DAC (1)");
        CHECK(items[1].group == 1 && !items[1].checked);
        CHECK(items[3].checked && items[3].label == L"USB && DAC (2)");
        CHECK(items[5].group == 3 && items[5].checked && items[5].label == L"Mic USB");
        Flow flow{};
        Role role{};
        CHECK(!devices.resolve(0, flow, role) && !devices.resolve(999, flow, role));
        for (const auto& item : items) {
            PCWSTR id = devices.resolve(item.id, flow, role);
            CHECK(id && flow == (item.group < 2 ? Flow::Playback : Flow::Recording));
            CHECK(role == (item.group % 2 ? Role::Communications : Role::Default));
            worker.select(flow, role, id);
        }
        // Exit while work may still be queued. Requests own their IDs.
        Devices empty;
        empty.swap(devices);
    }
    DestroyWindow(owner);
    CHECK(requests.size() == 6);
    CHECK(requests[0].id == L"a" && requests[3].id == L"b" && requests[5].id == L"mic");
    return 0;
}
