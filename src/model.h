#pragma once

#include <string>
#include <vector>

namespace ads {

struct Strings;
enum class Flow { Playback, Recording };
enum class Role { Default, Communications, Both };
enum class Status { Loading, Ready, Offline };

struct Device {
    std::wstring id, name;

    bool operator==(const Device& other) const {
        return id == other.id && name == other.name;
    }
};

struct Endpoints {
    std::vector<Device> devices;
    std::wstring primary, communications;

    const Device* find(const std::wstring& id) const;
    bool matches(const std::wstring& id, Role role) const;
};

struct Snapshot {
    Endpoints playback, recording;

    const Endpoints& get(Flow flow) const {
        return flow == Flow::Playback ? playback : recording;
    }
};

struct Selection {
    Flow flow;
    Role role;
    std::wstring id;
};

enum class Action { None, Select, Refresh, Sound, Startup, Exit };
struct Command {
    Action action = Action::None;
    Selection selection{};
};

void prepareNames(Endpoints& endpoints);
std::wstring menuLabel(const std::wstring& name);
std::wstring tooltip(const Snapshot& snapshot, const Strings& labels);

} // namespace ads
