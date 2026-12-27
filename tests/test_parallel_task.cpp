#include <dangine/parallel_task.h>

#include <doctest/doctest.h>

#include <chrono>
#include <thread>

using namespace dangine;

TEST_CASE("parallel task: the stall fills itself over its time, then finishes") {
    ParallelTask task;
    CHECK_FALSE(task.isStarted());
    task.execute(ParallelTask::stall(0.15f));
    CHECK(task.isStarted());
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    const float mid = task.completion();
    CHECK(mid > 0.1f);
    CHECK(mid < 1.0f);
    CHECK_FALSE(task.isFinished());
    task.wait();
    CHECK(task.isFinished());
    CHECK(task.completion() == doctest::Approx(1.0f));
}

TEST_CASE("parallel task: work reports progress and a label, and stops when cancelled") {
    ParallelTask task;
    task.execute([](ParallelTask& t) {
        t.report(0.5f, "half");
        while (!t.cancelled()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    });
    for (int i = 0; i < 500 && task.label().empty(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(task.label() == "half");
    CHECK(task.completion() == doctest::Approx(0.5f));
    task.cancel();
    task.wait();
    CHECK(task.isFinished());
}
