#include "core/jobs.h"
#include <windows.h>
#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>
#include "core/log.h"

namespace ms::jobs {
namespace {
constexpr int kMost = 4;
struct State {
    std::mutex lock;
    std::condition_variable more;
    std::deque<std::function<void()>> waiting;
    int threads = 0, resting = 0, busy = 0;
};
// Never freed: when the game ends, a thread may still be in here.
State& state() { static State& s = *new State; return s; }

void work() {
    State& s = state();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    std::unique_lock lock(s.lock);
    for (;;) {
        s.resting++;
        const bool any = s.more.wait_for(lock, std::chrono::seconds(4), [&] { return !s.waiting.empty(); });
        s.resting--;
        if (!any) break;
        auto job = std::move(s.waiting.front());
        s.waiting.pop_front();
        s.busy++;
        lock.unlock();
        try { job(); } catch (const std::exception& e) { log("job: %s", e.what()); }
        job = nullptr;
        lock.lock();
        s.busy--;
    }
    s.threads--;
}
}  // namespace

void post(std::function<void()> job, bool first) {
    State& s = state();
    std::lock_guard lock(s.lock);
    if (first) s.waiting.push_front(std::move(job)); else s.waiting.push_back(std::move(job));
    if (static_cast<size_t>(s.resting) < s.waiting.size() && s.threads < kMost) {
        s.threads++;
        std::thread(work).detach();
    }
    s.more.notify_one();
}
bool idle() {
    State& s = state();
    std::lock_guard lock(s.lock);
    return s.waiting.empty() && s.busy == 0;
}
void forget() {
    State& s = state();
    std::lock_guard lock(s.lock);
    s.waiting.clear();
}
}  // namespace ms::jobs
