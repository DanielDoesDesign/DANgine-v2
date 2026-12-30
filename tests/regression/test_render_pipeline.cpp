// Regression suite (label regression: ctest --preset regression, on a release build; no debug preset runs
// it). The render pipeline's guardrails (docs/design/RENDER_PIPELINE.md): while you work, the guards speak
// in the log; this suite checks now and then, before a release or for an agent, that they still exist and
// still trip.
#include <dangine/guard.h>
#include <dangine/log.h>
#include <dangine/render/stages.h>

#include "render/pipeline_guards.h"

#include <doctest/doctest.h>
#include <imgui.h>

#include <algorithm>
#include <string>
#include <vector>

using namespace dangine;
using render::Group;

namespace {

std::vector<std::string> names(Group g) {
    std::vector<std::string> out;
    for (const render::Stage& s : render::stages())
        if (s.group == g) out.emplace_back(s.name);
    return out;
}

render::StageId idOf(std::string_view name) {
    for (const render::Stage& s : render::stages())
        if (name == s.name) return s.id;
    return 0;
}

std::vector<log::Entry> guardLines() {
    std::vector<log::Entry> out;
    for (log::Entry& e : log::entries())
        if (e.category == "guard") out.push_back(std::move(e));
    return out;
}

using Names = std::vector<std::string>;

// The render pipeline's guards are asserts: a test that trips them on purpose keeps the program going.
struct QuietAsserts {
    bool stops = guard::assertStops();
    QuietAsserts() { guard::setAssertStops(false); }
    ~QuietAsserts() { guard::setAssertStops(stops); }
};

std::string lastGuardLine() {
    const std::vector<log::Entry> lines = guardLines();
    return lines.empty() ? std::string() : lines.back().text;
}

} // namespace

TEST_CASE("the frame's stages: A and B built in, C and D fixed") {
    CHECK(names(Group::SubViewport) == Names{"sky", "world", "sprites", "pixel 2d"});
    CHECK(names(Group::Viewport) == Names{"picture", "smooth sprites", "overlays", "hud"});
    CHECK(names(Group::Debug) == Names{"world debug", "screen debug", "dev tools ui"});
    CHECK(names(Group::Editor) == Names{"editor overlay", "editor ui"});
    CHECK(render::groupLetter(Group::SubViewport) == 'A');
    CHECK(render::groupLetter(Group::Editor) == 'D');
}

TEST_CASE("C and D cannot be added to; each refusal trips a guard") {
    QuietAsserts quiet;
    const auto before = guard::trips();
    CHECK(render::addStage(Group::Debug, "regression debug", 99, "regression") == 0);
    CHECK(render::addStage(Group::Editor, "regression editor", 99, "regression") == 0);
    CHECK(guard::trips() == before + 2);
    CHECK(names(Group::Debug).size() == 3);
    CHECK(names(Group::Editor).size() == 2);
}

TEST_CASE("A and B are open: a stage is added, listed by order and removed; clashes are refused") {
    const render::StageId id = render::addStage(Group::Viewport, "regression minimap", 25, "regression");
    REQUIRE(id != 0);
    QuietAsserts quiet;
    CHECK(std::string(render::stageName(id)) == "regression minimap");
    CHECK(names(Group::Viewport) == Names{"picture", "smooth sprites", "regression minimap", "overlays", "hud"});

    const auto before = guard::trips();
    CHECK(render::addStage(Group::Viewport, "regression minimap", 26, "regression") == 0); // the name is taken
    CHECK(render::addStage(Group::SubViewport, "sky", 50, "regression") == 0);             // in any group
    CHECK(render::addStage(Group::Viewport, "regression inset", 25, "regression") == 0);   // the order is taken
    CHECK(render::addStage(Group::Viewport, "", 27, "regression") == 0);                   // no name
    CHECK(guard::trips() == before + 4);

    CHECK(render::removeStage(id));
    CHECK(names(Group::Viewport) == Names{"picture", "smooth sprites", "overlays", "hud"});
    CHECK_FALSE(render::removeStage(idOf("sky"))); // built in
    CHECK_FALSE(render::removeStage(id));          // gone already
    CHECK(guard::trips() == before + 6);
    CHECK(names(Group::SubViewport) == Names{"sky", "world", "sprites", "pixel 2d"});
}

