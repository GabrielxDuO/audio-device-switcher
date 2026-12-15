#pragma once

#include "audio.h"
#include "i18n.h"
#include "menu.h"
#include "startup.h"
#include "tray.h"

#include <new>
#include <utility>

namespace ads::lite {

// Each cached row owns its exact endpoint ID and an unescaped display name.
// Neither names nor IDs are truncated when applying a menu command.
struct Row {
    Row* next;
    PWSTR id, name;
    bool primary, comms;
};

struct Devices {
    Row* lists[2]{};
    Status status = Status::Loading;
    bool watching = false;

    Devices() = default;
    Devices(const Devices&) = delete;
    Devices& operator=(const Devices&) = delete;
    ~Devices() {
        for (Row* row : lists) {
            while (row) {
                Row* next = row->next;
                CoTaskMemFree(row);
                row = next;
            }
        }
    }

    void swap(Devices& other) {
        std::swap(lists, other.lists);
        std::swap(status, other.status);
        std::swap(watching, other.watching);
    }

    static HRESULT append(void* context, PCWSTR id, PCWSTR name, bool primary, bool comms) {
        const size_t idLen = wcslen(id) + 1, nameLen = wcslen(name) + 1;
        void* memory = CoTaskMemAlloc(sizeof(Row) + (idLen + nameLen) * sizeof(wchar_t));
        if (!memory) return E_OUTOFMEMORY;
        auto* row = new (memory) Row{};
        row->id = reinterpret_cast<PWSTR>(row + 1);
        row->name = row->id + idLen;
        memcpy(row->id, id, idLen * sizeof(wchar_t));
        memcpy(row->name, name, nameLen * sizeof(wchar_t));
        for (auto* p = row->name; *p; ++p) if (*p < L' ') *p = L' ';
        row->primary = primary;
        row->comms = comms;
        auto** link = static_cast<Row**>(context);
        while (*link) {
            int order = wcscmp((*link)->name, row->name);
            if (order > 0 || (!order && wcscmp((*link)->id, id) > 0)) break;
            link = &(*link)->next;
        }
        row->next = *link;
        *link = row;
        return S_OK;
    }

    void updateTip(Tray& tray) const {
        const auto& s = strings();
        if (status != Status::Ready) {
            tray.setTip(s.offline);
            return;
        }
        wchar_t tip[128]{};
        size_t length = 0;
        for (int i = 0; i < 4; ++i) {
            if (i) tip[length++] = L'\n';
            const auto* label = s.tipLabels[i];
            const size_t prefix = wcslen(label);
            memcpy(tip + length, label, prefix * sizeof(wchar_t));
            length += prefix;
            PCWSTR name = s.none;
            for (auto* row = lists[i / 2]; row; row = row->next)
                if (i % 2 ? row->comms : row->primary) { name = row->name; break; }
            const size_t limit = 31 - prefix;
            size_t count = wcslen(name);
            const bool shorten = count > limit;
            if (shorten) {
                count = limit - 1;
                if (IS_HIGH_SURROGATE(name[count - 1])) --count;
            }
            memcpy(tip + length, name, count * sizeof(wchar_t));
            length += count;
            if (shorten) tip[length++] = L'…';
        }
        tray.setTip(tip);
    }

    // Use the same iteration order for building the menu and interpreting
    // its result. A role pair is assigned two consecutive command IDs.
    PCWSTR resolve(UINT command, Flow& flow, Role& role) const {
        if (command < TrayMenu::firstDevice || status != Status::Ready) return nullptr;
        UINT n = (command - TrayMenu::firstDevice) / 2;
        for (unsigned i = 0; i < 2; ++i) {
            for (auto* row = lists[i]; row; row = row->next) {
                if (!n) {
                    flow = i ? Flow::Recording : Flow::Playback;
                    role = (command & 1) ? Role::Communications : Role::Default;
                    return row->id;
                }
                --n;
            }
        }
        return nullptr;
    }

