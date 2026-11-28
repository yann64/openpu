// SPDX-License-Identifier: MIT
#pragma once

#include <deque>
#include <functional>
#include <glibmm/dispatcher.h>
#include <mutex>

namespace openpu::gtk {

/// Runs closures posted from worker threads on the GTK main loop.
/// Must be constructed on the main thread (Glib::Dispatcher requirement).
class UiQueue {
public:
    UiQueue() { dispatcher_.connect([this] { drain(); }); }

    void post(std::function<void()> fn)
    {
        {
            std::scoped_lock lock(mutex_);
            queue_.push_back(std::move(fn));
        }
        dispatcher_.emit();
    }

private:
    void drain()
    {
        std::deque<std::function<void()>> local;
        {
            std::scoped_lock lock(mutex_);
            local.swap(queue_);
        }
        for (auto& fn : local)
            fn();
    }

    Glib::Dispatcher dispatcher_;
    std::mutex mutex_;
    std::deque<std::function<void()>> queue_;
};

} // namespace openpu::gtk
