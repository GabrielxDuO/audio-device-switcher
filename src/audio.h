#pragma once

#include "model.h"

#include <windows.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

namespace ads {

// Own on a single COM-initialized thread, and destroy before CoUninitialize.
class AudioBackend final {
public:
    AudioBackend() = default;
    ~AudioBackend();
    AudioBackend(const AudioBackend&) = delete;
    AudioBackend& operator=(const AudioBackend&) = delete;

    // A null HWND skips notifications. S_FALSE means polling is still available.
    HRESULT connect(HWND window, UINT message);
    bool watching() const { return callback_ != nullptr; }
    HRESULT read(Snapshot& snapshot);
    HRESULT apply(const Selection& selection);
    // The strings passed to the visitor are valid for that call only. Both
    // front ends share the same COM enumeration and selection validation.
    using Visitor = HRESULT (*)(void*, PCWSTR, PCWSTR, bool, bool);
    HRESULT visit(Flow flow, void* context, Visitor visitor);
    HRESULT apply(Flow flow, Role role, PCWSTR id);
    static HRESULT checkPolicy();

private:
    void disconnect();
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator_;
    Microsoft::WRL::ComPtr<IMMNotificationClient> callback_;
};

} // namespace ads
