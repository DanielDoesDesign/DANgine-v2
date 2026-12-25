#include <dangine/console.h>
#include <dangine/cvar.h>

#include <doctest/doctest.h>

using namespace dangine;

TEST_CASE("cvar registration, typed reads and set results") {
    CVarRegistry reg;
    CVar* w = reg.add("t_width", "320", "width");
    REQUIRE(w != nullptr);
    CHECK(w->asInt() == 320);
    CHECK(reg.add("t_width", "999", "dup") == w); // re-registering keeps the original
    CHECK(reg.set("t_width", "160") == CVarRegistry::SetResult::Ok);
    CHECK(w->asInt() == 160);
    CHECK(w->modificationCount == 1);
    CHECK(reg.set("missing", "1") == CVarRegistry::SetResult::Unknown);

    reg.add("t_ro", "x", "read only", CVAR_READONLY);
    CHECK(reg.set("t_ro", "y") == CVarRegistry::SetResult::ReadOnly);
    CHECK(reg.set("t_ro", "y", true) == CVarRegistry::SetResult::Ok);

    CVar* f = reg.add("t_float", "1.5", "");
    CHECK(f->asFloat() == doctest::Approx(1.5f));
    CHECK(f->asInt() == 1);
    CVar* b = reg.add("t_bool", "true", "");
    CHECK(b->asBool());
}

TEST_CASE("console tokenizer honours quotes") {
    auto args = Console::tokenize("  set  name \"hello world\" \"\"  ");
    REQUIRE(args.size() == 4);
    CHECK(args[0] == "set");
    CHECK(args[1] == "name");
    CHECK(args[2] == "hello world");
    CHECK(args[3].empty());
}

TEST_CASE("console exec: commands, cvar fallback, statements") {
    Console c;
    c.addCommand("say", "", [](const Console::Args& a, std::string& out) { out += a.size() > 1 ? a[1] : ""; });
    cvars().add("test_console_var", "1", "test");
    CHECK(c.exec("say hi") == "hi");
    CHECK(c.exec("say a; say b") == "ab");
    CHECK(c.exec("say \"x;y\"") == "x;y");
    c.exec("test_console_var 42");
    CHECK(cvars().find("test_console_var")->asInt() == 42);
    CHECK(c.exec("nope").find("unknown") != std::string::npos);
}

TEST_CASE("commands and cvars know whether the engine or a game registered them") {
    CHECK(fromEngineSource("C:/softdev/DANgine/engine/src/core/engine.cpp"));
    CHECK(fromEngineSource(R"(C:\softdev\DANgine\engine\src\editor\editor.cpp)"));
    CHECK_FALSE(fromEngineSource("C:/softdev/DANgine/game/sandbox/src/main.cpp"));
    CHECK_FALSE(fromEngineSource("C:/softdev/DANgine/tests/engine_only/main.cpp"));
    Console c;
    c.addCommand("from_test", "", [](const Console::Args&, std::string&) {}); // this file is under tests/
    CHECK_FALSE(c.commandFromEngine("from_test"));
    CHECK_FALSE(cvars().add("test_origin_var", "0", "test")->engine);
}
