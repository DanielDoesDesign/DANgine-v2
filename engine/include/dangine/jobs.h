#pragma once
// Background jobs: work prepared on worker threads, committed on the main thread.
//
// A job is two functions. `prepare` runs on a worker and must not touch GL (read files, decode,
// generate, build CPU meshes). Its result goes to `commit`, which runs on the main thread inside
// pumpCommits(), under a per-frame time budget (upload, spawn). Lower priority runs sooner (e.g.
// distance to the player), both for prepares and for commits.
//
//   struct ChunkCpu { MeshData mesh; };
//   Job job = jobs().submit(distance,
//       [cx, cz] { return ChunkCpu{buildChunkMesh(cx, cz)}; },          // worker
//       [&, cx, cz](ChunkCpu& c) { chunk(cx, cz).mesh = r.createMesh(c.mesh); }); // main thread
//   ...as the player moves:   jobs().setPriority(job, newDistance);
//   ...if it leaves range:    job.cancel();
//
// The engine owns one global system (jobs()), started at init and pumped once a frame before
// App::onUpdate with the budget in the `ld_budget_ms` cvar. Tests make their own JobSystem.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dangine {

namespace detail {
struct JobState;
}

// Handle to a submitted job (copyable; empty when default-constructed). Its cancel flag is the
// job's cancellation token: safe from any thread.
class Job {
public:
    Job() = default;
    // A cancelled job skips its commit, and its prepare if that has not started yet.
    void cancel() const;
    bool cancelled() const; // prepare may poll this to stop long work early
    // The commit ran, or the job was dropped (cancelled, failed or shut down).
    bool finished() const;
    std::uint64_t id() const;
    explicit operator bool() const { return state_ != nullptr; }

private:
    friend class JobSystem;
    explicit Job(std::shared_ptr<detail::JobState> s) : state_(std::move(s)) {}
    std::shared_ptr<detail::JobState> state_;
};

// Counters for the overlay and MCP watches (jobs_* watches).
struct JobStats {
    int workers = 0;
    int queued = 0;         // waiting for a worker (cancelled ones count until a worker drops them)
    int running = 0;        // in prepare right now
    int commitsPending = 0; // prepared, waiting for the main thread
    std::uint64_t done = 0;      // commits run since start
    std::uint64_t cancelled = 0; // jobs dropped: cancelled, failed prepare, or shut down
    float lastPumpMs = 0.0f;     // time spent in the last pumpCommits
    int lastPumpCommits = 0;     // commits run by it
    float longestCommitMs = 0.0f; // the slowest single commit since start
    float workerBusy = 0.0f;      // share of worker time spent in prepare between the last two pumps (0..1)
};

class JobSystem {
public:
    JobSystem() = default;
    ~JobSystem(); // shutdown()
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    // Starts `workers` threads (0 = max(1, hardware threads - 2)). Jobs submitted before this wait.
    void start(int workers = 0);
    // Drops every job not yet committed (queued ones never prepare), waits for running prepares
    // to return, and joins the workers. Main thread. start() may be called again afterwards.
    void shutdown();

    // Queues a job (any thread). `prepare` returns a value (or void) that is passed to
    // `commit(R&)` (or `commit()`). The result is created on the worker and destroyed on the
    // main thread. A prepare that throws drops the job (logged).
    template <class Prepare, class Commit> Job submit(float priority, Prepare prepare, Commit commit);

    // New priority for a job still waiting to prepare or to commit (any thread). No effect otherwise.
    void setPriority(const Job& job, float priority);

    // Main thread: runs ready commits, lowest priority first, until `budgetMs` is spent. Always
    // runs at least one if any is ready, so the last one may overrun. Returns the commits run.
    int pumpCommits(float budgetMs);
    // Main thread: waits for every submitted job to prepare and commits all of them, ignoring the
    // budget (loading screens, the editor and tests: "load it all now").
    void flush();

    JobStats stats() const;

private:
    using Key = std::pair<float, std::uint64_t>; // priority, then submission order
    Job submitErased(float priority, std::function<void()> prepare, std::function<void()> commit);
    void workerLoop();
    bool prepareOne(std::unique_lock<std::mutex>& lock); // pops and prepares one job; false if none

    mutable std::mutex mutex_;
    std::condition_variable wake_;    // workers: work queued or stopping
    std::condition_variable settled_; // flush(): a prepare finished
    std::set<Key> queue_;             // waiting to prepare
    std::set<Key> ready_;             // waiting to commit
    std::unordered_map<std::uint64_t, std::shared_ptr<detail::JobState>> live_; // every job in the sets above or preparing
    std::vector<std::thread> threads_;
    std::uint64_t nextId_ = 1;
    int running_ = 0;
    bool stopping_ = false;
    std::uint64_t done_ = 0, cancelled_ = 0;
    float lastPumpMs_ = 0.0f, longestCommitMs_ = 0.0f, workerBusy_ = 0.0f;
    int lastPumpCommits_ = 0;
    std::atomic<std::int64_t> busyNs_{0}; // prepare time, summed over workers
    std::int64_t lastPumpAtNs_ = 0, lastBusyNs_ = 0;
};

template <class Prepare, class Commit> Job JobSystem::submit(float priority, Prepare prepare, Commit commit) {
    using R = std::invoke_result_t<Prepare&>;
    if constexpr (std::is_void_v<R>) {
        return submitErased(priority, std::move(prepare), std::move(commit));
    } else {
        auto slot = std::make_shared<std::optional<R>>();
        return submitErased(
            priority, [slot, p = std::move(prepare)]() mutable { slot->emplace(p()); },
            [slot, c = std::move(commit)]() mutable { c(**slot); });
    }
}

// The engine's job system (started before App::onInit, shut down before App::onShutdown).
JobSystem& jobs();

} // namespace dangine
