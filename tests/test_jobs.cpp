#include <dangine/files.h>
#include <dangine/image.h>
#include <dangine/jobs.h>

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

using namespace dangine;
using namespace std::chrono_literals;

namespace {

// Polls until `done` or a generous timeout (a hang fails the check instead of the run).
template <class F> bool waitFor(F done) {
    const auto until = std::chrono::steady_clock::now() + 10s;
    while (!done()) {
        if (std::chrono::steady_clock::now() > until) return false;
        std::this_thread::sleep_for(1ms);
    }
    return true;
}

// Busy-waits: sleep_for can overshoot by a whole timer tick on Windows.
void spin(std::chrono::microseconds d) {
    const auto until = std::chrono::steady_clock::now() + d;
    while (std::chrono::steady_clock::now() < until) {
    }
}

} // namespace

TEST_CASE("jobs: prepares and commits run lowest priority first, results reach the commit") {
    JobSystem js;
    std::mutex m;
    std::vector<int> prepared, committed;
    const float priorities[] = {5.0f, 1.0f, 3.0f, 0.5f, 4.0f};
    for (float p : priorities) {
        js.submit(
            p,
            [&, p] {
                std::lock_guard lock(m);
                prepared.push_back(static_cast<int>(p * 10));
                return static_cast<int>(p * 10);
            },
            [&](int& v) { committed.push_back(v); });
    }
    js.start(1); // one worker: prepares run strictly in queue order
    REQUIRE(waitFor([&] { return js.stats().commitsPending == 5; }));
    CHECK(prepared == std::vector<int>{5, 10, 30, 40, 50});
    CHECK(js.pumpCommits(1000.0f) == 5);
    CHECK(committed == std::vector<int>{5, 10, 30, 40, 50});
    const JobStats st = js.stats();
    CHECK(st.done == 5);
    CHECK(st.queued == 0);
    CHECK(st.commitsPending == 0);
    CHECK(st.lastPumpCommits == 5);
}

TEST_CASE("jobs: priorities update while queued and while waiting to commit") {
    JobSystem js;
    std::vector<int> order;
    Job a = js.submit(1.0f, [] { return 1; }, [&](int& v) { order.push_back(v); });
    Job b = js.submit(2.0f, [] { return 2; }, [&](int& v) { order.push_back(v); });
    Job c = js.submit(3.0f, [] { return 3; }, [&](int& v) { order.push_back(v); });
    js.setPriority(c, 0.0f); // queued: c prepares first
    js.start(1);
    REQUIRE(waitFor([&] { return js.stats().commitsPending == 3; }));
    js.setPriority(a, 10.0f); // ready: a commits last
    js.pumpCommits(1000.0f);
    CHECK(order == std::vector<int>{3, 2, 1});
    js.setPriority(a, 0.0f); // finished: ignored
    CHECK(a.finished());
}

TEST_CASE("jobs: a job cancelled before its prepare runs neither function") {
    JobSystem js;
    bool prepared = false, committed = false;
    Job job = js.submit(0.0f, [&] { prepared = true; }, [&] { committed = true; });
    CHECK(job.id() != 0);
    job.cancel();
    CHECK(job.cancelled());
    js.start(1);
    js.flush();
    CHECK_FALSE(prepared);
    CHECK_FALSE(committed);
    CHECK(job.finished());
    CHECK(js.stats().cancelled == 1);
    CHECK(js.stats().done == 0);
}

TEST_CASE("jobs: a job cancelled during or after its prepare skips its commit") {
    JobSystem js;
    js.start(1);
    std::atomic<bool> release{false};
    bool committed = false;
    Job during = js.submit(0.0f, [&] { while (!release) std::this_thread::yield(); return 7; },
                           [&](int&) { committed = true; });
    REQUIRE(waitFor([&] { return js.stats().running == 1; }));
    during.cancel(); // mid-prepare
    release = true;
    REQUIRE(waitFor([&] { return during.finished(); }));
    CHECK(js.pumpCommits(1000.0f) == 0);
    CHECK_FALSE(committed);

    Job after = js.submit(0.0f, [] { return 1; }, [&](int&) { committed = true; });
    REQUIRE(waitFor([&] { return js.stats().commitsPending == 1; }));
    after.cancel(); // prepared, waiting for the main thread
    CHECK(js.pumpCommits(1000.0f) == 0);
    CHECK_FALSE(committed);
    CHECK(after.finished());
    CHECK(js.stats().cancelled == 2);
    CHECK(js.stats().commitsPending == 0);
}

