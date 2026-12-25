# The standard arm64-windows triplet (vcpkg's), plus one change: Dear ImGui is compiled with its
# test engine hooks (IMGUI_ENABLE_TEST_ENGINE), which the engine implements to list every widget
# for the MCP tools (ui_items, click by label). No test engine library is used.
set(VCPKG_TARGET_ARCHITECTURE arm64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)

if(PORT STREQUAL "imgui")
    set(VCPKG_C_FLAGS "/DIMGUI_ENABLE_TEST_ENGINE")
    set(VCPKG_CXX_FLAGS "/DIMGUI_ENABLE_TEST_ENGINE")
endif()
