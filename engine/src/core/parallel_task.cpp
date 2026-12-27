#include <dangine/parallel_task.h>

#include <algorithm>
#include <chrono>

namespace dangine {

ParallelTask::~ParallelTask() {
    cancel();
    wait();
}

void ParallelTask::execute(Work work) {
    cancel();
    wait();
    {
        std::lock_guard lock(mutex_);
        started_ = true;
        finished_ = cancelled_ = false;
        completion_ = 0.0f;
        label_.clear();
        start_ = std::chrono::steady_clock::now();
    }
    thread_ = std::thread([this, work = std::move(work)] {
        if (work) work(*this);
        std::lock_guard lock(mutex_); // finished_ is read from the main thread: guarded
        finished_ = true;
        completion_ = 1.0f;
    });
}

ParallelTask::Work ParallelTask::stall(float seconds) {
    return [seconds](ParallelTask& task) {
        // The book's dummy work: busy until the clock says so, its completion the time passed.
        while (!task.cancelled()) {
            const double t = task.elapsedSeconds();
            if (t >= seconds) break;
            task.report(static_cast<float>(t / std::max(seconds, 1e-3f)), "stalling");
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    };
}

bool ParallelTask::isStarted() const {
    std::lock_guard lock(mutex_);
    return started_;
}

bool ParallelTask::isFinished() const {
    std::lock_guard lock(mutex_);
    return finished_;
}

float ParallelTask::completion() const {
    std::lock_guard lock(mutex_);
    return completion_;
}

std::string ParallelTask::label() const {
    std::lock_guard lock(mutex_);
    return label_;
}

double ParallelTask::elapsedSeconds() const {
    std::lock_guard lock(mutex_);
    return started_ ? std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count() : 0.0;
}

void ParallelTask::cancel() {
    std::lock_guard lock(mutex_);
    cancelled_ = true;
}

void ParallelTask::wait() {
    if (thread_.joinable()) thread_.join();
}

void ParallelTask::report(float completion, std::string label) {
    std::lock_guard lock(mutex_);
    completion_ = std::clamp(completion, 0.0f, 1.0f);
    if (!label.empty()) label_ = std::move(label);
}

bool ParallelTask::cancelled() const {
    std::lock_guard lock(mutex_);
    return cancelled_;
}

} // namespace dangine
