#include "tile_meshes.h"
#include "tile_meshes_l52.h"

namespace iris {
const BakedModel* tile_mesh(LevelId id, int tile, bool pc) {
    if (id == LevelId::L52) {
        const int count = (int)(sizeof(L52_TILE_MESHES) / sizeof(L52_TILE_MESHES[0])) / 2;
        if (tile < 0 || tile >= count) return nullptr;
        const BakedModel& m = L52_TILE_MESHES[tile * 2 + (pc ? 1 : 0)];
        return m.nt > 0 ? &m : nullptr;
    }
    return nullptr;
}
} // namespace iris
