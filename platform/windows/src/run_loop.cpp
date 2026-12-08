#include <mln/actor/scheduler.hpp>
#include <mln/util/async_task.hpp>
#include <mln/util/run_loop.hpp>
#include <mln/util/timer.hpp>

#include <algorithm>
#include <cassert>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <vector>

// The run loop, timers and async tasks on the standard library alone, for builds without libuv. The app container
// has no libuv, and nothing here needs more than a wait with a deadline.

namespace mln {
namespace util {

namespace {

struct LoopAsync {
    std::function<void()> task;
    bool queued = false;
};

struct LoopTimer {
    Clock::time_point due;
    Duration repeat{};
    std::function<void()> callback;
};

} // namespace

class RunLoop::Impl {
public:
    // Any thread.
    void send(LoopAsync* async) {
        {
            std::scoped_lock lock(mutex);
            if (async->queued) {
                return;
            }
            async->queued = true;
            ready.push_back(async);
        }
        wake.notify_one();
    }

    void cancel(LoopAsync* async) {
        std::scoped_lock lock(mutex);
        ready.erase(std::remove(ready.begin(), ready.end(), async), ready.end());
    }

    void start(LoopTimer* timer) {
        if (std::find(timers.begin(), timers.end(), timer) == timers.end()) {
            timers.push_back(timer);
        }
    }

    void stop(LoopTimer* timer) { timers.erase(std::remove(timers.begin(), timers.end(), timer), timers.end()); }

    void iterate(bool wait) {
        runTimers();
        runReady();

        if (!wait || stopped) {
            return;
        }

        std::unique_lock lock(mutex);
        if (!ready.empty()) {
            return;
        }
        if (timers.empty()) {
            wake.wait(lock, [this] { return !ready.empty(); });
        } else {
            const auto next = std::min_element(timers.begin(), timers.end(), [](auto* a, auto* b) {
                                  return a->due < b->due;
                              });
            // A bounded wait, because the standard library converts the deadline to a relative timeout.
            const auto deadline = std::min((*next)->due, Clock::now() + std::chrono::hours(1));
            wake.wait_until(lock, deadline, [this] { return !ready.empty(); });
        }
    }

    std::unique_ptr<AsyncTask> async;
    bool stopped = false;

private:
    void runTimers() {
        // Local, because a callback can re-enter through waitForEmpty and runOnce.
        const auto now = Clock::now();
        std::vector<LoopTimer*> due;
        for (auto* timer : timers) {
            if (timer->due <= now) {
                due.push_back(timer);
            }
        }

        for (auto* timer : due) {
            // An earlier callback may have stopped, restarted or destroyed this one.
            if (std::find(timers.begin(), timers.end(), timer) == timers.end() || timer->due > now) {
                continue;
            }
            if (timer->repeat > Duration::zero()) {
                timer->due = now + timer->repeat;
            } else {
                stop(timer);
            }
            timer->callback();
        }
    }

    void runReady() {
        // Only the tasks queued so far, so one that keeps sending itself cannot hold the loop.
        std::unique_lock lock(mutex);
        for (std::size_t count = ready.size(); count > 0 && !ready.empty(); --count) {
            LoopAsync* next = ready.front();
            ready.pop_front();
            next->queued = false;
            lock.unlock();
            next->task();
            lock.lock();
        }
    }

    std::mutex mutex;
    std::condition_variable wake;
    std::deque<LoopAsync*> ready;

    // Loop thread only.
    std::vector<LoopTimer*> timers;
};

RunLoop* RunLoop::Get() {
    assert(static_cast<RunLoop*>(Scheduler::GetCurrent()));
    return static_cast<RunLoop*>(Scheduler::GetCurrent());
}

RunLoop::RunLoop(Type)
    : impl(std::make_unique<Impl>()) {
    Scheduler::SetCurrent(this);
    impl->async = std::make_unique<AsyncTask>(std::bind(&RunLoop::process, this));
}

RunLoop::~RunLoop() {
    Scheduler::SetCurrent(nullptr);
    impl->async.reset();
}

LOOP_HANDLE RunLoop::getLoopHandle() {
    return Get()->impl.get();
}

void RunLoop::wake() {
    if (impl->async) impl->async->send();
}

void RunLoop::run() {
    MBGL_VERIFY_THREAD(tid);

    impl->stopped = false;
    while (!impl->stopped) {
        impl->iterate(true);
    }
}

void RunLoop::runOnce() {
    MBGL_VERIFY_THREAD(tid);

    impl->iterate(false);
}

void RunLoop::stop() {
    invoke([&] { impl->stopped = true; });
}

void RunLoop::updateTime() {}

void RunLoop::waitForEmpty([[maybe_unused]] const mln::util::SimpleIdentity tag) {
    while (true) {
        std::size_t remaining;
        {
            std::scoped_lock lock(mutex);
            remaining = defaultQueue.size() + highPriorityQueue.size();
        }

        if (remaining == 0) {
            return;
        }

        runOnce();
    }
}

void RunLoop::addWatch(int, Event, std::function<void(int, Event)>&&) {
    throw std::runtime_error("RunLoop watches need libuv.");
}

void RunLoop::removeWatch(int) {
    throw std::runtime_error("RunLoop watches need libuv.");
}

class AsyncTask::Impl : public LoopAsync {
public:
    explicit Impl(std::function<void()>&& fn)
        : loop(static_cast<RunLoop::Impl*>(RunLoop::getLoopHandle())) {
        task = std::move(fn);
    }

    ~Impl() { loop->cancel(this); }

    RunLoop::Impl* const loop;
};

AsyncTask::AsyncTask(std::function<void()>&& fn)
    : impl(std::make_unique<Impl>(std::move(fn))) {}

AsyncTask::~AsyncTask() = default;

void AsyncTask::send() {
    impl->loop->send(impl.get());
}

class Timer::Impl : public LoopTimer {
public:
    Impl()
        : loop(static_cast<RunLoop::Impl*>(RunLoop::getLoopHandle())) {}

    ~Impl() { loop->stop(this); }

    RunLoop::Impl* const loop;
};

Timer::Timer()
    : impl(std::make_unique<Impl>()) {}

Timer::~Timer() = default;

void Timer::start(Duration timeout, Duration repeat, std::function<void()>&& cb) {
    // Duration::max() means never, as in offline mode's parked requests; adding it to now would overflow into the past.
    const auto now = Clock::now();
    impl->due = timeout >= Clock::time_point::max() - now ? Clock::time_point::max() : now + timeout;
    impl->repeat = repeat;
    impl->callback = std::move(cb);
    impl->loop->start(impl.get());
}

void Timer::stop() {
    impl->callback = nullptr;
    impl->loop->stop(impl.get());
}

} // namespace util
} // namespace mln
