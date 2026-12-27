#include <dangine/jobs.h>
#include <dangine/profiler.h>

#include "core/jobs_internal.h"

#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/log.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <limits>

namespace dangine {

namespace detail {
struct JobState {
    enum class Phase { Queued, Preparing, Ready, Finished };
    std::uint64_t id = 0;
    float priority = 0.0f;       // under JobSystem::mutex_
    Phase phase = Phase::Queued; // under JobSystem::mutex_
    std::atomic<bool> cancel{false};
    std::atomic<bool> finished{false};
    std::function<void()> prepare, commit;
};
} // namespace detail

namespace {
std::int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
float msSince(std::int64_t startNs) { return static_cast<float>(nowNs() - startNs) / 1e6f; }

// Marks a job finished (under the lock) and queues it for release().
void finish(std::shared_ptr<detail::JobState> s, std::vector<std::shared_ptr<detail::JobState>>& dead) {
    s->phase = detail::JobState::Phase::Finished;
    s->finished = true;
    dead.push_back(std::move(s));
}

// Frees finished jobs' functions (and the captures and result they hold), outside the lock:
// their destructors are user code. The handle may outlive the job.
void release(std::vector<std::shared_ptr<detail::JobState>>& dead) {
    for (auto& s : dead) {
        s->prepare = nullptr;
        s->commit = nullptr;
    }
    dead.clear();
}
} // namespace

void Job::cancel() const {
    if (state_) state_->cancel = true;
}
bool Job::cancelled() const { return state_ && state_->cancel; }
bool Job::finished() const { return state_ && state_->finished; }
std::uint64_t Job::id() const { return state_ ? state_->id : 0; }

JobSystem::~JobSystem() { shutdown(); }

void JobSystem::start(int workers) {
    std::lock_guard lock(mutex_);
    if (!threads_.empty()) return;
    if (workers <= 0) workers = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 2);
    stopping_ = false;
    lastPumpAtNs_ = nowNs();
    lastBusyNs_ = busyNs_;
    for (int i = 0; i < workers; ++i) threads_.emplace_back([this] { workerLoop(); });
}

void JobSystem::shutdown() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    for (std::thread& t : threads_) t.join(); // running prepares finish; their jobs are dropped
    threads_.clear();
    std::vector<std::shared_ptr<detail::JobState>> dead;
    {
        std::lock_guard lock(mutex_);
        for (auto& [id, s] : live_) {
            ++cancelled_;
            finish(std::move(s), dead);
        }
        live_.clear();
        queue_.clear();
        ready_.clear();
        stopping_ = false; // start() may run again
    }
    release(dead);
}

Job JobSystem::submitErased(float priority, std::function<void()> prepare, std::function<void()> commit) {
    auto s = std::make_shared<detail::JobState>();
    s->priority = priority;
    s->prepare = std::move(prepare);
    s->commit = std::move(commit);
    {
        std::lock_guard lock(mutex_);
        s->id = nextId_++;
        live_.emplace(s->id, s);
        queue_.insert({priority, s->id});
    }
    wake_.notify_one();
    return Job(std::move(s));
}

void JobSystem::setPriority(const Job& job, float priority) {
    if (!job.state_) return;
    detail::JobState& s = *job.state_;
    std::lock_guard lock(mutex_);
    using Phase = detail::JobState::Phase;
    if (s.phase == Phase::Finished) return;
    std::set<Key>* set = s.phase == Phase::Queued ? &queue_ : s.phase == Phase::Ready ? &ready_ : nullptr;
    if (set) {
        set->erase({s.priority, s.id});
        set->insert({priority, s.id});
    }
    s.priority = priority; // a preparing job commits with it
}

bool JobSystem::prepareOne(std::unique_lock<std::mutex>& lock) {
    using Phase = detail::JobState::Phase;
    std::vector<std::shared_ptr<detail::JobState>> dead;
    std::shared_ptr<detail::JobState> s;
    while (!queue_.empty() && !s) { // skip cancelled jobs without running them
        const Key key = *queue_.begin();
        queue_.erase(queue_.begin());
        auto it = live_.find(key.second);
        std::shared_ptr<detail::JobState> next = it->second;
        if (next->cancel) {
            live_.erase(it);
            ++cancelled_;
            finish(std::move(next), dead);
        } else {
            s = std::move(next);
        }
    }
    if (!s) {
        if (!dead.empty()) {
            lock.unlock();
            release(dead);
            lock.lock();
            settled_.notify_all();
        }
        return false;
    }
    s->phase = Phase::Preparing;
    ++running_;
    lock.unlock();
    release(dead);

    const std::int64_t t0 = nowNs();
    bool ok = true;
    try {
        if (s->prepare) {
            DANGINE_ZONE("job");
            s->prepare();
        }
    } catch (const std::exception& ex) {
        log::error("job {} prepare failed: {}", s->id, ex.what());
        ok = false;
    } catch (...) {
        log::error("job {} prepare failed", s->id);
        ok = false;
    }
    s->prepare = nullptr; // only this thread touches it while preparing
    busyNs_ += nowNs() - t0;

    lock.lock();
    --running_;
    if (!ok || s->cancel || stopping_) { // skips its commit
        live_.erase(s->id);
        ++cancelled_;
        finish(std::move(s), dead);
        lock.unlock();
        release(dead);
        lock.lock();
    } else {
        s->phase = Phase::Ready;
        ready_.insert({s->priority, s->id});
    }
    settled_.notify_all();
    return true;
}

