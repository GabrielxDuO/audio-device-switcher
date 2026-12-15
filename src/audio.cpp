#include "audio.h"
#include "PolicyConfig.h"

#include <new>
#include <utility>

#include <initguid.h>
#include <functiondiscoverykeys_devpkey.h>

namespace ads {
namespace {

using Microsoft::WRL::ComPtr;

// Core Audio invokes these from its own threads. Never enumerate, block, or
// refer to the worker's mutable state inside a callback.
class Notifications final : public IMMNotificationClient {
public:
    Notifications(HWND window, UINT message) : window_(window), message_(message) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IMMNotificationClient))
            return E_NOINTERFACE;
        *out = static_cast<IMMNotificationClient*>(this);
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG refs = InterlockedDecrement(&refs_);
        if (!refs) {
            this->~Notifications();
            CoTaskMemFree(this);
        }
        return refs;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return notify(); }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return notify(); }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return notify(); }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override {
        return notify();
    }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY key) override {
        return key == PKEY_Device_FriendlyName ? notify() : S_OK;
    }

private:
    HRESULT notify() const {
        PostMessageW(window_, message_, 0, 0);
        return S_OK;
    }

    LONG refs_ = 1;
    const HWND window_;
    const UINT message_;
};

struct EndpointId {
    LPWSTR text = nullptr;
    ~EndpointId() { CoTaskMemFree(text); }
    bool matches(PCWSTR id) const { return text && !wcscmp(text, id); }
};

HRESULT defaultId(IMMDeviceEnumerator* enumerator, EDataFlow flow, ERole role,
                  EndpointId& id) {
    ComPtr<IMMDevice> device;
    const HRESULT hr = enumerator->GetDefaultAudioEndpoint(flow, role, device.GetAddressOf());
    if (hr == E_NOTFOUND) return S_OK;
    return FAILED(hr) ? hr : device->GetId(&id.text);
}

HRESULT createPolicy(ComPtr<policy::IPolicyConfig>& config) {
    return CoCreateInstance(policy::client, nullptr, CLSCTX_ALL, policy::iid,
                            reinterpret_cast<void**>(config.GetAddressOf()));
}

} // namespace

HRESULT AudioBackend::visit(Flow direction, void* context, Visitor visitor) {
    if (!enumerator_) return E_UNEXPECTED;
    const auto flow = direction == Flow::Playback ? eRender : eCapture;
    ComPtr<IMMDeviceCollection> devices;
    HRESULT hr = enumerator_->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, devices.GetAddressOf());
    if (FAILED(hr)) return hr;
    UINT count = 0;
    hr = devices->GetCount(&count);
    if (FAILED(hr)) return hr;

    EndpointId primary, communications;
    hr = defaultId(enumerator_.Get(), flow, eConsole, primary);
    if (FAILED(hr)) return hr;
    hr = defaultId(enumerator_.Get(), flow, eCommunications, communications);
    if (FAILED(hr)) return hr;
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        EndpointId id;
        // Unplugging one endpoint must not hide the others.
        if (FAILED(devices->Item(i, device.GetAddressOf())) ||
            FAILED(device->GetId(&id.text)) || !id.text || !*id.text) continue;
        ComPtr<IPropertyStore> store;
        PROPVARIANT value{};
        PCWSTR name = id.text;
        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, store.GetAddressOf())) &&
            SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) &&
            value.vt == VT_LPWSTR && value.pwszVal && *value.pwszVal)
            name = value.pwszVal;
        hr = visitor(context, id.text, name, primary.matches(id.text), communications.matches(id.text));
        PropVariantClear(&value);
        if (FAILED(hr)) return hr;
    }
    return S_OK;
}

AudioBackend::~AudioBackend() {
    disconnect();
}

void AudioBackend::disconnect() {
    // RegisterEndpointNotificationCallback does not own a reference.
    if (watching()) enumerator_->UnregisterEndpointNotificationCallback(callback_.Get());
    enumerator_.Reset();
    callback_.Reset();
}

HRESULT AudioBackend::connect(HWND window, UINT message) {
    disconnect();
    const HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                        IID_PPV_ARGS(enumerator_.GetAddressOf()));
    if (FAILED(hr) || !window) return hr;
    auto* memory = CoTaskMemAlloc(sizeof(Notifications));
    if (!memory) return S_FALSE;
    callback_.Attach(new (memory) Notifications(window, message));
    if (FAILED(enumerator_->RegisterEndpointNotificationCallback(callback_.Get()))) {
        callback_.Reset();
        return S_FALSE;
    }
    return S_OK;
}

#ifndef ADS_LITE
HRESULT AudioBackend::read(Snapshot& snapshot) {
    Snapshot next;
    auto append = [](void* context, PCWSTR id, PCWSTR name, bool primary, bool comms) -> HRESULT {
        auto& out = *static_cast<Endpoints*>(context);
        out.devices.push_back({id, name});
        if (primary) out.primary = id;
        if (comms) out.communications = id;
        return S_OK;
    };
    HRESULT hr = visit(Flow::Playback, &next.playback, append);
    if (FAILED(hr)) return hr;
    hr = visit(Flow::Recording, &next.recording, append);
    if (FAILED(hr)) return hr;
    snapshot = std::move(next);
    return S_OK;
}

HRESULT AudioBackend::checkPolicy() {
    ComPtr<policy::IPolicyConfig> config;
    return createPolicy(config);
}

HRESULT AudioBackend::apply(const Selection& selection) {
    return apply(selection.flow, selection.role, selection.id.c_str());
}
#endif

HRESULT AudioBackend::apply(Flow direction, Role selectedRole, PCWSTR id) {
    if (!enumerator_.Get()) return E_UNEXPECTED;
    if (!id || !*id) return E_INVALIDARG;

    // The menu can outlive its snapshot. Revalidate the exact endpoint ID,
    // its state and direction immediately before making any system changes.
    ComPtr<IMMDevice> device;
    HRESULT hr = enumerator_->GetDevice(id, device.GetAddressOf());
    if (FAILED(hr)) return hr;
    DWORD state = 0;
    hr = device->GetState(&state);
    if (FAILED(hr)) return hr;
    if (!(state & DEVICE_STATE_ACTIVE)) return E_NOTFOUND;
    ComPtr<IMMEndpoint> endpoint;
    hr = device.As(&endpoint);
    if (FAILED(hr)) return hr;
    EDataFlow flow{};
    hr = endpoint->GetDataFlow(&flow);
    if (FAILED(hr)) return hr;
    if (flow != (direction == Flow::Playback ? eRender : eCapture))
        return E_INVALIDARG;

    ComPtr<policy::IPolicyConfig> config;
    hr = createPolicy(config);
    if (FAILED(hr)) return hr;

    return policy::setRoles(selectedRole, [&](ERole role) {
        return config->SetDefaultEndpoint(id, role);
    });
}

} // namespace ads