    void populate(TrayMenu& menu) const {
        if (status != Status::Ready) return;
        UINT id = TrayMenu::firstDevice;
        for (unsigned i = 0; i < 2; ++i) {
            unsigned duplicate = 0;
            for (auto* row = lists[i]; row; row = row->next, id += 2) {
                const bool sameNext = row->next && !wcscmp(row->name, row->next->name);
                // Ampersands must be escaped in a Windows menu. Allow space for
                // a numeric suffix to distinguish devices with identical labels.
                const size_t capacity = 2 * wcslen(row->name) + 16;
                auto* label = static_cast<PWSTR>(CoTaskMemAlloc(capacity * sizeof(wchar_t)));
                if (label) {
                    auto* dest = label;
                    for (auto* p = row->name; *p; ++p) {
                        if (*p == L'&') *dest++ = L'&';
                        *dest++ = *p;
                    }
                    *dest = 0;
                    if (sameNext || duplicate) wsprintfW(dest, L" (%u)", duplicate + 1);
                    menu.add(i * 2, label, id, row->primary);
                    menu.add(i * 2 + 1, label, id + 1, row->comms);
                    CoTaskMemFree(label);
                }
                duplicate = sameNext ? duplicate + 1 : 0;
            }
        }
    }
};

// Only one MTA thread touches Core Audio. The UI can run a nested menu loop
// against a stable snapshot even while another refresh finishes.
class LiteWorker {
    struct Request {
        Request* next;
        Flow flow;
        Role role;
        PCWSTR id;
    };
    HWND owner_;
    HANDLE wake_ = nullptr, thread_ = nullptr;
    SRWLOCK lock_ = SRWLOCK_INIT;
    Request* first_ = nullptr;
    Request* last_ = nullptr;
    bool stop_ = false, reconnect_ = false, refresh_ = false, available_ = false;
    Devices completed_;

    static DWORD WINAPI run(void* context) {
        auto& self = *static_cast<LiteWorker*>(context);
        bool initialized = false;
        self.loop(initialized);
        if (initialized) CoUninitialize();
        return 0;
    }

    void publish(Devices& next) {
        AcquireSRWLockExclusive(&lock_);
        next.swap(completed_);
        available_ = true;
        ReleaseSRWLockExclusive(&lock_);
        PostMessageW(owner_, ready, 0, 0);
    }

    void loop(bool& initialized) {
        AudioBackend audio;
        bool connected = false;
        for (;;) {
            AcquireSRWLockExclusive(&lock_);
            const bool stop = stop_, reconnect = reconnect_, refresh = refresh_;
            reconnect_ = refresh_ = false;
            Request* task = first_;
            if (task && !(first_ = task->next)) last_ = nullptr;
            ReleaseSRWLockExclusive(&lock_);
            if (stop && !task) break;
            if (!task && !refresh) {
                WaitForSingleObject(wake_, INFINITE);
                continue;
            }
            if (!initialized)
                initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED | COINIT_DISABLE_OLE1DDE));
            if (!connected || reconnect)
                connected = initialized && SUCCEEDED(audio.connect(owner_, changed));
            if (task) {
                if (connected) audio.apply(task->flow, task->role, task->id);
                CoTaskMemFree(task);
            }
            if (stop) continue; // Finish accepted selections, skip the final refresh.
            Devices next;
            connected = connected &&
                SUCCEEDED(audio.visit(Flow::Playback, &next.lists[0], Devices::append)) &&
                SUCCEEDED(audio.visit(Flow::Recording, &next.lists[1], Devices::append));
            next.status = connected ? Status::Ready : Status::Offline;
            next.watching = connected && audio.watching();
            publish(next);
        }
    }

public:
    explicit LiteWorker(HWND window) : owner_(window) {}
    ~LiteWorker() {
        if (thread_) {
            AcquireSRWLockExclusive(&lock_);
            stop_ = true;
            ReleaseSRWLockExclusive(&lock_);
            SetEvent(wake_);
            WaitForSingleObject(thread_, INFINITE);
            CloseHandle(thread_);
        }
        if (wake_) CloseHandle(wake_);
        while (first_) {
            auto* next = first_->next;
            CoTaskMemFree(first_);
            first_ = next;
        }
    }
    bool start() {
        wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!wake_) return false;
        refresh_ = true;
        thread_ = CreateThread(nullptr, 0, run, this, 0, nullptr);
        return thread_ != nullptr;
    }
    void refresh(bool reconnect = false) {
        AcquireSRWLockExclusive(&lock_);
        refresh_ = true;
        reconnect_ |= reconnect;
        ReleaseSRWLockExclusive(&lock_);
        SetEvent(wake_);
    }
    void select(Flow flow, Role role, PCWSTR id) {
        const size_t bytes = (wcslen(id) + 1) * sizeof(wchar_t);
        auto* memory = CoTaskMemAlloc(sizeof(Request) + bytes);
        if (!memory) return;
        auto* text = reinterpret_cast<PWSTR>(static_cast<BYTE*>(memory) + sizeof(Request));
        memcpy(text, id, bytes);
        auto* task = new (memory) Request{nullptr, flow, role, text};
        AcquireSRWLockExclusive(&lock_);
        if (last_) last_->next = task;
        else first_ = task;
        last_ = task;
        ReleaseSRWLockExclusive(&lock_);
        SetEvent(wake_);
    }
    bool take(Devices& snapshot) {
        AcquireSRWLockExclusive(&lock_);
        const bool available = available_;
        if (available) snapshot.swap(completed_);
        available_ = false;
        ReleaseSRWLockExclusive(&lock_);
        return available;
    }
};

} // namespace ads::lite