void JobSystem::workerLoop() {
    std::unique_lock lock(mutex_);
    for (;;) {
        wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
        if (stopping_) return;
        prepareOne(lock);
    }
}

int JobSystem::pumpCommits(float budgetMs) {
    using Phase = detail::JobState::Phase;
    const std::int64_t start = nowNs();
    int count = 0;
    float longest = 0.0f;
    for (;;) {
        std::vector<std::shared_ptr<detail::JobState>> dead;
        std::shared_ptr<detail::JobState> s;
        {
            std::lock_guard lock(mutex_);
            while (!ready_.empty() && !s) {
                const Key key = *ready_.begin();
                ready_.erase(ready_.begin());
                auto it = live_.find(key.second);
                std::shared_ptr<detail::JobState> next = std::move(it->second);
                live_.erase(it);
                if (next->cancel) {
                    ++cancelled_;
                    finish(std::move(next), dead);
                } else {
                    next->phase = Phase::Finished; // committing: priority updates no longer apply
                    s = std::move(next);
                }
            }
        }
        release(dead);
        if (!s) break;
        const std::int64_t c0 = nowNs();
        if (s->commit) {
            DANGINE_ZONE("job commit");
            s->commit();
        }
        longest = std::max(longest, msSince(c0));
        {
            std::lock_guard lock(mutex_);
            ++done_;
            finish(std::move(s), dead);
        }
        release(dead);
        ++count;
        if (msSince(start) >= budgetMs) break;
    }
    const std::int64_t end = nowNs();
    std::lock_guard lock(mutex_);
    lastPumpMs_ = static_cast<float>(end - start) / 1e6f;
    lastPumpCommits_ = count;
    longestCommitMs_ = std::max(longestCommitMs_, longest);
    const std::int64_t busy = busyNs_;
    const double window = static_cast<double>(end - lastPumpAtNs_) * static_cast<double>(threads_.size());
    workerBusy_ = window > 0.0 ? static_cast<float>(std::clamp((busy - lastBusyNs_) / window, 0.0, 1.0)) : 0.0f;
    lastPumpAtNs_ = end;
    lastBusyNs_ = busy;
    return count;
}

void JobSystem::flush() {
    for (;;) {
        pumpCommits(std::numeric_limits<float>::infinity());
        std::unique_lock lock(mutex_);
        if (prepareOne(lock)) continue; // the main thread helps (and works with no workers)
        if (running_ > 0) {
            settled_.wait(lock, [this] { return running_ == 0 || !ready_.empty() || !queue_.empty(); });
            continue;
        }
        if (ready_.empty()) return;
    }
}

JobStats JobSystem::stats() const {
    std::lock_guard lock(mutex_);
    JobStats st;
    st.workers = static_cast<int>(threads_.size());
    st.queued = static_cast<int>(queue_.size());
    st.running = running_;
    st.commitsPending = static_cast<int>(ready_.size());
    st.done = done_;
    st.cancelled = cancelled_;
    st.lastPumpMs = lastPumpMs_;
    st.lastPumpCommits = lastPumpCommits_;
    st.longestCommitMs = longestCommitMs_;
    st.workerBusy = workerBusy_;
    return st;
}

JobSystem& jobs() {
    static JobSystem system;
    return system;
}

// ---- Engine glue -------------------------------------------------------------

namespace {
const CVar* g_budget = nullptr;
}

void startEngineJobs() {
    g_budget = cvars().add("ld_budget_ms", "3", "main-thread time per frame for background-load commits (uploads, spawns)");
    jobs().start();
    log::info("jobs: {} worker thread(s)", jobs().stats().workers);
    const auto stat = [](auto field) { return [field] { return static_cast<double>(jobs().stats().*field); }; };
    watch("jobs_queued", stat(&JobStats::queued), "background jobs waiting for a worker");
    watch("jobs_running", stat(&JobStats::running), "background jobs preparing on workers");
    watch("jobs_pending", stat(&JobStats::commitsPending), "prepared jobs waiting to commit on the main thread");
    watch("jobs_done", stat(&JobStats::done), "background jobs committed since start");
    watch("jobs_cancelled", stat(&JobStats::cancelled), "background jobs dropped (cancelled, failed, shut down)");
    watch("jobs_pump_ms", stat(&JobStats::lastPumpMs), "main-thread ms spent on commits last frame");
    watch("jobs_commit_max_ms", stat(&JobStats::longestCommitMs), "slowest single commit since start (ms)");
    watch("jobs_busy", stat(&JobStats::workerBusy), "share of worker time spent preparing (0..1)");
}

void pumpEngineJobs() { jobs().pumpCommits(g_budget ? g_budget->asFloat() : 3.0f); }

void stopEngineJobs() { jobs().shutdown(); }

} // namespace dangine