TEST_CASE("jobs: pumpCommits keeps to its budget over several pumps") {
    JobSystem js;
    int commits = 0;
    for (int i = 0; i < 10; ++i) {
        js.submit(static_cast<float>(i), [] { return 0; }, [&](int&) {
            spin(3ms);
            ++commits;
        });
    }
    js.start(2);
    REQUIRE(waitFor([&] { return js.stats().commitsPending == 10; }));
    int pumps = 0;
    while (commits < 10 && pumps < 100) {
        const int n = js.pumpCommits(5.0f); // 3 ms commits: the second one crosses 5 ms
        CHECK(n >= 1);
        CHECK(n <= 2);
        ++pumps;
    }
    CHECK(commits == 10);
    CHECK(pumps >= 5);
    CHECK(js.stats().longestCommitMs >= 3.0f);
    CHECK(js.stats().lastPumpMs >= 3.0f);
}

TEST_CASE("jobs: every pump runs at least one ready commit, even with no budget") {
    JobSystem js;
    int commits = 0;
    for (int i = 0; i < 3; ++i) js.submit(0.0f, [] { return 0; }, [&](int&) { ++commits; });
    js.start(1);
    REQUIRE(waitFor([&] { return js.stats().commitsPending == 3; }));
    CHECK(js.pumpCommits(0.0f) == 1);
    CHECK(js.pumpCommits(-1.0f) == 1);
    CHECK(js.pumpCommits(0.0f) == 1);
    CHECK(js.pumpCommits(0.0f) == 0); // nothing left
    CHECK(commits == 3);
}

TEST_CASE("jobs: shutdown with pending work drops it without hanging") {
    std::atomic<int> prepared{0};
    int committed = 0;
    std::vector<Job> handles;
    {
        JobSystem js;
        js.start(2);
        for (int i = 0; i < 500; ++i) {
            handles.push_back(js.submit(static_cast<float>(i), [&] {
                std::this_thread::sleep_for(1ms);
                ++prepared;
                return std::vector<int>(64, i); // a result that owns memory
            }, [&](std::vector<int>&) { ++committed; }));
        }
        REQUIRE(waitFor([&] { return prepared > 4; }));
        js.shutdown();
        CHECK(js.stats().queued == 0);
        CHECK(js.stats().running == 0);
        CHECK(js.stats().commitsPending == 0);
        CHECK(js.stats().workers == 0);
        CHECK(js.stats().cancelled == 500);
        CHECK(js.pumpCommits(1000.0f) == 0);

        // Restartable; and the destructor shuts down again with work pending.
        js.start(1);
        for (int i = 0; i < 50; ++i) js.submit(0.0f, [] { std::this_thread::sleep_for(1ms); }, [&] { ++committed; });
    }
    CHECK(committed == 0);
    CHECK(prepared < 500);
    for (const Job& j : handles) CHECK(j.finished());
}

TEST_CASE("jobs: flush prepares and commits everything, with or without workers") {
    for (int workers : {0, 3}) {
        JobSystem js;
        if (workers) js.start(workers);
        int sum = 0;
        for (int i = 1; i <= 100; ++i) js.submit(static_cast<float>(i), [i] { return i; }, [&](int& v) { sum += v; });
        js.flush();
        CHECK(sum == 5050);
        CHECK(js.stats().done == 100);
    }
}

TEST_CASE("jobs: a prepare that throws drops its job") {
    JobSystem js;
    js.start(1);
    bool committed = false;
    Job job = js.submit(0.0f, []() -> int { throw std::runtime_error("boom"); }, [&](int&) { committed = true; });
    js.flush();
    CHECK(job.finished());
    CHECK_FALSE(committed);
    CHECK(js.stats().cancelled == 1);
}

