#pragma once
#include <atomic>
#include <utility>

namespace rb::support {
// F4SE 0.6.23 drains its main queue to empty. A task that requeues itself
// synchronously would never yield to the game. Only the timer requests work.
// This object and the queue live for the lifetime of a loaded plugin.
class QueuedFrame {
    std::atomic_flag pending{};
public:
    template<class Queue,class Tick>
    void request(Queue&& enqueue,Tick tick) noexcept {
        if (pending.test_and_set()) return;
        try {
            std::forward<Queue>(enqueue)([this,tick] {
                struct Done {
                    std::atomic_flag& flag;
                    ~Done(){flag.clear();}
                } done{pending};
                tick();
            });
        } catch (...) {
            pending.clear();
        }
    }
};
} // namespace rb::support
