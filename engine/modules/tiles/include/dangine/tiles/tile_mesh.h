#pragma once
// Meshing a tile map (dangine_tiles, docs/engine/tiles.md): one chunk of kChunkTiles x kChunkTiles tiles at
// a time, as Squadfare's TileChunk_twoMeshArray.gd builds it. Pure CPU work, safe on a job worker.
//
// - Tops: four triangles fanned around the tile's centre; a top edge raised above the tile's base gets a
//   skirt down to the base.
// - Walls: where a neighbour's base is lower (outside the map counts as level 0), a wall from its base up
//   to this tile's, in 0.5 m quads that darken going down, in the wall colour.
// - Textured tops (material id >= 1 with an atlas layer >= 1) go into `textured`, with UVs in the material's
//   atlas cell; vertex-coloured tops and all walls go into `coloured` (drawn with a white texture).
// - Every triangle faces out (counter-clockwise seen from outside). `collision` holds the same surfaces with
//   fewer triangles: a flat top as two, a wall face as one quad its whole height.
//
//   TileMaterials mats = identityMaterials(8, 9);
//   TileChunkMesh c = buildTileChunk(map, mats, look, cx, cz);
//   renderer.createMesh(c.textured); collision.addTriangleMesh(c.collision);
#include <dangine/renderer.h>
#include <dangine/tiles/tile_map.h>

#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace dangine::tiles {

// Material id -> texture atlas layer (the source's MaterialDatabase), and the atlas grid. Layer 0, an id
// past the table and id 0 all mean the tile's vertex colour. Layer L is cell (L % columns, L / columns).
struct TileMaterials {
    std::vector<int> layers; // by material id
    int columns = 8, rows = 9;
    int cellPixels = 64; // the UVs keep half a texel inside the cell

    // The atlas layer of material `id`, 0 for vertex colour.
    int layerOf(int id) const { return id > 0 && id < static_cast<int>(layers.size()) ? layers[static_cast<std::size_t>(id)] : 0; }
};
// The table where material id == layer, for `count` ids (a map without a material database).
TileMaterials identityMaterials(int columns, int rows, int cellPixels = 64);

// How the meshes are lit and coloured: light = ambient + sun * max(0, n . toSun), baked into the vertex
// colours; or, `lit`, left to the renderer (MeshData::lit: the level's environment, environment.h).
struct TileLook {
    bool lit = false;
    glm::vec3 ambient{0.6f};
    glm::vec3 sunColor{0.55f};
    glm::vec3 toSun{0.37f, 0.84f, 0.4f}; // unit length
    glm::vec3 wallColor{0.667f, 0.441f, 0.0f}; // the source's wall material
    float wallDarken = 0.08f;                  // each 0.5 m quad down a wall is this much darker
};

struct TileChunkMesh {
    MeshData textured; // tops with an atlas material
    MeshData coloured; // vertex-coloured tops and the walls
    std::vector<glm::vec3> collision; // the collision triangles, three corners each
    int tops = 0, skirts = 0, walls = 0; // drawn triangles of each kind
};

// Chunk (cx, cz): tiles [cx*16, cx*16+16) x [cz*16, cz*16+16), clipped to the map. Neighbours outside the
// chunk are read from the map, so chunk edges meet without gaps.
TileChunkMesh buildTileChunk(const TileMap& map, const TileMaterials& materials, const TileLook& look, int cx, int cz);

} // namespace dangine::tiles