TEST_CASE("jobs: stress, many jobs with priority updates and cancels from the main thread") {
    constexpr int N = 4000;
    JobSystem js;
    js.start(4);
    const std::thread::id mainThread = std::this_thread::get_id();
    std::vector<std::atomic<int>> prepares(N), commits(N);
    std::atomic<int> preparedOnMain{0};
    std::vector<Job> handles;
    handles.reserve(N);
    std::mt19937 rng(1234);
    std::uniform_real_distribution<float> prio(0.0f, 100.0f);
    for (int i = 0; i < N; ++i) {
        handles.push_back(js.submit(prio(rng), [&, i] {
            if (std::this_thread::get_id() == mainThread) ++preparedOnMain;
            ++prepares[i];
            int x = i;
            for (int k = 0; k < 200; ++k) x = x * 1103515245 + 12345; // a little work
            return std::pair<int, int>(i, x);
        }, [&](std::pair<int, int>& r) { ++commits[r.first]; }));
    }
    std::uniform_int_distribution<int> pick(0, N - 1);
    std::vector<char> cancelled(N, 0);
    int rounds = 0;
    while (rounds < 100000) {
        for (int k = 0; k < 20; ++k) js.setPriority(handles[pick(rng)], prio(rng));
        if (rounds % 3 == 0) {
            const int c = pick(rng);
            handles[c].cancel();
            cancelled[c] = 1;
        }
        js.pumpCommits(1.0f);
        ++rounds;
        const JobStats st = js.stats();
        if (st.queued == 0 && st.running == 0 && st.commitsPending == 0) break;
    }
    REQUIRE(rounds < 100000);
    const JobStats st = js.stats();
    CHECK(st.done + st.cancelled == N);
    CHECK(preparedOnMain == 0);
    int done = 0;
    for (int i = 0; i < N; ++i) {
        CHECK(prepares[i] <= 1);
        CHECK(commits[i] <= 1);
        CHECK(handles[i].finished());
        if (!cancelled[i]) CHECK(commits[i] == 1); // never cancelled: committed exactly once
        if (commits[i]) CHECK(prepares[i] == 1);
        done += commits[i];
    }
    CHECK(static_cast<std::uint64_t>(done) == st.done);
}

TEST_CASE("jobs: decodeImage on a worker matches the main thread") {
    const std::filesystem::path file =
        std::filesystem::path(DANGINE_SOURCE_DIR) / "game/sandbox/assets/textures/barrel.png";
    std::ifstream in(file, std::ios::binary);
    REQUIRE(in);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    const ImageData mainImage = decodeImage(bytes.data(), bytes.size());
    REQUIRE(mainImage.valid());
    CHECK(mainImage.rgba.size() == static_cast<std::size_t>(mainImage.width) * mainImage.height * 4);

    JobSystem js;
    js.start(2);
    std::vector<ImageData> fromWorkers;
    for (int i = 0; i < 8; ++i) { // several at once: decoding shares no state
        js.submit(0.0f, [&bytes] { return decodeImage(bytes.data(), bytes.size()); },
                  [&](ImageData& img) { fromWorkers.push_back(std::move(img)); });
    }
    // The path overload reads relative to the executable (assets are copied next to it with the sandbox).
    const bool haveAsset = std::filesystem::exists(std::filesystem::path(executableDir()) / "assets/textures/barrel.png");
    if (haveAsset) {
        js.submit(0.0f, [] { return decodeImage("assets/textures/barrel.png"); },
                  [&](ImageData& img) { fromWorkers.push_back(std::move(img)); });
    }
    const int expected = haveAsset ? 9 : 8;
    REQUIRE(waitFor([&] { return js.stats().commitsPending == expected; })); // all decoded on workers
    js.pumpCommits(1000.0f);
    REQUIRE(fromWorkers.size() == static_cast<std::size_t>(expected));
    for (const ImageData& img : fromWorkers) {
        CHECK(img.width == mainImage.width);
        CHECK(img.height == mainImage.height);
        CHECK(img.rgba == mainImage.rgba);
    }
    CHECK_FALSE(decodeImage("assets/no_such_texture.png").valid());
}
