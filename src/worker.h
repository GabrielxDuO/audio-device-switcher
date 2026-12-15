#pragma once

#include "model.h"

#include <windows.h>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace ads {

struct Result {
    Snapshot snapshot;
    HRESULT readStatus = E_PENDING;
    HRESULT switchStatus = S_FALSE;
    bool watching = false;
    std::optional<Selection> selection;
};

class Worker final {
public:
    Worker(HWND owner, UINT changed, UINT ready);
    ~Worker();

    void refresh(bool reconnect = false);
    void select(Selection request);
    std::vector<Result> take();

private:
    struct Request {
        bool reconnect = false;
        std::optional<Selection> selection;
    };

    void run(HWND owner, UINT changed, UINT ready);

    std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_ = false;
    std::deque<Request> pending_;
    std::vector<Result> results_;
    std::thread thread_;
};

} // namespace ads
