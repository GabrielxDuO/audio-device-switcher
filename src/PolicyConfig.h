#pragma once

#include "model.h"
#include <mmdeviceapi.h>
#include <mmreg.h>

namespace ads::policy {

// Undocumented PolicyConfig client. Use explicit GUIDs so MSVC and MinGW
// agree on the interface without compiler-specific UUID attributes.
inline constexpr CLSID client = {0x870af99c, 0x171d, 0x4f9e,
                                {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
inline constexpr IID iid = {0xf8679f50, 0x850a, 0x41cf,
                            {0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8}};

struct IPolicyConfig : IUnknown {
private:
    // Preserve the ten vtable entries preceding SetDefaultEndpoint.
    STDMETHOD(GetMixFormat)(PCWSTR, WAVEFORMATEX**) PURE;
    STDMETHOD(GetDeviceFormat)(PCWSTR, BOOL, WAVEFORMATEX**) PURE;
    STDMETHOD(ResetDeviceFormat)(PCWSTR) PURE;
    STDMETHOD(SetDeviceFormat)(PCWSTR, WAVEFORMATEX*, WAVEFORMATEX*) PURE;
    STDMETHOD(GetProcessingPeriod)(PCWSTR, BOOL, PINT64, PINT64) PURE;
    STDMETHOD(SetProcessingPeriod)(PCWSTR, PINT64) PURE;
    STDMETHOD(GetShareMode)(PCWSTR, struct DeviceSharing*) PURE;
    STDMETHOD(SetShareMode)(PCWSTR, struct DeviceSharing*) PURE;
    STDMETHOD(GetPropertyValue)(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) PURE;
    STDMETHOD(SetPropertyValue)(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) PURE;

public:
    STDMETHOD(SetDefaultEndpoint)(PCWSTR id, ERole role) PURE;
};

// Windows has three roles. The flyout groups console and media under
// "Default". Stop on the first failed call, even in a combined selection.
template<class Setter>
HRESULT setRoles(Role role, Setter set) {
    if (role != Role::Communications) {
        HRESULT hr = set(eConsole);
        if (FAILED(hr)) return hr;
        hr = set(eMultimedia);
        if (FAILED(hr)) return hr;
    }
    return role == Role::Default ? S_OK : set(eCommunications);
}

} // namespace ads::policy
