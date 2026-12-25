#pragma once
// Image decoding split from GPU upload, so decoding can run on a worker (see jobs.h):
//
//   jobs().submit(0.0f, [] { return decodeImage("assets/textures/stone.png"); },   // worker
//                 [&](ImageData& img) { tex = uploadImage(renderer, img, "stone"); }); // main thread
//
// loadTexture (renderer.h) is decodeImage + uploadImage in one call on the main thread.
#include <dangine/renderer.h>

#include <cstdint>
#include <string>
#include <vector>

namespace dangine {

// Decoded pixels: RGBA8, top row first. Empty (width 0) when decoding failed.
struct ImageData {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
    bool valid() const { return width > 0 && height > 0; }
};

// Reads and decodes a PNG/TGA/BMP (path relative to the executable). Thread-safe: no GL, no
// shared state (stb_image keeps its error text per thread). Logs and returns an empty image on failure.
ImageData decodeImage(const std::string& relativePath);
// Same from bytes already in memory. Thread-safe.
ImageData decodeImage(const std::uint8_t* bytes, std::size_t size);

// Creates a texture from decoded pixels. Main thread only (GL). 0 for an empty image.
// `name` is only for the log line.
TextureHandle uploadImage(Renderer& renderer, const ImageData& image, const std::string& name = {});

} // namespace dangine
