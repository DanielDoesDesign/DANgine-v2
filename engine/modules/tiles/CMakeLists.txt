# dangine_tiles: the tile level kind (docs/engine/tiles.md). Tile maps of 1 m tiles in 0.5 m levels, meshed
# in 16 x 16 chunks on the job system, with a Jolt triangle mesh per chunk and an exact height query.
dangine_module(tiles
    src/tile_map.cpp
    src/tile_sidecar.cpp
    src/tile_mesh.cpp
    src/tile_level.cpp
    src/tile_grid.cpp
)
