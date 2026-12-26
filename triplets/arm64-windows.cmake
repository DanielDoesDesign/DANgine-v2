# The standard arm64-windows triplet (vcpkg's), plus two changes:
# - Dear ImGui is compiled with its test engine hooks (IMGUI_ENABLE_TEST_ENGINE), which the engine
#   implements to list every widget for the MCP tools (ui_items, click by label). No test engine
#   library is used.
# - Jolt Physics is a static library built with clang-cl (clang-cl.cmake). Built with MSVC, its C++
#   interface did not match ours: Jolt calls back into the engine's layer classes, and values returned
#   across that line arrived garbled.
set(VCPKG_TARGET_ARCHITECTURE arm64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)

if(PORT STREQUAL "imgui")
    set(VCPKG_C_FLAGS "/DIMGUI_ENABLE_TEST_ENGINE")
    set(VCPKG_CXX_FLAGS "/DIMGUI_ENABLE_TEST_ENGINE")
endif()

if(PORT STREQUAL "joltphysics")
    set(VCPKG_LIBRARY_LINKAGE static)
    set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/clang-cl.cmake")
endif()
