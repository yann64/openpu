// SPDX-License-Identifier: MIT
#pragma once

#include <Messenger.h>

#include <atomic>
#include <deque>
#include <functional>
#include <mutex>

namespace openpu::haiku {

/// Runs closures posted from worker threads on a window's thread.
/// post() never blocks: a single kMessage is in flight at a time and drain() runs everything queued.
class UiQueue {
public:
    static constexpr uint32 kMessage = 'uiqd';

    void setTarget(const BMessenger& target) { target_ = target; }

    void post(std::function<void()> fn)
    {
        {
            std::scoped_lock lock(mutex_);
            queue_.push_back(std::move(fn));
        }
        if (!pending_.exchange(true)) {
            BMessage message(kMessage);
            // Zero timeout: a worker must never wait for the window (it may be joining the worker).
            if (target_.SendMessage(&message, static_cast<BHandler*>(nullptr), 0) != B_OK)
                pending_ = false;
        }
    }

    /// Called by the target window when it receives kMessage.
    void drain()
    {
        pending_ = false;
        std::deque<std::function<void()>> local;
        {
            std::scoped_lock lock(mutex_);
            local.swap(queue_);
        }
        for (auto& fn : local)
            fn();
    }

private:
    BMessenger target_;
    std::atomic<bool> pending_{false};
    std::mutex mutex_;
    std::deque<std::function<void()>> queue_;
};

} // namespace openpu::haiku
