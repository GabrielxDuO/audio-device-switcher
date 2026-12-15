#include "model.h"
#include "i18n.h"

#include <algorithm>

namespace ads {

const Device* Endpoints::find(const std::wstring& id) const {
    for (const auto& device : devices)
        if (device.id == id) return &device;
    return nullptr;
}

bool Endpoints::matches(const std::wstring& id, Role role) const {
    return !id.empty() && (role == Role::Communications || primary == id)
                       && (role == Role::Default || communications == id);
}

void prepareNames(Endpoints& endpoints) {
    for (auto& d : endpoints.devices) {
        for (auto& ch : d.name)
            if (ch < L' ') ch = L' ';
    }
    // Number identical labels by stable endpoint ID, independent of enumeration order.
    auto& list = endpoints.devices;
    std::sort(list.begin(), list.end(), [](const Device& a, const Device& b) {
        return a.name == b.name ? a.id < b.id : a.name < b.name;
    });
    for (size_t i = 0; i < list.size();) {
        size_t end = i + 1;
        while (end < list.size() && list[end].name == list[i].name) ++end;
        if (end > i + 1)
            for (size_t j = i; j < end; ++j)
                list[j].name += L" (" + std::to_wstring(j - i + 1) + L")";
        i = end;
    }
}

std::wstring menuLabel(const std::wstring& name) {
    std::wstring label;
    for (wchar_t ch : name) {
        if (ch == L'&') label += L'&';
        label += ch;
    }
    return label;
}

std::wstring tooltip(const Snapshot& snapshot, const Strings& labels) {
    const auto& out = snapshot.playback;
    const auto& in = snapshot.recording;
    const Device* devices[] = {out.find(out.primary), out.find(out.communications),
                               in.find(in.primary), in.find(in.communications)};
    // Shell reserves just 127 UTF-16 units. Reserve all four labels and
    // redistribute unused space from shorter names before eliding long ones.
    size_t budget = 127 - 3;
    std::array<std::wstring, 4> names;
    std::array<size_t, 4> order{0, 1, 2, 3};
    for (size_t i : order) {
        names[i] = devices[i] ? devices[i]->name : labels.none;
        budget -= wcslen(labels.tipLabels[i]);
    }
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return names[a].size() < names[b].size();
    });
    size_t left = names.size();
    for (size_t i : order) {
        const size_t limit = budget / left--;
        auto& name = names[i];
        if (name.size() > limit) {
            name.resize(limit - 1);
            if (!name.empty() && IS_HIGH_SURROGATE(name.back())) name.pop_back();
            name += L'…';
        }
        budget -= name.size();
    }
    std::wstring result;
    for (size_t i = 0; i < names.size(); ++i) {
        if (i) result += L'\n';
        result += labels.tipLabels[i];
        result += names[i];
    }
    return result;
}

} // namespace ads
