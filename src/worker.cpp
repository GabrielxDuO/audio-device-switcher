#include "worker.h"
#include "audio.h"

#include <utility>

namespace ads {
namespace {

struct Apartment {
    HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED | COINIT_DISABLE_OLE1DDE);
    ~Apartment() {
        if (SUCCEEDED(status)) CoUninitialize();
    }
};

} // namespace

Worker::Worker(HWND owner, UINT changed, UINT ready)
    : thread_(&Worker::run, this, owner, changed, ready) {}

Worker::~Worker() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

void Worker::refresh(bool reconnect) {
    {
        std::lock_guard lock(mutex_);
        // Only merge adjacent reads. A selection between them fixes their order.
        if (pending_.empty() || pending_.back().selection) pending_.emplace_back();
        pending_.back().reconnect |= reconnect;
    }
    wake_.notify_one();
}

void Worker::select(Selection request) {
    {
        std::lock_guard lock(mutex_);
        pending_.push_back({false, std::move(request)});
    }
    wake_.notify_one();
}

std::vector<Result> Worker::take() {
    std::vector<Result> batch;
    std::lock_guard lock(mutex_);
    batch.swap(results_);
    return batch;
}

void Worker::run(HWND owner, UINT changed, UINT ready) {
    std::optional<Apartment> com;
    std::optional<AudioBackend> audio;
    for (;;) {
        Request request;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !pending_.empty(); });
            if (stopping_) return;
            request = std::move(pending_.front());
            pending_.pop_front();
        }

        Result result;
        result.selection = std::move(request.selection);
        if (!com || FAILED(com->status)) com.emplace();
        HRESULT hr = com->status;
        if (SUCCEEDED(hr) && (!audio || request.reconnect))
            hr = audio.emplace().connect(owner, changed);
        if (result.selection)
            result.switchStatus = FAILED(hr) ? hr : audio->apply(*result.selection);

        // A partially successful switch may still have changed some roles.
        result.readStatus = FAILED(hr) ? hr : audio->read(result.snapshot);
        if (FAILED(result.readStatus)) audio.reset();
        result.watching = audio && audio->watching();
        {
            std::lock_guard lock(mutex_);
            if (stopping_) return;
            results_.push_back(std::move(result));
        }
        // The message is just a wakeup. Worker owns any undelivered results.
        PostMessageW(owner, ready, 0, 0);
    }
}

} // namespace ads