TEST_CASE("a guard logs a warning once per call site, and counts every trip") {
    const auto before = guard::trips();
    const std::size_t lines = guardLines().size();
    for (int i = 0; i < 3; ++i) DANGINE_GUARD(i < 0, "regression guard {}", i);
    CHECK(guard::trips() == before + 3);
    const std::vector<log::Entry> after = guardLines();
    REQUIRE(after.size() == lines + 1);
    CHECK(after.back().level == log::Level::Warn);
    CHECK(after.back().text.find("regression guard 0") != std::string::npos);
    CHECK(after.back().text.find("test_render_pipeline.cpp:") != std::string::npos); // where it tripped
    DANGINE_GUARD(true, "never logged");
    CHECK(guard::trips() == before + 3);
}

TEST_CASE("an assert logs an error; with stopping off the program goes on") {
    const bool stops = guard::assertStops();
    guard::setAssertStops(false);
    const auto before = guard::trips();
    DANGINE_ASSERT(1 + 1 == 3, "regression assert {}", 7);
    CHECK(guard::trips() == before + 1);
    const std::vector<log::Entry> lines = guardLines();
    REQUIRE_FALSE(lines.empty());
    CHECK(lines.back().level == log::Level::Error);
    CHECK(lines.back().text.find("regression assert 7") != std::string::npos);
    guard::setAssertStops(stops);
}

TEST_CASE("guards 1 and 2 are asserts: a refused stage logs an error") {
    QuietAsserts quiet;
    CHECK(render::addStage(Group::Editor, "regression editor 2", 98, "regression") == 0);
    const std::vector<log::Entry> lines = guardLines();
    REQUIRE_FALSE(lines.empty());
    CHECK(lines.back().level == log::Level::Error);
}

TEST_CASE("guard 3: A and B draw within the frame, C2 inside its hook, C and D into their own targets") {
    QuietAsserts quiet;
    render::PassGuard pass;
    const render::StageId world = idOf("world");
    auto before = guard::trips();
    pass.draw(world); // no frame open
    CHECK(guard::trips() == before + 1);
    CHECK(lastGuardLine().find("outside the frame") != std::string::npos);
    pass.openFrame();
    pass.draw(world);
    pass.closeFrame();
    CHECK(guard::trips() == before + 1);

    before = guard::trips();
    pass.screenDebugDraw(); // outside the hook
    CHECK(guard::trips() == before + 1);
    pass.openScreenDebug();
    pass.screenDebugDraw();
    pass.closeScreenDebug();
    CHECK(guard::trips() == before + 1);

    before = guard::trips();
    CHECK(render::PassGuard::devTarget(Group::Debug, 7, 3, 4));
    CHECK_FALSE(render::PassGuard::devTarget(Group::Debug, 3, 3, 4));  // B's target
    CHECK_FALSE(render::PassGuard::devTarget(Group::Editor, 4, 3, 4)); // the frame's
    CHECK(guard::trips() == before + 2);
}

TEST_CASE("guard 4: only C3 and D2 draw on ImGui's background and foreground lists") {
    QuietAsserts quiet;
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; // no renderer: the atlas is never drawn
    io.DisplaySize = {640, 480};
    io.DeltaTime = 1.0f / 60.0f;

    ImGui::NewFrame();
    render::imgui_lists::beginFrame();
    {
        render::ImGuiListsAllowed devTools; // a banner, as the control indicator draws it
        ImGui::GetForegroundDrawList()->AddRectFilled({10, 10}, {50, 20}, IM_COL32_WHITE);
        render::ImGuiListsAllowed nested; // the outer scope counts
        ImGui::GetBackgroundDrawList()->AddRectFilled({10, 30}, {50, 40}, IM_COL32_WHITE);
    }
    CHECK(render::imgui_lists::allowed() == render::imgui_lists::vertices());
    auto before = guard::trips();
    CHECK(render::imgui_lists::check());
    CHECK(guard::trips() == before);

    ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, {640, 480}, IM_COL32_BLACK); // over the picture
    CHECK_FALSE(render::imgui_lists::check());
    CHECK(guard::trips() == before + 1);
    CHECK(lastGuardLine().find("drew over the window with ImGui") != std::string::npos);
    ImGui::EndFrame();

    ImGui::NewFrame(); // a new frame starts the lists and the allowance afresh
    render::imgui_lists::beginFrame();
    CHECK(render::imgui_lists::vertices() == 0);
    CHECK(render::imgui_lists::check());
    ImGui::EndFrame();
    ImGui::DestroyContext(ctx);
}
