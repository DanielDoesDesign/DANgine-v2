# Chainload toolchain for ports that must be built with our own compiler (see arm64-windows.cmake):
# clang-cl, LLVM's MSVC-style driver, so they share the engine's C++ ABI (the engine builds with clang).
# vcpkg builds in a clean environment (LLVM is not on its PATH), so the compiler is looked up here.
find_program(DANGINE_CLANG_CL clang-cl PATHS "$ENV{ProgramFiles}/LLVM/bin" "C:/Program Files/LLVM/bin" REQUIRED)
set(CMAKE_C_COMPILER "${DANGINE_CLANG_CL}")
set(CMAKE_CXX_COMPILER "${DANGINE_CLANG_CL}")
find_program(DANGINE_LLVM_RC llvm-rc PATHS "$ENV{ProgramFiles}/LLVM/bin" "C:/Program Files/LLVM/bin" REQUIRED)
set(CMAKE_RC_COMPILER "${DANGINE_LLVM_RC}") # MSVC's rc is not on vcpkg's PATH either
if(DEFINED _VCPKG_ROOT_DIR)
    include("${_VCPKG_ROOT_DIR}/scripts/toolchains/windows.cmake")
else()
    include("${Z_VCPKG_ROOT_DIR}/scripts/toolchains/windows.cmake")
endif()
