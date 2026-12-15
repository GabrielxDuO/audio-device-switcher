#include "check.h"
#include "audio.h"
#include "worker.h"

#include <future>

namespace {

constexpr UINT ready = WM_APP + 10;
std::promise<void> started, resume;
int connections = 0;
int reads = 0;

} // namespace

// Link the real worker against a deterministic replacement for audio.cpp.
// Missing audio hardware on a runner must never cause this test to be skipped.
namespace ads {

AudioBackend::~AudioBackend() = default;

HRESULT AudioBackend::connect(HWND, UINT) {
    ++connections;
    return S_FALSE;
}

HRESULT AudioBackend::read(Snapshot& snapshot) {
    if (++reads == 1) {
        started.set_value();
        resume.get_future().wait();
    }
    if (reads == 4) return E_FAIL;
    snapshot.playback.primary = std::to_wstring(reads);
    return S_OK;
}

HRESULT AudioBackend::apply(const Selection& request) {
    return request.id == L"missing" ? E_NOTFOUND : S_OK;
}

} // namespace ads

int main() {
    using namespace ads;
    HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                  nullptr, GetModuleHandleW(nullptr), nullptr);
    CHECK(window);
    {
        Worker worker(window, WM_APP + 9, ready);
        worker.refresh();
        started.get_future().wait();
        // Block read 1 while queuing a burst. Reads 2 and 4 must coalesce,
        // separated by a failed switch and the worker's read-back (read 3).
        worker.refresh();
        for (int i = 0; i < 100; ++i) worker.refresh();
        worker.select({Flow::Playback, Role::Both, L"missing"});
        worker.refresh(true);
        for (int i = 0; i < 100; ++i) worker.refresh();
        resume.set_value();
        auto waitForResults = [&](size_t count) {
            std::vector<Result> results;
            MSG message{};
            while (results.size() < count && GetMessageW(&message, window, ready, ready) > 0) {
                for (auto& result : worker.take()) results.push_back(std::move(result));
            }
            return results;
        };

        auto batch = waitForResults(4);
        CHECK(batch.size() == 4);
        CHECK(batch[0].snapshot.playback.primary == L"1");
        CHECK(batch[1].snapshot.playback.primary == L"2");
        CHECK(batch[2].selection && batch[2].selection->id == L"missing");
        CHECK(batch[2].switchStatus == E_NOTFOUND && batch[2].snapshot.playback.primary == L"3");
        CHECK(batch[3].readStatus == E_FAIL && !batch[3].watching);

        worker.refresh();
        auto recovered = waitForResults(1);
        CHECK(recovered.size() == 1 && recovered[0].snapshot.playback.primary == L"5");

        // A second click in the open panel must not replace a pending switch.
        worker.select({Flow::Playback, Role::Default, L"speaker"});
        worker.select({Flow::Recording, Role::Communications, L"headset"});
        const auto consecutive = waitForResults(2);
        CHECK(consecutive.size() == 2);
        CHECK(consecutive[0].selection && consecutive[0].selection->id == L"speaker");
        CHECK(consecutive[1].selection && consecutive[1].selection->id == L"headset");
        CHECK(consecutive[0].switchStatus == S_OK && consecutive[1].switchStatus == S_OK);
    }
    DestroyWindow(window);
    CHECK(connections == 3);
    return 0;
}
