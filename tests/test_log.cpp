// The log's filters (log.h) and the console's aliases and scripts (console.h).
#include <dangine/console.h>
#include <dangine/files.h>
#include <dangine/log.h>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

using namespace dangine;

TEST_CASE("a category's minimum level drops lines from every output") {
    log::setCategoryLevel("test_chatty", log::Level::Warn);
    log::Channel{"test_chatty"}.info("dropped");
    log::Channel{"test_chatty"}.warn("kept");
    const auto lines = log::tail(50, "[TEST_CHATTY]");
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].find("kept") != std::string::npos);
    CHECK_FALSE(log::passes(log::Output::Console, log::Level::Info, "test_chatty"));
}

TEST_CASE("the HUD shows only the categories turned on for it") {
    CHECK_FALSE(log::passes(log::Output::Hud, log::Level::Info, "test_hud_cat"));
    log::setOutputCategory(log::Output::Hud, "test_hud_cat", true);
    CHECK(log::passes(log::Output::Hud, log::Level::Info, "test_hud_cat"));
    CHECK_FALSE(log::passes(log::Output::Hud, log::Level::Debug, "test_hud_cat")); // the HUD starts at info
    log::Channel{"test_hud_cat"}.info("on the hud");
    CHECK(log::hudEntries().back().text == "on the hud");
    log::clearHud();
    CHECK(log::hudEntries().empty());
}

TEST_CASE("aliases append the words typed after them; scripts run line by line") {
    Console c;
    c.addCommand("t_echo", "", [](const Console::Args& a, std::string& out) {
        for (std::size_t i = 1; i < a.size(); ++i) out += a[i] + ";";
    });
    c.addAlias("t_hi", "t_echo hello");
    CHECK(c.exec("t_hi world") == "hello;world;");
    c.addAlias("t_loop", "t_loop");
    CHECK(c.exec("t_loop").find("nest too deep") != std::string::npos);
    const std::filesystem::path script = std::filesystem::path(executableDir()) / "test_log_script.cfg";
    std::ofstream(script) << "# a comment\n\nt_echo a\n// another\nt_hi b\n";
    std::string out;
    CHECK(c.execFile(script.string(), out));
    CHECK(out == "a;hello;b;");
    std::filesystem::remove(script);
    CHECK_FALSE(c.execFile("no_such_script.cfg", out));
}

TEST_CASE("a line repeated soon after folds into one, moved to the end with a new seq") {
    log::Channel{"test_fold"}.warn("again");
    log::Channel{"test_fold"}.info("between");
    const std::uint64_t before = log::lastSeq();
    log::Channel{"test_fold"}.warn("again");
    const std::vector<log::Entry> after = log::entries(before);
    REQUIRE(after.size() == 1);
    CHECK(after[0].repeats == 2);
    CHECK(after[0].seq > before);
    CHECK(log::format(after[0]).ends_with("again (x2)"));
    CHECK(log::tail(50, "[TEST_FOLD] again").size() == 1);
}

TEST_CASE("lines about an entity carry its id; a timer logs at its scope's end; a break catches a line") {
    log::Channel{"test_about"}.at(24).info("hit");
    CHECK(log::tail(1, "[TEST_ABOUT #24] hit").size() == 1);
    CHECK(log::entries(log::lastSeq() - 1).back().entity == 24);
    {
        const auto t = log::Channel{"test_timed"}.timed("work");
    }
    CHECK(log::tail(1, "[TEST_TIMED] work: ").size() == 1);
    {
        auto t = log::Channel{"test_timed"}.timed("cancelled");
        t.cancel();
    }
    CHECK(log::tail(50, "cancelled").empty());
    log::setBreak("needle here");
    log::Channel{"test_break"}.info("hay");
    CHECK_FALSE(log::takeBreakHit());
    log::Channel{"test_break"}.info("a needle here");
    const auto hit = log::takeBreakHit();
    REQUIRE(hit);
    CHECK(hit->find("a needle here") != std::string::npos);
    CHECK_FALSE(log::takeBreakHit()); // taken once
    CHECK(log::breakHits() == 1);
    log::setBreak("");
}

TEST_CASE("a --json flag comes off the arguments wherever it is") {
    bool had = false;
    const Console::Args a = Console::withoutFlag({"ent_find", "--json", "spawner"}, "--json", had);
    CHECK(had);
    CHECK(a == Console::Args{"ent_find", "spawner"});
    Console::withoutFlag({"ent_find", "spawner"}, "--json", had);
    CHECK_FALSE(had);
}
