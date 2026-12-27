// Floating ImGui windows kept as fractions of the game window (ui/relative_windows.h), headless.
#include <doctest/doctest.h>

#include "ui/relative_windows.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <string>

namespace {

void frame(ImVec2 display) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = display;
    io.DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    ImGui::Begin("Panel");
    ImGui::End();
    ImGui::Render();
}

} // namespace

TEST_CASE("relative windows: saved fractions place a window, a resize keeps them, the ini keeps all four") {
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures; // no renderer: the atlas is never drawn
    dangine::relwin::install();
    ImGui::LoadIniSettingsFromMemory("[RelativeWindow][Panel]\nRect=0.5,0.25,0.25,0.5\n");

    frame({1000, 800}); // created (ImGui's own place)
    frame({1000, 800}); // given its saved fractions
    const ImGuiWindow* w = ImGui::FindWindowByName("Panel");
    REQUIRE(w);
    CHECK(w->Pos.x == doctest::Approx(500.0f));
    CHECK(w->Pos.y == doctest::Approx(200.0f));
    CHECK(w->SizeFull.x == doctest::Approx(250.0f));
    CHECK(w->SizeFull.y == doctest::Approx(400.0f));

    frame({2000, 1600}); // the game window doubles: so does the panel, at the same place
    CHECK(w->Pos.x == doctest::Approx(1000.0f));
    CHECK(w->Pos.y == doctest::Approx(400.0f));
    CHECK(w->SizeFull.x == doctest::Approx(500.0f));
    CHECK(w->SizeFull.y == doctest::Approx(800.0f));

    const std::string ini = ImGui::SaveIniSettingsToMemory();
    CHECK(ini.find("[RelativeWindow][Panel]\nRect=0.5000,0.2500,0.2500,0.5000") != std::string::npos);
    ImGui::DestroyContext(ctx);
}
