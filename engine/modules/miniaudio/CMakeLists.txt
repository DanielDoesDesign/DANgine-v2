# dangine_miniaudio: the audio service's real backend, on miniaudio (docs/engine/audio.md). Opt-in: a
# game links it and calls registerMiniaudio() in its init; snd_backend "miniaudio" then makes the sound.
find_path(MINIAUDIO_INCLUDE_DIR miniaudio.h REQUIRED) # header-only (vcpkg "miniaudio")
dangine_module(miniaudio
    src/miniaudio_audio.cpp
    src/miniaudio_impl.c
)
target_include_directories(dangine_miniaudio PRIVATE ${MINIAUDIO_INCLUDE_DIR})
target_compile_definitions(dangine_miniaudio PRIVATE MA_NO_ENCODING MA_NO_GENERATION)
# The library's own code: its warnings are not ours.
set_source_files_properties(src/miniaudio_impl.c PROPERTIES COMPILE_OPTIONS "-w")
