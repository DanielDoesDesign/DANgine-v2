#pragma once
// A task on a thread of its own, its progress read from the main thread (the SFML book's ParallelTask,
// DANgine v1's loading screen): one std::thread, one mutex guarding what both threads touch, a clock.
//
//   ParallelTask task;
//   task.execute(ParallelTask::stall(2.0f)); // the book's dummy work: fills itself over 2 seconds
//   ...each frame:  bar.fill = task.completion();  if (task.isFinished()) ...
//
// Real work reports as it goes: task.execute([](ParallelTask& t) { ...; t.report(0.5f, "half"); });
// The work must not touch GL or the scene (they belong to the main thread). For many small jobs
// committed on the main thread, use jobs.h instead.
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace dangine {

class ParallelTask {
public:
    using Work = std::function<void(ParallelTask&)>;

    ParallelTask() = default;
    ~ParallelTask(); // cancels and joins
    ParallelTask(const ParallelTask&) = delete;
    ParallelTask& operator=(const ParallelTask&) = delete;

    // Starts `work` on a new thread (one running already is cancelled and joined first).
    void execute(Work work);
    // The book's dummy task: reports its elapsed share of `seconds` until they have passed.
    static Work stall(float seconds);

    // Main thread (or any):
    bool isStarted() const;
    bool isFinished() const;
    float completion() const;  // 0..1, as last reported (1 once finished)
    std::string label() const; // what it is doing, as last reported
    double elapsedSeconds() const; // since execute
    void cancel();             // asks the work to stop early (it polls cancelled())
    void wait();               // joins the thread

    // The work's thread:
    void report(float completion, std::string label = {});
    bool cancelled() const;

private:
    mutable std::mutex mutex_; // guards everything below the thread
    std::thread thread_;
    bool started_ = false, finished_ = false, cancelled_ = false;
    float completion_ = 0.0f;
    std::string label_;
    std::chrono::steady_clock::time_point start_;
};

} // namespace dangine
