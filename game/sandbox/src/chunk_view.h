#pragma once
// Seeing the overworld's chunks (docs/design/STREAMING.md stage 2). With r_show_chunks 1 every chunk
// the streamer holds is outlined on the ground, a little inside its edges (neighbours show as two
// lines), coloured by state and detail: loaded chunks by their LOD step (1 green, 2 yellow, 4 orange,
// 8 red), loading ones blue, queued ones grey. Walking, the ring fills in ahead and empties behind.
// Drawn over everything (through hills), in game and in the editor's 3D view; the F3 screen's
// Chunk outlines and the editor's View > Chunks toggle it.
#include <dangine/chunk_stream.h>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <vector>

struct GameContext;
namespace dangine {
class Renderer;
}

// One line of the drawing, in world space.
struct ChunkLine {
    glm::vec3 a, b;
    int colour = 0; // index into chunkPalette()
};

// The colours (RGBA, 0..1): LOD steps 1, 2, 4, 8, then loading, then queued.
const std::vector<glm::vec4>& chunkPalette();
// A chunk's colour index in chunkPalette().
int chunkColour(const dangine::ChunkStreamer::ChunkInfo& chunk);
// Each chunk's outline: its cells clipped to `world` (cells of `hf`), `inset` metres inside its
// edges, one segment per cell along each side, `lift` metres over the ground of `hf`.
std::vector<ChunkLine> chunkLines(const dangine::Heightfield& hf, const std::vector<dangine::ChunkStreamer::ChunkInfo>& chunks,
                                  const dangine::HeightfieldCellRect& world, float inset = 0.3f, float lift = 0.15f);

// Queues the outlines as overlay wire for the current camera when r_show_chunks is on (after the world).
void drawChunkView(const GameContext& ctx, dangine::Renderer& r, const dangine::ChunkStreamer& streamer);
// The r_show_chunks cvar. Once, at start-up.
void registerChunkView();
